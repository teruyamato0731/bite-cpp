"""Compare the production candidate and a full-fit/element-loop fallback.

Run on a single compiler/runner per job. No production files are changed.
"""
from pathlib import Path
import json
import re
import statistics
import subprocess
import sys

BASE = "7b511532255c6b2401e44547e31f8c1b994e42c3"
ROOT = Path("build/decode-study").resolve()
SRC = Path("studies/decode-review").resolve()
TESTS = Path("tests").resolve()
MODES = ("base", "fallback", "prefix")


def run(args, path=None):
    if path is None:
        subprocess.run(args, check=True)
    else:
        with path.open("w") as out:
            subprocess.run(args, stdout=out, stderr=subprocess.STDOUT, check=True)


def generate():
    import shutil
    for mode in MODES:
        dest = ROOT / mode / "include"
        shutil.copytree("include", dest)
        if mode == "base":
            for p in (dest / "bite").glob("*.hpp"):
                p.write_bytes(subprocess.check_output(["git", "show", BASE + ":include/bite/" + p.name]))
        if mode == "fallback":
            p = dest / "bite/codec.hpp"
            text = p.read_text()
            old = """        return detail::decode_primitive_sequence(value, input);"""
            new = """        const auto count = std::size(value);
        if (count == 0) {
          return {};
        }
        if (count <= input.remaining() / sizeof(Element)) {
          const auto bytes = input.read(count * sizeof(Element));
          if (!bytes) {
            return std::unexpected(bytes.error());
          }
          std::memcpy(std::data(value), bytes->data(), bytes->size());
          return {};
        }"""
            assert text.count(old) == 1
            p.write_text(text.replace(old, new))
    # Test a forced non-little-endian choice using the same actual compiler.
    # This is a branch-selection check, not big-endian hardware testing.
    dest = ROOT / "nonlittle" / "include"
    shutil.copytree("include", dest)
    p = dest / "bite/codec.hpp"
    text = p.read_text()
    assert text.count("if constexpr (bulk_decode_compatible<Element>())") == 1
    p.write_text(text.replace("if constexpr (bulk_decode_compatible<Element>())",
                              "if constexpr (bulk_decode_compatible<Element>(std::endian::big))"))


def native(cxx, standard):
    flags = [cxx, "-std=c++" + standard, "-O3", "-DNDEBUG",
             "-fno-exceptions", "-fno-rtti", "-I" + str(TESTS)]
    run([cxx, "--version"], ROOT / "compiler.txt")
    run(["lscpu"], ROOT / "cpu.txt")
    run(["dpkg-query", "-W", "libbenchmark-dev"], ROOT / "benchmark-package.txt")
    (ROOT / "flags.txt").write_text(" ".join(flags))
    # Compile the focused GTest suite against both experimental modes and the
    # forced-endian path; the predicate tests still describe the actual host.
    for mode in ("fallback", "prefix", "nonlittle"):
        out = ROOT / mode
        opts = flags + ["-I" + str(out / "include")]
        run(opts + [str(TESTS / "test_primitive_decode.cpp"), "-lgtest_main", "-lgtest",
                    "-pthread", "-o", str(out / "contracts")], out / "contracts-build.log")
        run([str(out / "contracts")], out / "contracts.log")
        print("Passed focused tests:", mode, flush=True)
    for mode in MODES:
        out = ROOT / mode
        opts = flags + ["-I" + str(out / "include")]
        run(opts + [str(SRC / "bench.cpp"), "-lbenchmark", "-pthread", "-o", str(out / "study")],
            out / "study-build.log")
        run(opts + [str(TESTS / x) for x in ("benchmark_speed.cpp", "benchmark_sequences.cpp",
                                            "benchmark_schemas.cpp")] +
            ["-lbenchmark_main", "-lbenchmark", "-pthread", "-o", str(out / "existing")],
            out / "existing-build.log")
        for name in ("study", "existing"):
            run([str(out / name), "--benchmark_list_tests"], out / (name + "-registered.txt"))
            run(["objdump", "-d", "-C", str(out / name)], out / (name + ".asm"))
        for case in (2, 3, 4, 5, 6, 7, 8, 10, 11, 12):
            run(opts + [f"-DSTUDY_CASE={case}", "-DSTUDY_DECODE", "-S",
                        str(SRC / "probe.cpp"), "-o", str(out / f"probe-{case}.s")])
    for name, seconds in (("study", "0.03"), ("existing", "0.1")):
        results = {}
        # Both candidate orders; two baseline controls at the ends.
        order = ("base", "fallback", "prefix", "prefix", "fallback", "base")
        # Existing all cases; study decode-only + matching encode controls.
        for i, mode in enumerate(order):
            out = ROOT / mode
            label = f"{name}-{i}-{mode}"
            path = out / (label + ".json")
            args = [str(out / name), "--benchmark_repetitions=5",
                    "--benchmark_min_time=" + seconds + "s",
                    "--benchmark_out_format=json", "--benchmark_out=" + str(path)]
            if name == "study":
                args += ["--benchmark_filter=^(seq/|matrix/|scalar/)"]
            run(args, out / (label + ".log"))
            rows = {}
            for e in json.loads(path.read_text())["benchmarks"]:
                if e.get("error_occurred"):
                    raise RuntimeError(e)
                if e.get("run_type") == "iteration":
                    assert e["time_unit"] == "ns"
                    rows.setdefault(e["run_name"], []).append(e["cpu_time"])
            expected = set((out / (name + "-registered.txt")).read_text().splitlines())
            if name == "study":
                expected = {n for n in expected if re.search(r"^(seq/|matrix/|scalar/)", n)}
            assert set(rows) == expected and all(len(v) == 5 for v in rows.values())
            results[i] = rows
            print("Measured", label, len(rows), flush=True)
        lines = ["| Case | Base 1 | Base 2 | Fallback 1 | Fallback 2 | Prefix 1 | Prefix 2 |",
                 "|---|---:|---:|---:|---:|---:|---:|"]
        for case in sorted(results[0]):
            values = [statistics.median(results[i][case]) for i in (0, 5, 1, 4, 2, 3)]
            lines.append("| " + case + " | " + " | ".join(f"{x:.4f}" for x in values) + " |")
        (ROOT / (name + "-summary.md")).write_text("\n".join(lines) + "\n")
        print("\n".join(lines), flush=True)


