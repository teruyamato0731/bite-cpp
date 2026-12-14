# Development guide

[Documentation](README.md)

## Contents

- [Environment](#environment)
- [Local development](#local-development)
- [Sanitizer checks](#sanitizer-checks)
- [Fuzzing](#fuzzing)
- [Package and consumer checks](#package-and-consumer-checks)
- [Embedded verification](#embedded-verification)
- [GitHub Actions](#github-actions)
- [Direct CMake build](#direct-cmake-build)

## Environment

Development and CI use Ubuntu 26.04, GCC 15 and Clang 22 with libstdc++
in C++23 mode, and GCC 16 for additional C++26 coverage.
See [installation requirements](installation.md#requirements) for
consumer requirements and portability limits.

Install [mise](https://mise.jdx.dev/), then from the repository root:

```sh
mise run setup
```

The [mise configuration](../mise.toml) uses apt to install CMake, host
compilers, clangd 22, clang-format 22 and GoogleTest. Optional dependencies
for C++26, sanitizers, benchmarks and ARM are selected by the corresponding
setup environment. These tools are for development, not library consumers.

## Local development

Select the compiler and standard through mise. The default environment
uses GCC 15.

| Environment | Compiler | Standard | Build directory |
| --- | --- | --- | --- |
| Default | GCC 15 | C++23 | `build/gcc` |
| `clang` | Clang 22 | C++23 | `build/clang` |
| `cpp26` | GCC 16 | C++26 | `build/cpp26` |

```sh
mise run test
mise -E clang run test
mise -E cpp26 run setup
mise -E cpp26 run test
```

The cpp26 setup selects the additional `g++-16` apt package. If the host
dependencies are already installed, installing that package is sufficient.
Inplace-vector support and the corresponding tests and example depend on
the standard-library feature-test macro, not just the compiler version.
The conditional example also uses `-fno-exceptions -fno-rtti` with GCC/Clang.

Use the same environment for configuring, building and testing:

```sh
mise run configure
mise run build
mise run test
mise run format
mise run format:check
```

The build task depends on configure; test builds first and runs CTest.
Configure exports `compile_commands.json` in the selected build directory.
clangd uses `build/gcc` by default. Formatting covers C++ headers and sources
under `include/`, `examples/` and `tests/`. `format:check` does not modify
files. `mise run clean` removes the entire `build/` directory, including
local benchmark results and generated fuzz inputs.

The [tests](../tests/) cover wire representations, value and buffer
boundaries, state/error ordering, public concepts, constexpr operations
and ADL. Compile-time assertions are compiled with the test executable;
runtime tests are discovered by CTest through GoogleTest. The
[header checks](../tests/headers/) compile each public header independently.
[Examples](../examples/README.md) are built and registered as CTest programs
when tests and examples are both enabled.

Use trailing return types for functions with explicit non-void return
types (e.g. `constexpr auto size() const noexcept -> std::size_t`).
Keep conventional `void` declarations and deduced `auto` or
`decltype(auto)` returns. Constructors, destructors and conversion
operators are unchanged; do not add unnecessary return types to lambdas.

See [Benchmarks](benchmarks.md) for performance measurements and
[Release guide](release.md) for publication and release validation.

## Sanitizer checks

For Clang 22 C++23 with ASan and UBSan:

```sh
mise -E sanitizer run setup
mise -E sanitizer run test
```

The setup selects `libclang-rt-22-dev`. The
[sanitizer environment](../mise.sanitizer.toml) uses `build/sanitizer` and
`-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`.
This is the sanitizer environment used in ordinary CI.

To exercise C++26 and inplace vectors with ASan/UBSan, install GCC 16
through the cpp26 setup and use the
[cpp26-sanitizer environment](../mise.cpp26-sanitizer.toml):

```sh
mise -E cpp26 run setup
mise -E cpp26-sanitizer run configure
mise -E cpp26-sanitizer exec -- cmake --build build/cpp26-sanitizer --parallel 2
mise -E cpp26-sanitizer exec -- ctest --test-dir build/cpp26-sanitizer --output-on-failure --timeout 20
```

The separate build directory, `-O0 -g1` and two-worker build limit build
cost. This environment enables ASan leak detection and UBSan halt-on-error
and stack traces. CMake initializes flags from the environment on first
configuration; recreate the respective directory if flags change.
Sanitizer flags are development-only and do not propagate through
`bite::bite`. Sanitizers cover executed host paths, not all inputs or
target hardware behavior.

## Fuzzing

The optional [codec fuzzer](../tests/fuzz/decode.cpp) uses Clang 22,
libFuzzer, ASan and UBSan. Install compiler-rt using the sanitizer setup:

```sh
mise -E sanitizer run setup
mise run fuzz
mise run fuzz -- -max_total_time=120 -max_len=512
```

The [task](../.mise/tasks/fuzz) selects Clang 22 and C++23 independently of
the ordinary compiler environment, builds `bite_decode_fuzz` in `build/fuzz`
without tests or examples, and runs it. Defaults: 60 seconds, 256-byte
inputs and a five-second timeout per input. Additional libFuzzer arguments
override defaults (e.g. `-runs=10000`).

The tracked [seed corpus](../tests/fuzz/corpus/) is read-only to the task.
New inputs go to `build/fuzz/corpus`; failure artifacts go to
`build/fuzz/artifacts`. Remove the generated corpus or use a fresh build
directory to start again from only tracked seeds.

Replay an individual failure without mutation:

```sh
build/fuzz/bite_decode_fuzz path/to/crash-file
```

Preserve the input, compiler version, sanitizer report and command for a
regression test. Assertions abort even in release builds; ordinary decode
errors are expected.

The harness tests fixed scalars/bitsets, nested optional/variant/array,
a composite with static and dynamic spans, equivalent member and external
field registration, and representative custom codecs (fixed conversion,
value validation, bounded/unbounded variable sizes and zero-size values).
It reuses the [custom regression schemas](../tests/custom_codec_cases.hpp)
and [count-free archive fixtures](../tests/archive_elements_cases.hpp).
Two harness-control bytes select the two borrowed destination lengths
(0–4); the remaining bytes
are wire input for that schema. Checks include errors and offsets,
size/write agreement (and static maxima where available), round-trip bytes
(except platform-dependent NaN payloads), owned versus in-place decoding,
output preservation and unchanged span bindings and out-of-view storage.
The same input also generates typed sources using bounded storage and
explicit integer conversion. The encode checks cover valid and invalid
sources, checked narrowing, exact/short/larger output capacities,
preflight preservation and required successful decode/re-encode against
independently constructed wire bytes. Deliberately inconsistent
size declarations and nested local limits have explicit error/offset
oracles; archive failure must stop later operations. No invalid object
lifetimes or arbitrary user code are generated. Existing wire-only
corpus files remain valid; small extra seeds cover successful custom
and nested schemas, invalid values, truncated inputs and boundary ties.
Fuzzing is bounded host validation; large count and overflow regressions
are covered separately by tests. The C++23 fuzzer does not test C++26
inplace vectors and is not registered with CTest.

## Package and consumer checks

```sh
mise run check:package
# Optionally supply an independently expected major.minor.patch version:
mise run check:package -- 0.5.0
```

The [task](../.mise/tasks/check/package) checks CMake/project and package.xml
version agreement, performs a test-free header-only installation, and
builds/runs the [independent consumer](../tests/consumer/) using local
add_subdirectory, local FetchContent (without network), and find_package
before and after relocating the installation prefix. It verifies imported
paths, target usage requirements, installed LICENSE and manifest, and
disabled installation rules for source consumers and explicit opt-out.
Fresh consumers do not inherit development CXXFLAGS/LDFLAGS.

The expected version defaults to package.xml; an optional argument
overrides it. Installed and relocated consumers use
`find_package(bite ... EXACT CONFIG REQUIRED)`; a mismatch fails the check.
The example above is for a checkout with that version; substitute the
intended version when checking a release. See [installation](installation.md)
for integration instructions.

## Embedded verification

ARM GCC 14.2-based arm-none-eabi and matching target headers are optional
for host development. Install them via mise:

```sh
mise -E embedded run setup
```

For compile-only checks, the following minimal apt installation avoids
recommended compiled target libraries and is also used in CI:

```sh
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
  gcc-arm-none-eabi libnewlib-dev libstdc++-arm-none-eabi-dev
```

The mise setup uses normal apt Recommends policy. Required dependencies,
including ARM binutils, are installed automatically. With the toolchain
on PATH, run from the repository root:

```sh
mise run check:embedded
```

The [task](../.mise/tasks/check/embedded) uses these representative CPU/FPU
configurations with `-std=c++23 -mthumb -Os -fno-exceptions -fno-rtti` and
warning flags.

| CPU | Floating-point ABI |
| --- | --- |
| Cortex-M0+ | Soft (`-mfloat-abi=soft`) |
| Cortex-M4 | Hard, `fpv4-sp-d16` |
| Cortex-M7 | Hard, `fpv5-d16` |

It compiles [constexpr tests](../tests/test_compile_time.cpp),
[constraint tests](../tests/test_constraints.cpp),
[embedded smoke tests](../tests/embedded_smoke.cpp) (actual codec
instantiations, including borrowed sequences, checked sizes and 32-bit
classification) and the [basic example](../examples/basic.cpp).
Objects are written to `build/embedded/<cpu>/`; compiler version and
smoke object ELF/ARM attributes are printed using arm-none-eabi-readelf.
No GoogleTest, target execution or firmware linking is required.
C++26 inplace vectors are outside this C++23 check.

These CPU/FPU configurations do not guarantee support for any specific
STM32 product or firmware ABI. See [embedded projects](installation.md#embedded-projects)
for integration limits and [object measurements](benchmarks.md#code-size-and-stack-usage)
for separate size and stack checks.

## GitHub Actions

[CI](../.github/workflows/ci.yml) runs on pull requests, pushes to main and
manual dispatch, including docs-only changes. Superseded runs for the same
ref are cancelled. Its matrix runs GCC 15, Clang 22, Clang 22 C++23
ASan/UBSan and GCC 16 C++26; the sanitizer job also checks package
integration. Separate jobs check formatting and compile Cortex-M objects.
All three workflows use the [toolchain installation action](../.github/actions/install-toolchain/action.yml)
for GCC 16 and ARM where needed. APT resolves current packages, restores
verified .deb archives when available, and installs normally. Independent
cache keys include the toolchain, OS/version, architecture and resolved
installation plan. On the known hosted-runner mirror layout, the action
prefers the public Ubuntu archive and retains Azure and security mirrors
as fallbacks. A miss downloads packages from apt; local mise setup is unchanged.

[Validation](../.github/workflows/validation.yml) and
[Benchmarks](../.github/workflows/benchmarks.yml) support manual dispatch.
Validation also runs automatically on PRs changing the fuzz harness,
shared custom regression schemas (`tests/custom_codec_cases.hpp` and
`tests/archive_elements_cases.hpp`), fuzz task or validation workflow
(600 seconds, maximum input 4096 bytes, plus GCC 16 C++26 sanitizer). Superseded validation runs for the same
PR are cancelled. Other PRs use ordinary CI. In Actions,
choose **Validation**, **Run workflow**, the ref and
`all`, `fuzz` or `cpp26-sanitizer`. Fuzz inputs default to 60 seconds and
256 bytes; use decimal integers within 1–600 and 1–4096 respectively.
The workflow uses a 1000-run smoke check and individual replay of all
tracked seeds before the timed campaign, seed 42, final statistics, leak
detection and halt-on-error sanitizer settings. The smoke, seed replay
and timed logs and generated corpus are retained;
manual duration applies to the timed campaign, not the smoke check. The C++26 job uses the low-parallelism
procedure above.

| Artifact | Contents |
| --- | --- |
| `validation-fuzz` | Environment, compiler commands, log, corpus and failure inputs |
| `validation-cpp26-sanitizer` | Environment, compiler commands, configure/build/test logs and CTest results |

Uploads are attempted even after failed steps; cancellation or runner
failure may prevent them. Artifacts follow repository retention settings.
For performance workflow inputs and artifacts, see
[Benchmarks](benchmarks.md#github-actions).

## Direct CMake build

With host dependencies installed, from the repository root:

```sh
cmake -S . -B build/gcc -DCMAKE_CXX_COMPILER=g++-15 \
  -DCMAKE_CXX_STANDARD=23 -DCMAKE_CXX_STANDARD_REQUIRED=ON \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DBITE_BUILD_TESTS=ON -DBITE_BUILD_EXAMPLES=ON
cmake --build build/gcc --parallel
ctest --test-dir build/gcc --output-on-failure
```

For Clang use `clang++-22` and `build/clang`; for GCC 16 use `g++-16`,
`build/cpp26` and `-DCMAKE_CXX_STANDARD=26`. Do not reuse a directory
configured with a different compiler. The required standard prevents
fallback, and the example feature check is rerun at configuration.
`bite::bite` itself only propagates C++23.

The [CMake project](../CMakeLists.txt) declares CMake 3.20 as its minimum.
Tests/examples/install default to ON standalone and OFF as a dependency;
benchmarks and fuzzing default to OFF. See [CMake options](installation.md#cmake-options).
With tests enabled, CMake uses system GoogleTest (>= 1.17.0) or downloads
the pinned 1.17.0 archive with its SHA-256 via FetchContent.

For a direct fuzzer build, select Clang 22, enable `BITE_BUILD_FUZZING`,
disable tests/examples/install and build `bite_decode_fuzz`. The
[fuzz task](../.mise/tasks/fuzz) records the exact configure and run options.
