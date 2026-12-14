"""Compare five Encode modes with the same accepted Decode implementation."""
from pathlib import Path
import json
import re
import statistics
import subprocess
import sys

BASE = "279906f4c88a39290b72f45f369b06179fb769f7"
ROOT = Path("build/encode-study").resolve()
SRC = Path("studies/encode-review").resolve()
TESTS = Path("tests").resolve()
MODES = ("base", "writer", "bulk", "combined", "selective")


def run(args, path=None):
    if path is None:
        subprocess.run(args, check=True)
    else:
        with path.open("w") as out:
            subprocess.run(args, stdout=out, stderr=subprocess.STDOUT, check=True)


def generate():
    import shutil
    def baseline(path):
        return subprocess.check_output(["git", "show", BASE + ":include/bite/" + path], text=True)
    def replace(text, old, new):
        assert text.count(old) == 1, old
        return text.replace(old, new)
    for mode in (*MODES, "nonlittle"):
        dest = ROOT / mode / "include"
        shutil.copytree("include", dest)
        writer = dest / "bite/writer.hpp"
        codec = dest / "bite/codec.hpp"
        if mode in ("base", "writer"):
            for p in (dest / "bite").glob("*.hpp"):
                p.write_text(baseline(p.name))
        if mode in ("bulk", "combined"):
            writer.write_text(baseline("writer.hpp"))
            c = codec.read_text()
            start = c.index("  auto write_sequence(")
            end = c.index("  [[nodiscard]] constexpr auto read(", start)
            c = c[:start] + c[end:]
            start = c.index("          if constexpr (std::same_as<std::remove_reference_t<decltype(output)>,")
            end = c.index("\n        }", start)
            c = c[:start] + "          return output.write(bytes);" + c[end:]
            codec.write_text(c)
        if mode in ("writer", "combined"):
            w = writer.read_text().replace("#include <cstddef>", "#include <cstddef>\n#include <cstring>")
            w = replace(w, """    for (const auto byte : bytes) {
      output_[offset_++] = byte;
    }""", """    if consteval {
      for (const auto byte : bytes) {
        output_[offset_++] = byte;
      }
    } else {
      if (!bytes.empty()) {
        std::memcpy(output_.data() + offset_, bytes.data(), bytes.size());
        offset_ += bytes.size();
      }
    }""")
            writer.write_text(w)
        if mode == "nonlittle":
            c = codec.read_text()
            c = replace(c, "bulk_wire_compatible<std::remove_const_t<Element>>()",
                        "bulk_wire_compatible<std::remove_const_t<Element>>(std::endian::big)")
            codec.write_text(c)


def native(cxx, standard):
    flags = [cxx, "-std=c++" + standard, "-O3", "-DNDEBUG",
             "-fno-exceptions", "-fno-rtti", "-I" + str(TESTS)]
    run([cxx, "--version"], ROOT / "compiler.txt")
    run(["lscpu"], ROOT / "cpu.txt")
    run(["dpkg-query", "-W", "libbenchmark-dev"], ROOT / "benchmark-package.txt")
    (ROOT / "flags.txt").write_text(" ".join(flags))
    # Compile the focused GTest suite against both experimental modes and the
    # forced-endian path; the predicate tests still describe the actual host.
    for mode in (*MODES, "nonlittle"):
        out = ROOT / mode
        opts = flags + ["-I" + str(out / "include")]
        run(opts + [str(TESTS / "test_primitive_encode.cpp"), "-lgtest_main", "-lgtest",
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
        for case in range(14):
            run(opts + [f"-DSTUDY_CASE={case}", "-S",
                        str(SRC / "probe.cpp"), "-o", str(out / f"probe-{case}.s")])
    for name, seconds in (("study", "0.03"), ("existing", "0.03")):
        results = {}
        # Both candidate orders; two baseline controls at the ends.
        order = ("base", "writer", "bulk", "combined", "selective", "base")
        # Existing all cases; study decode-only + matching encode controls.
        for i, mode in enumerate(order):
            out = ROOT / mode
            label = f"{name}-{i}-{mode}"
            path = out / (label + ".json")
            args = [str(out / name), "--benchmark_repetitions=5",
                    "--benchmark_min_time=" + seconds + "s",
                    "--benchmark_out_format=json", "--benchmark_out=" + str(path)]
            run(args, out / (label + ".log"))
            rows = {}
            for e in json.loads(path.read_text())["benchmarks"]:
                if e.get("error_occurred"):
                    raise RuntimeError(e)
                if e.get("run_type") == "iteration":
                    assert e["time_unit"] == "ns"
                    rows.setdefault(e["run_name"], []).append(e["cpu_time"])
            expected = set((out / (name + "-registered.txt")).read_text().splitlines())
            assert set(rows) == expected and all(len(v) == 5 for v in rows.values())
            results[i] = rows
            print("Measured", label, len(rows), flush=True)
        lines = ["| Case | Base 1 | Base 2 | Writer | Bulk | Combined | Selective |",
                 "|---|---:|---:|---:|---:|---:|---:|"]
        for case in sorted(results[0]):
            values = [statistics.median(results[i][case]) for i in (0, 5, 1, 2, 3, 4)]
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
        for case in range(14):
            name = f"probe-{case}"
            obj = out / (name + ".o")
            elf = out / (name + ".elf")
            args = flags + ["-I" + str(out / "include"), f"-DSTUDY_CASE={case}"]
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
