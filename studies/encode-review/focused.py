"""Focused mixed versus isolated benchmark on the original five-mode study tree."""
import json
import re
import statistics
import sys
from pathlib import Path
from compare import ROOT, SRC, TESTS, generate, run

cxx, standard = sys.argv[1:3]
generate()
modes = ("base", "combined", "selective")
cases = {
    "bulk": ("existing", "BM_Schema<BulkMatrix, Operation::Encode>", "benchmark_schemas.cpp", "BulkMatrix, Operation::Encode"),
    "custom": ("existing", "BM_Schema<CustomSmall, Operation::Encode>", "benchmark_schemas.cpp", "CustomSmall, Operation::Encode"),
    "word": ("existing", "BM_Sequence<WordArray, Operation::DecodeInto>", "benchmark_sequences.cpp", "WordArray, Operation::DecodeInto"),
    "double": ("study", "seq/f64/span/encode/64", "bench.cpp", ""),
    "percent": ("existing", "BM_Schema<CheckedPercent, Operation::DecodeInto>", "benchmark_schemas.cpp", "CheckedPercent, Operation::DecodeInto"),
    "optional": ("existing", "BM_Sequence<OptionalSpan, Operation::DecodeInto>", "benchmark_sequences.cpp", "OptionalSpan, Operation::DecodeInto"),
}
selected = {"clang++-22": ("bulk", "optional"), "g++-16": ("double", "custom", "word"), "g++-15": ("percent",)}[cxx]
flags = [cxx, "-std=c++"+standard, "-O3", "-DNDEBUG", "-fno-exceptions", "-fno-rtti", "-I"+str(TESTS)]
run([cxx, "--version"], ROOT/"compiler.txt")
run(["lscpu"], ROOT/"cpu.txt")
run(["dpkg-query", "-W", "libbenchmark-dev"], ROOT/"benchmark-package.txt")
(ROOT/"flags.txt").write_text(" ".join(flags))
for mode in modes:
    out = ROOT/mode
    opts = flags + ["-I"+str(out/"include")]
    for suite in {cases[k][0] for k in selected}:
        sources = [SRC/"bench.cpp"] if suite == "study" else [TESTS/x for x in ("benchmark_speed.cpp", "benchmark_sequences.cpp", "benchmark_schemas.cpp")]
        libs = ["-lbenchmark", "-pthread"] if suite == "study" else ["-lbenchmark_main", "-lbenchmark", "-pthread"]
        run(opts + list(map(str,sources)) + libs + ["-o", str(out/suite)], out/(suite+"-build.log"))
        run(["objdump","-dC",str(out/suite)],out/(suite+".asm"))
    for k in selected:
        suite, name, filename, registration = cases[k]
        source = (SRC/filename if suite == "study" else TESTS/filename).read_text()
        if suite == "existing":
            pattern = r"BENCHMARK_TEMPLATE\(.*?\)\s*->Unit\(benchmark::kNanosecond\);"
            source = re.sub(pattern, lambda m: m[0] if registration in m[0] else "", source, flags=re.S)
            assert source.count("BENCHMARK_TEMPLATE(") == 1
        else:
            start = source.index("  register_copy<1>();")
            end = source.index("  benchmark::Initialize", start)
            source = source[:start] + '  benchmark::RegisterBenchmark("seq/f64/span/encode", sequence<double, 1024, Shape::Dynamic, false>)->Arg(64)->Unit(benchmark::kNanosecond);\n' + source[end:]
        path = out/(k+".cpp")
        path.write_text(source)
        libs = ["-lbenchmark", "-pthread"] if suite == "study" else ["-lbenchmark_main","-lbenchmark","-pthread"]
        run(opts+[str(path)]+libs+["-o",str(out/k)],out/(k+"-build.log"))
        run([str(out/k),"--benchmark_list_tests"],out/(k+"-registered.txt"))
        assert (out/(k+"-registered.txt")).read_text().splitlines()==[name]
        run(["objdump","-dC",str(out/k)],out/(k+".asm"))
        # Compiler inlining diagnostics, separate from measured executable.
        diag = ["-Rpass=inline","-Rpass-missed=inline"] if cxx.startswith("clang") else ["-fopt-info-inline"]
        run(opts+diag+["-c",str(path),"-o",str(out/(k+".o"))],out/(k+"-inline.log"))
def benchmark_filter(name):
    # Google Benchmark uses std::regex (ECMAScript), not Python's regex dialect.
    # Escape only regex metacharacters, leaving spaces and other literals intact.
    return "^" + re.sub(r"([\\.^$|?*+()\[\]{}])", r"\\\1", name) + "$"


def require_registration(exe, name, log):
    pattern = benchmark_filter(name)
    run([str(exe), "--benchmark_list_tests", "--benchmark_filter=" + pattern], log)
    registered = log.read_text().splitlines()
    if registered != [name]:
        raise RuntimeError(
            f"Expected exactly {name!r} in {exe}, filter={pattern!r}; "
            f"listing ({log}):\n{log.read_text()}"
        )


def read_measurement(path, log, name, exe):
    context = f"{exe}: {name!r}, filter={benchmark_filter(name)!r}, JSON={path}, log={log}"
    if not path.is_file() or not path.read_text().strip():
        raise RuntimeError(f"Missing or empty benchmark JSON: {context}\n{log.read_text()}")
    try:
        raw = json.loads(path.read_text())["benchmarks"]
    except (json.JSONDecodeError, KeyError, TypeError) as exc:
        raise RuntimeError(f"Invalid benchmark JSON: {context}\n{log.read_text()}") from exc
    if any(x.get("error_occurred") for x in raw):
        raise RuntimeError(f"Benchmark reported an error: {context}\n{log.read_text()}")
    iterations = [x for x in raw if x.get("run_type") == "iteration"]
    if len(iterations) != 5 or any(
        x.get("run_name") != name or x.get("time_unit") != "ns" for x in iterations
    ):
        raise RuntimeError(
            f"Expected five ns iterations of {name!r}: {context}\n"
            f"Actual iterations: {iterations!r}\n{log.read_text()}"
        )
    return [x["cpu_time"] for x in iterations]


# Verify each exact filter in both executable contexts before any timing.
for mode in modes:
    out = ROOT/mode
    for k in selected:
        suite, name, _, _ = cases[k]
        for context, exe in (("mixed", out/suite), ("isolated", out/k)):
            require_registration(exe, name, out/f"{k}-{context}-filtered.txt")

rows=[]
for block, order in enumerate((("base","combined","selective","base"),("base","selective","combined","base"))):
    for i,mode in enumerate(order):
        out=ROOT/mode
        for k in selected:
            suite,name,_,_=cases[k]
            for context in ("mixed","isolated"):
                exe=out/(suite if context=="mixed" else k)
                label=f"{block}-{i}-{k}-{context}"
                path=out/(label+".json")
                log = out/(label+".log")
                run([str(exe),"--benchmark_filter="+benchmark_filter(name),"--benchmark_repetitions=5","--benchmark_min_time=0.05s","--benchmark_out_format=json","--benchmark_out="+str(path)],log)
                vals = read_measurement(path, log, name, exe)
                rows.append((block,i,mode,k,context,statistics.median(vals),min(vals),max(vals)))
lines=["| Block | Order | Mode | Case | Context | Median ns | Min ns | Max ns |","|---|---|---|---|---|---:|---:|---:|"]
for row in rows:
    lines.append("| "+" | ".join(f"{v:.4f}" if isinstance(v,float) else str(v) for v in row)+" |")
(ROOT/"focused-summary.md").write_text("\n".join(lines)+"\n")
print("\n".join(lines),flush=True)
