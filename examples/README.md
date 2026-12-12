# Examples

[Project README](../README.md) | [Documentation](../docs/README.md)

Each example is a self-contained program using only bite and the standard
library. All require C++23, except the optional inplace-vector example
which requires the corresponding C++26 standard-library feature. The programs return zero on success and nonzero on failure.

## Choose an example

| Use case | Programs |
| --- | --- |
| External field registration without modifying a type | [schema.cpp](schema.cpp) |
| Custom representation via public accessors | [custom_codec.cpp](custom_codec.cpp) |
| Checked narrowing and application value validation | [custom_validation.cpp](custom_validation.cpp) |
| Protocol-specific variable-length representation | [custom_variable.cpp](custom_variable.cpp) |
| Fixed-size packets, registered and nested fields | [basic.cpp](basic.cpp), [composite.cpp](composite.cpp) |
| Optional payloads, variant commands | [optional.cpp](optional.cpp), [variant.cpp](variant.cpp) |
| Existing destination and local metadata | [decode_into.cpp](decode_into.cpp) |
| Borrowed slices and text | [span.cpp](span.cpp), [string_view.cpp](string_view.cpp) |
| Owned fixed-capacity sequences (C++26) | [inplace_vector.cpp](inplace_vector.cpp) |
| Constant request packets | [constexpr.cpp](constexpr.cpp) |

Prefer member or external field registration when a field list suffices.
See [Usage](../docs/usage.md) for API selection and safe decoding, and the
[custom codec guide](../docs/custom-codecs.md) for the three custom examples.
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

for example in basic composite schema decode_into optional variant constexpr span string_view \
  custom_codec custom_validation custom_variable; do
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
