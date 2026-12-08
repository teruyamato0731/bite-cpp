# bite-cpp

[![CI](https://github.com/teruyamato0731/bite-cpp/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/teruyamato0731/bite-cpp/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/teruyamato0731/bite-cpp)](https://github.com/teruyamato0731/bite-cpp/releases/latest)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue)](#requirements)
[![MIT License](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
[![Header-only](https://img.shields.io/badge/header--only-yes-blue)](docs/installation.md)
[![Zero-allocation codec](https://img.shields.io/badge/codec-zero--allocation-blue)](docs/api.md#type-constraints-and-guarantees)

A small C++23 serialization library intended for sharing wire-format code
between embedded targets such as STM32 and Linux/ROS 2 applications.

## Features

- Header-only, with caller-provided buffers (`std::span`).
- Zero-allocation, exception-free and RTTI-free codec operations (see
  [guarantee boundaries](docs/api.md#type-constraints-and-guarantees)).
- Fixed-size and bounded variable-size serialization with `constexpr`
  size calculation and decoding into existing objects.
- Little-endian, field-by-field encoding independent of struct padding
  and memory layout.
- Compile-time type constraints and explicit errors via `std::expected`.

## Requirements

- C++23 explicit object parameters (deducing `this`), `std::expected` and
  constexpr `std::bitset` operations for compile-time bitset serialization.
- CMake 3.20 or newer when using CMake integration.
- 8-bit bytes (`CHAR_BIT == 8`).
- IEEE 754 binary32 `float` and binary64 `double` with compatible integer
  bit representations for floating-point serialization.

GCC 15 and Clang 22 with libstdc++ on Ubuntu 26.04 are tested in CI.
See [embedded verification](docs/embedded.md) for Cortex-M cross-compilation
and its limitations. STM32 hardware execution is not verified.

## Quick Start

For a fixed-size schema, list the fields to serialize with `bite_fields()`,
allocate a buffer of the compile-time wire size, and check the results of
encode and decode.

```cpp
#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <tuple>

struct MotorCommand {
  float velocity;
  float torque;
  std::uint8_t mode;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.velocity, self.torque, self.mode);
  }
};

int main() {
  const MotorCommand command{.velocity = 1.0F, .torque = 0.5F, .mode = 2};

  std::array<std::byte, bite::fixed_encoded_size_v<MotorCommand>> buffer{};
  const auto encoded = bite::encode(command, buffer);
  if (!encoded) {
    return 1;
  }

  const auto decoded = bite::decode<MotorCommand>(buffer);
  if (!decoded) {
    return 1;
  }

  return decoded->velocity == command.velocity &&
                 decoded->torque == command.torque &&
                 decoded->mode == command.mode
             ? 0
             : 1;
}
```

To decode into an existing writable object without constructing a result value,
use `bite::decode_into(buffer, destination)` and check the returned
`std::expected<void, bite::error>`. A failed call can partially update the
destination; see the [API contract](docs/api.md#decoding-into-an-existing-object).

For a bounded variable-size value, allocate its maximum wire size and pass
only the encoded prefix to decode:

```cpp
using Value = std::optional<std::uint16_t>;
const Value value = std::nullopt;
std::array<std::byte, bite::max_encoded_size_v<Value>> buffer{};
const auto encoded = bite::encode(value, buffer);
if (encoded) {
  const auto decoded = bite::decode<Value>(
      std::span{buffer}.first(*encoded));
  // Check decoded before accessing its value.
}
```

Include `<optional>` and `<span>` for this example. The buffer has three
bytes of capacity, but the empty optional uses only one byte.

## CMake

Use FetchContent with a pinned Git revision:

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

The [installation guide](docs/installation.md) covers release archives with
SHA-256 verification, add_subdirectory, find_package and ROS 2/colcon.

## Supported types

- Signed and unsigned integer types, `bool`, `float`, `double`.
- Enums with fixed, supported non-bool integer underlying types.
- `std::byte`, `std::monostate`, `std::bitset<N>` (packed bits).
- `std::optional<T>` (one-byte presence flag, followed by the value if present).
- `std::variant<T...>` (one-byte alternative index, followed by the selected value; up to 256 alternatives).
- `std::array<T, N>`, `std::tuple<T...>`, `std::pair<T, U>`.
- Built-in arrays `T[N]` (encode and `decode_into` directly; no array-valued `decode`).
- User-defined types with a valid `bite_fields()` schema.

All supported schemas have a static maximum wire size.
`is_fixed_size_v<T>` and `is_bounded_size_v<T>` classify supported schemas;
`max_encoded_size_v<T>` gives the maximum, and `encoded_size(value)` gives
the exact size as `std::expected<std::size_t, bite::error>`.
For valid values of fixed-size schemas, both equal `fixed_encoded_size_v<T>`.
`encoded_size` and `encode` reject a valueless variant before writing. See the
[size API](docs/api.md#encoded-size) for constraints and guarantees.
Prefer fixed-width integers and explicitly sized enum underlying types
for cross-platform protocols.
The [wire format](docs/wire-format.md) defines the v0.2.0 compatibility
baseline; library and application protocol versions are independent.

## Documentation

**Using bite-cpp**

- [Installation](docs/installation.md) — CMake, FetchContent, installed packages and ROS 2/colcon.
- [API reference](docs/api.md) — codec, concepts, field schemas, errors and guarantees.
- [Wire format](docs/wire-format.md) — byte representations, field order, portability and compatibility policy.
- [Embedded verification](docs/embedded.md) — ARM bare-metal toolchain, compile-only checks and integration limits.

**Developing bite-cpp**

- [Development guide](docs/development.md) — mise, CMake, tests, Sanitizer, CI and consumer checks.
- [Benchmarks](docs/benchmarks.md) — native speed, Cortex-M object size and stack usage.
- [Release guide](docs/release.md) — release preparation, notes, archives and publication.

## Current limitations

The core supports fixed-size and bounded optional/variant-based messages.
Variable-length containers,
protocol framing, CRC, named-enumerator validation and transport
integration are not provided. See [detailed limitations](docs/api.md#current-limitations) and
[guarantee boundaries](docs/api.md#type-constraints-and-guarantees).

## License

[MIT](LICENSE).
