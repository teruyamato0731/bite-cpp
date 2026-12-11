# Installation

[Documentation](README.md)

## Contents

- [Requirements](#requirements)
- [FetchContent](#fetchcontent)
- [add_subdirectory](#add_subdirectory)
- [find_package and installation](#find_package-and-installation)
- [CMake options](#cmake-options)
- [Direct headers](#direct-headers)
- [Embedded projects](#embedded-projects)
- [ROS 2 and colcon integration](#ros-2-and-colcon-integration)

All CMake integration methods provide the header-only CMake interface target
`bite::bite`, propagate C++23, and need no GoogleTest, Google Benchmark, libFuzzer,
development warning flags or sanitizer flags. Direct inclusion of the public
headers is also possible.

## Requirements

- A C++23 compiler and standard library supporting explicit object
  parameters (deducing `this`), `std::expected` and, for compile-time bitset
  serialization, constexpr `std::bitset` operations.
- CMake 3.20 or newer when using CMake integration.

The following toolchains have been tested; these are not minimum
supported compiler versions.

| Compiler | Standard | Verification |
| --- | --- | --- |
| GCC 15 | C++23 | Host tests |
| Clang 22 | C++23 | Host tests |
| GCC 16 | C++26 | Host tests, including inplace vectors |
| ARM GCC 14.2 (arm-none-eabi) | C++23 | Cortex-M cross-compilation only |

Host tests use libstdc++. The optional `std::inplace_vector` codec
requires the corresponding C++26 standard-library feature; see the
[API reference](api.md#inplace-vectors). The rest of the library requires
only C++23.

The wire format requires eight-bit bytes and, for floating-point fields,
compatible IEEE 754 binary32/binary64 and integer bit representations.
See the [wire format](wire-format.md) for portability requirements.

libc++, MSVC, macOS, big-endian execution and the minimum CMake version
have not been independently verified. See the
[development guide](development.md#environment) for the test environment.

## FetchContent

### Git repository

Use a pinned Git revision, for example the published release shown below.
When reading main, consult the selected tag's documentation for its
available features; unreleased additions are not available in old releases.

```cmake
include(FetchContent)
FetchContent_Declare(
    bite
    GIT_REPOSITORY https://github.com/teruyamato0731/bite-cpp.git
    GIT_TAG v0.4.0
)
FetchContent_MakeAvailable(bite)
target_link_libraries(your_target PRIVATE bite::bite)
```

### Release archive

Use the archive-based FetchContent example in the chosen
[GitHub Release](https://github.com/teruyamato0731/bite-cpp/releases).
The release notes for current releases provide the actual asset URL and
SHA-256 checksum.
Use the explicitly uploaded release archive, not GitHub's automatically
generated source-code archives.

## add_subdirectory

For a local source checkout or vendored copy:

```cmake
add_subdirectory(path/to/bite-cpp)
target_link_libraries(your_target PRIVATE bite::bite)
```

## find_package and installation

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

No build step is needed. The installation includes the public headers,
CMake package files, package manifest and license. Configure the consuming
project with `-DCMAKE_PREFIX_PATH=/path/to/prefix` if needed.

Then use the installed package in an independent CMake project:

```cmake
find_package(bite CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE bite::bite)
```

For example, `find_package(bite 0.4 CONFIG REQUIRED)` requests an
installed v0.4 package no older than the requested version. CMake package
version compatibility does not establish wire compatibility.

## CMake options

| Option | Default | Purpose |
| --- | --- | --- |
| `BITE_BUILD_TESTS` | ON standalone; OFF as a dependency | Build tests (requires GoogleTest) |
| `BITE_BUILD_EXAMPLES` | ON standalone; OFF as a dependency | Build examples |
| `BITE_BUILD_BENCHMARKS` | OFF | Build native benchmarks (requires Google Benchmark) |
| `BITE_BUILD_FUZZING` | OFF | Build the decoder fuzzer (Clang/libFuzzer/compiler-rt) |
| `BITE_INSTALL` | ON standalone; OFF as a dependency | Install headers and package files |

Set options explicitly when configuring CMake to override these defaults.
See the [development guide](development.md#direct-cmake-build) for building
and testing the repository and [consumer checks](development.md#package-and-consumer-checks)
for how the integration methods are verified.

## Direct headers

Add the repository or extracted archive's `include/` directory to your
compiler include path (e.g. `-I/path/to/bite-cpp/include`) and include
`<bite/bite.hpp>`. Select C++23 or newer and meet the requirements above.
No generated files, compiled bite library or development dependencies
are required.

## Embedded projects

Use the headers directly or link `bite::bite` in an existing firmware
project. No HAL, RTOS, board dependencies, startup code or toolchain file
are supplied. Select CPU/FPU flags, runtime libraries and linker settings
for the actual hardware and ABI. The compiler and target standard library
must support C++23 explicit object parameters and `std::expected`.

CI cross-compiles representative Cortex-M0+, M4 and M7 configurations
with GCC 14.2-based arm-none-eabi and exceptions/RTTI disabled.
These are representative CPU/FPU configurations, not a guarantee of
support for specific STM32 products. Verification is compile-only.
Firmware linking, STM32Cube toolchains, newlib-nano, hardware execution,
target timing and final flash/RAM usage are not verified. See
[embedded verification](development.md#embedded-verification) for developer checks and
[API guarantees](api.md#type-constraints-and-guarantees) for limits.

## ROS 2 and colcon integration

The repository's [package.xml](../package.xml) declares `bite` as a plain
CMake package, with no ROS or ament dependency. Colcon requires its CMake
and ROS package-identification extensions; the C++23 requirements still
apply. A full ROS installation is not required to build bite itself.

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

Disable tests and examples when building bite as a standalone colcon
package, and leave `BITE_INSTALL` enabled (the default).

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

Keep the consuming package's normal ament configuration if applicable.
Build it with `colcon build --packages-select your_package`, or build
its dependency closure with `--packages-up-to your_package` (the CMake
options above then apply to all selected CMake packages). Use
`rosdep --ignore-src` when resolving dependencies against the local source
workspace.

This is source-workspace integration, not a ROS distribution release.
No ament-index registration or ROS node is provided. Independent CMake
consumer tests verify package installation; end-to-end ROS 2/colcon
integration and ROS message transport remain unverified.
