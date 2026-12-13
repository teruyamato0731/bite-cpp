"""Summarize benchmark artifacts without imposing performance thresholds."""

import argparse
from collections import Counter
import json
import math
from pathlib import Path
import statistics
import re
import shlex
import subprocess
import sys


def require_cases(actual, expected, label):
    if actual != expected:
        raise RuntimeError(
            f"{label}: missing {sorted(expected - actual)}, "
            f"unexpected {sorted(actual - expected)}"
        )


def registered_cases(path, vector, schemas):
    names = path.read_text().splitlines()
    if not names or any(not name for name in names) or len(names) != len(set(names)):
        raise RuntimeError(f"empty or duplicate registrations: {path}")
    categories = Counter()
    for name in names:
        if name.startswith(("BM_Encode<", "BM_Decode<", "BM_DecodeInto<")):
            category = "composite"
        elif name.startswith(("BM_Sequence<WordVector,", "BM_Sequence<OptionalVector,")):
            category = "vector"
        elif name.startswith("BM_Sequence<"):
            category = "sequence"
        elif name.startswith("BM_Schema<"):
            category = "schema"
        else:
            raise RuntimeError(f"unknown benchmark category: {name}")
        categories[category] += 1
    expected = {"composite": 9, "sequence": 18, "vector": 8 if vector else 0,
                "schema": 32 if schemas else 0}
    if any(categories[name] != count for name, count in expected.items()):
        raise RuntimeError(f"{path}: expected categories {expected}, got {dict(categories)}")
    return set(names)


def record_features(commands, output):
    # Probe the actual sequence translation unit with its compiler and flags,
    # rather than inferring library support from the selected language mode.
    entries = [e for e in json.loads(commands.read_text())
               if Path(e["file"]).name == "benchmark_sequences.cpp"]
    if len(entries) != 1:
        raise RuntimeError(f"expected one sequence compile command: {commands}")
    entry = entries[0]
    args = iter(entry.get("arguments") or shlex.split(entry["command"]))
    command = []
    for arg in args:
        if arg == "-o":
            next(args)
        elif arg != "-c":
            command.append(arg)
    macros = subprocess.check_output(command + ["-E", "-dM"],
                                     cwd=entry["directory"], text=True)
    features = [line for line in macros.splitlines()
                if re.match(r"#define (__cpp_lib_inplace_vector|__GLIBCXX__|_GLIBCXX_RELEASE|_LIBCPP_VERSION) ", line)]
    output.write_text("\n".join(sorted(features)) + "\n")


def has_vector(path):
    match = re.search(r"^#define __cpp_lib_inplace_vector (\d+)L?$",
                      path.read_text(), re.MULTILINE)
    return bool(match and int(match[1]) >= 202406)


def read_native(path, expected):
    groups = {}
    indices = {}
    for entry in json.loads(path.read_text())["benchmarks"]:
        if entry.get("error_occurred") or entry.get("error_message"):
            raise RuntimeError(f"benchmark failed: {entry}")
        name = entry["run_name"]
        if name not in expected:
            raise RuntimeError(f"{path}: unexpected benchmark {name}")
        if entry.get("run_type") == "aggregate":
            continue
        if entry["run_type"] != "iteration" or entry["time_unit"] != "ns":
            raise RuntimeError(f"unexpected iteration: {entry}")
        index = entry["repetition_index"]
        seen = indices.setdefault(name, set())
        if (entry["repetitions"] != 5 or index not in range(5)
                or index in seen or entry["iterations"] <= 0
                or not math.isfinite(entry["cpu_time"]) or entry["cpu_time"] <= 0
                or not math.isfinite(entry["real_time"]) or entry["real_time"] <= 0):
            raise RuntimeError(f"invalid repetition: {entry}")
        seen.add(index)
        groups.setdefault(name, []).append(entry["cpu_time"])
    require_cases(set(groups), expected, str(path))
    if any(seen != set(range(5)) for seen in indices.values()):
        raise RuntimeError(f"missing repetitions: {path}")
    return groups


def median(values):
    return statistics.median(values)


def check_commands(out):
    def commands(path):
        result = {}
        for entry in json.loads(path.read_text()):
            source = Path(entry["file"])
            if source.name not in ("benchmark_speed.cpp", "benchmark_sequences.cpp"):
                continue
            root = str(source.parent.parent)
            command = entry.get("arguments") or shlex.split(entry["command"])
            result[source.name] = [arg.replace(root, "<source>") for arg in command]
        return result

    current = commands(out / "compile_commands.json")
    reference = commands(out / "baseline-compile_commands.json")
    if len(current) != 2 or current != reference:
        raise RuntimeError(f"legacy compiler commands differ: {current} / {reference}")
    print("\nIdentical legacy compiler commands (source roots normalized):")
    for name, command in sorted(current.items()):
        print(name, shlex.join(command))


