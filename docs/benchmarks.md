# Benchmarks

[README](../README.md) | [Documentation](../README.md#documentation)

## Contents

- [Speed benchmarks](#speed-benchmarks)
- [Code size and stack usage](#code-size-and-stack-usage)

The existing manual benchmark tasks measure native processing speed and
Cortex-M object size and per-function stack usage. Both use the same fixed-size
schemas and measure encode, decode and decode_into independently. They are not
permanent CI jobs and do not enforce performance thresholds.

## Speed benchmarks

The optional native microbenchmarks use
[Google Benchmark](https://github.com/google/benchmark). Install its
development package on Ubuntu 26.04, either through the optional mise
bootstrap environment or directly:

```sh
mise -E benchmark run setup
# Or: sudo apt-get install libbenchmark-dev
mise run bench:speed
```

To use Clang 22 instead, run `mise -E clang run bench:speed` after installing
the dependency. The [file task](../.mise/tasks/bench/speed) uses the selected
compiler and a separate Release build directory under `build/bench/speed/`
(`gcc` or `clang` with the standard environments). It configures
`BITE_BUILD_BENCHMARKS=ON`, disables tests, examples and installation, builds
only `bite_benchmarks`, and runs it. The default CMake Release flags for
GCC and Clang are normally `-O3 -DNDEBUG`; inspect the generated
`compile_commands.json` for the actual compiler flags. Do not use the
sanitizer environment for performance comparisons. If the compiler or
environment flags change, recreate that benchmark build directory.
The installed Google Benchmark library has its own build configuration:
if it reports `Library was built as DEBUG`, the bite benchmark executable
is still built in Release mode, but the timings may be affected. For
controlled comparisons, use a Release-built Google Benchmark package
(e.g. select its installation via `CMAKE_PREFIX_PATH`) and record its
version and build configuration.

For a direct CMake build (native single-config generator):

```sh
cmake -S . -B build/bench/speed/custom -DCMAKE_BUILD_TYPE=Release \
  -DBITE_BUILD_TESTS=OFF -DBITE_BUILD_EXAMPLES=OFF \
  -DBITE_BUILD_BENCHMARKS=ON -DBITE_INSTALL=OFF
cmake --build build/bench/speed/custom --target bite_benchmarks --parallel
build/bench/speed/custom/bite_benchmarks
```

`BITE_BUILD_BENCHMARKS` defaults to OFF even when bite is the top-level
project. Only when enabled does CMake look for an installed Google Benchmark
package (`find_package(benchmark CONFIG REQUIRED)`); there is no automatic
download or dependency in the exported `bite::bite` target.

The [benchmark source](../tests/benchmark_speed.cpp) uses exactly the same
[Small and Large schemas](../tests/benchmark_types.hpp) as
[`bench:size`](#code-size-and-stack-usage): 9-byte Small
(sequence, float position, bool valid) and 1033-byte Large (Small header
and 256 uint32_t samples). Six single-threaded cases measure each API
independently:

- Encode: reuse an input object and an exactly sized output buffer.
- Decode: prepare valid encoded input once, then construct and return
  a result object per iteration.
- DecodeInto: reuse the same valid input and an existing writable
  destination object.

Input generation, caller-side buffer allocation and destination
initialization for DecodeInto are outside the timed loop. The timed
operation includes normal API error checks and, for value-returning decode,
result construction and destruction. The benchmarks escape pointers to
the input/output objects and buffers with `DoNotOptimize`, use
`ClobberMemory` around each operation, and make the returned expected
observable. This limits constant folding, elimination and motion across
iterations while allowing normal inlining and optimization. The barriers
and result checks themselves have a small cost.

Google Benchmark reports real time and CPU time in ns/operation,
iterations, items/s (one message per iteration) and bytes/s (wire size
times iterations, not object size or total memory traffic). The default
single-threaded CPU-time-based throughput reflects repeated successful
operations on hot, reused data; it is not worst-case latency, a transport
throughput, or STM32 execution speed. Compare the same schema on the same
machine, compiler/library versions, flags and CPU frequency/power settings.
For stable measurements, reduce competing workloads and use repeated runs;
for example:

```sh
mise run bench:speed -- --benchmark_repetitions=5 --benchmark_report_aggregates_only=true
```

Google Benchmark options are passed through to the executable (see
[its user guide](https://github.com/google/benchmark/blob/main/docs/user_guide.md)).
The task does not link a firmware image or measure target timing. CI does
not run the speed benchmarks permanently or impose performance thresholds.

## Code size and stack usage

With the optional [ARM toolchain](embedded.md#toolchain) installed, run from the repository root:

```sh
mise run bench:size
```

The [file task](../.mise/tasks/bench/size) compiles
[embedded_size.cpp](../tests/embedded_size.cpp) separately for each of
three operations and two [shared benchmark schemas](../tests/benchmark_types.hpp),
on the same Cortex-M0+, M4 and M7
CPU/FPU configurations as the [compile checks](embedded.md#cross-compilation).

| Schema | Fields | Wire size |
| --- | --- | ---: |
| Small | uint32_t sequence, float position, bool valid | 9 bytes |
| Large | Small header, std::array<uint32_t, 256> samples | 1033 bytes |

Each object contains only one benchmark entry point (and any helpers
emitted for that operation). The entry points have external linkage and
accept caller-supplied spans and object references, or return the
value/error from decode. No constant test input, unused local result
or artificially disabled codec inlining is used. The compiler cannot
remove the entire externally callable operation in these compile-only
builds; normal optimizations within it are allowed.

The task prints the compiler version and flags. All measurements use
`-std=c++23 -mthumb -Os -fno-exceptions -fno-rtti -fno-lto`,
`-ffunction-sections -fdata-sections -fstack-usage` and the same
warning flags as the cross-compilation check. It does not link or execute
target code. Use the same compiler version, CPU/FPU ABI, source revision
and flags when comparing results; changing optimization settings can
change both size and stack usage.

Results are printed directly to the terminal; object files and GCC
stack-usage reports remain under `build/bench/size/<cpu>/`:

- `arm-none-eabi-size`: the default Berkeley text/data/bss summary for
  each object. The text total includes read-only sections, not just
  instructions. For individual sections, run e.g.
  `arm-none-eabi-size -A build/bench/size/cortex-m4/large-decode.o`.
- `arm-none-eabi-nm`: defined symbol sizes (decimal bytes, demangled)
  and unresolved symbols, such as memory routines supplied by the linker.
  Inspect helpers as well as the entry point; its symbol size alone may
  omit most of the codec.
- `-fstack-usage`: GCC's per-function stack usage, in bytes, with its
  static/dynamic/bounded qualifier. Inspect all relevant emitted functions,
  not just the wrapper. A static report is the function's own fixed stack
  frame; a dynamic report may have a bounded or unbounded component.
  Inlined work is reflected in its caller's report.

For example, compare `small-encode.o`, `small-decode.o` and
`small-decode_into.o`, then repeat with the large schema. Value-returning
decode creates a result object; decode_into writes to caller-owned storage.
The comparison includes each API's actual return convention, error handling,
and any optimized-away copies or temporaries. It does not include the
caller's input/output buffer, destination or return storage. In particular,
an ABI may place a returned object in caller-provided memory. Do not infer
total RAM savings by subtracting wrapper stack figures.

A .su report is not a whole-call-chain peak: non-inlined callees, external
library routines, caller frames, interrupt nesting and RTOS context are
not accounted for by a single entry. Summing all emitted functions is
also not generally a valid worst-case bound. Use call-chain analysis
and target measurements when establishing a firmware stack budget.

Relocatable objects are not final firmware. Their text/data/bss totals
are not the size of the .o file on disk, nor the incremental flash/RAM
cost of linking bite. Alignment, relocations, runtime library functions,
startup code, linker garbage collection, deduplication and LTO can change
the final result. Evaluate a linked ELF and its linker map using the real
firmware toolchain and options for device-specific flash/RAM budgets.
The benchmark task is manual; CI has no permanent size measurement or
performance threshold.
