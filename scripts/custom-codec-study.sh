#!/usr/bin/env bash
set -euo pipefail

# Run in a clean worktree with the baseline supplied as an independent worktree.
baseline=$(realpath "$1")
out=$(realpath -m "$2")
compiler=$3
mkdir -p "$out"
prototype=$(pwd)
"$compiler" --version | tee "$out/compiler.txt"
lscpu > "$out/cpu.txt"
cmake --version > "$out/cmake.txt"
dpkg-query -W libbenchmark-dev > "$out/benchmark-package.txt"

# Build identical existing benchmark TUs in both trees, then run ABBA on
# the same runner; CPU-time medians of each five-repetition run retained.
for name in base prototype; do
  if [[ "$name" == base ]]; then
    src=$baseline
  else
    src=$prototype
  fi
  git -C "$src" rev-parse HEAD > "$out/$name-head.txt"
  cmake -S "$src" -B "$out/$name-build" \
    -DCMAKE_CXX_COMPILER="$compiler" -DCMAKE_CXX_STANDARD=23 \
    -DCMAKE_CXX_STANDARD_REQUIRED=ON -DCMAKE_BUILD_TYPE=Release \
    -DBITE_BUILD_TESTS=OFF -DBITE_BUILD_EXAMPLES=OFF \
    -DBITE_BUILD_BENCHMARKS=ON -DBITE_INSTALL=OFF \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
done
for pass in 1 2; do
  if [[ "$pass" == 1 ]]; then order=(base prototype); else order=(prototype base); fi
  for name in "${order[@]}"; do
    /usr/bin/time -f 'wall=%e user=%U sys=%S maxrss_kb=%M' \
      -o "$out/$name-build-$pass.time" \
      cmake --build "$out/$name-build" --clean-first --parallel 2
  done
done
for pass in 1 2; do
  if [[ "$pass" == 1 ]]; then order=(base prototype); else order=(prototype base); fi
  for name in "${order[@]}"; do
    "$out/$name-build/bite_benchmarks" --benchmark_repetitions=5 \
      --benchmark_min_time=0.05s --benchmark_out_format=json \
      --benchmark_out="$out/$name-$pass.json" > "$out/$name-$pass.log" 2>&1
  done
done

# Separate custom-only measurement so ordinary benchmark build timing is not
# confounded by the additional TU.
flags=(-std=c++23 -O3 -DNDEBUG -Iinclude -pthread)
if [[ "$compiler" == clang++* ]]; then
  flags+=(-ftime-trace -ftime-trace-granularity=0)
fi
/usr/bin/time -f 'wall=%e user=%U sys=%S maxrss_kb=%M' \
  -o "$out/custom-build.time" \
  "$compiler" "${flags[@]}" -c tests/benchmark_custom_codec.cpp -o "$out/custom.o"
"$compiler" "$out/custom.o" -pthread -lbenchmark_main -lbenchmark -o "$out/custom"
"$out/custom" --benchmark_repetitions=5 --benchmark_min_time=0.1s \
  --benchmark_out_format=json --benchmark_out="$out/custom-results.json" \
  > "$out/custom.log" 2>&1

# Clang trace is a separate instrumented compile, not the build timing.
if [[ "$compiler" == clang++* ]]; then
  for name in base prototype; do
    if [[ "$name" == base ]]; then src=$baseline; else src=$prototype; fi
    "$compiler" -std=c++23 -O3 -DNDEBUG -I"$src/include" \
      -ftime-trace -ftime-trace-granularity=0 \
      -c "$src/tests/benchmark_sequences.cpp" -o "$out/$name-trace.o"
  done
  for kind in member custom; do
    extra=()
    if [[ "$kind" == custom ]]; then extra=(-DBITE_TRACE_CUSTOM); fi
    "$compiler" -std=c++23 -O3 -DNDEBUG -Iinclude \
      "${extra[@]}" -ftime-trace -ftime-trace-granularity=0 \
      -c tests/custom_codec_trace.cpp -o "$out/nested-$kind-trace.o"
    size "$out/nested-$kind-trace.o"
  done
fi

# Report the concrete cursor layout in each build.
cat > "$out/cursor-layout.cpp" <<'CPP'
#include <bite/bite.hpp>
#include <cstdio>
int main() {
  std::printf("reader=%zu writer=%zu\n", sizeof(bite::reader), sizeof(bite::writer));
}
CPP
for name in base prototype; do
  if [[ "$name" == base ]]; then src=$baseline; else src=$prototype; fi
  "$compiler" -std=c++23 -I"$src/include" "$out/cursor-layout.cpp" -o "$out/cursor-layout"
  printf '%s cursor layout: ' "$name"
  "$out/cursor-layout"
done

python3 - "$out" <<'PY'
import collections
import json
import pathlib
import statistics
import sys

root = pathlib.Path(sys.argv[1])

def medians(path):
    data = json.loads(path.read_text())["benchmarks"]
    if any(x.get("error_occurred") for x in data):
        raise RuntimeError(f"benchmark error: {path}")
    result = {}
    for x in data:
        if x.get("aggregate_name") == "median":
            assert x["time_unit"] == "ns"
            result[x["run_name"]] = x["cpu_time"]
    assert result
    return result

base = [medians(root / f"base-{i}.json") for i in (1, 2)]
proto = [medians(root / f"prototype-{i}.json") for i in (1, 2)]
assert all(x.keys() == base[0].keys() for x in base + proto)
print("CASE,base1_ns,prototype1_ns,base2_ns,prototype2_ns,paired_ratio_geomean")
ratios = []
for name in sorted(base[0]):
    a, b, c, d = base[0][name], proto[0][name], base[1][name], proto[1][name]
    ratio = ((b / a) * (d / c)) ** 0.5
    ratios.append(ratio)
    print(f"{name},{a:.3f},{b:.3f},{c:.3f},{d:.3f},{ratio:.4f}")
print(f"Ratio min/median/max: {min(ratios):.4f}/{statistics.median(ratios):.4f}/{max(ratios):.4f}")
print("CUSTOM MEDIANS (ns)")
for name, value in sorted(medians(root / "custom-results.json").items()):
    print(f"{name},{value:.3f}")
for path in sorted(root.glob("*.time")):
    print(path.name, path.read_text().strip())
for path in sorted([*root.glob("*-trace.json"), root / "custom.json"]):
    if not path.exists():
        continue
    events = json.loads(path.read_text())["traceEvents"]
    counts = collections.Counter(x["name"] for x in events if x["name"] in ("InstantiateFunction", "InstantiateClass"))
    # Compiler trace events, not a language-level exact unique count.
    codec = [x.get("args", {}).get("detail", "") for x in events if x["name"] == "InstantiateFunction"]
    print(path.name, dict(counts), "bite::detail events", sum("bite::detail::" in x for x in codec))
PY
