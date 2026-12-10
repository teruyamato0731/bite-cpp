# Wire format

[Documentation](README.md)

## Contents

- [General layout](#general-layout)
- [Type representations](#type-representations)
  - [Integer and enumeration values](#integer-and-enumeration-values)
  - [Floating-point values](#floating-point-values)
- [Bitsets](#bitsets)
- [Optionals](#optionals)
- [Variants](#variants)
- [Dynamic-extent spans](#dynamic-extent-spans)
- [String views](#string-views)
- [Inplace vectors](#inplace-vectors)
- [Field order](#field-order)
- [Size calculation](#size-calculation)
- [Portable wire schemas](#portable-wire-schemas)
- [Compatibility policy](#compatibility-policy)

This document specifies the v0.2.0 wire-format compatibility baseline and
subsequent additive type representations. No version or schema identifier
is embedded in the byte stream.

## General layout

The wire format uses 8-bit bytes (`CHAR_BIT == 8`) and little-endian
multi-byte scalar representations. Values are encoded field by field,
without copying a struct's object representation. Struct padding and
alignment do not determine the encoded layout. The format contains only
field data and the explicit flags, indices and sequence counts described
below, with no implicit type/schema identifiers, message lengths, alignment
padding or framing. All fields begin on byte boundaries.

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
| `std::optional<T>` | `00` for absent; `01` followed by the payload for present | 1, or 1 plus payload wire size |
| `std::variant<T...>` | Unsigned one-byte index followed by selected alternative | 1 plus selected alternative wire size |
| `std::array<T, N>` | Elements in increasing index order | Sum of N actual element wire sizes |
| Built-in array `T[N]` | Same as `std::array<T, N>` | Sum of N actual element wire sizes |
| `std::span<T, N>` (static extent) | Same as `std::array<T, N>`; no pointer or length | Sum of N actual element wire sizes |
| `std::span<T>` (dynamic extent) | Little-endian `uint16_t` element count, then elements in index order | 2 plus sum of actual element wire sizes |
| `std::string_view` | Same as `std::span<const char>`; count followed by bytes | 2 plus char count |
| `std::inplace_vector<T, N>` (when available) | Same as a dynamic span of T; capacity not encoded | 2 plus sum of actual element wire sizes |
| `std::tuple<T...>` | Elements in tuple order | Sum of element wire sizes |
| `std::pair<T, U>` | `first`, then `second`; identical to `std::tuple<T, U>` | Sum of element wire sizes |
| User-defined type | Fields in `bite_fields()` tuple order | Sum of field wire sizes |

### Integer and enumeration values

For an integer of width W = `sizeof(T) * 8`, the wire bytes represent its
value modulo 2^W, least significant byte first. Signed integers use the
corresponding two's complement representation; all W-bit patterns are valid.
The integer type must have no padding bits. `bool` is a separate one-byte
representation, independent of `sizeof(bool)`.

A fixed-underlying enum uses exactly its underlying integer representation,
including signedness and width. Every value representable by that underlying
type is valid, whether or not it names an enumerator. Enums with an unfixed
underlying type or a `bool` underlying type are not supported. `std::byte`
uses the same enum codec and accepts all 256 byte values.

### Floating-point values

The wire representation is the IEEE 754 binary32 or binary64 bit pattern,
serialized as a little-endian `std::uint32_t` or `std::uint64_t`, respectively.
The codec uses `std::bit_cast`, not numeric conversion, and performs no
explicit normalization or rejection of floating-point bit patterns. This
requires the floating-point and corresponding integer representations to
have compatible bit layout and byte order on the target. Mixed-endian or
otherwise incompatible representations are outside the portability guarantee;
the size and `is_iec559` checks alone do not establish this property.

Host tests cover signed zero, infinities, a quiet NaN payload and the
smallest positive subnormal for both widths. The codec does not guarantee
preservation of signaling NaNs or NaN payloads across all floating-point
assignments, ABIs, compiler modes or targets. The application must choose
compatible floating-point settings if those properties matter.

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

## Optionals

An optional has exactly one presence byte: `00` denotes no value;
`01` denotes an engaged value and is immediately followed by the ordinary
wire representation of its payload. All other presence bytes are invalid
and report `invalid_bool` at the byte's input-relative offset. No payload
bytes, padding or length prefix follow `00`.

| Type and value | Encoded bytes (hex) |
| --- | --- |
| `std::optional<std::uint16_t>{}` | `00` |
| `std::optional<std::uint16_t>{0x1234}` | `01 34 12` |
| `std::optional<std::monostate>{}` | `00` |
| Engaged `std::optional<std::monostate>` | `01` |

A nested optional contributes its own presence byte only if the outer
optional is engaged. A fixed zero-byte payload still requires a presence
byte, so both states of such an optional use exactly one byte. Otherwise
the optional is variable-size. For a bounded payload its static maximum is
one plus the payload maximum; an unbounded payload or an unrepresentable
maximum makes the optional unbounded.
Arrays, tuples, pairs and user-defined fields concatenate the
actual representations, without padding absent values to their maximum.
A missing flag or payload byte reports `unexpected_end` in normal wire order.

## Variants

A variant uses exactly one unsigned index byte, from `00` to `FF`,
followed immediately by the ordinary encoding of the selected alternative.
There must be 1–256 alternatives. An index outside the schema's range
reports `invalid_variant_index` at the index byte's offset. A missing
index reports `unexpected_end`. A valueless variant has no wire
representation; encoding or measuring it reports `valueless_variant`
at the planned index position, before writing.

For `std::variant<std::monostate, std::uint16_t, std::uint16_t>`:

| Alternative | Value | Encoded bytes (hex) |
| --- | --- | --- |
| 0 | monostate | `00` |
| 1 | 0x1234 | `01 34 12` |
| 2 | 0x1234 | `02 34 12` |

Duplicate types are distinguished by their indices. **Alternative order is
part of the wire schema**; changing it can change the interpretation of
previously valid messages. If every alternative is bounded, the maximum
size is one plus the maximum of all alternative maximum sizes; otherwise
the variant is unbounded. An overflowing maximum makes a variable-size
variant unbounded or a fixed-size variant invalid. Only variants whose alternatives all have
the same fixed size have a fixed wire size. Neither unused alternative
storage nor padding to maximum size is encoded.

## Dynamic-extent spans

The two-byte little-endian unsigned count records the number of
elements, not the number of payload bytes. It is followed by the ordinary
wire representations of the elements in index order, without padding.
For example, a dynamic span of two `uint16_t` values 0x1234 and 0x5678 is:

```text
02 00 34 12 78 56
```

An empty dynamic span is `00 00`. A span of three zero-byte elements
is `03 00`. Static spans and arrays retain their count-free layout.
Nested dynamic spans each contribute their own count. The earlier
unreleased 32-bit count layout is not supported.

A source count exceeding UINT16_MAX (65,535) is rejected before writing. On
decode, the full count must match the existing destination view's size
before any of its elements are updated. This is not an allocation or
capacity request. A truncated count reports `unexpected_end`; an
unrepresentable source count or a mismatching destination count reports
`sequence_count_overflow` or `sequence_count_mismatch`, respectively,
at the count field start. See [dynamic span API restrictions](api.md#dynamic-extent-spans).

## String views

A `std::string_view` uses the same count and char element representation
as a dynamic `std::span<const char>`. Since bytes are eight bits,
the char count is also the payload byte count. For a view of the three
bytes 41 00 FF, the wire representation is:

```text
03 00 41 00 FF
```

No terminating null is appended; a null within the view is ordinary
data. No character encoding conversion or validity check is performed.
An empty view has representation `00 00`. Count and size
overflow follow the dynamic sequence rules. String views are encode-only;
a receiver may use a writable dynamic span of char with the matching
count. See [string view API restrictions](api.md#string-views).

## Inplace vectors

A supported `std::inplace_vector<T, N>` uses the dynamic-span wire
representation: a two-byte little-endian element count followed by
elements. Capacity N is not encoded. A two-element vector of uint16_t
values 0x1234 and 0x5678 has the same representation as a dynamic span:

```text
02 00 34 12 78 56
```

Empty vectors, including capacity zero, encode `00 00`. A count greater
than 65,535 is rejected on encode even if the source capacity is larger.
On decode, a complete count exceeding destination capacity reports
`sequence_capacity_exceeded` at the count field start, without changing
that container. A valid count sets the destination size before payload
decoding. Different capacities and dynamic spans are wire-compatible
when their respective destination checks succeed. See
[inplace-vector API requirements](api.md#inplace-vectors).

## Field order

Arrays, fixed-extent spans, tuples, pairs and user-defined types are encoded
recursively by
concatenating the representations of their elements or fields. The order
returned by `bite_fields()` is the wire order, not necessarily the
declaration order of the members. Both mutable and const schemas must
describe the same fields in the same order; see the
[field schema contract](api.md#user-defined-structs).

Multidimensional arrays are processed recursively in increasing index
order at each dimension (row-major order for a rectangular array). Array
bounds and static span extents are not encoded. A span of extent zero
contributes no bytes, just like an empty array. A character array includes all its elements, not
just those preceding a null character.

An empty `std::array` of a supported element type, an empty tuple,
`std::monostate`, `std::bitset<0>` or an empty `bite_fields()` schema
consumes zero bytes. Compositions of zero-size fields also have zero wire
size. They add no tag or metadata, and do not affect the offsets of
subsequent fields. A zero-size top-level value requires an empty input
span on decode; nonempty input reports trailing bytes. A selected
`std::monostate` variant alternative still has its one-byte index.

For the `MotorCommand` in the [Quick Start](../README.md#quick-start),
the fields are `float velocity`, `float torque` and `std::uint8_t mode`.
The example values (1.0, 0.5, 2) are encoded as:

```text
00 00 80 3F  00 00 00 3F  02
```

The spaces between fields are for illustration only.

## Size calculation

Fixed-size and bounded schemas have a representable static maximum
wire size computed at compile time. Fixed-size schemas are also bounded-size
schemas. For dynamic sequences the maximum is derived from the wire format:
`sizeof(uint16_t) + UINT16_MAX * max_element_size`, where UINT16_MAX is
65,535. For inplace vectors, replace UINT16_MAX by `min(N, UINT16_MAX)`.
A dynamic span or inplace vector of fixed zero-byte elements, or an
inplace vector of capacity zero, has fixed wire size two, with mandatory
count validation.

| Schema | Maximum wire size (bytes) |
| --- | ---: |
| `std::span<uint8_t>` | 65,537 |
| `std::span<uint16_t>` | 131,072 |
| `std::span<uint32_t>` | 262,142 |
| `std::span<std::optional<uint16_t>>` | 196,607 |
| `std::string_view` | 65,537 |
| `std::span<std::monostate>` | 2 (fixed) |
| `std::inplace_vector<uint16_t, 3>` | 8 |
| `std::inplace_vector<uint8_t, 65536>` | 65,537 |
| `std::inplace_vector<uint16_t, 0>` | 2 (fixed) |

The protocol count limit is independent of the storage available to the
caller. The static maximum for an inplace vector also incorporates its
capacity N; neither maximum is a memory-allocation guarantee. Unbounded denotes a valid variable-size
schema whose maximum cannot be represented by `std::size_t`, not an
infinite mathematical maximum. For example, a dynamic span of dynamic
byte spans has a maximum of 4,294,967,297 bytes, so it is unbounded on
32-bit targets but bounded on 64-bit targets.

```cpp
static_assert(bite::fixed_encoded_size_v<std::uint32_t> == 4);
static_assert(bite::fixed_encoded_size_v<MotorCommand> == 9);
static_assert(bite::is_fixed_size_v<MotorCommand>);
static_assert(bite::is_bounded_size_v<MotorCommand>);
static_assert(bite::max_encoded_size_v<MotorCommand> == 9);
```

Sizes are computed recursively according to the table above, never from
`sizeof(struct)`. They include explicit optional presence and variant
index bytes and explicit dynamic sequence count fields, but no implicit padding or metadata.
Recursive size sums and products are checked at compile time. An
unrepresentable fixed wire size makes the schema invalid; an
unrepresentable variable-size maximum makes it unbounded. Invalid child
schemas remain invalid even in a zero-element container. Zero-element
arrays and extent-zero spans of valid unbounded elements are fixed-size
zero. Bitset size uses division and a remainder test rather than rounding
up N by addition.
For valid fixed-size values, `encoded_size(value)` equals
`max_encoded_size_v<T>` and `fixed_encoded_size_v<T>`. Fixed-size subtrees
without state validation need no runtime inspection. Variants must be
checked for a valueless state and dynamic sequences for count validity even
when fixed-size. Variable-size schemas
use actual payload and element sizes; the static maximum uses checked sums,
products and alternative maxima, including explicit flags and indices.
A composite sum determines variability and child validity before summing
maxima. An invalid immediate child dominates; an unbounded child or an
overflowing sum of a variable-size composite yields unbounded, regardless
of sibling order. A fixed-size composite with an overflowing sum is invalid.
An already invalid nested child is never revived. No minimum-wire-size
analysis is performed, so an unbounded schema need not admit a representable
actual value. Its actual size is checked at runtime. For fixed-width,
validation-free dynamic sequence elements, multiplication computes the
payload size in constant time after count validation. Bounded roots use
their static maximum to guarantee safe arithmetic; unbounded roots check
each contribution. A size overflow is reported before any encoding.
See the [API reference](api.md#encoded-size) for constraints and preflight
behavior.
Both `decode` and `decode_into` use the same byte representations, field
order, exact input consumption and error offsets. The latter can decode
into a writable built-in array or static span without changing its wire
representation. Dynamic spans use the count-prefixed representation.
Span decoding writes through existing bindings; see
[API restrictions](api.md#fixed-extent-spans) for non-owning schemas.
See the [codec API](api.md#codec-api) for input and output span requirements.

## Portable wire schemas

`bite` encodes integral types using their actual width and signedness on
the target platform. Types such as `int`, `long`, `std::size_t`, `char` and
`wchar_t` may differ in width, signedness or character representation across
architectures and ABIs. Character arrays are sequences of integer elements,
not a text encoding or a length-prefixed string format. Dynamic char spans
and string views add the explicit count prefix described above; the
application remains responsible for interpreting the bytes as text.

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

Prefer a shared serialization type on the sender and receiver, using
portable field types. A compatible wire schema must agree on field order,
widths, signedness, representations, array bounds, bitset sizes, presence
flags, variant alternative order and any sequence count fields.

Different C++ types can deliberately describe the same wire schema, for
example a pair and an equivalent tuple, an array and a static span of the
same extent, or a dynamic span and an inplace vector of matching elements
and sufficient capacity. The C++ object sizes, alignment, padding, member
declaration order and underlying bitset storage need not match. Access
and lifetime constraints still apply on each side. A fixed array and a
dynamic span of the same elements are not interchangeable: the dynamic
span has a count prefix.
For example, a fixed-width integer may have different C++ typedefs on
32-bit ARM and 64-bit Linux without changing its wire bytes.

Check `encodable<T>`, `decodable<T>` or `decodable_into<T>` as appropriate,
and the expected `max_encoded_size_v<T>` (or `fixed_encoded_size_v<T>`
for fixed-size schemas) on every target. Equal total size alone does not
establish schema compatibility: for example, a single uint16_t and two
uint8_t fields both use two bytes but describe different values. Equal
maximum sizes are likewise insufficient. The library neither stores type
information nor checks schema equivalence between types.
Standard-library constructor exception specifications can affect API availability
without affecting the byte representation. See the [API contract](api.md).
CI verifies native Linux execution and Cortex-M compilation, not big-endian
execution or behavior on STM32 hardware.

## Compatibility policy

- v0.2.0 is the baseline for the wire representation of existing supported
  types and valid schemas.
- Patch releases are intended to preserve existing valid wire representations.
- Adding support for new types must not change the representation of existing
  supported types and schemas.
- Incompatible wire-format changes require at least a minor-version update
  and must be explicitly documented in the release notes.

The changes after v0.4.0 are additive wire representations for spans,
string views and conditional inplace vectors. Existing valid v0.4.0
representations and the pre-existing codec contracts are preserved.
The size traits now distinguish valid variable-size schemas with an
unrepresentable maximum from invalid schemas; this can make previously
rejected types available without changing any old wire bytes. New error
codes are appended to the enum. The unreleased 32-bit sequence-count
experiment is not a compatibility baseline. See the
[release regression verification](development.md#tests-and-ci) for the
scope of the compatibility checks.

Library versioning is distinct from application protocol versioning. The
sender and receiver must agree on the schema; bite does not negotiate or
verify schema identity, versions, message IDs, lengths or framing. Applications
are responsible for protocol evolution, framing, semantic validation and
any required integrity checks. No such metadata is implicitly inserted into
the wire format. A successful decode establishes structural validity for the
chosen schema, not that the sender used that schema.
