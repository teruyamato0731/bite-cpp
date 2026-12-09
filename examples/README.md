# Examples

[Project README](../README.md) | [Documentation](../docs/README.md)

Each example is a self-contained C++23 program using only bite and the standard
library. The programs return zero on success and nonzero on failure.

| Example | Demonstrates |
| --- | --- |
| [basic.cpp](basic.cpp) | Register struct fields and encode/decode a fixed-size motor command. |
| [composite.cpp](composite.cpp) | Nested telemetry with an enum, array and packed alarm bits. |
| [decode_into.cpp](decode_into.cpp) | Update an existing controller while preserving fields outside the wire schema. |
| [optional.cpp](optional.cpp) | Reuse a maximum-sized buffer, measure the actual size and decode only the written prefix. |
| [variant.cpp](variant.cpp) | Encode, decode and dispatch different command types with a shared schema. |
| [span.cpp](span.cpp) | Encode and decode static and runtime-sized slices of existing sample storage without rebinding views. |
| [string_view.cpp](string_view.cpp) | Encode borrowed text bytes with a 16-bit count and decode into existing character storage. |
| [constexpr.cpp](constexpr.cpp) | Generate and decode a constant request packet at compile time. |

## Build and run

From the repository root, with a supported C++23 compiler (see the
[requirements](../docs/installation.md#requirements)):

```sh
cmake -S . -B build/examples -DCMAKE_CXX_COMPILER=g++-15 \
  -DBITE_BUILD_EXAMPLES=ON -DBITE_BUILD_TESTS=OFF
cmake --build build/examples --parallel

for example in basic composite decode_into optional variant constexpr span string_view; do
  "build/examples/examples/bite_${example}_example" || exit 1
done
```

For Clang, use a separate build directory and `clang++-22`. To build one
example, specify its target, for example:

```sh
cmake --build build/examples --target bite_optional_example
build/examples/examples/bite_optional_example
```

The executable paths above assume a single-config CMake generator. The
examples need no GoogleTest or Google Benchmark. With both
`BITE_BUILD_EXAMPLES=ON` and `BITE_BUILD_TESTS=ON`, CTest also runs every
example; the normal `mise run test` task builds and executes them.

See the [API reference](../docs/api.md) for error handling and type constraints,
the [wire format](../docs/wire-format.md) for portable schema design, and the
[development guide](../docs/development.md) for the test environment.
