# Examples

[Project README](../README.md) | [Documentation](../docs/README.md)

Each example is a self-contained program using only bite and the standard
library. All require C++23, except the optional inplace-vector example
which requires the corresponding C++26 standard-library feature. The programs return zero on success and nonzero on failure.

## Choose an example

| Use case | API or guidance | Complete examples |
| --- | --- | --- |
| Fixed-size packets | [`fixed_encoded_size_v<T>`, `encode`, `decode<T>`](../docs/api.md#codec-api) | [basic.cpp](basic.cpp), [composite.cpp](composite.cpp) — struct fields, nested telemetry and bitsets |
| Variable-size packets | [`max_encoded_size_v<T>`, `encoded_size`, encoded prefix](../docs/api.md#encoded-size) | [optional.cpp](optional.cpp), [variant.cpp](variant.cpp) — optional payloads and command alternatives |
| Existing storage or borrowed data | [Fixed spans](../docs/api.md#fixed-extent-spans), [dynamic spans](../docs/api.md#dynamic-extent-spans), [string views](../docs/api.md#string-views) | [span.cpp](span.cpp), [string_view.cpp](string_view.cpp) — inspect count, select existing storage and decode without rebinding |
| Large or already constructed objects | [`decode_into`](../docs/api.md#decoding-into-an-existing-object) | [decode_into.cpp](decode_into.cpp) — a small controller illustrates direct updates and preservation of receiver-local fields |
| Variable element count with fixed capacity (C++26) | [Inplace vectors](../docs/api.md#inplace-vectors) | [inplace_vector.cpp](inplace_vector.cpp) — size adjustment and capacity checks |
| Compile-time packets | [Constant evaluation](../docs/api.md#type-constraints-and-guarantees) | [constexpr.cpp](constexpr.cpp) — generate and decode a constant request |

These programs demonstrate codec use, not complete communication or control
applications. See [safe decoding](../docs/api.md#validating-decoded-values)
before applying received data.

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
