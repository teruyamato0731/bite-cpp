# Examples

[Project README](../README.md) | [Documentation](../docs/README.md)

Each example is a self-contained program using only bite and the standard
library. All require C++23, except the optional inplace-vector example
which requires the corresponding C++26 standard-library feature. The programs return zero on success and nonzero on failure.

| Example | Demonstrates |
| --- | --- |
| [basic.cpp](basic.cpp) | Register struct fields and encode/decode a fixed-size motor command. |
| [composite.cpp](composite.cpp) | Nested telemetry with an enum, array and packed alarm bits. |
| [decode_into.cpp](decode_into.cpp) | Update an existing controller while preserving fields outside the wire schema. |
| [optional.cpp](optional.cpp) | Reuse a maximum-sized buffer, measure the actual size and decode only the written prefix. |
| [variant.cpp](variant.cpp) | Encode, decode and dispatch different command types with a shared schema. |
| [span.cpp](span.cpp) | Encode static and dynamic slices; inspect a received count and safely select a destination view without rebinding it in the codec. |
| [string_view.cpp](string_view.cpp) | Encode borrowed text bytes with a 16-bit count and decode into existing character storage. |
| [inplace_vector.cpp](inplace_vector.cpp) | Optional C++26 example: encode, decode and resize within existing fixed capacity. |
| [constexpr.cpp](constexpr.cpp) | Generate and decode a constant request packet at compile time. |

Prefer shared sender/receiver serialization types. The string-view and
inplace-vector examples deliberately use compatible alternative destination
types; see [schema compatibility](../docs/wire-format.md#portable-wire-schemas)
for the required agreement and limitations.

## Build and run

From the repository root, with a supported C++23 compiler (see the
[requirements](../docs/installation.md#requirements)):

```sh
cmake -S . -B build/examples -DCMAKE_CXX_COMPILER=g++-15 \
  -DCMAKE_CXX_STANDARD=23 -DCMAKE_CXX_STANDARD_REQUIRED=ON \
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

For the conditional C++26 example, use `mise -E cpp26 run test` or configure
with `-DCMAKE_CXX_COMPILER=g++-16 -DCMAKE_CXX_STANDARD=26` in a separate
build directory and a CMake version supporting C++26 mode. CMake registers the example only when the standard library
advertises inplace_vector support. With GCC or Clang this example is built
with exceptions and RTTI disabled.

The executable paths above assume a single-config CMake generator. The
examples need no GoogleTest or Google Benchmark. With both
`BITE_BUILD_EXAMPLES=ON` and `BITE_BUILD_TESTS=ON`, CTest also runs every
example; the normal `mise run test` task builds and executes them.

See the [API reference](../docs/api.md) for error handling and type constraints,
the [wire format](../docs/wire-format.md) for portable schema design, and the
[development guide](../docs/development.md) for the test environment.
