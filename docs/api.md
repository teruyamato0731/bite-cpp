# API reference

[Documentation](README.md)

## Contents

- [Codec API](#codec-api)
  - [Encoded size](#encoded-size)
  - [Decoding into an existing object](#decoding-into-an-existing-object)
  - [Validating decoded values](#validating-decoded-values)
  - [Buffer requirements](#buffer-requirements)
  - [Matching sender and receiver schemas](#matching-sender-and-receiver-schemas)
- [Supported types](#supported-types)
- [Bitsets](#bitsets)
- [Optionals](#optionals)
- [Variants](#variants)
- [Built-in arrays](#built-in-arrays)
- [Fixed-extent spans](#fixed-extent-spans)
- [Dynamic-extent spans](#dynamic-extent-spans)
- [String views](#string-views)
- [Inplace vectors](#inplace-vectors)
- [User-defined structs](#user-defined-structs)
- [Type constraints and guarantees](#type-constraints-and-guarantees)
- [Errors](#errors)
  - [Error detection order](#error-detection-order)
- [Buffer cursors](#buffer-cursors)
- [Current limitations](#current-limitations)

## Codec API

Include `<bite/bite.hpp>` for all public headers, or use
[`<bite/codec.hpp>`](../include/bite/codec.hpp) for the codec.

```cpp
namespace bite {

template <class T>
inline constexpr bool is_fixed_size_v = /* implementation */;

template <class T>
inline constexpr bool is_bounded_size_v = /* implementation */;

template <class T>
  requires is_fixed_size_v<T>
inline constexpr std::size_t fixed_encoded_size_v = /* implementation */;

template <class T>
  requires is_bounded_size_v<T>
inline constexpr std::size_t max_encoded_size_v = /* implementation */;

template <encodable T>
[[nodiscard]] constexpr std::expected<std::size_t, error> encoded_size(
    const T& value) noexcept;

template <encodable T>
[[nodiscard]] constexpr std::expected<std::size_t, error> encode(
    const T& value, std::span<std::byte> output) noexcept;

template <decodable_into T>
[[nodiscard]] constexpr std::expected<void, error> decode_into(
    std::span<const std::byte> input, T& value) noexcept;

template <decodable T>
[[nodiscard]] constexpr std::expected<T, error> decode(
    std::span<const std::byte> input) noexcept;

}  // namespace bite
```

- The [encoded size APIs](#encoded-size) classify schemas and provide
  exact and maximum wire sizes.
- `encode(value, output)` returns the actual number of encoded bytes on success.
  It checks output capacity against the exact size before writing any byte.
  For fixed-size schemas without runtime state to validate it uses the
  compile-time size without calling `bite_fields()`. Otherwise it first
  calculates `encoded_size(value)`, which may enumerate fields and reject a
  valueless variant, an unrepresentable sequence count or size overflow.
  A preflight error takes precedence over insufficient
  capacity. Any reported size or state error during preflight and
  `buffer_too_small` leave the entire output span unchanged.
  A larger output buffer is allowed; only the encoded prefix is written.
  Zero-size values require no output storage.
- `decode<T>(input)` constructs and returns a value of T on success, consuming
  the entire input. A short input or trailing bytes cannot succeed.
  Errors are detected in wire order, not by a whole-input length check
  before decoding.
- `decode_into(input, value)` decodes directly into an existing writable
  object and returns an engaged `std::expected<void, error>` on success.
  Like `decode`, it requires exact input consumption and detects errors
  in wire order.
- On reported failure, the codec functions return an `std::expected`
  containing a `bite::error`. Check the result before accessing it.
  Value-returning decode does not expose a partially decoded result.
  Neither decoding API rolls back user-provided operations or their
  external side effects.

### Encoded size

The size classification concerns encoded bytes, not C++ object storage or
the ability to construct a decode result.

| API | Meaning |
| --- | --- |
| `is_fixed_size_v<T>` | Valid supported schema with a value-independent wire size |
| `is_bounded_size_v<T>` | Valid supported schema with a representable static maximum wire size (includes fixed-size schemas) |
| `fixed_encoded_size_v<T>` | Exact compile-time size, available only for fixed-size schemas |
| `max_encoded_size_v<T>` | Compile-time upper bound, available only for bounded-size schemas |
| `encoded_size(value)` | Exact encoded size of the value, as `std::expected<std::size_t, error>`, available for encodable types |

```cpp
static_assert(bite::is_fixed_size_v<std::uint16_t>);
static_assert(bite::is_bounded_size_v<std::uint16_t>);
static_assert(bite::fixed_encoded_size_v<std::uint16_t> == 2);
static_assert(bite::max_encoded_size_v<std::uint16_t> == 2);
constexpr auto size = bite::encoded_size(std::uint16_t{0x1234});
static_assert(size && *size == 2);
```

The four internal size categories distinguish wire size from C++ storage:
invalid means an unsupported or invalid schema, including an
unrepresentable fixed wire size; fixed means a representable exact size;
bounded means a variable size with a representable static wire maximum;
unbounded means a valid variable-size schema whose static wire maximum
cannot be represented by `std::size_t`. Unbounded does not mean that the
mathematical maximum is infinite. The same schema can be bounded on a
64-bit target and unbounded on a 32-bit target.

For valid fixed-size values both flags are true and all three size values
agree, including zero-byte schemas. `encoded_size` is constexpr, noexcept
and nodiscard. A fixed size is a property of the schema, not proof that a
particular value is encodable. A valueless variant reports
`valueless_variant` at the planned index byte offset, even in a fixed-size
schema. Dynamic sequences also require count validation, even if their
wire size is fixed. Fixed-size subtrees that do not require state validation are
calculated without inspecting values, calling `bite_fields()` or traversing
arrays, even with non-constexpr enumerators. Otherwise the codec traverses
only the necessary fields and active payloads in wire order, without
encoding or allocating. The checked static maximum bounds every
intermediate sum for bounded schemas. Unbounded schemas use checked runtime
arithmetic for all contributions, including finite subtrees. A dynamic
sequence of fixed-width, validation-free elements is measured in constant
time, without visiting its elements. After validating the count, bounded
roots use ordinary multiplication and addition; unbounded roots use
checked arithmetic.

Both classification flags are false for unsupported or invalid schemas
(including fixed wire size overflow), and neither size constant nor `encoded_size`
is available for them. Const and reference qualifiers at the top level
are accepted as in `encodable`; volatile and invalid nested types are
rejected. Zero is a valid size, not a sentinel. Bounded variable-size
types are non-fixed but bounded. An encodable unbounded type has both flags
false and provides only the runtime size API. The maximum is derived from
the wire schema, including protocol count limits and a fixed-capacity
container's declared capacity, not its C++ object size or available memory. A valid unbounded schema can be encoded when
the actual size fits in `std::size_t` and the output buffer is sufficient.
Use `encodable<T>` to distinguish support from size classification.

See [wire size calculation](wire-format.md#size-calculation) for
recursive size rules and overflow handling. See the [optional example](../examples/optional.cpp)
for maximum-sized buffer reuse and actual encoded size.

A representable static maximum does not guarantee available memory and is
not a required buffer allocation. For a bounded variable-size value, use
that maximum as a capacity only when it fits the application's memory
budget. Alternatively, measure the actual value with `encoded_size`, check
it against the available capacity and application limits, and provide a
sufficient buffer. Pass only the encoded prefix to decode:

```cpp
using Value = std::optional<std::uint16_t>;
const Value value = std::nullopt;
std::array<std::byte, bite::max_encoded_size_v<Value>> buffer{};
const auto encoded = bite::encode(value, buffer);
if (encoded) {
  const auto decoded = bite::decode<Value>(
      std::span{buffer}.first(*encoded));
  // Check decoded before accessing its value.
}
```

Include `<optional>` and `<span>` for this example. The buffer has three
bytes of capacity, but the empty optional uses only one byte.

### Decoding into an existing object

```cpp
std::uint16_t values[2]{};
constexpr std::array input{std::byte{0x34}, std::byte{0x12},
                           std::byte{0x78}, std::byte{0x56}};
const auto result = bite::decode_into(input, values);
if (!result) {
  // Handle result.error(); values may already be partially updated.
}
```

Use `decode_into` for existing storage or large objects when avoiding a
separate value-returning result is desirable. The destination must already
be a live writable object. The destination itself is not default-constructed,
copied, moved, assigned as a whole or destroyed by this API. Optional payloads, variant alternatives and inplace-vector
elements may be constructed or destroyed as described in [optionals](#optionals),
[variants](#variants) and [inplace vectors](#inplace-vectors). Existing elements
are reused where possible; only registered fields or composite elements are
decoded, so omitted fields in reused objects retain their existing values
(subject to the user's schema and object invariants). Newly constructed
values are value-initialized.

**Failure is not transactional.** Successfully decoded fields are
written immediately in wire order; an error stops further decoding.
A composite field, including a bitset, optional, variant or sequence, may
itself be partially updated. An inplace vector's size may already have changed.
For `trailing_bytes`, all fields have already been decoded. The caller
must not assume the original destination is preserved, and must decide
how to recover or discard partially updated state. No temporary
destination or rollback is provided. See the [decode_into example](../examples/decode_into.cpp)
for updating an existing object while preserving receiver-local metadata.

### Validating decoded values

Check every decode result before using received fields. Successful decoding
validates the byte representation for the selected schema, not the
application's constraints. For example, an enum with a fixed underlying
type can contain an unnamed value, and a decoded floating-point command
may be non-finite or outside the permitted operating range.

For control or other state-changing operations, decode into a separate
candidate (which can be preallocated storage), check the result and
validate relevant ranges, enum values and cross-field invariants before
applying or publishing the update. If direct decoding into active state
is necessary, prevent consumers from observing it until both checks
succeed and define recovery for failure; merely checking the return
value does not undo partial updates. See
[decoding into an existing object](#decoding-into-an-existing-object).

### Buffer requirements

The spans are non-owning. The caller must provide valid, live, readable
input or writable output storage of the specified extent throughout the
operation. The byte buffers need no alignment beyond that required by
`std::byte`; source and destination objects must satisfy their own C++
lifetime and alignment requirements. Empty spans are valid.

During encode, the output storage must not overlap the source object or
storage accessed through its field references. During `decode_into`, the
input span must not overlap the destination object or storage accessed
through its field references. Keep source fields and input bytes stable
during the operation, including optional engagement, variant index/state
and field identity between the size/validation and write passes. Overlapping buffer/object storage is not supported;
overlap is not detected or reported as a codec error. The caller is responsible for synchronization with concurrent
accesses, including DMA and interrupts. The codec does not retain buffer views after returning;
this guarantee applies to the codec itself, not to storage retained by
user-defined code.

### Matching sender and receiver schemas

Prefer using a shared serialization type (and shared field and variant
ordering) at both ends. Storage/access requirements may make different
types useful, for example a string view on the sender and a writable
dynamic char span on the receiver, or an inplace vector and a dynamic
span with the same element schema. These are deliberate wire-schema
choices, not automatic type conversions.

The codec does not store or verify type or schema identity. A successful
decode means the input is structurally valid for the chosen destination
schema, not that the sender used a compatible type. Equal total sizes,
even equal static maxima, do not imply compatibility. See
[portable wire schemas](wire-format.md#portable-wire-schemas) and
[compatibility policy](wire-format.md#compatibility-policy).

## Supported types

| Type | Requirements |
| --- | --- |
| Signed and unsigned integer types | No padding bits; wire width is the actual type width |
| `bool` | Only 0 and 1 are valid wire values |
| `float`, `double` | IEEE 754 binary32 and binary64 with compatible integer bit layout; see wire format |
| Enum | Fixed, supported non-bool integer underlying type |
| `std::byte` | All 256 byte values; uses the enum codec |
| `std::monostate` | Zero-byte value |
| `std::bitset<N>` | Fixed bit count; unused high bits of the last byte must be zero |
| `std::optional<T>` | Recursively supported payload; decoding requires non-throwing default construction and destruction of T |
| `std::variant<T...>` | 1–256 recursively supported alternatives; decoding requires non-throwing default construction and destruction of each alternative |
| `std::array<T, N>` | Recursively supported element type |
| Built-in array `T[N]` | Known bound, recursively supported element type; direct `decode_into`, no array-valued `decode` |
| `std::span<T, N>` | Static or dynamic extent, recursively supported elements; encode or write through with `decode_into`, no value-returning decode |
| `std::string_view` | Dynamic sequence of const `char` elements; encode-only |
| `std::inplace_vector<T, N>` | Conditional on `__cpp_lib_inplace_vector >= 202406L`; recursively supported elements, with non-throwing element lifetime operations for decoding |
| `std::tuple<T...>` | Recursively supported, non-reference elements |
| `std::pair<T, U>` | Same element rules as tuple |
| User-defined type | Valid `bite_fields()` schema |

Enums with no fixed underlying type are rejected for both encoding and
decoding; scoped enums without an explicit underlying type have fixed `int`.
All values of a supported fixed underlying type are permitted, including
values without a named enumerator. Application-level validation is the
caller's responsibility.

Empty standard arrays of supported element types, empty tuples,
`std::monostate`, `std::bitset<0>` and empty field schemas consume no bytes.
The same rules apply recursively to nested types. See
[type constraints](#type-constraints-and-guarantees) for distinctions
between encoding and decoding, and the
[wire format](wire-format.md) for byte representations. The [composite example](../examples/composite.cpp)
combines an enum, array, bitset and nested struct.

## Bitsets

`std::bitset<N>` is encoded in `N / 8 + (N % 8 != 0)` bytes.
Bit index zero maps to the least significant bit of the first byte.
Unused high bits of the final byte are written as zero and rejected
on decode if nonzero. No bit count, length or other metadata is stored.
Bitsets larger than 64 bits are supported. See
[bitset representation](wire-format.md#bitsets) for the exact mapping.

## Optionals

`std::optional<T>` encodes a one-byte flag followed by the payload only
when engaged. The flag is encoded as a bool: 0 means disengaged, 1 means
engaged; other values report `invalid_bool` at the flag offset. For a bounded
payload, the maximum size is one plus its maximum; if that sum cannot be
represented or the payload is unbounded, the optional is unbounded. An optional is fixed-size only when
its payload has fixed size zero, in which case both states use one byte.

```cpp
using Value = std::optional<std::uint16_t>;
static_assert(!bite::is_fixed_size_v<Value>);
static_assert(bite::is_bounded_size_v<Value>);
static_assert(bite::max_encoded_size_v<Value> == 3);
static_assert(bite::encoded_size(Value{}).value() == 1);
static_assert(bite::encoded_size(Value{0x1234}).value() == 3);

std::array<std::byte, bite::max_encoded_size_v<Value>> buffer{};
const auto written = bite::encode(Value{}, buffer);
if (written) {
  const auto decoded = bite::decode<Value>(
      std::span{buffer}.first(*written));
  // Check decoded; a successful result can contain a disengaged optional.
}
```

Always pass only the bytes actually written, not the whole maximum-sized
buffer, to decode. The same rule applies to `decode_into`.

After reading a valid flag, decoding resets an optional for an absent
value or emplaces a default-constructed payload if a present value is
needed and the destination is empty. An engaged payload is reused and
decoded in place. A missing or invalid flag leaves that optional unchanged;
a payload error can leave a newly engaged or partially updated payload.
Trailing bytes are detected after these updates. No rollback is performed.

Encoding needs only a readable payload schema. Decoding requires a writable
payload schema without registered spans or string views, and `std::is_nothrow_default_constructible_v<T>` and
`std::is_nothrow_destructible_v<T>`, because either lifetime transition
may be required. This applies even if the destination is already engaged
or the payload has zero wire size. Neither copying nor moving the payload
is needed for `decode_into`; returning `decode` still requires the existing
non-throwing result construction/transfer/destruction contract.
All nested fields must remain valid during these lifetime transitions;
references into a payload that is reset must not be used as later fields.

See [optional wire representation](wire-format.md#optionals).

## Variants

`std::variant<T...>` encodes a one-byte unsigned alternative index followed
by the selected alternative's ordinary representation. One to 256
alternatives are supported; duplicate types are distinguished by index.
The order of alternatives is part of the wire schema. Reordering them
can change the meaning of an existing byte stream.

If every alternative is bounded, the static maximum is one plus the largest
alternative maximum. An unbounded alternative or overflow of a variable-size
variant's maximum makes the variant unbounded; overflow of a fixed-size
variant's size makes it invalid. The variant is
fixed-size only when all alternatives have the same fixed
wire size. A valueless variant is not a valid wire value, irrespective
of size classification. Both `encoded_size` and `encode` detect the first
active valueless variant in wire order, before writing, with
`valueless_variant` at its planned index byte offset. Inactive optional
payloads and unselected alternatives are not visited.

```cpp
using Value = std::variant<std::monostate, std::uint16_t, std::uint16_t>;
static_assert(bite::max_encoded_size_v<Value> == 3);
static_assert(!bite::is_fixed_size_v<Value>);

const Value value{std::in_place_index<2>, 0x1234};
std::array<std::byte, bite::max_encoded_size_v<Value>> buffer{};
const auto written = bite::encode(value, buffer);
if (written) {
  const auto decoded = bite::decode<Value>(std::span{buffer}.first(*written));
  // On success, decoded->index() == 2.
}
```

Decoding reads and validates the index before modifying the variant.
An out-of-range index reports `invalid_variant_index`. For the same index,
the existing alternative is decoded in place, preserving omitted fields.
Otherwise `emplace<I>()` creates the selected alternative, including when
the destination was valueless. Subsequent payload errors may leave the
new alternative active and partially updated. A missing or invalid index
leaves the variant itself unchanged; there is no rollback of earlier fields.

Encoding requires readable alternative schemas, not non-throwing
construction or transfer. Decoding requires writable schemas without
registered spans or string views, and non-throwing default construction and destruction for every alternative,
because any alternative can be selected or destroyed. Direct decoding
does not require copying or moving alternatives; value-returning decode
retains the existing result constraints. References to destroyed
alternatives must not be used as later fields.

See [variant wire representation](wire-format.md#variants) and the
[variant example](../examples/variant.cpp) for message dispatch.

## Built-in arrays

A built-in array of known bound is encoded element by element, with the
same wire representation as an equivalent `std::array`. Multidimensional
arrays are supported recursively. The bound is part of the type; pointers
and arrays of unknown bound are not supported. Zero-length built-in array
extensions are not supported. Character arrays encode every element,
including any terminating null character.

```cpp
std::uint16_t values[2]{0x1234, 0x5678};
std::array<std::byte, bite::fixed_encoded_size_v<decltype(values)>> output{};
const auto encoded = bite::encode(values, output);
const auto decoded = bite::decode_into(output, values);
```

A built-in array cannot be the value type of `std::expected`, so
`decodable<T[N]>` is false even when `encodable<T[N]>` is true.
Use `decode_into` with an existing array (`decodable_into<T[N]>`), a
wire-equivalent `std::array` as the result of `decode`, or place the built-in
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

## Fixed-extent spans

A `std::span<T, N>` with static extent has the same wire representation and
size classification as `std::array<T, N>`. The codec serializes referenced
elements in index order, not the span object, pointer or extent. Element
sizes are combined using the existing checked size rules. Extent zero
consumes no bytes and still requires a valid element schema. A valid
unbounded element is allowed at extent zero; an invalid element (including
fixed-size overflow) is rejected even at extent zero.

```cpp
std::uint16_t storage[2]{};
std::span view{storage};  // std::span<std::uint16_t, 2>
constexpr std::array input{std::byte{0x34}, std::byte{0x12},
                           std::byte{0x78}, std::byte{0x56}};
const auto result = bite::decode_into(input, view);
// Check result before using storage.
```

`encoded_size` and `encode` accept static spans with mutable or const
elements. `decode_into` requires a writable, non-const span object with
writable elements; it updates the referenced elements in place without
rebinding any span. Volatile element types are rejected. The access and
lifetime restrictions below also apply to dynamic-extent spans.
Spans can appear recursively in arrays, tuples, pairs and registered fields.
A span of ordinary optional or variant elements supports direct decoding
when the element schema is writable.

Value-returning `decode` rejects any schema containing a span, even one
with extent zero or an inactive payload. `decode_into` also rejects optional,
variant or inplace-vector schemas whose payload, alternative or element recursively contains
a span: creating or destroying such values cannot establish valid
borrowed storage. Such schemas may still be encoded when otherwise valid.
Only registered wire fields participate in these checks, not omitted
members. Use the public concepts to check API availability.

The caller must supply live referents of the declared extent, ensure
readability or writability as appropriate and keep all bindings and source
values stable throughout the operation. Referenced storage is subject to
the same non-overlap and synchronization requirements as registered fields
(see [buffer requirements](#buffer-requirements)). Decoding is not
transactional, and a failed decode may have updated earlier referenced
elements. No storage is allocated or borrowed from the input buffer;
this is not zero-copy decoding. See the [span example](../examples/span.cpp).

## Dynamic-extent spans

A `std::span<T>` (equivalently, `std::span<T, std::dynamic_extent>`) encodes
a two-byte little-endian `uint16_t` element count, followed by the
elements in index order. An empty span writes two zero bytes. This is
different from the static-extent representation, which has no count.
The protocol supports counts up to UINT16_MAX (65,535); a larger source count
reports `sequence_count_overflow` at the count field's planned offset,
before output capacity is checked or bytes are written.

Dynamic spans use the wire count limit to derive their static maximum:
two bytes plus 65,535 times the element maximum. A representable maximum
makes a variable-size span bounded; an unrepresentable maximum makes it
unbounded. For an element schema with fixed zero-byte wire size, the span
is fixed-size (two bytes), but count validation remains mandatory.
The wire maximum does not require or imply that much storage is available. Use `encoded_size`
to measure a value and a caller-owned buffer of sufficient capacity.
Fixed-width elements requiring no validation are measured by the product
of count and element width, with checked arithmetic for unbounded roots. Otherwise the elements are measured
in wire order. Overflow of the count field's size reports
`size_overflow` at the field start; overflow of the fixed-width payload
product or its addition reports it at the payload start.

`decode_into` requires the received count to equal the destination
`span.size()`, not merely fit within it. A complete mismatching count
reports `sequence_count_mismatch` at the count field's start before
updating any of that span's elements. A truncated count reports
`unexpected_end` at the end of the input as usual. Earlier fields or
earlier nested views may already have been updated. With a matching
count, payload errors may partially update the referenced elements.
The library neither allocates storage nor resizes/rebinds the view.

All [span access and lifetime restrictions](#fixed-extent-spans) apply:
const span objects or const elements are encode-only, volatile elements are unsupported,
value-returning decode is unavailable and optional/variant payloads or
inplace-vector elements containing views cannot be decoded. The caller supplies the destination
extent and live storage, including for nested views. See the complete
[span example](../examples/span.cpp) for runtime-sized slices and
caller-provided buffers.

When the count is not known in advance, a C++23 receiver can use the
existing scalar codec to inspect a top-level dynamic sequence's first
two bytes. Check that the complete prefix is present, then call
`decode<std::uint16_t>(input.first(2))`. Check the result and the count
against the actual capacity of the caller-owned, live element storage
before constructing a dynamic span of exactly that length. Finally call
`decode_into` with the **entire original input**, including the count;
the codec checks it again and rejects malformed payloads or trailing bytes.
The [span example](../examples/span.cpp) implements this pattern without
allocation or any additional public API. This is not a general framing
or unknown-length decode API: the field's wire position and complete
message boundary must already be known, and nested views must be prepared
by the application.

## String views

`std::string_view` has the same wire representation as
`std::span<const char>`: a two-byte little-endian `uint16_t` count of
char elements followed by their byte representations. No terminating
null is appended; embedded nulls and all other byte values are preserved.
No text encoding conversion or validation is performed. An empty view
encodes two zero bytes.

The schema is bounded on supported 32-bit and 64-bit targets, with
`max_encoded_size_v<std::string_view> == 65537`, and supports
`encoded_size` and `encode`.
Size measurement is constant time: the count is validated and the
two-byte prefix and payload size are accumulated (checked for unbounded roots),
without visiting the characters. The count and overflow errors, offsets
and output-preservation guarantee are identical to those of dynamic spans.

Neither `decode` nor `decode_into` accepts a string view, including when
it is nested in a registered field, array, tuple, optional, variant or inplace vector
(even an inactive payload or zero-element array). The caller must keep
the referenced characters alive, readable, stable and nonoverlapping
with the output buffer throughout encoding. No storage is allocated or
borrowed from the input. A receiver can decode the same representation
into a writable dynamic `std::span<char>` with the exact expected count.
See [the complete example](../examples/string_view.cpp).

Only the standard `std::string_view` alias is supported, not owning
`std::string`, other character types or custom character traits.

## Inplace vectors

When the standard library advertises `__cpp_lib_inplace_vector >= 202406L`
in `<version>`, bite supports `std::inplace_vector<T, N>`. This is an
optional C++26 facility; the library's minimum requirement remains C++23.
No compiler-version test or external container is required.

The representation is identical to a dynamic span of the same elements:
a two-byte little-endian `uint16_t` count followed by the elements in
index order. The capacity is not encoded. Different capacities are
wire-compatible provided the destination capacity is sufficient.
The maximum permitted source count is 65,535 even when N is larger.
The maximum wire size is `2 + min(N, 65535) * max_element_size` when
representable. Capacity zero and fixed zero-byte elements have a fixed
wire size of two, without dropping count or required state validation.
Invalid child schemas remain invalid even at capacity zero. The ordinary
overflow classification and constant-time measurement of fixed-width,
validation-free elements apply.

Both decoding APIs read the full count and check it against N before
modifying the container. An excessive count reports
`sequence_capacity_exceeded` at the count field's start; a truncated
count reports `unexpected_end` at the input end. A valid count causes
the destination size to be adjusted before decoding any elements:
existing prefix elements are reused, excess tail elements are destroyed,
and missing elements are default-constructed in place. No allocation,
copy, move or assignment of elements is required for this adjustment.
After successful count validation, a payload or trailing-byte error can
leave the changed size and partially decoded elements in place. Earlier
fields are not rolled back. Even malformed payloads can therefore incur
construction or destruction of many elements after a valid count. Bound
accepted message sizes and sequence counts according to application
resource limits (including the chosen destination capacity), rather than
relying on a failed decode being cheap. Dynamic spans retain their
exact-match rule.

Encoding requires only readable element schemas. Decoding requires
recursively writable owned element schemas with non-throwing default
construction and destruction, including at capacity zero. Elements
containing registered spans or string views are rejected for both
decoding APIs, even when empty or inactive. The codec checks capacity
and uses the nonthrowing lifetime operations and `try_emplace_back()`
without relying on its exception specification or return type.
Value-returning decode additionally follows the usual nonthrowing
construction, transfer and destruction requirements for the complete
result; use `decodable<T>` to query availability. Direct decoding can
support elements that cannot be copied or moved.

See [the inplace-vector example](../examples/inplace_vector.cpp)
for encoding, value-returning decode and direct decode into a different
capacity, with no dynamic allocation by the codec.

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

The tuple order returned by `bite_fields()` is the wire order. All supported composite and sequence types are handled recursively.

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
subobjects), including only active union members, in the same order in both
overloads. Their identity and ordering must be consistent across values;
field enumeration must not have side effects or invalidate references.
Variable-size encoding and variant validation may enumerate the same fields
twice, so identity, values, engagement and variant state must remain
consistent across both passes.
Fields must remain valid and readable or writable as appropriate throughout
the operation. The schema must not depend on data that is changed during
decoding to select a different set of fields. These are user contracts:
type checking cannot prove them.

Only listed fields are serialized. Value-returning decode begins with
`T{}`, even for malformed or empty input, and writes the listed fields in
wire order; omitted fields are not restored from the wire. Its construction
and move/copy operations also determine the final state. `decode_into`
uses an existing object and preserves omitted fields in reused objects;
newly constructed payloads, alternatives or inplace-vector elements have their initial values. If fields are listed repeatedly or alias, they are visited
in order and later writes can replace earlier ones. The caller is responsible
for a schema and object operations that preserve the desired round-trip
semantics and class invariants. The codec does not validate those invariants.

## Type constraints and guarantees

Use the public concepts to test availability without instantiating the codec:

```cpp
static_assert(bite::encodable<Position>);
static_assert(bite::decodable<Position>);
static_assert(bite::decodable_into<Position>);
static_assert(bite::decodable_into<std::uint16_t[2]>);
static_assert(!bite::decodable_into<const Position>);
static_assert(bite::encodable<const Position&>);
static_assert(!bite::decodable<const Position>);
static_assert(!bite::encodable<int*>);
```

- `encodable<T>` checks read access and a valid schema. It accepts const and
  reference qualifiers on the top-level type (but never volatile), and
  does not require default construction, moving, copying or destruction of
  a value of T. Both `encode` and `encoded_size` use this concept. The
  compile-time size constants use their corresponding classification flags.
- `decodable_into<T>` requires a non-cv-qualified, non-reference type with
  a valid recursively writable schema, including valid unbounded schemas.
  The mutable and const field-enumeration contracts are unchanged.
  Built-in arrays of known bound are supported. No construction, move, copy or destruction
  requirement is imposed on the destination itself. Optional payloads and
  variant alternatives and inplace-vector elements must satisfy the
  non-throwing lifetime-transition constraints above; their nested
  registered spans or string views are rejected.
  The API accepts an lvalue
  via `T&` (normal template deduction removes the reference).
- `decodable<T>` additionally excludes array result types and schemas containing
  a span or string view, and requires non-throwing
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
  fixed wire size cannot be represented by `std::size_t`. Valid variable-size
  schemas with an unrepresentable maximum remain supported subject to the
  access and result constraints. Query concepts for
  complete types; malformed C++ class definitions, invalid standard-library
  specializations and ill-formed deduced-return function bodies may still
  produce compiler errors outside the constraints' control.

The result-construction constraint depends on the standard library's
exception specifications. In particular, libstdc++ 14 does not declare
`std::pair`'s default constructor `noexcept`, so a top-level pair may be
unavailable for value-returning decode on that toolchain. An existing
writable pair can still be decoded with `decode_into`, or as a field of
an enclosing result that meets the non-throwing construction requirements.
Use `decodable<T>` to check availability.

`encoded_size`, `encode`, `decode` and `decode_into` are `noexcept`. Decode creates a
destination with `T{}`, calls `decode_into`, and directly constructs the
returned `std::expected<T, bite::error>` value from the destination rvalue. The
library's own codec and cursor operations do not dynamically allocate,
throw exceptions or require RTTI. Zero-allocation does not imply constant
time, constant stack usage or a real-time guarantee. Work depends on the
schema, active payloads, sequence counts and lifetime transitions;
value-returning decode requires result storage and both decoding APIs
use recursive calls and small scalar temporaries. Assess execution time
and stack budgets on the actual target, including user code and callers;
see [benchmark limitations](benchmarks.md#code-size-and-stack-usage). User-defined field
enumeration, construction, moving/copying and destruction may allocate or
have side effects, even when declared `noexcept`. A violation of a `noexcept`
contract can terminate the program; errors are not a mechanism for catching
user exceptions or recovering from invalid lifetimes, overlap, data races
or other violated C++ preconditions.

The concepts and size classification flags are defined in
[`<bite/type_traits.hpp>`](../include/bite/type_traits.hpp); the size constants
and `encoded_size` are available from `<bite/codec.hpp>`.
The library does not require aggregate, standard-layout, trivially copyable
or copy-assignable types. A nested field need not be independently
default-constructible or movable if the enclosing result satisfies the
requirements, except for the explicit optional, variant and inplace-vector
lifetime transition constraints.

The codec and cursor operations are `constexpr` when the executed path,
arguments, standard-library implementation and user-provided operations
permit constant evaluation. In particular, for a fixed-size schema not
requiring state validation, an insufficient output span can be rejected in
constant evaluation without invoking a non-constexpr `bite_fields()`. No blanket guarantee of constant evaluation is made for
arbitrary user-defined types or every compiler/standard-library combination.
See the [constexpr example](../examples/constexpr.cpp) for preparing a constant packet.

## Errors

[`<bite/error.hpp>`](../include/bite/error.hpp) defines:

```cpp
enum class error_code {
  buffer_too_small = 0,
  unexpected_end = 1,
  trailing_bytes = 2,
  invalid_bool = 3,
  invalid_bitset_padding = 4,
  invalid_variant_index = 5,
  valueless_variant = 6,
  size_overflow = 7,
  sequence_count_overflow = 8,
  sequence_count_mismatch = 9,
  sequence_capacity_exceeded = 10,
};

struct error {
  error_code code;
  std::size_t offset;

  friend constexpr bool operator==(const error&, const error&) = default;
};
```

Offsets are zero-based byte positions relative to the supplied span, not
the enclosing allocation. Nested codec operations share the same cursor,
so their errors use the same coordinate system. Preflight offsets are
planned positions relative to the start of the encoded value and may
exceed the actual output capacity.

| Error code | Meaning | Offset |
| --- | --- | --- |
| `buffer_too_small` | Insufficient output capacity | Output span size |
| `unexpected_end` | Insufficient input bytes | Input span size |
| `trailing_bytes` | Bytes remain after decoding the value | First unconsumed byte |
| `invalid_bool` | Boolean or optional presence byte is neither 0 nor 1 | Position of the invalid byte |
| `invalid_bitset_padding` | Unused high bits of the last bitset byte are nonzero | Position of the invalid byte |
| `invalid_variant_index` | Index is outside the variant's alternative range | Position of the index byte |
| `valueless_variant` | Source variant has no active alternative | Planned index byte position (even if output capacity is insufficient) |
| `size_overflow` | Runtime size multiplication or addition overflows `std::size_t` | Planned start of the failing contribution; for a multiplied payload, its start |
| `sequence_count_overflow` | Source sequence count cannot be represented by `uint16_t` | Planned start of the count field |
| `sequence_count_mismatch` | Received sequence count differs from destination span size | Start of the count field |
| `sequence_capacity_exceeded` | Received sequence count exceeds destination inplace-vector capacity | Start of the count field |

### Error detection order

Encode checks the source state and calculates the size as needed, then
checks total output capacity, before writing any byte. Measurement visits
contributions in wire order and stops on the first error. For a variant,
the valueless-state check precedes measuring its index byte. Both decoding APIs traverse the schema in
wire order, stopping at the first failed read or invalid field value. It
does not precheck the total input size: an invalid earlier field can take
precedence over a missing later field. Each read must succeed before its
bytes are interpreted (bitsets are read one byte at a time). Trailing bytes
are checked only after every field has decoded successfully.

For example, for `std::tuple<bool, std::bitset<10>, std::uint16_t>`
(wire size 5), hexadecimal inputs give the following results:

| Input | Error | Offset |
| --- | --- | --- |
| `02` | `invalid_bool` | 0 |
| `02 05 FF 34 12 00` | `invalid_bool` | 0 |
| `01 05` | `unexpected_end` | 2 |
| `01 05 FF` | `invalid_bitset_padding` | 2 |
| `01 05 FF 34 12 00` | `invalid_bitset_padding` | 2 |
| `01 05 02 34` | `unexpected_end` | 4 |
| `01 05 02 34 12 00` | `trailing_bytes` | 5 |

The enumerators above have values 0–10 in order. The v0.4.0 values 0–6
are unchanged; the four newer codes were appended. Error codes and offsets
describe codec failures, not general validation of application data.
They are C++ API values, not protocol metadata.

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
The span returned by `read` refers to the original input storage, which
must remain live for as long as that span is used. The backing buffers
must remain valid while the cursors are used. A successful `write` copies
bytes in increasing index order; its source span must not overlap the
written destination range. Overlapping copies are not supported (this is
not `memmove`), and overlap is not checked. Failure guarantees apply to each
individual cursor operation, not to a sequence of operations as a transaction.

All cursor constructors and methods listed here are `constexpr` and
`noexcept`.

## Current limitations

The [supported types](#supported-types) table and public concepts define
the codec's scope. Unsupported types include pointers, arrays of unknown
bound, reference elements in ordinary tuples/pairs, volatile values,
`long double`, enums without a fixed underlying type or with a bool
underlying type, `std::vector`, owning strings, other character-view
types and other unregistered containers. User-defined types must satisfy
the explicit field-registration contract; there is no generic object
memory dump.

The codec does not provide named-enumerator validation, general bit
packing across fields, CRC, framing, message IDs, protocol versioning,
COBS/SLIP, transport abstractions, ROS/STM32 HAL integration, custom
endianness, non-intrusive type registration or zero-copy decode views.

See [wire format](wire-format.md) for representation and portability details.
