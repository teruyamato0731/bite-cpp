"""Summarize benchmark artifacts without imposing performance thresholds."""

import json
from pathlib import Path
import statistics
import re
import shlex
import subprocess
import sys


def read_native(path):
    groups = {}
    for entry in json.loads(path.read_text())["benchmarks"]:
        if entry.get("error_occurred") or entry.get("error_message"):
            raise RuntimeError(f"benchmark failed: {entry}")
        if entry.get("run_type") == "aggregate":
            continue
        if entry["time_unit"] != "ns":
            raise RuntimeError(f"unexpected time unit: {entry}")
        groups.setdefault(entry["run_name"], []).append(entry["cpu_time"])
    if not groups or any(len(values) != 5 for values in groups.values()):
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


def speed(out):
    current = read_native(out / "benchmark.json")
    print("| Case | CPU median ns | Min ns | Max ns | CV % |")
    print("| --- | ---: | ---: | ---: | ---: |")
    for name, values in sorted(current.items()):
        cv = 100 * statistics.stdev(values) / statistics.mean(values)
        print(f"| {name} | {median(values):.4f} | {min(values):.4f} | {max(values):.4f} | {cv:.2f} |")
    assembly_summary(out)
    if not (out / "baseline-first.json").exists():
        return
    check_commands(out)
    first = read_native(out / "baseline-first.json")
    second = read_native(out / "current-second.json")
    last = read_native(out / "baseline-last.json")
    legacy = {name for name in current if not name.startswith("BM_Schema")}
    if set(first) != legacy or set(second) != legacy or set(last) != legacy:
        raise RuntimeError("legacy benchmark sets differ")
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


def arm(root):
    print("| CPU | Object | Text | Data | BSS | Max frame | Reference text/data/bss/frame |")
    print("| --- | --- | ---: | ---: | ---: | ---: | --- |")
    objects = sorted((root / "size").glob("*/*.o"))
    if not objects:
        raise RuntimeError("missing ARM objects")
    for obj in objects:
        reference = root / "size-reference" / obj.parent.name / obj.name
        ref = "/".join(map(str, object_metrics(reference))) if reference.exists() else "-"
        metrics = " | ".join(map(str, object_metrics(obj)))
        print(f"| {obj.parent.name} | {obj.stem} | {metrics} | {ref} |")


if __name__ == "__main__":
    {"speed": speed, "arm": arm}[sys.argv[1]](Path(sys.argv[2]))
