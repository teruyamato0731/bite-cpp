"""Final performance isolation; production PR remains unchanged."""
import hashlib
import json
import re
import statistics
import subprocess
import sys
from pathlib import Path

from compare import BASE, MODES, ROOT, SRC, TESTS, generate, run

TARGETS = {
    "g++-15": ("char-study", "custom-small"),
    "clang++-22": ("char-existing", "dynamic-existing", "sensor"),
    "g++-16": ("double-study",),
}
CASES = {
    "char-study": ("study", "seq/char/span/encode", "char", False),
    "double-study": ("study", "seq/f64/span/into", "double", True),
    "char-existing": ("sequence", "BM_Sequence<CharSpan, Operation::Encode>", "CharSpan", "Encode"),
    "dynamic-existing": ("sequence", "BM_Sequence<DynamicSpan, Operation::Encode>", "DynamicSpan", "Encode"),
    "sensor": ("schema", "BM_Schema<SensorPacket, Operation::DecodeInto>", "SensorPacket", "DecodeInto"),
    "custom-small": ("schema", "BM_Schema<CustomSmall, Operation::DecodeInto>", "CustomSmall", "DecodeInto"),
}


def isolated_source(case):
    family, name, typ, operation = CASES[case]
    if family == "study":
        # The identical benchmark template body and argument list; only
        # main's registration list changes. No encode/decode wrapper added.
        original = (SRC / "bench.cpp").read_text()
        start = original.index("  register_copy<1>();")
        end = original.index("  benchmark::Initialize", start)
        func = f"sequence<{typ}, 1024, Shape::Dynamic, {str(operation).lower()}>"
        text = original[:start] + (
            f'  benchmark::RegisterBenchmark("{name}", {func})\n'
            '      ->Unit(benchmark::kNanosecond)->Arg(4)->Arg(64)->Arg(1024);\n'
        ) + original[end:]
    else:
        source = TESTS / ("benchmark_sequences.cpp" if family == "sequence"
                          else "benchmark_schemas.cpp")
        original = source.read_text()
        # Retain everything before registrations, including all fixture,
        # template, barriers, checks, names and preprocessor type definitions.
        start = original.index("BENCHMARK_TEMPLATE(")
        function = "BM_Sequence" if family == "sequence" else "BM_Schema"
        registration = (f"BENCHMARK_TEMPLATE({function}, {typ}, Operation::{operation})\n"
                        "    ->Unit(benchmark::kNanosecond);")
        assert registration in original
        text = original[:start] + registration + "\n\n}  // namespace\n"
    path = ROOT / (case + ".cpp")
    path.write_text(text)
    return path


def evidence(exe, path, pattern):
    # Full disassembly, symbol sizes and addresses; a compact extract includes
    # benchmark and outlined bite functions. Preserve actual opcode bytes.
    run(["objdump", "-d", "-C", str(exe)], path.with_suffix(".asm"))
    run(["nm", "-S", "-n", "-C", str(exe)], path.with_suffix(".symbols"))
    asm = path.with_suffix(".asm").read_text()
    blocks = re.split(r"(?m)(?=^[0-9a-f]+ <.*>:$)", asm)
    relevant = [b for b in blocks if re.search(pattern, b.splitlines()[0] if b else "")]
    path.with_suffix(".hot.txt").write_text("".join(relevant))


