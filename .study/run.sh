#!/usr/bin/env bash
set -euo pipefail
mode="$1"
dir="$PWD/build/optional-span-study"
mkdir -p "$dir"
cd "$dir"
git -C "$GITHUB_WORKSPACE" archive e7668524fe42f54655149b16f7893714437d84f8 include | tar -x -C "$dir"
mv include baseline
git -C "$GITHUB_WORKSPACE" archive cebca8d46ac57c5bb2052891023f600a63d15ced include | tar -x -C "$dir"
mv include current
cp -a current direct
cp -a current guard
python3 - <<'PY'
from pathlib import Path
p=Path('direct/bite/codec.hpp')
s=p.read_text()
old='''  const auto next = detail::checked_add(offset, count);
  if (!next) {
    return std::unexpected(error{error_code::size_overflow, offset});
  }
  offset = *next;'''
new='''  if (count > std::numeric_limits<std::size_t>::max() - offset) {
    return std::unexpected(error{error_code::size_overflow, offset});
  }
  offset += count;'''
assert s.count(old)==1
p.write_text(s.replace(old,new))
p=Path('guard/bite/codec.hpp')
s=p.read_text()
old='''      }
    }
    // A zero-capacity dynamic sequence'''
new='''      }
      if constexpr (Checked && (element.kind == size_kind::fixed ||
                                element.kind == size_kind::bounded)) {
        const auto maximum = detail::checked_multiply(count, element.max_size);
        if (maximum && *maximum <= std::numeric_limits<std::size_t>::max() - offset) {
          for (const auto& item : value) {
            const auto result = detail::measure_value<false>(item, offset);
            if (!result) {
              return result;
            }
          }
          return {};
        }
      }
    }
    // A zero-capacity dynamic sequence'''
assert s.count(old)==1
p.write_text(s.replace(old,new))
PY
cp "$GITHUB_WORKSPACE/tests/benchmark_sequences.cpp" benchmark.cpp
cp "$GITHUB_WORKSPACE/.study/probe.cpp" probe.cpp
cp "$GITHUB_WORKSPACE/.study/check.cpp" check.cpp
uname -a > environment.txt
lscpu >> environment.txt
if [[ "$mode" == arm ]]; then
  cxx=arm-none-eabi-g++
  "$cxx" --version >> environment.txt
  for v in baseline current direct guard; do
    for cpu in cortex-m0plus cortex-m4 cortex-m7; do
      for op in size encode; do
        "$cxx" -std=c++23 -Os -DNDEBUG -fno-exceptions -fno-rtti -fno-lto -ffunction-sections -fdata-sections -fstack-usage -mthumb -mcpu="$cpu" -I"$v" -D"PROBE_${op^^}" -c probe.cpp -o "$v-$cpu-$op.o"
        arm-none-eabi-size "$v-$cpu-$op.o" >> arm-size.txt
        arm-none-eabi-objdump -drC "$v-$cpu-$op.o" > "$v-$cpu-$op.asm"
      done
    done
  done
else
  cxx="$mode"
  "$cxx" --version >> environment.txt
  dpkg-query -W libbenchmark-dev >> environment.txt
  flags=(-std=gnu++23 -O3 -DNDEBUG)
  for v in baseline current direct guard; do
    "$cxx" "${flags[@]}" -I"$v" benchmark.cpp -lbenchmark_main -lbenchmark -pthread -o "$v-bench"
    "$cxx" "${flags[@]}" -I"$v" -DPROBE_SIZE -DPROBE_ENCODE -c probe.cpp -o "$v-probe.o"
    objdump -drC "$v-probe.o" > "$v-probe.asm"
    size "$v-probe.o" >> native-size.txt
    if [[ "$v" != baseline ]]; then
      "$cxx" "${flags[@]}" -I"$v" check.cpp -o "$v-check"
      "./$v-check" | tee "$v-check.txt"
    fi
  done
  # Interleave the variants in opposite order, to reduce drift.
  for pass in 1 2; do
    if [[ "$pass" == 1 ]]; then variants=(baseline current direct guard); else variants=(guard direct current baseline); fi
    for v in "${variants[@]}"; do
      "./$v-bench" --benchmark_filter='BM_Sequence<(OptionalSpan|DynamicSpan|Text|StaticSpan), Operation::(Encode|Size)>' --benchmark_repetitions=5 --benchmark_min_time=0.05s --benchmark_out="$v-$pass.json" --benchmark_out_format=json 2>&1 | tee "$v-$pass.log"
    done
  done
fi
