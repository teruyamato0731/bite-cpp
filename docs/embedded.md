# Embedded verification

[Documentation](README.md)

## Contents

- [Scope](#scope)
- [Toolchain](#toolchain)
- [Cross-compilation](#cross-compilation)
- [Integration and limitations](#integration-and-limitations)

## Scope

bite is intended for embedded use without HAL, RTOS or board dependencies.
The checks in this repository cross-compile C++23 code using an AArch32
bare-metal `arm-none-eabi` toolchain on Ubuntu 26.04. They do not link firmware,
execute target code, or establish compatibility with a particular STM32Cube
toolchain, MCU, linker script, startup code or C library configuration.

## Toolchain

Ubuntu 26.04 provides GCC 14.2-based
[`gcc-arm-none-eabi`](https://packages.ubuntu.com/resolute/gcc-arm-none-eabi)
and matching
[libstdc++ headers](https://packages.ubuntu.com/resolute/libstdc++-arm-none-eabi-dev).
GCC 14 introduced C++23 explicit object parameters
([GCC C++ status](https://gcc.gnu.org/projects/cxx-status.html)).
The target standard library must also support `std::expected` and the
other C++23 facilities used by bite.

The ARM toolchain is optional for ordinary host development. The
[mise configuration](../mise.toml) declares the three ARM packages with
`env = "embedded"`; ordinary `mise run setup` does not select them.
To install the host development dependencies and optional ARM packages
through mise, activate the embedded environment for setup:

```sh
mise -E embedded run setup
```

mise uses the system apt policy for recommended dependencies. On a
default Ubuntu installation, apt may also install the compiled target
newlib and libstdc++ libraries through Recommends. For compile-only checks,
prefer the minimal apt installation below if you do not need those
libraries:

```sh
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
  gcc-arm-none-eabi libnewlib-dev libstdc++-arm-none-eabi-dev
```

CI uses this minimal installation rather than changing the machine-wide
apt policy. Required dependencies (including ARM binutils) are installed
automatically. The embedded environment is only needed to select optional
packages for setup; the check task itself uses the compiler on PATH.

## Cross-compilation

From the repository root, with mise and the ARM toolchain installed:

```sh
mise run check:embedded
```

The task is implemented as an executable Bash [file task](../.mise/tasks/check/embedded).
It compiles the same sources for three representative STM32
Cortex-M target configurations:

| CPU | Representative STM32 families | Floating-point ABI |
| --- | --- | --- |
| Cortex-M0+ | G0, L0 | Soft (`-mfloat-abi=soft`) |
| Cortex-M4 | F4, G4 | Hard, `fpv4-sp-d16` |
| Cortex-M7 | F7, H7 | Hard, `fpv5-d16` |

These are representative CPU/FPU configurations, not a supported-device
list. Select flags matching the actual hardware and firmware ABI;
not every device in a listed family has the same FPU.

All checks use `-std=c++23 -mthumb -Os -fno-exceptions -fno-rtti` and
the existing warning flags. They compile:

- [test_compile_time.cpp](../tests/test_compile_time.cpp): existing constexpr
  round-trips, size classification and calculation, and error handling.
- [test_constraints.cpp](../tests/test_constraints.cpp): concepts, schema
  validation, noexcept and ADL regressions.
- [embedded_smoke.cpp](../tests/embedded_smoke.cpp): actual runtime encode
  and decode instantiations with caller-supplied buffers for scalar,
  enum, array and user-defined fields, plus `std::bitset<65>` and direct decoding into a structure or a
  multidimensional built-in array, optional payloads and variant alternatives.
  Also instantiates static and dynamic spans, string_view encoding, checked
  runtime size measurement and nested dynamic spans; asserts 32-bit size
  classification and wire maxima. C++26 inplace_vector is not part of this
  C++23 toolchain check.
- [basic.cpp](../examples/basic.cpp): the complete program used in the README Quick Start.

Object files are generated under `build/embedded/<cpu>/`, independent
of the host build directories. The task reports the compiler version
and the smoke object's ELF header and ARM attributes using
`arm-none-eabi-readelf`. The existing CI workflow runs the same task in
a separate job; no GoogleTest or target execution is needed.

## Integration and limitations

Use the public headers or the existing CMake interface target
`bite::bite` in a firmware project whose toolchain meets the
[requirements](installation.md#requirements). Configure the firmware's
own CPU/FPU flags, linker and runtime libraries. bite does not provide
a board-specific toolchain file or startup code.

The compile checks establish that the tested codec instantiations can
be compiled with exceptions and RTTI disabled. They do not prove that
arbitrary user code is allocation-free, that a complete firmware links,
or that the generated code executes correctly on hardware. Final firmware flash/RAM
usage, execution time, newlib-nano linking and hardware tests remain
unverified. The [manual benchmarks](benchmarks.md#code-size-and-stack-usage) provide object-level estimates. See the [API guarantee boundaries](api.md#type-constraints-and-guarantees)
and [portable wire schemas](wire-format.md#portable-wire-schemas).
