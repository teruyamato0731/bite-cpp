# Wire format

[Documentation](README.md) | [API reference](api.md) | [Usage](usage.md)

## Contents

- [General layout](#general-layout)
- [Scalars](#scalars)
- [Bitsets](#bitsets)
- [Field order](#field-order)
- [Custom codecs](#custom-codecs)
- [Optionals](#optionals)
- [Variants](#variants)
- [Count-prefixed sequences](#count-prefixed-sequences)
- [Size calculation](#size-calculation)
- [Portable wire schemas](#portable-wire-schemas)
- [Compatibility policy](#compatibility-policy)

This specification defines the v0.2.0 compatibility baseline and additive
type representations. No schema identifier or protocol version is encoded.

## General layout

The wire format uses 8-bit bytes (`CHAR_BIT == 8`) and little-endian
multi-byte scalar representations. Values are encoded field by field,
without copying a struct's object representation. Struct padding and
alignment do not determine the encoded layout. The format contains only
field data and the explicit flags, indices and sequence counts described
below, with no implicit type/schema identifiers, message lengths, alignment
padding or framing. All fields begin on byte boundaries.

## Scalars

| Type | Representation | Bytes |
| --- | --- | --- |
| Unsigned integer | Least significant byte first | `sizeof(T)` |
| Signed integer | Two's complement, least significant byte first | `sizeof(T)` |
| `bool` | `00` for false, `01` for true; other bytes invalid | 1 |
| float, double | IEEE 754 binary32/binary64 bits, little endian | 4, 8 |
| Enum | Fixed supported non-bool underlying integer representation | Underlying width |
| `std::byte` | Unchanged byte value | 1 |
| `std::monostate` | Empty | 0 |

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

The codec does not guarantee preservation of signaling NaNs or NaN payloads
across all floating-point assignments, ABIs, compiler modes or targets.

| Value | Encoded bytes (hex) |
| --- | --- |
| `uint16_t{0x1234}` | 34 12 |
| `int16_t{-2}` | FE FF |
| true | 01 |
| 1.0F | 00 00 80 3F |
| 1.0 | 00 00 00 00 00 00 F0 3F |

## Bitsets

For `std::bitset<N>`, bit index `i` maps to byte `i / 8`, bit
`i % 8` (bit zero is the least significant bit). The wire size is
`N / 8 + (N % 8 != 0)` bytes, independent of the object's memory
representation. No bit count is encoded. There is no 64-bit size limit.

When N is not a multiple of eight, all unused high bits of the last
byte are zero on encode. Decode rejects nonzero unused bits with
`invalid_bitset_padding` at that byte's offset relative to the full
input span. A missing byte reports an input error as specified in the API reference.

For a `std::bitset<10>` with bits 0, 2 and 9 set, the canonical wire
representation is `05 02`. Inputs `05 06` and `05 FF` are invalid
because they set unused bits in the final byte. For `std::bitset<0>`
the wire representation is empty.

Bit packing is local to each bitset. Separate fields begin on byte
boundaries; unused bits are never shared with the next field.

## Field order

Fixed sequences and composites concatenate their field representations
without padding or length prefixes:

| Schema | Order |
| --- | --- |
| `std::array<T,N>`, `T[N]`, static `std::span<T,N>` | Increasing index; no bound, extent or pointer |
| `std::tuple<T...>` | Tuple order |
| `std::pair<T,U>` | first, then second |
| Registered type | Field tuple order (member or external registration), not declaration order |

Multidimensional arrays recurse in increasing index order (row-major).
Character arrays include all elements including any terminating null.
Empty standard arrays of valid element types, extent-zero spans, empty tuples,
`std::monostate`,
`bitset<0>` and empty field schemas consume zero bytes. Zero-size fields
do not affect later offsets. A top-level zero-size value requires empty
input; otherwise the error is `trailing_bytes`.

For the [Quick Start](../README.md#quick-start) MotorCommand (velocity
1.0F, torque 0.5F, mode 2), the bytes are:

```text
00 00 80 3F  00 00 00 3F  02
```

Spaces between fields are illustrative only.

## Custom codecs

A custom codec concatenates the ordinary wire representations of its
successful typed archive operands in call and operand order. It adds
no implicit metadata, padding, length prefix or endianness change.
`size_of<T>` derives size information only; it does not select T's wire
representation. A fixed declaration requires exactly that byte count;
a bounded declaration limits the local byte count but does not frame the
value. An unbounded declaration adds no local size limit, subject to
inherited and physical bounds and representable size arithmetic.
The encode and decode callbacks must agree on the representation,
including dynamic choices. For example, a codec that bites one float
uses the ordinary four-byte little-endian float representation.
An archive call to `bite_elements(sequence, count)` concatenates the
ordinary representations of the first count elements without the outer
sequence count prefix. Any length field must be explicitly written by
the custom codec; the ordinary uint16_t count limit does not apply to
this outer operation. Nested elements retain their own wire formats.
See the [custom codec contract](schemas.md#custom-codecs) and
[count-free elements](schemas.md#process-elements-without-a-wire-count).

## Optionals

One presence byte: 00 means absent, 01 means present followed immediately
by the ordinary payload representation; all other values are invalid.
No padding or payload follows 00. Nested optional flags are present only
when their enclosing payload is present.

| Value | Bytes (hex) |
| --- | --- |
| `optional<uint16_t>{}` | 00 |
| `optional<uint16_t>{0x1234}` | 01 34 12 |
| Engaged `optional<monostate>` | 01 |

## Variants

One unsigned index byte (00–FF), followed by the selected alternative's
ordinary representation. There must be 1–256 alternatives; an index
outside that range for the schema is invalid. Duplicate types are
distinguished by index. A valueless variant has no representation.
Alternative order is part of the schema; changing it changes interpretation.
No unused alternative storage or padding is encoded.

| Alternative in `variant<monostate,uint16_t,uint16_t>` | Value | Bytes (hex) |
| --- | --- | --- |
| 0 | monostate | 00 |
| 1 | 0x1234 | 01 34 12 |
| 2 | 0x1234 | 02 34 12 |

## Count-prefixed sequences

Dynamic spans, string views and conditional inplace vectors share the
same format: a little-endian `uint16_t` element count, then each element's
ordinary representation in index order. The count is an element count,
not a byte count; the maximum is 65,535 even if capacity is larger.
Capacity is not encoded. Nested dynamic sequences each have their own
count. Static sequences have no count and are not interchangeable with
these types.

| Value | Bytes (hex) |
| --- | --- |
| Empty sequence | 00 00 |
| Two `uint16_t` elements 0x1234, 0x5678 | 02 00 34 12 78 56 |
| Three zero-byte elements | 03 00 |
| String view of bytes 41 00 FF | 03 00 41 00 FF |

String views use exactly the dynamic const char span representation;
with eight-bit bytes the count equals payload bytes. No null terminator
is appended and embedded nulls are ordinary data. No text conversion
or validation occurs. For receiver extent/capacity checks and errors,
see [API reference](api.md#supported-types).

## Size calculation

Let S(x) be the actual wire size, M(T) a schema-derived static maximum
when available and representable, and K = min(N,65535) for
`inplace_vector<T,N>`. The wire count limit remains 65,535 for built-in
count-prefixed sequences; custom codecs define their own typed representation.

| Schema | Actual size | Static maximum |
| --- | --- | --- |
| Scalar/bitset | Fixed width | Same |
| Fixed sequence of N elements | Sum of actual element sizes | N × M(element) |
| Tuple, pair, registered fields | Sum of field sizes | Sum of field maxima |
| Optional | 1 + present payload size (0 if absent) | 1 + M(payload) |
| Variant | 1 + selected size | 1 + largest alternative maximum |
| Dynamic span, string view | 2 + sum of actual element sizes | None (2 for fixed zero-byte elements) |
| Inplace vector | 2 + sum of actual element sizes | 2 + K × M(element) |
| Custom codec | Sum of successfully processed operand sizes, subject to the declaration | From the explicit size declaration, if bounded |

A fixed composite has all fixed-size children; a variant is fixed only
when all alternatives have the same fixed width. An optional is fixed
only for a fixed zero-byte payload. Dynamic sequences of fixed zero-byte
elements and capacity-zero inplace vectors have fixed size two, but
still require count validation. Zero-element fixed sequences are fixed
size zero even for valid unbounded elements. Otherwise, a schema-derived
maximum requires maxima for all children; an unbounded child propagates
through the composite.

Recursive static size arithmetic is checked against `std::size_t`. An
invalid child remains invalid even with zero extent/capacity. Overflow of a fixed size
makes the schema invalid; overflow of a variable maximum makes it
unbounded. For a composite sum, invalid immediate children dominate;
an unbounded child or overflowing variable sum yields unbounded regardless
of sibling order. Invalid nested children are never revived. No minimum-size
analysis is performed: an unbounded schema need not admit a representable
actual value. Runtime measurement checks actual size and state as described
in the [API reference](api.md#encoded-size).

| Schema | Static maximum bytes |
| --- | ---: |
| `span<uint8_t>` / `string_view` | None |
| `span<uint16_t>` | None |
| `span<optional<uint16_t>>` | None |
| `span<monostate>` | 2 (fixed) |
| `array<string_view,0>` / `span<string_view,0>` | 0 (fixed) |
| `inplace_vector<uint16_t,3>` | 8 |
| `inplace_vector<uint8_t,65535>` | 65,537 |
| `inplace_vector<uint8_t,65536>` | 65,537 |
| `inplace_vector<string_view,0>` | 2 (fixed) |

A dynamic span of dynamic byte spans is unbounded on both 32-bit and
64-bit targets, regardless of its mathematical wire maximum. A static
maximum is neither a guarantee of value validity nor a memory budget.

## Portable wire schemas

Integer widths and signedness depend on the platform; int, long, `size_t`,
char and wchar_t can differ across ABIs, including character representation.
Floating-point portability requires compatible bit layouts as specified
above. Prefer fixed-width integers, explicit enum underlying types and
a shared serialization schema.

Compatibility requires agreement on field order, widths, signedness,
representations, static extents, bitset sizes, flags, variant alternative
order and count fields. Object sizes, alignment, padding and declaration
order need not match. Equivalent pairs/tuples, arrays/static spans,
dynamic spans/inplace vectors and string views/dynamic char spans may
interoperate subject to the [API constraints](api.md#supported-types).
Equal actual or maximum wire sizes alone do not establish compatibility
(e.g. `uint16_t` and two `uint8_t` fields). Constructor exception specifications
can affect API availability without changing bytes. See
[designing portable schemas](usage.md#portable-schemas) for practical checks.

## Compatibility policy

- v0.2.0 is the baseline for existing supported types and valid schemas.
- Patch releases are intended to preserve existing valid representations.
- Adding types must not change the representation of existing schemas.
- Incompatible wire-format changes require at least a minor-version update
  and explicit release notes.

The post-v0.4.0 span, string-view and conditional inplace-vector formats
are additive; the count field is 16-bit (not 32-bit). Size classification can admit previously rejected variable-size
schemas without changing existing bytes. Library versioning is distinct
from application protocol versioning. Applications own framing, message IDs,
schema/version negotiation, semantic validation and integrity checks.
Successful decoding establishes structural validity for the chosen schema,
not the sender's identity or schema equivalence.
