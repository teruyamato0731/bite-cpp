<h1 align="center">bite-cpp</h1>

<p align="center">
  A small C++23 serialization library for embedded systems and Linux/ROS 2 applications.
</p>

<p align="center">
  <a href="https://github.com/teruyamato0731/bite-cpp/actions/workflows/ci.yml?query=branch%3Amain"><img src="https://github.com/teruyamato0731/bite-cpp/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI"></a>
  <a href="https://github.com/teruyamato0731/bite-cpp/releases/latest"><img src="https://img.shields.io/github/v/release/teruyamato0731/bite-cpp" alt="Release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/teruyamato0731/bite-cpp" alt="License"></a>
  <a href="#requirements"><img src="https://img.shields.io/badge/C%2B%2B-23-blue?logo=cplusplus&amp;logoColor=white" alt="C++23"></a>
</p>

<p align="center">
  <a href="docs/README.md">Documentation</a> |
  <a href="examples/">Examples</a> |
  <a href="https://github.com/teruyamato0731/bite-cpp/releases">Releases</a>
</p>

## Features

- Header-only, with caller-provided buffers (`std::span`).
- Zero-allocation, exception-free and RTTI-free codec operations ([guarantees](docs/api.md#type-constraints-and-guarantees)).
- Fixed-size and variable-size schemas with constexpr size calculation and direct decoding.
- Little-endian, field-by-field serialization independent of struct padding.
- Compile-time type constraints and explicit errors via `std::expected`.

## Requirements

- C++23 compiler and standard library (GCC 15 and Clang 22 tested with libstdc++).
- Optional `std::inplace_vector` support requires the corresponding C++26
  standard-library feature (tested with GCC 16); no other supported type
  requires C++26.
- CMake 3.20 or newer for CMake integration.

See [platform and toolchain requirements](docs/installation.md#requirements) and
[embedded projects](docs/installation.md#embedded-projects) for details and limitations.

## CMake

```cmake
include(FetchContent)
FetchContent_Declare(
    bite
    GIT_REPOSITORY https://github.com/teruyamato0731/bite-cpp.git
    GIT_TAG v0.5.0
)
FetchContent_MakeAvailable(bite)
target_link_libraries(your_target PRIVATE bite::bite)
```

The pinned tag is a published release. The documentation on main also
covers changes that may not yet be released; see the selected release's
own README and docs when using a tag. See [Installation](docs/installation.md)
for release archives, add_subdirectory, find_package and ROS 2/colcon.

## Quick Start

List fields with `bite_fields()`, provide a byte buffer and check the results:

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

auto main() -> int {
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

Prefer `bite_fields()` when a field list suffices and you can modify the type.
Otherwise, register accessible fields with `bite::schema<T>::fields()`
([external schema example](examples/schema.cpp)). Use a [custom codec](docs/custom-codecs.md)
only when conversion, validation, public accessors or procedural wire
representations require it.

See [Usage](docs/usage.md) to choose an API, manage buffers and decode safely,
or [Examples](examples/README.md) for more complete programs.

## Supported Types

- Integers, `bool`, `float`, `double` and enums with supported fixed underlying types.
- `std::byte`, `std::monostate`, `std::bitset`.
- `std::optional`, `std::variant` (up to 256 alternatives).
- `std::array`, built-in arrays, `std::span` (static and dynamic extent), `std::tuple`, `std::pair`.
- `std::string_view` (encode-only).
- `std::inplace_vector` (when available in the standard library; [requirements](docs/api.md#inplace-vectors)).
- User-defined types with a valid `bite_fields()` member or external `bite::schema<T>` specialization.

Dynamic sequences use a 16-bit element count. Borrowed views and owned
containers have different decoding constraints. `std::vector` and
`std::string` are not supported. See the [API reference](docs/api.md#supported-types)
and [wire format](docs/wire-format.md) for the exact contracts.

## Documentation

- [Installation](docs/installation.md) — integrate bite in a project.
- [Usage](docs/usage.md) — schemas, buffers, API selection and safe decoding.
- [Custom codecs](docs/custom-codecs.md) — when and how to implement a custom representation.
- [API reference](docs/api.md) and [Wire format](docs/wire-format.md) — contracts and byte representations.
- [Examples](examples/README.md) — complete programs.
- [All documentation](docs/README.md) — including developer guides.

## License

This project is licensed under the [MIT License](LICENSE).
