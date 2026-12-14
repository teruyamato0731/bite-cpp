# Benchmarks

[Documentation](README.md)

## Contents

- [Speed benchmarks](#speed-benchmarks)
- [Benchmark cases](#benchmark-cases)
- [Code size and stack usage](#code-size-and-stack-usage)
- [Detailed reports and regression comparisons](#detailed-reports-and-regression-comparisons)
- [GitHub Actions](#github-actions)
- [Interpreting results](#interpreting-results)

These optional benchmarks measure native serialization speed and
Cortex-M object size and per-function stack usage. They are not
ordinary CI jobs and enforce no performance thresholds. PRs modifying
benchmark sources or their execution infrastructure run the benchmark
workflow to validate the measurement code.

## Speed benchmarks

Install [Google Benchmark](https://github.com/google/benchmark) on Ubuntu
26.04 via mise or apt:

```sh
mise -E benchmark run setup
# Or: sudo apt-get install libbenchmark-dev
mise run bench:speed
mise -E clang run bench:speed
mise -E cpp26 run setup
mise -E cpp26 run bench:speed
```

The [speed task](../.mise/tasks/bench/speed) builds `bite_benchmarks`
in Release mode in `build/bench/speed/<environment>/` (gcc, clang or cpp26)
with the selected compiler and required C++ standard. It enables
`BITE_BUILD_BENCHMARKS` and disables tests, examples and installation.
CMake requires an installed Google Benchmark package
(`find_package(benchmark CONFIG REQUIRED)`), without automatic download.
It does not become a dependency of `bite::bite`.

The usual GCC/Clang Release flags are `-O3 -DNDEBUG`; inspect the actual
`compile_commands.json` in the benchmark build directory. Recreate it
if compiler or environment flags change. Do not use sanitizer environments.
For example, request repeated measurements and save JSON:

```sh
mise run bench:speed -- --benchmark_repetitions=5 --benchmark_min_time=0.1s --benchmark_out=benchmark.json --benchmark_out_format=json
```

Options pass through to the executable; see the
[Google Benchmark user guide](https://github.com/google/benchmark/blob/main/docs/user_guide.md).
A `Library was built as DEBUG` warning describes the installed Google
Benchmark library, not necessarily the benchmark executable. Timings
may still be affected. For controlled comparisons prefer a Release-built
library and record its version and build configuration.

## Benchmark cases

The [speed benchmarks](../tests/benchmark_speed.cpp) measure encode,
decode and decode_into for these schemas:

| Schema | Fields | Actual wire bytes |
| --- | --- | ---: |
| Small | uint32_t sequence, float position, bool valid | 9 |
| Large | Small header and 256 uint32_t samples | 1033 |
| Variable | Present optional uint32_t and 32 variants (half monostate, half uint16_t) | 69 |

Small and Large share [schema definitions](../tests/benchmark_types.hpp)
with the ARM measurements. Variable has a 101-byte maximum.

The [schema benchmarks](../tests/benchmark_schemas.cpp) independently
measure encoded_size, encode, decode and decode_into for these cases:

| Case | Wire bytes | Purpose |
| --- | ---: | --- |
| Small / ExternalSmall / CustomSmall | 9 | Identical values and wire representation; registration overhead |
| MemberMatrix / BulkMatrix / ElementMatrix | 128 | Same 64 uint16_t values; registration, bulk archive or elementwise archive |
| PrefixElementMatrix / PrefixElementsMatrix | 97 | Shared one-byte count, 48 of 64 uint16_t values; repeated bite vs bite_elements (Size, Encode, DecodeInto) |
| CheckedPercent | 1 | Checked narrowing from int |
| SensorPacket | 13 | Bounded shared presence flags, both arrays present (maximum 13) |

The schema suite uses independent expected wire fixtures, checks round
trips outside timing and checks operation results inside timing. The
same types, except the native-only prefix comparison pair, are used for ARM measurements. Small is deliberately repeated
with the same new measurement loop for fair registration comparisons.

The [sequence benchmarks](../tests/benchmark_sequences.cpp) use 256
elements (vector capacity 256). Optional sequences are half engaged.

| Schema | Wire bytes | Operations |
| --- | ---: | --- |
| array of uint32_t | 1024 | Encode, Decode, DecodeInto, Size |
| static span of uint32_t | 1024 | Encode, DecodeInto, Size |
| dynamic span of uint32_t | 1026 | Encode, DecodeInto, Size |
| dynamic char span | 258 | Encode, DecodeInto, Size |
| string_view | 258 | Encode, Size |
| dynamic span of optional uint16_t | 514 | Encode, DecodeInto, Size |
| inplace_vector of uint32_t (C++26) | 1026 | Encode, Decode, DecodeInto, Size |
| inplace_vector of optional uint16_t (C++26) | 514 | Encode, Decode, DecodeInto, Size |

Size measures `encoded_size` separately, including fixed-width and
variable-width cases. Vector cases are enabled by the standard-library
feature-test macro. Input generation and caller buffer allocation are
outside timing. Encode reuses an object and buffer; Decode creates a
result per iteration; DecodeInto reuses an existing destination (size 256
for sequences). The latter measures steady-state updates, not capacity
growth/shrink transitions. DoNotOptimize, ClobberMemory and result checks
limit elimination and motion of work while allowing ordinary optimization.

## Code size and stack usage

Install the [ARM toolchain](development.md#embedded-verification), then run:

```sh
mise run bench:size
```

The [size task](../.mise/tasks/bench/size) compiles
[embedded_size.cpp](../tests/embedded_size.cpp) separately for Small and
Large, each of encode/decode/decode_into, plus encoded_size for Small
and all four operations for the seven original additional schema cases above (not the native-only prefix comparison pair).
Each is measured on the Cortex-M0+, M4 and M7 CPU/FPU configurations
used by the [embedded checks](development.md#embedded-verification).
Each object contains one externally callable benchmark entry point and
any emitted helpers. The compiler can optimize normally but cannot remove
the entire externally callable operation.

Flags: `-std=c++23 -mthumb -Os -fno-exceptions -fno-rtti -fno-lto`,
`-ffunction-sections -fdata-sections -fstack-usage` and the check task's
warning flags. The task prints compiler version, flags and reports;
objects, .su files and disassembly remain in `build/bench/size/<cpu>/`.

- `arm-none-eabi-size`: Berkeley text/data/bss totals per object; text
  includes read-only sections. Use `arm-none-eabi-size -A build/bench/size/cortex-m4/large-decode.o`
  for individual sections.
- `arm-none-eabi-nm`: defined symbol sizes (decimal bytes, demangled)
  and unresolved symbols. Include helpers, not just the entry point.
- `-fstack-usage`: GCC per-function bytes with static/dynamic/bounded
  qualifiers; inlined work is included in the caller's report.

## Detailed reports and regression comparisons

The simple tasks above remain useful for interactive measurements.
For the same detailed reports as CI, use
[bench:report:speed](../.mise/tasks/bench/report/speed) and
[bench:report:size](../.mise/tasks/bench/report/size) from the repository
root, after installing the relevant toolchains and Google Benchmark:

```sh
mise run bench:report:speed
mise -E clang run bench:report:speed
mise -E cpp26 run bench:report:speed
mise run bench:report:size
# Optional: compare a trusted baseline tag or commit
mise -E clang run bench:report:speed -- v0.5.0
mise run bench:report:size -- v0.5.0
```

Native reports use five repetitions with 0.1 seconds minimum per repetition,
retaining raw samples and aggregates in JSON. A baseline enables same-runner
comparison of legacy cases: identical legacy sources and build task are
required. Both revisions are built, then measured in
baseline/current/current/baseline order, with the new schema suite included
in the first current pass only. Native comparisons reject differing
compiler commands or benchmark case sets. ARM uses the same current
translation unit and flags with the baseline headers for Small and Large.
Only use a trusted baseline, since the native report runs its mise task.
Native reports check registered category counts (including the actual
inplace_vector feature macro from the sequence compile command), exact
registration/result sets and five distinct repetitions per case. ARM
reports require every expected CPU/schema/operation object and its
nonempty .su and .asm files, with reference files required only for an
explicit baseline. No automatic regression threshold is imposed.

Reports are stored in `build/bench/report/speed/<environment>/` and
`build/bench/report/size/`; ARM objects remain in `build/bench/size/`
and, for comparisons, `build/bench/size-reference/`. Each report replaces
the preceding report for that environment (and its native build or ARM
objects). Copy results elsewhere before repeating a measurement. Do not run
overlapping reports or simple benchmark tasks against the same output
directories. Temporary baseline worktrees are removed on exit, including
ordinary failures; partial reports and logs remain available. Abrupt
termination may require manual worktree cleanup.

## GitHub Actions

In Actions, select [Benchmarks](../.github/workflows/benchmarks.yml),
**Run workflow**, the ref and `all`, `gcc`, `clang`, `cpp26` or `arm`.
The workflow installs dependencies and invokes the report tasks above.
Benchmark-infrastructure PRs validate the current benchmark build,
execution and reports without a baseline. Manual runs also measure only
the current implementation by default. Explicitly enter a baseline tag
or commit to enable regression comparison in a manual run.

| Artifact | Contents |
| --- | --- |
| `benchmark-speed-gcc`, `benchmark-speed-clang`, `benchmark-speed-cpp26` | JSON, registration lists, feature macros, logs, median/range/CV and optional paired ratios, CPU/environment, library information, compile commands and disassembly |
| `benchmark-arm-size` | Report, summary, environment, object files, .su reports and disassembly (optional reference objects) |

Artifacts are retained according to repository settings; uploads are
attempted after failures, but cancellation may prevent preservation.

## Interpreting results

Native results report real/CPU time (ns/op), items/s and bytes/s (actual
wire bytes per iteration, not object size or memory traffic). Size reports
items/s without bytes/s. Sequence counters report wire bytes and element
count. Repeated successful operations on hot data are not worst-case
latency, transport throughput or target hardware timing. Barriers and
error checks contribute to the measured cost.

Compare revisions on the same machine, with identical benchmark source,
compiler/library versions, flags, input data and CPU frequency/power
settings. Reduce competing load and use repeated runs; compare medians
and variation, not just one measurement. Hosted runners may differ even
for the same ref. Preserve actual results and limitations in PRs or
artifacts, rather than treating historical measurements as guarantees.

Object totals are neither on-disk .o size nor the linked firmware's
incremental flash/RAM usage. Linker garbage collection, LTO, alignment
and runtime libraries can change them; evaluate the actual linked ELF
and linker map for firmware budgets.

A .su entry describes an individual function, not call-chain stack peak.
Caller-provided buffers, destinations and return storage (including
ABI-dependent return objects), non-inlined callees, interrupts and RTOS
context must be considered separately. Summing emitted function frames
or subtracting wrapper stack figures is not a valid general peak estimate.
Use call-chain analysis and target measurements for the actual stack budget.