def assembly_summary(out):
    # The full disassembly is retained. Report the representative hot
    # benchmark functions and their calls for inspection in the job log.
    for path in (out / "current.asm", out / "baseline.asm"):
        if not path.exists():
            continue
        functions = {}
        name = None
        for line in path.read_text().splitlines():
            match = re.match(r"^[0-9a-f]+ <(.+)>:$", line)
            if match:
                name = match[1]
                if ".cold" not in name and (
                    ("BM_Schema<" in name and ("BulkMatrix" in name or "ElementMatrix" in name))
                    or ("BM_Sequence<" in name and ("basic_string_view" in name or "span<unsigned int, 18446744073709551615" in name))
                ):
                    functions[name] = []
            elif name in functions and re.match(r"^\s*[0-9a-f]+:", line):
                functions[name].append(line)
        print(f"\nDisassembly summary ({path.name}):")
        for name, lines in functions.items():
            calls = [line for line in lines if re.search(r"\bcallq?\b", line)]
            print(f"{name}: {len(lines)} instructions; {len(calls)} call instructions")
            for line in calls[:12]:
                print(line)
        # Keep the full encode-loop bodies for both matrix archive styles.
        if path.name == "current.asm":
            for name, lines in functions.items():
                if "BM_Schema<" in name and "Operation)0>" in name:
                    print(f"\n{name}")
                    print("\n".join(lines))


def speed(out, baseline):
    vector = has_vector(out / "features.txt")
    registered = registered_cases(out / "registered.txt", vector, schemas=True)
    current = read_native(out / "benchmark.json", registered)
    if baseline:
        legacy = {name for name in registered if not name.startswith("BM_Schema<")}
        reference = registered_cases(out / "baseline-registered.txt",
                                     has_vector(out / "baseline-features.txt"),
                                     schemas=False)
        require_cases(reference, legacy, "legacy registrations")
        check_commands(out)
        first = read_native(out / "baseline-first.json", reference)
        second = read_native(out / "current-second.json", legacy)
        last = read_native(out / "baseline-last.json", reference)
    elif any((out / name).exists() for name in
             ("baseline-first.json", "current-second.json", "baseline-last.json",
              "baseline-registered.txt", "baseline-features.txt")):
        raise RuntimeError("unexpected baseline data in current-only report")
    print(f"Validated {len(registered)} registered cases, five repetitions each")
    print("| Case | CPU median ns | Min ns | Max ns | CV % |")
    print("| --- | ---: | ---: | ---: | ---: |")
    for name, values in sorted(current.items()):
        cv = 100 * statistics.stdev(values) / statistics.mean(values)
        print(f"| {name} | {median(values):.4f} | {min(values):.4f} | {max(values):.4f} | {cv:.2f} |")
    assembly_summary(out)
    if not baseline:
        return
    print("\nLegacy regression, baseline/current/current/baseline order:")
    print("| Case | Base 1 ns | Current 1 ns | Current 2 ns | Base 2 ns | Ratio 1 | Ratio 2 |")
    print("| --- | ---: | ---: | ---: | ---: | ---: | ---: |")
    for name in sorted(first):
        a, b, c, d = (median(group[name]) for group in (first, current, second, last))
        print(f"| {name} | {a:.4f} | {b:.4f} | {c:.4f} | {d:.4f} | {b/a:.4f} | {c/d:.4f} |")


def object_metrics(obj):
    rows = subprocess.check_output(["arm-none-eabi-size", str(obj)], text=True).splitlines()
    text, data, bss = map(int, rows[-1].split()[:3])
    frames = [line.rsplit("\t", 2) for line in obj.with_suffix(".su").read_text().splitlines()]
    maximum = max((int(row[1]) for row in frames), default=0)
    return text, data, bss, maximum


def arm_objects(root, reference):
    # The same schema/operation groups as bench:size; no list of 105 paths.
    cpus = ("cortex-m0plus", "cortex-m4", "cortex-m7")
    operations = ("encode", "decode", "decode_into")
    schemas = {"small": operations, "large": operations}
    if not reference:
        schemas["small"] += ("size",)
        for schema in ("ExternalSmall", "CustomSmall", "MemberMatrix",
                       "BulkMatrix", "ElementMatrix", "CheckedPercent", "SensorPacket"):
            schemas[schema] = operations + ("size",)
    expected = {f"{cpu}/{schema}-{op}" for cpu in cpus
                for schema, ops in schemas.items() for op in ops}
    for suffix in (".o", ".su", ".asm"):
        actual = {str(path.relative_to(root).with_suffix("")) for path in root.rglob(f"*{suffix}")
                  if path.is_file() and path.stat().st_size > 0}
        require_cases(actual, expected, f"{root} ({suffix})")
    return [root / f"{name}.o" for name in sorted(expected)]


def arm(root, baseline):
    objects = arm_objects(root / "size", reference=False)
    reference_root = root / "size-reference"
    references = set(arm_objects(reference_root, reference=True)) if baseline else set()
    if not baseline and reference_root.exists():
        raise RuntimeError("unexpected reference directory in current-only report")
    print(f"Validated {len(objects)} current and {len(references)} reference objects and companions")
    print("| CPU | Object | Text | Data | BSS | Max frame | Reference text/data/bss/frame |")
    print("| --- | --- | ---: | ---: | ---: | ---: | --- |")
    for obj in objects:
        reference = reference_root / obj.parent.name / obj.name
        ref = "/".join(map(str, object_metrics(reference))) if reference in references else "-"
        metrics = " | ".join(map(str, object_metrics(obj)))
        print(f"| {obj.parent.name} | {obj.stem} | {metrics} | {ref} |")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("speed", "arm", "features"))
    parser.add_argument("path", type=Path)
    parser.add_argument("--baseline", action="store_true")
    args = parser.parse_args()
    if args.mode == "features":
        prefix = "baseline-" if args.baseline else ""
        record_features(args.path / f"{prefix}compile_commands.json",
                        args.path / f"{prefix}features.txt")
    else:
        {"speed": speed, "arm": arm}[args.mode](args.path, args.baseline)
