# Development guide

[README](../README.md) | [API reference](api.md) | [Wire format](wire-format.md)

## Environment

The tested host environment is Ubuntu 26.04 with GCC 15 and Clang 22,
both using libstdc++. The header-only library's CMake project declares a
minimum CMake version of 3.20. A compiler and C++ standard library with
the features listed in the [README](../README.md#requirements) are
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

The compilers use separate CMake build directories: `build/gcc` and
`build/clang`. Both use Ubuntu's libstdc++ and the same CMake targets and
GoogleTest configuration. The `configure` and `build` tasks also accept the
Clang environment. `mise run clean` removes the entire `build/` directory.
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
overrides the compiler and build directory only.

| Task | Purpose |
| --- | --- |
| `mise run setup` | Install host development dependencies |
| `mise -E embedded run setup` | Also select optional ARM packages (see [minimal setup](embedded.md#toolchain)) |
| `mise run configure` | Configure CMake and export compile commands |
| `mise run build` | Configure and build tests and examples |
| `mise run test` | Build and run CTest |
| `mise run format` | Format C++ sources and headers |
| `mise run format:check` | Check formatting without modifying files |
| `mise run check:package` | Verify source integration and relocatable CMake installation |
| `mise run check:embedded` | Cross-compile Cortex-M checks (optional ARM toolchain) |
| `mise run bench:size` | Measure Cortex-M object size and stack usage ([method](embedded.md#code-size-and-stack-usage)) |
| `mise run bench:speed` | Run native Release-mode serialization benchmarks (optional Google Benchmark) |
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
[`bench:size`](embedded.md#code-size-and-stack-usage): 9-byte Small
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

## Direct CMake build

From the repository root, with dependencies installed:

```sh
cmake -S . -B build/gcc -DCMAKE_CXX_COMPILER=g++-15 \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DBITE_BUILD_TESTS=ON -DBITE_BUILD_EXAMPLES=ON
cmake --build build/gcc --parallel
ctest --test-dir build/gcc --output-on-failure
```

For Clang, use `clang++-22` and `build/clang` in place of the GCC
compiler and directory. Do not reuse a CMake build directory configured
with a different compiler.

The [CMake project](../CMakeLists.txt) provides the interface target
`bite::bite`. Tests and examples are enabled by default when building the
repository directly and disabled by default when included as a subdirectory.
The `BITE_BUILD_TESTS` and `BITE_BUILD_EXAMPLES` options can override
these defaults. `BITE_BUILD_BENCHMARKS` is always OFF by default. Installation has its own `BITE_INSTALL` option, described
below.

When `BITE_BUILD_TESTS` is enabled, CMake uses a system GoogleTest
(at least 1.17.0) when available. Otherwise, it downloads the pinned
GoogleTest 1.17.0 release using FetchContent with a SHA-256 hash.
Running `mise run setup` installs the system package on Ubuntu.
GoogleTest is not needed by consumers of the header-only library.

## Installation and consumer checks

The [README](../README.md#cmake) shows all three integration methods:
`add_subdirectory`, FetchContent and `find_package(bite CONFIG REQUIRED)`.
Source integration uses the existing interface target, while installation
exports the same target as `bite::bite`. Neither requires GoogleTest,
development warning flags or sanitizer flags.

`BITE_INSTALL` controls the installation rules and package config generation.
It defaults to ON when bite is the top-level project and OFF when consumed
via add_subdirectory or FetchContent. Set `-DBITE_INSTALL=ON` or
`-DBITE_INSTALL=OFF` at configuration time to override the default.

To install headers, CMake package files, package.xml and LICENSE without
building tests or examples:

```sh
cmake -S . -B build/install \
  -DBITE_BUILD_TESTS=OFF -DBITE_BUILD_EXAMPLES=OFF
cmake --install build/install --prefix /path/to/prefix
```

No build step is needed for the header-only installation. The default
layout is `include/bite/`, `share/cmake/bite/`,
`share/bite/package.xml` and `share/licenses/bite/LICENSE` under the prefix.
The paths follow GNUInstallDirs' `CMAKE_INSTALL_INCLUDEDIR` and
`CMAKE_INSTALL_DATADIR`; keep them relative to the prefix for relocation.
The installed config and exported target resolve their paths relative to
the installed package, not to the original source or build directories.

For an independent consumer, configure with
`-DCMAKE_PREFIX_PATH=/path/to/prefix` if needed. The generated version
file uses CMake's `SameMinorVersion` policy (compatible major/minor and
an installed version no older than the requested version), with
`ARCH_INDEPENDENT` because no target binaries are installed. This is
package discovery compatibility, not a claim that all toolchains support
the same C++ types or that application protocols are compatible.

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
standalone project. The package consumer also requests the discovered
version exactly and reports it in the configure log. The CI sanitizer
matrix entry runs this task with the producer's development flags removed
from the fresh consumer environment.

## ROS 2 and colcon integration

The repository contains a [package.xml](../package.xml) declaring the
package name `bite` and build type `cmake`. It is a plain CMake package,
not an ament package, and does not depend on ROS libraries. Colcon needs
its CMake and ROS package-identification extensions (normally included
in a ROS 2 development environment). A full ROS 2 installation is not
required to build bite itself. The usual C++23 compiler and standard
library requirements still apply.

In an existing ROS 2 workspace, source its ROS underlay as usual, then
clone bite into `src/`:

```sh
cd ~/ros2_ws
mkdir -p src
git clone --branch v0.4.0 https://github.com/teruyamato0731/bite-cpp.git src/bite-cpp
colcon build --packages-select bite --cmake-args \
  -DBITE_BUILD_TESTS=OFF -DBITE_BUILD_EXAMPLES=OFF
source install/local_setup.bash
```

ROS 2 workspace integration is available starting with v0.2.1.
The v0.2.0 release does not include `package.xml`.
Colcon configures each package as a
top-level CMake project, so explicitly disable tests and examples to
avoid building development targets or fetching GoogleTest. Installation
defaults to ON; do not disable `BITE_INSTALL`. The package manifest is
installed under `share/bite/` along with the normal CMake installation
in the workspace prefix.

In a consuming ROS 2 package, declare the dependency in its
`package.xml` (inside the existing `<package>` element):

```xml
<depend>bite</depend>
```

For a build-only dependency in a package that does not expose bite
headers to its own consumers, `<build_depend>bite</build_depend>` is
sufficient. In its `CMakeLists.txt`, after defining the consuming target:

```cmake
find_package(bite CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE bite::bite)
```

Colcon uses the manifest dependency to order the packages and the installed
CMake config to resolve `bite::bite`. For an existing ament package,
retain its normal ament configuration and `ament_package()`; bite
itself needs neither. The imported target propagates C++23. Use
`colcon build --packages-select your_package` after building bite, or
build the dependency closure with `--packages-up-to your_package`
and the same CMake options above (which then apply to all selected
CMake packages).

This is source-workspace integration, not a ROS distribution release
through bloom. No ament-index registration or ROS node is provided.
When using rosdep for the other workspace packages, use
`--ignore-src` so that the local bite source package satisfies the dependency.

## Release archives

Release assets are source archives generated from a Git tag, not from
the working tree. The [README FetchContent example](../README.md#cmake)
uses placeholders for the archive URL and SHA-256. Each
[GitHub Release](https://github.com/teruyamato0731/bite-cpp/releases)
must provide a ready-to-copy example with the actual asset URL and hash.
The explicitly uploaded archive is distinct from GitHub's automatically
generated source-code archives.

Before tagging, synchronize the version in `package.xml` with the CMake
project version and update the Git-based FetchContent example in README
to the new tag. Keep the archive-based example generic. From the
repository root, after the
release commit and tag are finalized, generate the archive and checksum.
For example, after creating the `v0.4.0` tag:

```sh
version=0.4.0
tag="v$version"
archive="bite-cpp-$version.tar.gz"
out=build/release

mkdir -p "$out"
git archive --format=tar.gz --prefix="bite-cpp-$version/" \
  --output="$out/$archive" "$tag"

(
  cd "$out"
  sha256sum "$archive" > SHA256SUMS
  sha256sum -c SHA256SUMS
)
```

Upload both files to the corresponding existing GitHub Release via its
web interface, or with an authenticated GitHub CLI (`gh`):

```sh
gh release upload "$tag" "$out/$archive" "$out/SHA256SUMS"
```

Use the checksum of the exact uploaded archive, rather than assuming that
a regenerated archive or GitHub's automatic source archive has identical
compressed bytes. Do not replace published assets or move published tags:
consumers may pin the archive hash.

For each release, include the following complete FetchContent example in
the release notes, replacing the URL and hash placeholders with the actual
uploaded archive URL and the 64-digit SHA-256 from `SHA256SUMS`:

```cmake
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(
    bite
    URL <release-archive-url>
    URL_HASH SHA256=<sha256>
)
FetchContent_MakeAvailable(bite)
target_link_libraries(your_target PRIVATE bite::bite)
```

Before announcing the release, download both assets from the release
page, run `sha256sum -c SHA256SUMS` in their download directory, and
configure, build and run an independent CMake consumer using the exact
URL and URL_HASH in the release notes. The regular consumer checks use
local sources; downloading release assets is a manual release
verification, not a permanent CI job. Do not publish the example with
unresolved placeholders. No post-release README update is needed.

## Tests and CI

The [tests](../tests/) cover scalar and composite wire representations,
boundary values, error handling, reader/writer operations, public
concepts, constexpr evaluation and unintended ADL. Compile-time checks
are compiled with the test executable; runtime tests are discovered by
CTest through GoogleTest. The [header checks](../tests/headers/) compile
one independent translation unit per public header, without pre-including
other headers or GoogleTest. The [example](../examples/basic.cpp) is also
built.

The [CI workflow](../.github/workflows/ci.yml) uses Ubuntu 26.04, with
a build/test matrix for GCC 15, Clang 22 and Clang 22 with ASan/UBSan,
and a clang-format 22 job checking all C++ sources and headers. A separate
embedded job runs [compile-only Cortex-M checks](embedded.md). CI runs
on pull requests, pushes to `main`, and manual dispatches, including
documentation-only changes so required status checks can complete. Superseded runs for the same ref
are canceled.

The host tests execute natively; the embedded checks only compile target
objects. Sanitizers check the executed host code paths, not every possible
input or ARM target behavior. None of these checks establishes runtime
behavior on STM32 hardware.
