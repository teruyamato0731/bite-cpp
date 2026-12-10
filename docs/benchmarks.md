# Benchmarks

[Documentation](README.md)

## Contents

- [Manual GitHub Actions benchmarks](#manual-github-actions-benchmarks)
- [Speed benchmarks](#speed-benchmarks)
- [Code size and stack usage](#code-size-and-stack-usage)

The existing manual benchmark tasks measure native processing speed and
Cortex-M object size and per-function stack usage. Both retain the same fixed-size
Small/Large schemas and measure encode, decode and decode_into independently.
The host suite additionally measures variable-size and sequence schemas. They are not
permanent CI jobs and do not enforce performance thresholds.

## Manual GitHub Actions benchmarks

In the repository's Actions tab select **Benchmarks**, then **Run workflow**,
choose the ref and select all, gcc, clang, cpp26, or arm.
Only manual dispatch triggers these measurements. Each native job invokes
the existing speed task in its selected compiler environment with five
repetitions and a 0.1-second minimum time; the JSON retains individual
samples and aggregates. For example, after installing dependencies:

```sh
mise run bench:speed -- --benchmark_repetitions=5 --benchmark_min_time=0.1s --benchmark_out=benchmark.json --benchmark_out_format=json
```

Use `-E clang` or `-E cpp26` before `run` for the other compilers.
Download benchmark-speed-gcc, benchmark-speed-clang, or
benchmark-speed-cpp26 from the run page for benchmark.json, the full
benchmark log, environment information (including CPU and library version),
and compile_commands.json. The ARM job invokes `mise run bench:size`
and saves benchmark-arm-size: the terminal report, environment information,
18 objects and their .su stack reports.

Hosted jobs may use different CPUs, frequencies, loads, toolchain versions
and benchmark-library builds, even on subsequent runs of the same ref.
Treat the results as measurements of the recorded environment, not a
controlled comparison across runners. No automatic comparison, regression
threshold or graph is produced. Artifacts follow repository retention
settings; uploads are attempted even after failed steps, but cancellation
or runner failure may prevent preservation.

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
(`gcc`, `clang` or `cpp26` with the standard environments). It configures
`BITE_BUILD_BENCHMARKS=ON`, disables tests, examples and installation, builds
only `bite_benchmarks`, and runs it. The selected mise environment also
sets the required C++ standard. For GCC 16/C++26 use
`mise -E cpp26 run bench:speed` after installing GCC 16 and Google Benchmark. The default CMake Release flags for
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
and 256 uint32_t samples). A Variable schema has a present optional
uint32_t and 32 variant elements (16 monostate and 16 uint16_t), for
69 actual bytes and a 101-byte maximum. Each schema measures:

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

### Sequence benchmarks

[Sequence cases](../tests/benchmark_sequences.cpp) use 256 elements and
the same barriers and error checks as the original cases. The source
and backing storage are prepared before timing. DecodeInto starts with
a size-256 destination (zero-valued words/chars or disengaged optional
elements); it reuses that destination on subsequent iterations. Owned
Decode constructs a new result from an initially empty vector or
default-constructed array each time. Vector capacity is 256.

| Schema | Actual wire bytes | Operations |
| --- | ---: | --- |
| array of uint32_t | 1024 | Encode, Decode, DecodeInto, Size |
| static span of uint32_t | 1024 | Encode, DecodeInto, Size |
| dynamic span of uint32_t | 1026 | Encode, DecodeInto, Size |
| dynamic char span | 258 | Encode, DecodeInto, Size |
| string_view | 258 | Encode, Size |
| dynamic span of optional uint16_t (128 present) | 514 | Encode, DecodeInto, Size |
| inplace_vector of uint32_t (C++26) | 1026 | Encode, Decode, DecodeInto, Size |
| inplace_vector of optional uint16_t (C++26, 128 present) | 514 | Encode, Decode, DecodeInto, Size |

Size measures `encoded_size` independently (items/s, not bytes/s).
These cases distinguish constant-time fixed-width size measurement
from traversal of variable-width elements. The conditional vector
cases are enabled only by the standard library feature-test macro.
The benchmarks use actual wire sizes for throughput and the sequence
cases also report wire bytes and element counts, not maximum capacity.
The reused DecodeInto destination measures steady-state updates, not
growth/shrink transitions; owned Decode includes construction and
result lifetime. These are successful hot-buffer microbenchmarks, not
worst-case execution time.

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

For an example of a controlled release comparison, see the measurements
in [PR #44](https://github.com/teruyamato0731/bite-cpp/pull/44): five paired
samples per native case (and a follow-up run), identical comparison sources
and flags, and identical ARM entry points across v0.4.0 and the pre-release
implementation. The tested native cases showed no reproducible regression;
the comparison executables' text and rodata sections matched in the
follow-up, and all 18 ARM object totals and normalized stack reports
matched. The sequence cases provide new host baselines, not regression
comparisons against unsupported old types. Google Benchmark reported a
DEBUG-library warning, and host timings varied between runner allocations.
These results are limited to those builds, schemas and measurement conditions.
