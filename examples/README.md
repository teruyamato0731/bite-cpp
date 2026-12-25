# Examples

[Project README](../README.md) | [Documentation](../docs/README.md)

Each example is a self-contained program using only bite and the standard
library. All require C++23, except the two optional inplace-vector examples,
which require the corresponding C++26 standard-library feature. The programs
return zero on success and nonzero on failure.

## Choose an example

| Use case | Programs |
| --- | --- |
| Fixed-size packets, registered and nested fields | [basic.cpp](basic.cpp), [composite.cpp](composite.cpp) |
| Optional payloads, variant commands | [optional.cpp](optional.cpp), [variant.cpp](variant.cpp) |
| Existing destination and local metadata | [decode_into.cpp](decode_into.cpp) |
| Ordinary variable-count sequences (`uint16_t` count), borrowed slices and text | [span.cpp](span.cpp), [string_view.cpp](string_view.cpp) |
| Owned fixed-capacity sequences with an ordinary `uint16_t` count (C++26) | [inplace_vector.cpp](inplace_vector.cpp) |
| Constant request packets | [constexpr.cpp](constexpr.cpp) |
| External field registration without modifying a type | [schema.cpp](schema.cpp) |
| Custom representation via public accessors | [custom_codec.cpp](custom_codec.cpp) |
| Checked narrowing and application value validation | [custom_validation.cpp](custom_validation.cpp) |
| Variable-length sensor packet with shared presence flags | [custom_variable.cpp](custom_variable.cpp) |
| Custom count or one count shared by several sequences | [custom_count.cpp](custom_count.cpp) |
| Owned fixed-capacity sequences with a custom `uint8_t` count (C++26) | [custom_inplace_vector.cpp](custom_inplace_vector.cpp) |
| MCU-to-host UART payload and cross-language byte check | [uart_payload.cpp](uart_payload.cpp), [walkthrough](uart_payload.md) |

Prefer member or external field registration when a field list suffices.
See [Usage](../docs/usage.md) for API selection and safe decoding, and the
[Schemas](../docs/schemas.md) for registration and custom codecs.
The examples use shared types or deliberately compatible schemas, not
automatic schema conversion.

## Build and run

From the repository root, with a supported C++23 compiler (see the
[requirements](../docs/installation.md#requirements)):

```sh
cmake -S . -B build/examples -DCMAKE_CXX_COMPILER=g++-15 \
  -DCMAKE_CXX_STANDARD=23 -DCMAKE_CXX_STANDARD_REQUIRED=ON \
  -DBITE_BUILD_EXAMPLES=ON -DBITE_BUILD_TESTS=OFF
cmake --build build/examples --parallel

for example in basic composite optional variant decode_into span string_view constexpr schema \
  custom_codec custom_validation custom_variable custom_count uart_payload; do
  "build/examples/examples/bite_${example}_example" || exit 1
done
```

For Clang, use a separate build directory and `clang++-22`. To build one
example, specify its target, for example:

```sh
cmake --build build/examples --target bite_optional_example
build/examples/examples/bite_optional_example
```

For the two conditional C++26 examples, use `mise -E cpp26 run test` or
configure with GCC16 and a CMake version supporting C++26 mode:

```sh
cmake -S . -B build/examples-cpp26 -DCMAKE_CXX_COMPILER=g++-16 \
  -DCMAKE_CXX_STANDARD=26 -DCMAKE_CXX_STANDARD_REQUIRED=ON \
  -DBITE_BUILD_EXAMPLES=ON -DBITE_BUILD_TESTS=OFF
cmake --build build/examples-cpp26 --parallel

build/examples-cpp26/examples/bite_inplace_vector_example
build/examples-cpp26/examples/bite_custom_inplace_vector_example
```

CMake registers both examples only when the standard library advertises
inplace_vector support. With GCC or Clang both are built with exceptions
and RTTI disabled.

The executable paths above assume a single-config CMake generator. The
examples need no GoogleTest or Google Benchmark. With both
`BITE_BUILD_EXAMPLES=ON` and `BITE_BUILD_TESTS=ON`, CTest also runs every
example; the normal `mise run test` task builds and executes them.

See the [API reference](../docs/api.md) for error handling and type constraints,
the [wire format](../docs/wire-format.md) for portable schema design, and the
[development guide](../docs/development.md) for the test environment.
