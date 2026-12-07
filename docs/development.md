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
| `mise run check:embedded` | Cross-compile Cortex-M checks (optional ARM toolchain) |
| `mise run clean` | Remove the entire build directory |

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
these defaults.

When `BITE_BUILD_TESTS` is enabled, CMake uses a system GoogleTest
(at least 1.17.0) when available. Otherwise, it downloads the pinned
GoogleTest 1.17.0 release using FetchContent with a SHA-256 hash.
Running `mise run setup` installs the system package on Ubuntu.
GoogleTest is not needed by consumers of the header-only library.

## Tests and CI

The [tests](../tests/) cover scalar and composite wire representations,
boundary values, error handling, reader/writer operations, public
concepts, constexpr evaluation and unintended ADL. Compile-time checks
are compiled with the test executable; runtime tests are discovered by
CTest through GoogleTest. The [example](../examples/basic.cpp) is also
built.

The [CI workflow](../.github/workflows/ci.yml) uses Ubuntu 26.04, with
independent GCC 15 and Clang 22 build/test jobs and a clang-format 22
job checking all C++ sources and headers. A separate embedded job runs
[compile-only Cortex-M checks](embedded.md). CI runs on pull requests,
pushes to `main`, and manual dispatches, including documentation-only changes
so required status checks can complete. Superseded runs for the same ref
are canceled.

The host tests execute natively; the embedded checks only compile target
objects. Neither establishes runtime behavior on STM32 hardware.
