# API reference

[README](../README.md) | [Wire format](wire-format.md) | [Development](development.md)

## Codec API

Include `<bite/bite.hpp>` for all public headers, or use
[`<bite/codec.hpp>`](../include/bite/codec.hpp) for the codec.

```cpp
namespace bite {

template <encodable T>
inline constexpr std::size_t fixed_encoded_size_v = /* implementation */;

template <encodable T>
[[nodiscard]] constexpr std::expected<std::size_t, error> encode(
    const T& value, std::span<std::byte> output) noexcept;

template <decodable T>
[[nodiscard]] constexpr std::expected<T, error> decode(
    std::span<const std::byte> input) noexcept;

}  // namespace bite
```

- `fixed_encoded_size_v<T>` gives the number of encoded bytes at compile time.
  See [size calculation](wire-format.md#size-calculation).
- `encode(value, output)` returns the number of bytes written on success.
  For a valid fixed-size schema, capacity is checked before any byte is
  written. A larger output buffer is allowed; unused bytes are left unchanged.
- `decode<T>(input)` constructs and returns a value of T on success. The input
  must contain exactly one encoded T; a short input or trailing bytes are
  errors.
- On reported failure, both functions return an `std::expected` containing
  a `bite::error` instead of a value. Check the result before accessing it.
- The spans are non-owning; the caller supplies valid buffer storage for
  the duration of the operation.

## Supported types

| Type | Requirements |
| --- | --- |
| Signed and unsigned integer types | No padding bits; wire width is the actual type width |
| `bool` | Only 0 and 1 are valid wire values |
| `float`, `double` | IEEE 754 binary32 and binary64, respectively |
| Enum | Fixed, supported non-bool integer underlying type |
| `std::byte` | All 256 byte values; uses the enum codec |
| `std::monostate` | Zero-byte value |
| `std::bitset<N>` | Fixed bit count; unused high bits of the last byte must be zero |
| `std::array<T, N>` | Recursively supported element type |
| Built-in array `T[N]` | Known bound, recursively supported element type; no top-level decode |
| `std::tuple<T...>` | Recursively supported, non-reference elements |
| `std::pair<T, U>` | Same element rules as tuple |
| User-defined type | Valid `bite_fields()` schema |

Enums with no fixed underlying type are rejected for both encoding and
decoding; scoped enums without an explicit underlying type have fixed `int`.
All values of a supported fixed underlying type are permitted, including
values without a named enumerator. Application-level validation is the
caller's responsibility.

Empty arrays of supported element types, empty tuples, `std::monostate`
and `std::bitset<0>` consume no bytes. The same rules apply recursively to
nested types. See [type constraints](#type-constraints-and-guarantees)
for distinctions between encoding and decoding, and the
[wire format](wire-format.md) for byte representations.

## Bitsets

`std::bitset<N>` is encoded in `N / 8 + (N % 8 != 0)` bytes.
Bit index zero maps to the least significant bit of the first byte.
Unused high bits of the final byte are written as zero and rejected
on decode if nonzero. No bit count, length or other metadata is stored.
Bitsets larger than 64 bits are supported. See
[bitset representation](wire-format.md#bitsets) for the exact mapping.

## Built-in arrays

A built-in array of known bound is encoded element by element, with the
same wire representation as an equivalent `std::array`. Multidimensional
arrays are supported recursively. The bound is part of the type; pointers
and arrays of unknown bound are not supported. Character arrays encode
every element, including any terminating null character.

```cpp
std::uint16_t values[2]{0x1234, 0x5678};
std::array<std::byte, bite::fixed_encoded_size_v<decltype(values)>> output{};
const auto encoded = bite::encode(values, output);
const auto decoded = bite::decode<std::array<std::uint16_t, 2>>(output);
```

A built-in array cannot be the value type of `std::expected`, so
`decodable<T[N]>` is false even when `encodable<T[N]>` is true.
Use a wire-equivalent `std::array` as the result, or place the built-in
array inside a user-defined type and expose it through `bite_fields()`:

```cpp
struct Samples {
  std::uint16_t values[2]{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.values);
  }
};

static_assert(bite::decodable<Samples>);
```

No special array-returning decode overload is provided. Nested arrays
are decoded into existing elements, subject to the enclosing result's
construction and destruction constraints.

## User-defined structs

C++23 has no standard reflection, so serializable fields are explicitly listed by a public `bite_fields()` member function using an explicit object parameter:

```cpp
struct Position {
  float x;
  float y;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.x, self.y);
  }
};
```

The `this auto& self` form deduces the cv-qualification of the object. Calling `bite_fields()` on a const object during encode therefore returns a tuple of const field references, while calling it on a mutable destination during decode returns mutable field references. One definition handles both cases.

The tuple order returned by `bite_fields()` is the wire order. Nested user-defined structs, arrays, tuples and pairs are handled recursively.

A valid `bite_fields()` schema must:

- be callable on both mutable and const lvalues, with both calls declared
  `noexcept`;
- return an unqualified `std::tuple` by value, including an empty tuple if
  appropriate;
- contain only non-const, non-volatile lvalue references in the mutable
  overload, and const, non-volatile lvalue references in the const overload;
- have the same number and corresponding cvref-stripped element types in
  both overloads, with recursively supported fields and no schema cycles.

The references must designate valid, live fields of the object (or its
subobjects), in the same order in both overloads. The schema must describe
the same fields consistently, and enumeration of fields must not have side
effects or invalidate references. These are user contracts: type checking
cannot prove them.

## Type constraints and guarantees

Use the public concepts to test availability without instantiating the codec:

```cpp
static_assert(bite::encodable<Position>);
static_assert(bite::decodable<Position>);
static_assert(bite::encodable<const Position&>);
static_assert(!bite::decodable<const Position>);
static_assert(!bite::encodable<int*>);
```

- `encodable<T>` checks read access and a valid schema. It accepts const and
  reference qualifiers on the top-level type (but never volatile), and
  does not require default construction, moving, copying or destruction of
  a value of T. Both `encode` and `fixed_encoded_size_v` use this concept.
- `decodable<T>` requires a non-cv-qualified, non-reference result type
  with recursively writable fields. It also requires non-throwing
  `T{}`, construction of T from T&& (which may use a non-throwing copy),
  and destruction. These requirements apply to the complete returned
  object, not independently to each nested field: decoding writes into
  existing subobjects.
- Ordinary `std::tuple<T...>` and `std::pair<T, U>` values must not contain
  reference elements; reference tuples are reserved for `bite_fields()`,
  which must still return a `std::tuple`. Const value elements
  can be encoded but not decoded. Volatile values are rejected recursively.
- Unsupported types and invalid schemas are rejected by constraints, as
  are incomplete object types, recursive schemas and schemas whose encoded
  size cannot be represented by `std::size_t`. Query concepts for
  complete types; malformed C++ class definitions, invalid standard-library
  specializations and ill-formed deduced-return function bodies may still
  produce compiler errors outside the constraints' control.

The result-construction constraint depends on the standard library's
exception specifications. In particular, libstdc++ 14 does not declare
`std::pair`'s default constructor `noexcept`, so a top-level pair may be
encode-only on that toolchain. A pair can still be decoded as a field of
an enclosing result that meets the non-throwing construction requirements.
Use `decodable<T>` to check availability.

`encode` and `decode` remain `noexcept`. Decode creates a destination with
`T{}`, assigns its listed fields, and directly constructs the returned
`std::expected<T, bite::error>` value from the destination rvalue. The
library does not allocate or throw in its own codec operations. It cannot
guarantee that user-provided functions, constructors, or destructors do
not allocate, have side effects, or violate their own `noexcept` contracts.
A violation of such a contract can terminate the program.

The concepts are defined in [`<bite/type_traits.hpp>`](../include/bite/type_traits.hpp).
The library does not require aggregate, standard-layout, trivially copyable
or copy-assignable types. A nested field need not be independently
default-constructible or movable if the enclosing result satisfies the
requirements.

The codec and cursor operations are `constexpr` when the arguments and
user-provided operations permit constant evaluation. No blanket guarantee
of constant evaluation is made for arbitrary user-defined types.

## Errors

[`<bite/error.hpp>`](../include/bite/error.hpp) defines:

```cpp
enum class error_code {
  buffer_too_small,
  unexpected_end,
  trailing_bytes,
  invalid_bool,
  invalid_bitset_padding,
};

struct error {
  error_code code;
  std::size_t offset;

  friend constexpr bool operator==(const error&, const error&) = default;
};
```

Offsets are zero-based byte positions relative to the supplied span, not
the enclosing allocation. Nested codec operations share the same cursor,
so their errors use the same coordinate system.

| Error code | Meaning | Offset |
| --- | --- | --- |
| `buffer_too_small` | Insufficient output capacity | Output span size |
| `unexpected_end` | Insufficient input bytes | Input span size |
| `trailing_bytes` | Bytes remain after decoding the value | First unconsumed byte |
| `invalid_bool` | Boolean byte is neither 0 nor 1 | Position of the invalid byte |
| `invalid_bitset_padding` | Unused high bits of the last bitset byte are nonzero | Position of the invalid byte |

## Buffer cursors

The public [`bite::reader`](../include/bite/reader.hpp) and
[`bite::writer`](../include/bite/writer.hpp) operate on non-owning byte
spans. Both start at offset zero.

| Operation | Result |
| --- | --- |
| `reader(std::span<const std::byte>)` | Input cursor |
| `reader::read(std::size_t count)` | `std::expected<std::span<const std::byte>, error>` |
| `writer(std::span<std::byte>)` | Output cursor |
| `writer::write(std::span<const std::byte> bytes)` | `std::expected<void, error>` |
| `offset() const` | Bytes consumed or written, as `std::size_t` |
| `remaining() const` | Bytes remaining, as `std::size_t` |

Successful operations advance by the requested size, including zero-length
operations which leave the offset unchanged. A failed read or write leaves
the cursor unchanged; a failed write also leaves the output unchanged.
The span returned by `read` refers to the original input storage.

All cursor constructors and methods listed here are `constexpr` and
`noexcept`.

## Current limitations

v0.1 intentionally does not include variable-length or protocol-layer features. In particular, it does not support `std::optional`, `std::variant`, `std::vector`, strings/string views, variable-length sequences, named-enumerator validation, general bit packing across fields, CRC, framing, message IDs, protocol versioning, COBS/SLIP, transport abstractions, ROS/STM32 HAL integration, custom endianness, non-intrusive type registration, or zero-copy decode views.

The core codec is recursive so these can be added later without changing the field-by-field wire-format model.

See [wire format](wire-format.md) for representation and portability details.
