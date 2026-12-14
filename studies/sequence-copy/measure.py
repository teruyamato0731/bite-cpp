"""Run isolated header variants under the same compiler and runner."""
from pathlib import Path
import json
import os
import statistics
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

from variants import MODES, generate

ROOT = Path("build/sequence-study").resolve()
SRC = Path("studies/sequence-copy").resolve()
TESTS = Path("tests").resolve()


def run(args, log=None):
    if log is None:
        subprocess.run(args, check=True)
    else:
        with log.open("w") as f:
            subprocess.run(args, stdout=f, stderr=subprocess.STDOUT, check=True)


def save(args, path):
    with path.open("w") as f:
        subprocess.run(args, stdout=f, check=True)


def native(cxx, standard):
    flags = [cxx, "-std=c++" + standard, "-O3", "-DNDEBUG", "-fno-exceptions", "-fno-rtti", "-I" + str(TESTS)]
    save([cxx, "--version"], ROOT / "compiler.txt")
    save(["lscpu"], ROOT / "cpu.txt")
    save(["dpkg-query", "-W", "libbenchmark-dev"], ROOT / "benchmark-package.txt")
    (ROOT / "flags.txt").write_text(" ".join(flags) + "\n")
    for mode in MODES:
        out = ROOT / mode
        opts = flags + ["-I" + str(out / "include")]
        run(opts + [str(SRC / "contracts.cpp"), "-o", str(out / "contracts")], out / "contracts-build.log")
        run([str(out / "contracts")], out / "contracts.log")
        run(opts + [str(SRC / "bench.cpp"), "-lbenchmark", "-pthread", "-o", str(out / "bench")], out / "build.log")
        save(["objdump", "-d", "-C", str(out / "bench")], out / "bench.asm")
        save(["nm", "-S", "-C", str(out / "bench")], out / "symbols.txt")
        save([str(out / "bench"), "--benchmark_list_tests"], out / "registered.txt")
        print("Built and passed contracts:", mode, flush=True)
    # Probe independent code generation without benchmark barriers.
    for mode in MODES:
        out = ROOT / mode
        for case in (0, 1, 2, 3, 4, 7, 10, 11):
            for op in ("encode", "into") if case > 1 else ("encode",):
                name = f"probe-{case}-{op}"
                args = flags + ["-I" + str(out / "include"), f"-DSTUDY_CASE={case}"]
                if op == "into":
                    args += ["-DSTUDY_DECODE"]
                run(args + ["-S", str(SRC / "probe.cpp"), "-o", str(out / (name + ".s"))])
    # Keep the same legacy schema fixtures and compare candidate and baseline
    # on one runner. Copy-only variants need not repeat the unaffected decoder.
    order = ["base", "offset", "copy", "ranges", "memcpy",
             "bulk-encode", "bulk-decode", "bulk-both", "combined", "base"]
    samples = {}
    for index, mode in enumerate(order):
        out = ROOT / mode
        label = f"{index:02d}-{mode}"
        path = out / (label + ".json")
        args = [str(out / "bench"), "--benchmark_repetitions=5",
                "--benchmark_min_time=0.03s", "--benchmark_out_format=json",
                "--benchmark_out=" + str(path)]
        if mode in ("offset", "copy", "ranges", "memcpy"):
            args += ["--benchmark_filter=^(copy/|.*?/encode)"]
        elif mode in ("bulk-encode", "bulk-decode", "bulk-both"):
            args += ["--benchmark_filter=^(seq/|matrix/)"]
        run(args, out / (label + ".log"))
        rows = {}
        for e in json.loads(path.read_text())["benchmarks"]:
            if e.get("error_occurred"):
                raise RuntimeError(e)
            if e.get("run_type") == "iteration":
                rows.setdefault(e["run_name"], []).append(e["cpu_time"])
        if not rows or any(len(v) != 5 for v in rows.values()):
            raise RuntimeError("incomplete results " + label)
        registered = (out / "registered.txt").read_text().splitlines()
        import re
        pattern = next((a.split("=", 1)[1] for a in args if a.startswith("--benchmark_filter=")), ".*")
        expected = {n for n in registered if re.search(pattern, n)}
        if set(rows) != expected:
            raise RuntimeError(f"{label}: missing {expected-set(rows)}; unexpected {set(rows)-expected}")
        samples[label] = rows
        print("Measured", label, len(rows), flush=True)
    first, last = samples["00-base"], samples["09-base"]
    if set(first) != set(last):
        raise RuntimeError("baseline set changed")
    lines = ["| Mode | Case | Base first ns | Base last ns | Candidate ns | Ratio first | Ratio last | CV % |",
             "|---|---|---:|---:|---:|---:|---:|---:|"]
    for label, rows in samples.items():
        if label.endswith("-base"):
            continue
        for name, values in sorted(rows.items()):
            a, b, c = map(statistics.median, (first[name], last[name], values))
            cv = 100 * statistics.stdev(values) / statistics.mean(values)
            lines.append(f"| {label} | {name} | {a:.4f} | {b:.4f} | {c:.4f} | {c/a:.4f} | {c/b:.4f} | {cv:.2f} |")
    (ROOT / "summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


def arm(cpu):
    flags = ["arm-none-eabi-g++", "-std=c++23", "-mthumb", "-Os", "-fno-exceptions", "-fno-rtti",
             "-fno-lto", "-ffunction-sections", "-fdata-sections", "-fstack-usage", "-mcpu=" + cpu, "-I" + str(TESTS)]
    flags += {"cortex-m0plus": ["-mfloat-abi=soft"],
              "cortex-m4": ["-mfloat-abi=hard", "-mfpu=fpv4-sp-d16"],
              "cortex-m7": ["-mfloat-abi=hard", "-mfpu=fpv5-d16"]}[cpu]
    save(["arm-none-eabi-g++", "--version"], ROOT / "compiler.txt")
    (ROOT / "flags.txt").write_text(" ".join(flags) + "\n")
    jobs = []
    for mode in MODES:
        for case in range(13):
            for op in ("encode", "into") if case not in (0, 1, 9) else ("encode",):
                if mode in ("offset", "copy", "ranges", "memcpy") and op == "into":
                    continue
                if mode in ("bulk-encode", "bulk-decode", "bulk-both") and case < 4:
                    continue
                jobs.append((mode, case, op))
    def compile_case(job):
        mode, case, op = job
        out = ROOT / mode
        name = f"probe-{case}-{op}"
        obj = out / (name + ".o")
        args = flags + ["-I" + str(out / "include"), f"-DSTUDY_CASE={case}"]
        if op == "into":
            args += ["-DSTUDY_DECODE"]
        run(args + ["-c", str(SRC / "probe.cpp"), "-o", str(obj)], out / (name + ".log"))
        save(["arm-none-eabi-objdump", "-drC", str(obj)], out / (name + ".asm"))
        save(["arm-none-eabi-nm", "-S", "-C", str(obj)], out / (name + ".symbols"))
        size = subprocess.check_output(["arm-none-eabi-size", str(obj)], text=True).splitlines()[-1].split()
        frames = [line.rsplit("\t", 2) for line in obj.with_suffix(".su").read_text().splitlines()]
        return mode, case, op, *map(int, size[:3]), max(int(x[1]) for x in frames)
    with ThreadPoolExecutor(max_workers=4) as pool:
        rows = list(pool.map(compile_case, jobs))
    lines = ["| Mode | Case | Operation | Text | Data | BSS | Max frame |",
             "|---|---:|---|---:|---:|---:|---:|"]
    lines += ["| " + " | ".join(map(str, row)) + " |" for row in rows]
    (ROOT / "summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    generate(ROOT)
    if sys.argv[1] == "native":
        native(sys.argv[2], sys.argv[3])
    else:
        arm(sys.argv[2])
