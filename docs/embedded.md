# Embedded verification

[README](../README.md) | [API reference](api.md) | [Development](development.md) | [Wire format](wire-format.md)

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
- [basic.cpp](../examples/basic.cpp): the README Quick Start.

Object files are generated under `build/embedded/<cpu>/`, independent
of the host build directories. The task reports the compiler version
and the smoke object's ELF header and ARM attributes using
`arm-none-eabi-readelf`. The existing CI workflow runs the same task in
a separate job; no GoogleTest or target execution is needed.

## Code size and stack usage

With the same optional ARM toolchain installed, run from the repository root:

```sh
mise run bench:size
```

The [file task](../.mise/tasks/bench/size) compiles
[embedded_size.cpp](../tests/embedded_size.cpp) separately for each of
three operations and two [shared benchmark schemas](../tests/benchmark_types.hpp),
on the same Cortex-M0+, M4 and M7
CPU/FPU configurations as the compile checks.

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

## Integration and limitations

Use the public headers or the existing CMake interface target
`bite::bite` in a firmware project whose toolchain meets the
[requirements](../README.md#requirements). Configure the firmware's
own CPU/FPU flags, linker and runtime libraries. bite does not provide
a board-specific toolchain file or startup code.

The compile checks establish that the tested codec instantiations can
be compiled with exceptions and RTTI disabled. They do not prove that
arbitrary user code is allocation-free, that a complete firmware links,
or that the generated code executes correctly on hardware. Final firmware flash/RAM
usage, execution time, newlib-nano linking and hardware tests remain
unverified. The manual measurements above provide object-level estimates. See the [API guarantee boundaries](api.md#type-constraints-and-guarantees)
and [portable wire schemas](wire-format.md#portable-wire-schemas).
