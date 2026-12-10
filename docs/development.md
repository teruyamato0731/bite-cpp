# Development guide

[Documentation](README.md)

## Contents

- [Environment](#environment)
- [Local development with mise](#local-development-with-mise)
- [Sanitizer checks](#sanitizer-checks)
- [Fuzzing](#fuzzing)
- [Manual GitHub Actions validation](#manual-github-actions-validation)
- [Direct CMake build](#direct-cmake-build)
- [Installation and consumer checks](#installation-and-consumer-checks)
- [Tests and CI](#tests-and-ci)
- [Related development guides](#related-development-guides)

## Environment

The tested host environment is Ubuntu 26.04 with GCC 15 and Clang 22
in C++23 mode, and GCC 16 in C++26 mode, all using libstdc++. The header-only library's CMake project declares a
minimum CMake version of 3.20. A compiler and C++ standard library with
the features listed in the [installation guide](installation.md#requirements) are
required; accepting `-std=c++23` alone is not sufficient.

## Local development with mise

On Ubuntu 26.04, use [mise](https://mise.jdx.dev/) to install the development
dependencies and run the GCC 15 build and tests (the default):

```sh
mise run setup
mise run test
```

To build and test with Clang 22 instead, select the Clang mise environment:

```sh
mise -E clang run test
```

For additional C++26 coverage, select the [cpp26 environment](../mise.cpp26.toml):

```sh
mise -E cpp26 run setup
mise -E cpp26 run test
```

The optional setup selects the Ubuntu `g++-16` package (the tested package
reported GCC 16.0.1 experimental). If the ordinary
host dependencies are already installed, `sudo apt-get install g++-16`
is sufficient. This is an additional development environment, not a
requirement for consumers. The optional inplace-vector codec and tests
are enabled by the standard library's feature-test macro, not the compiler
version. The example is built only when that feature is detected and uses
`-fno-exceptions -fno-rtti` with GCC or Clang to exercise the actual codec.

The environments use separate CMake build directories: `build/gcc`,
`build/clang`, `build/sanitizer` and `build/cpp26`. They use the same CMake
targets and GoogleTest configuration. The `configure`, `build` and `test`
tasks select the compiler and C++ standard via the mise environment;
`BITE_CXX_STANDARD` defaults to 23 and is 26 for cpp26. `mise run clean` removes the entire `build/` directory.
clangd uses the GCC compilation database in `build/gcc` by default.

The development environment uses clangd 22 and clang-format 22. To format or
check all C++ sources and headers under `include/`, `examples/`, and `tests/`:

```sh
mise run format
mise run format:check
```

The [mise configuration](../mise.toml) installs system build dependencies,
CMake, GCC 15, Clang 22, clangd 22, clang-format 22 and GoogleTest via the
Ubuntu package manager. The [Clang environment](../mise.clang.toml)
overrides the compiler and build directory only; cpp26 also overrides the
requested C++ standard.

| Task | Purpose |
| --- | --- |
| `mise run setup` | Install host development dependencies |
| `mise -E cpp26 run setup` | Also select GCC 16 from apt |
| `mise -E cpp26 run test` | Build and run the same tests and examples in C++26 mode |
| `mise -E embedded run setup` | Also select optional ARM packages (see [minimal setup](embedded.md#toolchain)) |
| `mise run configure` | Configure CMake and export compile commands |
| `mise run build` | Configure and build tests and examples |
| `mise run test` | Build and run CTest |
| `mise run format` | Format C++ sources and headers |
| `mise run format:check` | Check formatting without modifying files |
| `mise run check:package` | Verify source integration and relocatable CMake installation |
| `mise run check:embedded` | Cross-compile Cortex-M checks (optional ARM toolchain) |
| `mise run bench:size` | Measure Cortex-M object size and stack usage ([method](benchmarks.md#code-size-and-stack-usage)) |
| `mise run bench:speed` | Run native Release-mode serialization benchmarks (optional Google Benchmark; see [method](benchmarks.md#speed-benchmarks)) |
| `mise run fuzz` | Run the Clang 22 decoder fuzzer (optional compiler-rt) |
| `mise run clean` | Remove the entire build directory |

## Sanitizer checks

Use the [sanitizer environment](../mise.sanitizer.toml) to build and run
the same tests with Clang 22, AddressSanitizer (ASan) and
UndefinedBehaviorSanitizer (UBSan):

```sh
mise -E sanitizer run setup
mise -E sanitizer run test
```

The optional setup selects `libclang-rt-22-dev` in addition to the usual
host dependencies. If the regular host setup is already complete, only
the compiler-rt package may be needed.

This environment uses `build/sanitizer` and sets `CXXFLAGS` to
`-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`.
CMake initializes its compiler flags from that environment on the first
configuration and uses them for compilation and linking. Recreate
`build/sanitizer` if these flags change. Sanitizer reports cause the tests
to fail; these development-only flags do not become usage requirements
of `bite::bite`.

The permanent Sanitizer job uses C++23, so it does not exercise
inplace_vector. A separate, temporary GCC 16/C++26 ASan/UBSan run for
[PR #43](https://github.com/teruyamato0731/bite-cpp/pull/43) passed all
154 CTest entries, including the conditional tests and examples, with
`-O0 -g1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`
and leak detection enabled. This is recorded release-validation evidence,
not part of ordinary push/PR CI. The preceding attempt in PR #42 was
inconclusive (cancelled without usable logs).

The [cpp26-sanitizer environment](../mise.cpp26-sanitizer.toml) makes
those flags available locally with a separate build directory. After
installing GCC 16 via `mise -E cpp26 run setup`, run:

```sh
mise -E cpp26-sanitizer run configure
mise -E cpp26-sanitizer exec -- cmake --build build/cpp26-sanitizer --parallel 2
mise -E cpp26-sanitizer exec -- ctest --test-dir build/cpp26-sanitizer --output-on-failure --timeout 20
```

The two-worker build and low optimization/debug settings limit build
cost. Recreate the directory if flags change. This environment sets
ASan leak detection and UBSan halt-on-error/stack traces.

## Fuzzing

The optional [decoder fuzzer](../tests/fuzz/decode.cpp) uses Clang 22's
libFuzzer, ASan and UBSan. Install the compiler-rt package using the
existing sanitizer setup, then run the bounded local task:

```sh
mise -E sanitizer run setup
mise run fuzz
mise run fuzz -- -max_total_time=120 -max_len=512
```

The task uses a separate `build/fuzz` directory, independent of the
ordinary mise compiler environment. It defaults to 60 seconds of
mutation, 256-byte inputs and a five-second timeout per input. Additional
libFuzzer arguments override these defaults (for example `-runs=10000`).
The tracked [seed corpus](../tests/fuzz/corpus/) is read-only to the task;
new inputs are saved in `build/fuzz/corpus` and failure artifacts in
`build/fuzz/artifacts`. Use a fresh build directory or remove the
generated corpus to repeat a run from only the tracked seeds.

To build and run directly, without GoogleTest or examples:

```sh
cmake -S . -B build/fuzz -DCMAKE_CXX_COMPILER=clang++-22 \
  -DCMAKE_CXX_STANDARD=23 -DCMAKE_CXX_STANDARD_REQUIRED=ON \
  -DBITE_BUILD_TESTS=OFF -DBITE_BUILD_EXAMPLES=OFF \
  -DBITE_BUILD_FUZZING=ON -DBITE_INSTALL=OFF
cmake --build build/fuzz --target bite_decode_fuzz --parallel
mkdir -p build/fuzz/corpus build/fuzz/artifacts
build/fuzz/bite_decode_fuzz -max_total_time=60 -max_len=256 -timeout=5 \
  -artifact_prefix=build/fuzz/artifacts/ build/fuzz/corpus tests/fuzz/corpus
```

Replay a saved input without mutation using
`build/fuzz/bite_decode_fuzz path/to/crash-file`. Preserve the input,
compiler version, sanitizer report and exact command for a regression
test. The fuzzer's assertions use an explicit abort, including in release
builds; ordinary decode errors are expected outcomes.

One target exercises three representative schemas on each input: fixed
integers/bool/float/double/bitset, nested optional/variant/array, and a
registered composite with a static span and two dynamic spans. Two
leading harness-control bytes independently choose the lengths of the
borrowed destinations (0–4); the rest is the wire input for that schema.
Checks include error codes and offsets, exact input consumption,
`encoded_size` versus written size and static maximum, insufficient
output preservation, byte-identical re-encoding of valid inputs (except
NaN payloads, which need not be preserved on every platform), agreement
between owned decode and decode_into, unchanged span bindings and storage
outside their views. No allocation is required by the codec; libFuzzer
itself manages its own corpus and runtime memory.

These are bounded host experiments, not a proof of safety for every
schema, count or target. Large counts and arithmetic-overflow cases are
covered by the ordinary regression tests. The C++23 fuzzer does not
exercise conditional C++26 inplace-vector support. Fuzzing is not
registered with CTest and is not part of the permanent CI matrix.
The initial 61-second campaign in [PR #43](https://github.com/teruyamato0731/bite-cpp/pull/43)
used six tracked seeds and a 256-byte input limit; about 17.86 million
executions completed without a reported crash, sanitizer error or contract
violation. The tracked seeds are starting inputs, not an exhaustive corpus.

## Manual GitHub Actions validation

In the repository's Actions tab select **Validation**, then **Run workflow**,
choose the ref and select all, fuzz, or cpp26-sanitizer. Fuzzing defaults
to 60 seconds and a maximum input of 256 bytes; enter decimal integers
within 1–600 seconds and 1–4096 bytes. The workflow uses the existing
fuzz task with seed 42 and final statistics, and the C++26 sanitizer
commands above with separate configure/build/test timeouts.

```sh
mise run fuzz -- -max_total_time=60 -max_len=256 -seed=42 -print_final_stats=1
```

The workflow enables ASan leak detection and UBSan halt-on-error/stack
traces for the fuzz run. Download validation-fuzz from the run page for
the log, compiler flags, generated corpus and any failure inputs under
artifacts/. Replay an individual input as described in [Fuzzing](#fuzzing).
validation-cpp26-sanitizer contains environment information, configure,
build and test logs, compile commands and CTest results. Uploads are
attempted after failed steps as well as successful ones, but cancellation
or a runner failure can prevent preservation. Artifacts follow repository
retention settings. No new fuzzer or permanent sanitizer matrix entry
is added.

For performance measurements see [manual benchmarks](benchmarks.md#manual-github-actions-benchmarks).
Both workflows are workflow_dispatch-only; ordinary CI retains the same
jobs, now with explicit job time limits. GitHub Actions uses major-version
action references, least-privilege permissions and checkout without
persisted credentials.

## Direct CMake build

From the repository root, with dependencies installed:

```sh
cmake -S . -B build/gcc -DCMAKE_CXX_COMPILER=g++-15 \
  -DCMAKE_CXX_STANDARD=23 -DCMAKE_CXX_STANDARD_REQUIRED=ON \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DBITE_BUILD_TESTS=ON -DBITE_BUILD_EXAMPLES=ON
cmake --build build/gcc --parallel
ctest --test-dir build/gcc --output-on-failure
```

For Clang, use `clang++-22` and `build/clang` in place of the GCC
compiler and directory. Do not reuse a CMake build directory configured
with a different compiler. Separate directories for different C++ standards
are recommended; the inplace-vector example's feature check is rerun on
configuration so it follows changes to the selected standard. For GCC 16, use `g++-16`,
`build/cpp26` and `-DCMAKE_CXX_STANDARD=26`. The standard is required
without fallback; actual flags are recorded in `compile_commands.json`.
The interface target continues to propagate only `cxx_std_23`.

The [CMake project](../CMakeLists.txt) provides the interface target
`bite::bite`. Tests and examples are enabled by default when building the
repository directly and disabled by default when included as a subdirectory.
The `BITE_BUILD_TESTS` and `BITE_BUILD_EXAMPLES` options can override
these defaults. `BITE_BUILD_BENCHMARKS` and `BITE_BUILD_FUZZING` are always OFF by default. Installation has its own `BITE_INSTALL` option; see the
[CMake options](installation.md#cmake-options).

When `BITE_BUILD_TESTS` is enabled, CMake uses a system GoogleTest
(at least 1.17.0) when available. Otherwise, it downloads the pinned
GoogleTest 1.17.0 release using FetchContent with a SHA-256 hash.
Running `mise run setup` installs the system package on Ubuntu.
GoogleTest is not needed by consumers of the header-only library.

## Installation and consumer checks

The [installation guide](installation.md) describes source integration,
installation, package version discovery and ROS 2/colcon usage.

Run the [consumer checks](../tests/consumer/) with:

```sh
mise run check:package
```

The task configures a test-free installation in a temporary directory,
then builds and runs an independent consumer via local add_subdirectory,
local FetchContent (no network), and find_package before and after moving
the installation prefix. It checks target usage requirements and the
actual imported include/config locations, checks the installed LICENSE
before and after relocation, and verifies that installation is disabled
by default for source consumers and when explicitly switched off for the
standalone project. The task also compares the configured CMake project
version with package.xml and checks the installed manifest. By default,
the expected package version is read from package.xml. Both installed
and relocated consumers request that independently supplied version with
`find_package(bite ... EXACT CONFIG REQUIRED)`. To override the expected
version, pass it as the optional argument, for example
`mise run check:package -- 0.4.0` when checking v0.4.0.
A mismatch fails the check. The CI sanitizer matrix entry runs this task
with the producer's development flags removed from the fresh consumer
environment.

## Tests and CI

The [tests](../tests/) cover scalar and composite wire representations,
boundary values, error handling, reader/writer operations, public
concepts, constexpr evaluation and unintended ADL. Compile-time checks
are compiled with the test executable; runtime tests are discovered by
CTest through GoogleTest. The [header checks](../tests/headers/) compile
one independent translation unit per public header, without pre-including
other headers or GoogleTest. The [examples](../examples/README.md) are also built and registered as CTest
programs when both tests and examples are enabled.

The [CI workflow](../.github/workflows/ci.yml) uses Ubuntu 26.04, with
a build/test matrix for GCC 15, Clang 22 and Clang 22 with ASan/UBSan
in C++23 mode, plus GCC 16 in C++26 mode (installed via apt), and a
clang-format 22 job checking all C++ sources and headers. A separate
embedded job runs [compile-only Cortex-M checks](embedded.md). CI runs
on pull requests, pushes to `main`, and manual dispatches, including
documentation-only changes so required status checks can complete. Superseded runs for the same ref
are canceled.

The host tests execute natively; the embedded checks only compile target
objects. The tests cover the count limits, checked size arithmetic, mixed
sequence schemas and the different 32-bit/64-bit size classifications.
The temporary release-compatibility job in
[PR #42](https://github.com/teruyamato0731/bite-cpp/pull/42) passed the
102 v0.4.0 runtime tests with both released and current headers. Only ten
historical compile-time assertions for intentionally extended type support
or changed size classification were adapted; runtime and constexpr test
expectations were preserved. This is regression evidence, not a formal
proof for all schemas. Sanitizers check the executed host code paths,
not every possible input or ARM target behavior. None of these checks
establishes runtime behavior on STM32 hardware. Fuzzing and performance
benchmarks remain opt-in, not permanent CI jobs.

## Related development guides

- [Embedded verification](embedded.md): ARM toolchain and compile-only checks.
- [Benchmarks](benchmarks.md): native speed, Cortex-M object size and stack usage.
- [Release guide](release.md): version updates, archives and release notes.
