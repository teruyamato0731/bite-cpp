# Wire format

[README](../README.md) | [API reference](api.md) | [Development](development.md)

This document describes the current v0.1 implementation. It is not a
versioned protocol specification or a promise of compatibility with
future releases.

## General layout

The wire format is always little endian. Values are encoded field by
field, without copying a struct's object representation. Struct padding,
alignment and host byte order do not determine the encoded layout.
The format contains only field data, with no implicit type tags, lengths,
padding or framing.

## Type representations

| Type | Wire representation | Size in bytes |
| --- | --- | --- |
| Unsigned integer | Least significant byte first | `sizeof(T)` |
| Signed integer | Two's complement, least significant byte first | `sizeof(T)` |
| `bool` | `00` for false, `01` for true; other bytes are rejected | 1 |
| `float` | IEEE 754 binary32 bit pattern, little endian | 4 |
| `double` | IEEE 754 binary64 bit pattern, little endian | 8 |
| Enum | Representation of its fixed, supported non-bool integer underlying type | Underlying type size |
| `std::byte` | Unchanged byte value | 1 |
| `std::monostate` | No bytes | 0 |
| `std::bitset<N>` | Packed bits, least significant bit first; unused high bits zero | `N / 8 + (N % 8 != 0)` |
| `std::array<T, N>` | Elements in increasing index order | N times element wire size |
| Built-in array `T[N]` | Same as `std::array<T, N>` | N times element wire size |
| `std::tuple<T...>` | Elements in tuple order | Sum of element wire sizes |
| `std::pair<T, U>` | `first`, then `second`; identical to `std::tuple<T, U>` | Sum of element wire sizes |
| User-defined type | Fields in `bite_fields()` tuple order | Sum of field wire sizes |

Floating-point encoding uses bit representations rather than numeric
conversion. The host tests cover signed zero, infinities, a quiet NaN
payload and the smallest positive subnormal for both floating-point widths.
The codec does not normalize these values.

For example (hexadecimal bytes):

| Value | Encoded bytes |
| --- | --- |
| `std::uint16_t{0x1234}` | `34 12` |
| `std::int16_t{-2}` | `FE FF` |
| `true` | `01` |
| `1.0F` | `00 00 80 3F` |
| `1.0` | `00 00 00 00 00 00 F0 3F` |

## Bitsets

For `std::bitset<N>`, bit index `i` maps to byte `i / 8`, bit
`i % 8` (bit zero is the least significant bit). The wire size is
`N / 8 + (N % 8 != 0)` bytes, independent of the object's memory
representation. No bit count is encoded. There is no 64-bit size limit.

When N is not a multiple of eight, all unused high bits of the last
byte are zero on encode. Decode rejects nonzero unused bits with
`invalid_bitset_padding` at that byte's offset relative to the full
input span. A missing byte reports `unexpected_end` as usual.

For a `std::bitset<10>` with bits 0, 2 and 9 set, the canonical wire
representation is `05 02`. Inputs `05 06` and `05 FF` are invalid
because they set unused bits in the final byte. For `std::bitset<0>`
the wire representation is empty.

Bit packing is local to each bitset. Separate fields begin on byte
boundaries; unused bits are never shared with the next field.

## Field order

Arrays, tuples, pairs and user-defined types are encoded recursively by
concatenating the representations of their elements or fields. The order
returned by `bite_fields()` is the wire order, not necessarily the
declaration order of the members. Both mutable and const schemas must
describe the same fields in the same order; see the
[field schema contract](api.md#user-defined-structs).

Multidimensional arrays are processed recursively in increasing index
order at each dimension (row-major order for a rectangular array). Array
bounds are not encoded. A character array includes all its elements, not
just those preceding a null character.

An empty `std::array` of a supported element type, an empty tuple,
`std::monostate` or `std::bitset<0>` consumes zero bytes, including when
nested within another schema. A zero-size top-level value requires an empty input span on decode;
nonempty input reports trailing bytes. `std::monostate` adds no tag or
metadata and does not imply support for `std::variant`.

For the `MotorCommand` in the [Quick Start](../README.md#quick-start),
the fields are `float velocity`, `float torque` and `std::uint8_t mode`.
The example values (1.0, 0.5, 2) are encoded as:

```text
00 00 80 3F  00 00 00 3F  02
```

The spaces between fields are for illustration only.

## Size calculation

Every supported v0.1 schema has a fixed encoded size computed at compile
time with `bite::fixed_encoded_size_v<T>`.

```cpp
static_assert(bite::fixed_encoded_size_v<std::uint32_t> == 4);
static_assert(bite::fixed_encoded_size_v<MotorCommand> == 9);
```

The size is computed recursively according to the table above, never from
`sizeof(struct)`. It does not include implicit padding or metadata.
All additions and multiplications are checked at compile time; schemas
whose size cannot be represented by `std::size_t` are rejected by the public
concepts. Zero-size schemas remain valid, but an empty array still requires
a supported element schema with a representable size.
See the [codec API](api.md#codec-api) for input and output span requirements.

## Portable wire schemas

`bite` encodes integral types using their actual width on the target platform. Types such as `int`, `long`, and `unsigned long` may therefore produce different wire formats on different architectures or ABIs.

For protocols shared between embedded targets and desktop/Linux systems, prefer explicitly sized integer types:

```cpp
std::uint8_t
std::uint16_t
std::uint32_t
std::uint64_t
std::int8_t
std::int16_t
std::int32_t
std::int64_t
```

Similarly, enums are encoded using their fixed underlying integer type,
which determines their wire width. Enums without a fixed underlying type
are rejected. Scoped enums without an explicit underlying type have fixed
`int`. For portable protocols, explicitly specify the enum's underlying type:

```cpp
enum class Mode : std::uint8_t {
  stop,
  velocity,
  torque,
};
```

Platform-dependent integer types remain supported, but the resulting wire format is portable only between targets where those types have the same width and representation.

## Current scope

The sender and receiver must agree on the schema, field order, widths
and representations; no schema or protocol version is carried in the
encoded bytes. Every value representable by a supported fixed enum
underlying type is valid on the wire, whether or not it has a named
enumerator. Application-level enum validation is not performed.

A stricter wire-format specification and review are separate work; this
guide records the existing behavior only.
