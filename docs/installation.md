# Installation

[Documentation](README.md)

All integration methods provide the header-only CMake interface target
`bite::bite`, propagate C++23, and need no GoogleTest, Google Benchmark, libFuzzer,
development warning flags or sanitizer flags. Direct inclusion of the public
headers is also possible.

## Requirements

- C++23 explicit object parameters (deducing `this`), `std::expected` and
  `constexpr` `std::bitset` operations for compile-time bitset serialization.
- CMake 3.20 or newer when using CMake integration.
- 8-bit bytes (`CHAR_BIT == 8`).
- IEEE 754 binary32 `float` and binary64 `double` with compatible integer
  bit representations for floating-point serialization.

GCC 15 and Clang 22 with libstdc++ on Ubuntu 26.04 are tested in C++23.
GCC 16 is additionally tested in C++26 mode. The library still requires
only C++23. Inplace-vector serialization is the only conditional C++26
codec feature; it is enabled only when the standard library advertises
`__cpp_lib_inplace_vector >= 202406L` in `<version>`. Select C++26 mode
(e.g. `CMAKE_CXX_STANDARD=26` with a CMake version supporting that setting)
in the consuming project if that feature is needed; the imported target
still requires only `cxx_std_23`. See the
[development guide](development.md#local-development-with-mise).
The tested environment is Ubuntu 26.04 with libstdc++; libc++, MSVC,
macOS, big-endian execution and the minimum CMake version are not
independently verified. See [embedded integration](#embedded-projects)
and the ROS 2 limitations below.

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

To fetch a published release archive with SHA-256 verification, use:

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

Replace the placeholders with the actual archive URL and SHA-256 from the
chosen release. See [GitHub Releases](https://github.com/teruyamato0731/bite-cpp/releases)
for release-specific, ready-to-copy FetchContent examples.
The conditional policy setting avoids the extraction-timestamp warning on
CMake 3.24 and newer while retaining CMake 3.20 compatibility.

The explicitly uploaded release archive is distinct from GitHub's
automatically generated source-code archives. See the
[release guide](release.md#release-archives) for asset generation and verification.

## Direct headers

Add the repository or extracted archive's `include/` directory to your
compiler include path (e.g. `-I/path/to/bite-cpp/include`) and include
`<bite/bite.hpp>`. Select C++23 or newer and meet the requirements above.
No generated files, compiled bite library or development dependencies
are required.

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

Then use the installed package in an independent CMake project:

```cmake
find_package(bite CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE bite::bite)
```

For example, use `find_package(bite 0.4 CONFIG REQUIRED)` to request a
compatible v0.4 package. Set `CMAKE_PREFIX_PATH` to the installation
prefix if it is not found automatically.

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
and testing the repository and [consumer checks](development.md#installation-and-consumer-checks)
for how the integration methods are verified.

## Embedded projects

Use the headers directly or link `bite::bite` in an existing firmware
project. No HAL, RTOS, board dependencies, startup code or toolchain file
are supplied. Select CPU/FPU flags, runtime libraries and linker settings
for the actual hardware and ABI. The compiler and target standard library
must support C++23 explicit object parameters and `std::expected`.

CI cross-compiles representative Cortex-M0+, M4 and M7 configurations
with GCC 14.2-based arm-none-eabi and exceptions/RTTI disabled.
This is compile-only verification, not a supported-device list.
Firmware linking, STM32Cube toolchains, newlib-nano, hardware execution,
target timing and final flash/RAM usage are not verified. See
[embedded verification](embedded.md) for developer checks and
[API guarantees](api.md#type-constraints-and-guarantees) for limits.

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
The independent CMake consumer checks exercise the package installation,
not an end-to-end ROS 2 workspace or ROS message transport.
When using rosdep for the other workspace packages, use
`--ignore-src` so that the local bite source package satisfies the dependency.
