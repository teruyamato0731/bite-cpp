# bite-cpp

A small C++23 serialization library intended for sharing wire-format code
between embedded targets such as STM32 and Linux/ROS 2 applications.

## Features

- Header-only, with caller-provided buffers (`std::span`).
- Zero-allocation, exception-free and RTTI-free codec operations (see
  [guarantee boundaries](docs/api.md#type-constraints-and-guarantees)).
- Fixed-size serialization with compile-time size calculation and
  `constexpr` support, including decoding into an existing object.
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

List the fields to serialize with `bite_fields()`, allocate a buffer of the
compile-time wire size, and check the results of encode and decode.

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

## CMake

```cmake
add_subdirectory(path/to/bite-cpp)
target_link_libraries(your_target PRIVATE bite::bite)
```

To fetch a published release archive with SHA-256 verification, use
FetchContent:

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

Replace the placeholders with the archive URL and SHA-256 from the
chosen release. See [GitHub Releases](https://github.com/teruyamato0731/bite-cpp/releases)
for release-specific, ready-to-copy FetchContent examples.
The conditional policy setting avoids the extraction-timestamp warning on
CMake 3.24 and newer while retaining CMake 3.20 compatibility.

Alternatively, use FetchContent with a pinned Git revision:

```cmake
include(FetchContent)
FetchContent_Declare(
    bite
    GIT_REPOSITORY https://github.com/teruyamato0731/bite-cpp.git
    GIT_TAG v0.3.0
)
FetchContent_MakeAvailable(bite)
target_link_libraries(your_target PRIVATE bite::bite)
```

Or configure and install the header-only package from the repository.
`BITE_INSTALL` defaults to ON for standalone builds and OFF for
add_subdirectory/FetchContent; set it explicitly to override the default.

```sh
cmake -S . -B build/install -DBITE_BUILD_TESTS=OFF -DBITE_BUILD_EXAMPLES=OFF
cmake --install build/install --prefix "$HOME/.local"
```

This installs the headers, CMake package files and LICENSE.
Then use it in an independent CMake project:

```cmake
find_package(bite CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE bite::bite)
```

Use `find_package(bite 0.3 CONFIG REQUIRED)` to request a compatible
v0.3 package. Set `CMAKE_PREFIX_PATH` to the installation prefix if it is
not found automatically. All three methods provide `bite::bite`, require C++23
and need no GoogleTest or development flags. See the
[development guide](docs/development.md#installation-and-consumer-checks)
for installation details and verification.

Starting with v0.2.1, bite can also be built in ROS 2 workspaces as a
plain CMake package with colcon, without ament or ROS library dependencies. See
[ROS 2 and colcon integration](docs/development.md#ros-2-and-colcon-integration).

## Supported types

- Signed and unsigned integer types, `bool`, `float`, `double`.
- Enums with fixed, supported non-bool integer underlying types.
- `std::byte`, `std::monostate`, `std::bitset<N>` (packed bits).
- `std::array<T, N>`, `std::tuple<T...>`, `std::pair<T, U>`.
- Built-in arrays `T[N]` (encode and `decode_into` directly; no array-valued `decode`).
- User-defined types with a valid `bite_fields()` schema.

All supported schemas currently have a fixed wire size.
`is_fixed_size_v<T>` and `is_bounded_size_v<T>` classify supported schemas;
`fixed_encoded_size_v<T>`, `max_encoded_size_v<T>` and
`encoded_size(value)` give the same size for them (the latter returns
`std::expected<std::size_t, bite::error>`). See the
[size API](docs/api.md#encoded-size) for constraints and guarantees.
Prefer fixed-width integers and explicitly sized enum underlying types
for cross-platform protocols.
The [wire format](docs/wire-format.md) defines the v0.2.0 compatibility
baseline; library and application protocol versions are independent.

## Documentation

- [API reference](docs/api.md) — codec, concepts, field schemas, errors and guarantees.
- [Wire format](docs/wire-format.md) — byte representations, field order, portability and compatibility policy.
- [Development guide](docs/development.md) — mise, CMake, compilers, tests, speed benchmarks and CI.
- [Embedded verification](docs/embedded.md) — ARM bare-metal toolchain, compile-only checks and manual size/stack measurements.

## Current limitations

The core supports fixed-size messages only. Variable-length containers,
protocol framing, CRC, named-enumerator validation and transport
integration are not provided. See [detailed limitations](docs/api.md#current-limitations) and
[guarantee boundaries](docs/api.md#type-constraints-and-guarantees).

## License

[MIT](LICENSE).
