#!/usr/bin/env bash
set -euo pipefail

# Run in a clean worktree with the baseline supplied as an independent worktree.
baseline=$(realpath "$1")
out=$(realpath -m "$2")
compiler=$3
previous=$(realpath "$4")
mkdir -p "$out"
prototype=$(pwd)
declare -A sources=([base]="$baseline" [previous]="$previous" [prototype]="$prototype")
"$compiler" --version | tee "$out/compiler.txt"
lscpu > "$out/cpu.txt"
cmake --version > "$out/cmake.txt"
dpkg-query -W libbenchmark-dev > "$out/benchmark-package.txt"

# Build identical existing benchmark TUs in all three trees, then run forward/reverse order on
# the same runner; CPU-time medians of each five-repetition run retained.
for name in base previous prototype; do
  src=${sources[$name]}
  git -C "$src" rev-parse HEAD > "$out/$name-head.txt"
  cmake -S "$src" -B "$out/$name-build" \
    -DCMAKE_CXX_COMPILER="$compiler" -DCMAKE_CXX_STANDARD=23 \
    -DCMAKE_CXX_STANDARD_REQUIRED=ON -DCMAKE_BUILD_TYPE=Release \
    -DBITE_BUILD_TESTS=OFF -DBITE_BUILD_EXAMPLES=OFF \
    -DBITE_BUILD_BENCHMARKS=ON -DBITE_INSTALL=OFF \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
done
for pass in 1 2; do
  if [[ "$pass" == 1 ]]; then order=(base previous prototype); else order=(prototype previous base); fi
  for name in "${order[@]}"; do
    /usr/bin/time -f 'wall=%e user=%U sys=%S maxrss_kb=%M' \
      -o "$out/$name-build-$pass.time" \
      cmake --build "$out/$name-build" --clean-first --parallel 2
  done
done
for pass in 1 2; do
  if [[ "$pass" == 1 ]]; then order=(base previous prototype); else order=(prototype previous base); fi
  for name in "${order[@]}"; do
    "$out/$name-build/bite_benchmarks" --benchmark_repetitions=5 \
      --benchmark_min_time=0.05s --benchmark_out_format=json \
      --benchmark_out="$out/$name-$pass.json" > "$out/$name-$pass.log" 2>&1
  done
done

# Identical custom-only sources, compiled against each custom implementation.
# Time uninstrumented builds; trace separately to avoid confounding timings.
for name in previous prototype; do
  src=${sources[$name]}
  /usr/bin/time -f 'wall=%e user=%U sys=%S maxrss_kb=%M' \
    -o "$out/$name-custom-build.time" \
    "$compiler" -std=c++23 -O3 -DNDEBUG -I"$src/include" -pthread \
    -c tests/benchmark_custom_codec.cpp -o "$out/$name-custom.o"
  "$compiler" "$out/$name-custom.o" -pthread -lbenchmark_main -lbenchmark \
    -o "$out/$name-custom"
done
for pass in 1 2; do
  if [[ "$pass" == 1 ]]; then order=(previous prototype); else order=(prototype previous); fi
  for name in "${order[@]}"; do
    "$out/$name-custom" --benchmark_repetitions=5 --benchmark_min_time=0.1s \
      --benchmark_out_format=json --benchmark_out="$out/$name-custom-$pass.json" \
      > "$out/$name-custom-$pass.log" 2>&1
  done
done

# Clang trace is a separate instrumented compile, not the build timing.
if [[ "$compiler" == clang++* ]]; then
  for name in base previous prototype; do
    src=${sources[$name]}
    "$compiler" -std=c++23 -O3 -DNDEBUG -I"$src/include" \
      -ftime-trace -ftime-trace-granularity=0 \
      -c "$src/tests/benchmark_sequences.cpp" -o "$out/$name-trace.o"
  done
  for name in previous prototype; do
    src=${sources[$name]}
    for kind in member custom; do
      extra=()
      if [[ "$kind" == custom ]]; then extra=(-DBITE_TRACE_CUSTOM); fi
      "$compiler" -std=c++23 -O3 -DNDEBUG -I"$src/include" \
        "${extra[@]}" -ftime-trace -ftime-trace-granularity=0 \
        -c tests/custom_codec_trace.cpp -o "$out/$name-nested-$kind-trace.o"
      size "$out/$name-nested-$kind-trace.o"
    done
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
for name in base previous prototype; do
  src=${sources[$name]}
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

def compare(names, suffix=""):
    runs = {name: [medians(root / f"{name}{suffix}-{i}.json")
                   for i in (1, 2)] for name in names}
    assert all(x.keys() == runs[names[0]][0].keys()
               for v in runs.values() for x in v)
    pairs = [(names[0], n) for n in names[1:]]
    if len(names) == 3:
        pairs.append((names[1], names[2]))
    ratios = {pair: [] for pair in pairs}
    print("CASE," + ",".join(f"{n}{i}_ns" for n in names for i in (1, 2)) +
          "," + ",".join(f"{b}/{a}" for a, b in pairs))
    for case in sorted(runs[names[0]][0]):
        vals = {name: [v[case] for v in runs[name]] for name in names}
        rs = []
        for a, b in pairs:
            ratio = ((vals[b][0] / vals[a][0]) *
                     (vals[b][1] / vals[a][1])) ** 0.5
            ratios[a, b].append(ratio)
            rs.append(ratio)
        print(case + "," + ",".join(f"{v:.3f}" for n in names for v in vals[n]) +
              "," + ",".join(f"{r:.4f}" for r in rs))
    for (a, b), rs in ratios.items():
        print(f"{b}/{a} min/median/max: {min(rs):.4f}/{statistics.median(rs):.4f}/{max(rs):.4f}")

print("EXISTING THREE-WAY")
compare(["base", "previous", "prototype"])
print("CUSTOM TWO-WAY")
compare(["previous", "prototype"], "-custom")
for path in sorted(root.glob("*.time")):
    print(path.name, path.read_text().strip())
for path in sorted(root.glob("*-trace.json")):
    if not path.exists():
        continue
    events = json.loads(path.read_text())["traceEvents"]
    counts = collections.Counter(x["name"] for x in events if x["name"] in ("InstantiateFunction", "InstantiateClass"))
    # Compiler trace events, not a language-level exact unique count.
    codec = [x.get("args", {}).get("detail", "") for x in events if x["name"] == "InstantiateFunction"]
    print(path.name, dict(counts), "bite::detail events", sum("bite::detail::" in x for x in codec))
PY