def main(cxx, standard):
    generate()
    targets = TARGETS[cxx]
    flags = [cxx, "-std=c++" + standard, "-O3", "-DNDEBUG",
             "-fno-exceptions", "-fno-rtti", "-I" + str(TESTS)]
    (ROOT / "flags.txt").write_text(" ".join(flags) + "\n")
    run([cxx, "--version"], ROOT / "compiler.txt")
    run(["lscpu"], ROOT / "cpu.txt")
    run(["dpkg-query", "-W", "libbenchmark-dev"], ROOT / "benchmark-package.txt")
    run(["git", "rev-parse", "HEAD"], ROOT / "checkout.txt")
    # pin to the first allowed CPU; same process affinity for all passes.
    import os
    cpu = min(os.sched_getaffinity(0))
    os.sched_setaffinity(0, {cpu})
    (ROOT / "affinity.txt").write_text(str(cpu) + "\n")
    sources = {case: isolated_source(case) for case in targets}
    groups = sorted({CASES[c][0] if CASES[c][0] == "study" else "existing"
                     for c in targets})
    for mode in MODES:
        out = ROOT / mode
        opts = flags + ["-I" + str(out / "include")]
        for group in groups:
            if group == "study":
                srcs = [str(SRC / "bench.cpp")]
                libs = ["-lbenchmark", "-pthread"]
            else:
                srcs = [str(TESTS / x) for x in ("benchmark_speed.cpp",
                        "benchmark_sequences.cpp", "benchmark_schemas.cpp")]
                libs = ["-lbenchmark_main", "-lbenchmark", "-pthread"]
            exe = out / group
            run(opts + srcs + libs + ["-o", str(exe)], out / (group + "-build.log"))
            evidence(exe, out / group, r"BM_(Sequence|Schema)|sequence<|bite::detail::decode_integer")
        for case in targets:
            exe = out / case
            study = CASES[case][0] == "study"
            libs = ["-lbenchmark", "-pthread"] if study else ["-lbenchmark_main", "-lbenchmark", "-pthread"]
            run(opts + [str(sources[case])] + libs + ["-o", str(exe)], out / (case + "-build.log"))
            evidence(exe, out / case, r"BM_(Sequence|Schema)|sequence<|bite::")
            # Separate diagnostic compile, not the timed executable.
            remarks = (["-fopt-info-inline-all=" + str(out / (case + "-inline.txt"))]
                       if cxx.startswith("g++") else ["-Rpass=inline", "-Rpass-missed=inline"])
            run(opts + remarks + ["-S", str(sources[case]), "-o", str(out / (case + ".s"))],
                out / (case + "-inline.log"))
        print("Built", mode, flush=True)
    results = []
    for case in targets:
        family, name, _, _ = CASES[case]
        multi = "study" if family == "study" else "existing"
        # Study name contains slash lengths; existing names literal.
        pattern = "^" + name + ("/(4|64|1024)$" if family == "study" else "$")
        for config in ("multi", "isolated"):
            # Symmetric order; six passes, two per mode.
            order = ("base", "fallback", "prefix", "prefix", "fallback", "base")
            rows = []
            for i, mode in enumerate(order):
                out = ROOT / mode
                exe = out / (multi if config == "multi" else case)
                label = f"{case}-{config}-{i}"
                path = out / (label + ".json")
                run([str(exe), "--benchmark_filter=" + pattern,
                     "--benchmark_repetitions=7", "--benchmark_min_time=0.15s",
                     "--benchmark_out_format=json", "--benchmark_out=" + str(path)],
                    out / (label + ".log"))
                if not path.stat().st_size:
                    raise RuntimeError((out / (label + ".log")).read_text())
                values = {}
                for row in json.loads(path.read_text())["benchmarks"]:
                    if row.get("error_occurred"):
                        raise RuntimeError(row)
                    if row.get("run_type") == "iteration":
                        assert row["time_unit"] == "ns"
                        values.setdefault(row["run_name"], []).append(row["cpu_time"])
                expected = ({f"{name}/{n}" for n in (4, 64, 1024)}
                            if family == "study" else {name})
                assert set(values) == expected, (case, config, values.keys(), expected)
                assert all(len(v) == 7 for v in values.values())
                rows.append(values)
                print("Measured", label, mode, {k: round(statistics.median(v), 3) for k,v in values.items()}, flush=True)
            for n in sorted(rows[0]):
                med = [statistics.median(rows[i][n]) for i in (0,5,1,4,2,3)]
                cv = max(100*statistics.stdev(row[n])/statistics.mean(row[n]) for row in rows)
                results.append([case, config, n, *med, statistics.mean(med[4:])/statistics.mean(med[:2]), cv])
    lines = ["| Case | Config | Name | Base1 | Base2 | Fallback1 | Fallback2 | Prefix1 | Prefix2 | P/B | Max CV % |",
             "|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for row in results:
        lines.append("| " + " | ".join(str(x) if isinstance(x,str) else f"{x:.4f}" for x in row) + " |")
    (ROOT / "final-summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines), flush=True)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
