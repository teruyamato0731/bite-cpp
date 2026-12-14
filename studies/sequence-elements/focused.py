"""GCC16 OptionalSpan: compare full and isolated existing benchmark registrations."""
import json
import pathlib
import re
import statistics
import subprocess
import sys

root = pathlib.Path(sys.argv[1]).resolve()
baseline = pathlib.Path(sys.argv[2]).resolve()
current = pathlib.Path(sys.argv[3]).resolve()
early = pathlib.Path.cwd()
root.mkdir(parents=True, exist_ok=True)
cases = ("Encode", "DecodeInto")
modes = {"base": baseline, "current": current, "early": early}

def run(args, log):
    with log.open("w") as out:
        subprocess.run(args, stdout=out, stderr=subprocess.STDOUT, check=True)

for mode, repo in modes.items():
    out = root / mode
    out.mkdir()
    build = repo / "build/bench/speed/cpp26"
    mixed = build / "bite_benchmarks"
    compile_db = json.loads((build / "compile_commands.json").read_text())
    import shlex
    entry = next(x for x in compile_db if x["file"].endswith("/benchmark_sequences.cpp"))
    args = entry.get("arguments") or shlex.split(entry["command"])
    # Preserve CMake's actual compiler options, not an assumed set of flags.
    assert args[-2] == "-c" and args[-4] == "-o"
    assert args[-1].endswith("/benchmark_sequences.cpp")
    flags = args[:-4]
    (out / "flags.json").write_text(json.dumps(flags) + "\n")
    run(["objdump", "-dC", str(mixed)], out / "mixed.asm")
    for case in cases:
        original = (repo / "tests/benchmark_sequences.cpp").read_text()
        registration = f"OptionalSpan, Operation::{case}"
        pattern = r"BENCHMARK_TEMPLATE\(.*?\)\s*->Unit\(benchmark::kNanosecond\);"
        isolated = re.sub(pattern, lambda m: m[0] if registration in m[0] else "", original, flags=re.S)
        assert isolated.count("BENCHMARK_TEMPLATE(") == 1
        src = out / (case + ".cpp")
        src.write_text(isolated)
        exe = out / case
        run(flags + [str(src), "-lbenchmark_main", "-lbenchmark", "-pthread", "-o", str(exe)], out / (case + "-build.log"))
        run(["objdump", "-dC", str(exe)], out / (case + ".asm"))
        run(flags + ["-fopt-info-inline", "-c", str(src), "-o", str(out / (case + ".o"))], out / (case + "-inline.log"))
        name = f"BM_Sequence<OptionalSpan, Operation::{case}>"
        for context, binary in (("mixed", mixed), ("isolated", exe)):
            listing = out / f"{case}-{context}-registered.txt"
            run([str(binary), "--benchmark_list_tests", "--benchmark_filter=^" + name + "$"], listing)
            if listing.read_text().splitlines() != [name]:
                raise RuntimeError(f"Registration mismatch for {name}: {listing.read_text()}")

lines = ["| Block | Pass | Mode | Case | Context | Median ns | Min ns | Max ns |",
         "|---|---|---|---|---|---:|---:|---:|"]
for block, order in enumerate((("base","current","early","early","current","base"), ("early","base","current","current","base","early"))):
    for index, mode in enumerate(order):
        out = root / mode
        for case in cases:
            name = f"BM_Sequence<OptionalSpan, Operation::{case}>"
            for context in ("mixed", "isolated"):
                exe = modes[mode] / "build/bench/speed/cpp26/bite_benchmarks" if context == "mixed" else out / case
                label = f"{block}-{index}-{case}-{context}"
                path = out / (label + ".json")
                log = out / (label + ".log")
                run([str(exe), "--benchmark_filter=^" + name + "$", "--benchmark_repetitions=7", "--benchmark_min_time=0.15s", "--benchmark_out_format=json", "--benchmark_out=" + str(path)], log)
                if not path.is_file() or not path.read_text().strip():
                    raise RuntimeError(f"Missing result for {exe} {name}: {log.read_text()}")
                rows = json.loads(path.read_text())["benchmarks"]
                assert not any(x.get("error_occurred") for x in rows), log.read_text()
                iterations = [x for x in rows if x.get("run_type") == "iteration"]
                assert len(iterations) == 7 and all(x["run_name"] == name and x["time_unit"] == "ns" for x in iterations), rows
                values = [x["cpu_time"] for x in iterations]
                lines.append(f"| {block} | {index} | {mode} | {case} | {context} | {statistics.median(values):.4f} | {min(values):.4f} | {max(values):.4f} |")
(root / "summary.md").write_text("\n".join(lines) + "\n")
print("\n".join(lines))