def arm(cpu):
    flags = ["arm-none-eabi-g++", "-std=c++23", "-mthumb", "-Os",
             "-DNDEBUG", "-fno-exceptions", "-fno-rtti", "-fno-lto",
             "-ffunction-sections", "-fdata-sections", "-fstack-usage",
             "-mcpu=" + cpu, "-I" + str(TESTS)]
    flags += {"cortex-m0plus": ["-mfloat-abi=soft"],
              "cortex-m4": ["-mfloat-abi=hard", "-mfpu=fpv4-sp-d16"],
              "cortex-m7": ["-mfloat-abi=hard", "-mfpu=fpv5-d16"]}[cpu]
    run(["arm-none-eabi-g++", "--version"], ROOT / "compiler.txt")
    (ROOT / "flags.txt").write_text(" ".join(flags))
    lines = ["| Mode | Case | Object text | Data | BSS | Max frame | Linked text | Linked data | Linked bss |",
             "|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for mode in MODES:
        out = ROOT / mode
        for case in (2, 3, 4, 5, 6, 7, 8, 10, 11, 12):
            name = f"probe-{case}"
            obj = out / (name + ".o")
            elf = out / (name + ".elf")
            args = flags + ["-I" + str(out / "include"), f"-DSTUDY_CASE={case}", "-DSTUDY_DECODE"]
            run(args + ["-c", str(SRC / "probe.cpp"), "-o", str(obj)], out / (name + "-compile.log"))
            run(["arm-none-eabi-objdump", "-drC", str(obj)], out / (name + ".asm"))
            run(["arm-none-eabi-nm", "-S", "-C", str(obj)], out / (name + ".symbols"))
            def size(p):
                return subprocess.check_output(["arm-none-eabi-size", str(p)], text=True).splitlines()[-1].split()[:3]
            frames = [line.rsplit("\t", 2) for line in obj.with_suffix(".su").read_text().splitlines()]
            frame = max(int(x[1]) for x in frames)
            # Link isolated entry with newlib, no startup; not a bootable image.
            run(flags + ["-nostdlib", "-Wl,--gc-sections,-e,probe",
                         "-Wl,-Map," + str(out / (name + ".map")), str(obj),
                         "-Wl,--start-group", "-lc", "-lgcc", "-lnosys",
                         "-Wl,--end-group", "-o", str(elf)],
                out / (name + "-link.log"))
            run(["arm-none-eabi-nm", "-u", str(elf)], out / (name + "-undefined.txt"))
            assert not (out / (name + "-undefined.txt")).read_text().strip()
            run(["arm-none-eabi-objdump", "-dC", str(elf)], out / (name + "-linked.asm"))
            lines.append("| " + " | ".join(map(str, [mode, case, *size(obj), frame, *size(elf)])) + " |")
    (ROOT / "arm-summary.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines), flush=True)


if __name__ == "__main__":
    generate()
    if sys.argv[1] == "native":
        native(sys.argv[2], sys.argv[3])
    else:
        arm(sys.argv[2])
