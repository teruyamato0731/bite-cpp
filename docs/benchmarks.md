# Benchmarks

[Documentation](README.md)

## Contents

- [Speed benchmarks](#speed-benchmarks)
- [Benchmark cases](#benchmark-cases)
- [Code size and stack usage](#code-size-and-stack-usage)
- [GitHub Actions](#github-actions)
- [Interpreting results](#interpreting-results)
- [Custom codec study](#custom-codec-study)

These optional benchmarks measure native serialization speed and
Cortex-M object size and per-function stack usage. They are not
permanent CI jobs and enforce no performance thresholds.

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
Large, each of encode/decode/decode_into, and each Cortex-M0+, M4 and M7
CPU/FPU configuration used by the [embedded checks](development.md#embedded-verification).
It measures fixed-size schemas, not all supported sequence types.
Each object contains one externally callable benchmark entry point and
any emitted helpers. The compiler can optimize normally but cannot remove
the entire externally callable operation.

Flags: `-std=c++23 -mthumb -Os -fno-exceptions -fno-rtti -fno-lto`,
`-ffunction-sections -fdata-sections -fstack-usage` and the check task's
warning flags. The task prints compiler version, flags and reports;
objects and .su files remain in `build/bench/size/<cpu>/`.

- `arm-none-eabi-size`: Berkeley text/data/bss totals per object; text
  includes read-only sections. Use `arm-none-eabi-size -A build/bench/size/cortex-m4/large-decode.o`
  for individual sections.
- `arm-none-eabi-nm`: defined symbol sizes (decimal bytes, demangled)
  and unresolved symbols. Include helpers, not just the entry point.
- `-fstack-usage`: GCC per-function bytes with static/dynamic/bounded
  qualifiers; inlined work is included in the caller's report.

## GitHub Actions

In Actions, select [Benchmarks](../.github/workflows/benchmarks.yml),
**Run workflow**, the ref and `all`, `gcc`, `clang`, `cpp26` or `arm`.
Native jobs run five repetitions with 0.1 seconds minimum per repetition,
retaining raw samples and aggregates in JSON. The ARM job runs bench:size.

| Artifact | Contents |
| --- | --- |
| `benchmark-speed-gcc`, `benchmark-speed-clang`, `benchmark-speed-cpp26` | JSON, log, CPU/environment and library information, compile_commands.json |
| `benchmark-arm-size` | Report, environment, 18 object files and .su reports |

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

## Custom codec study

The experimental [Study #7](https://github.com/teruyamato0731/bite-cpp/actions/runs/48986849853)
in [PR #63](https://github.com/teruyamato0731/bite-cpp/pull/63) compared
the selected bounded-cursor prototype (`790384f`) with the earlier
prototype and the ordinary-codec baseline. The production implementation
in [PR #64](https://github.com/teruyamato0731/bite-cpp/pull/64) reused
the selected library headers unchanged.

For a 64-element uint16_t array, the study compared member registration,
one custom archive call for the array, and custom calls per element.
Illustrative CPU-time medians (ns/op, two five-repetition passes on
each compiler's runner, C++23 -O3 -DNDEBUG):

| Compiler | Encode pattern | Pass 1 | Pass 2 |
| --- | --- | ---: | ---: |
| GCC 15 | Member registration | 34.934 | 30.289 |
| GCC 15 | Custom bulk | 30.799 | 30.698 |
| GCC 15 | Custom per-element | 421.560 | 421.091 |
| Clang 22 | Member registration | 1.341 | 1.333 |
| Clang 22 | Custom bulk | 1.334 | 1.325 |
| Clang 22 | Custom per-element | 83.432 | 85.001 |

Bulk measurement can use the ordinary fixed-array size calculation;
per-element calls introduce repeated archive work. These measurements
illustrate optimization opportunities, not a general performance ratio.
The benchmark library reported a DEBUG-build warning, and tiny timings,
compiler optimization and runner variability limit interpretation.
Do not compare absolute timings across compiler runners.

In the same study, the selected implementation matched the baseline
text sizes and maximum individual stack frames of all 18 ordinary ARM
objects; reader/writer sizes matched baseline on both native compilers.
Custom-path object sizes and individual frames varied with the schema
and cursor implementation. The [focused Clang comparison](https://github.com/teruyamato0731/bite-cpp/actions/runs/48991608220)
also matched baseline for one nested member-only native object. These
are scoped prototype measurements, not guarantees of linked firmware
size, call-chain stack or hardware latency. The formal production
performance evaluation is separate from this historical study.
