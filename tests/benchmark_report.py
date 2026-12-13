"""Summarize benchmark artifacts without imposing performance thresholds."""

import json
from pathlib import Path
import statistics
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


def speed(out):
    current = read_native(out / "benchmark.json")
    print("| Case | CPU median ns | Min ns | Max ns | CV % |")
    print("| --- | ---: | ---: | ---: | ---: |")
    for name, values in sorted(current.items()):
        cv = 100 * statistics.stdev(values) / statistics.mean(values)
        print(f"| {name} | {median(values):.4f} | {min(values):.4f} | {max(values):.4f} | {cv:.2f} |")
    if not (out / "baseline-first.json").exists():
        return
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
