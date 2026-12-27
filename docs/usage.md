# Usage

[Documentation](README.md) | [Installation](installation.md) | [API reference](api.md)

## Contents

- [Why serialize fields instead of copying objects?](#why-serialize-fields-instead-of-copying-objects)
- [Choose an API](#choose-an-api)
- [Define a schema](#define-a-schema)
  - [Custom codec](#custom-codec)
- [Fixed-size packets](#fixed-size-packets)
- [Variable-size packets](#variable-size-packets)
- [Sequences and borrowed storage](#sequences-and-borrowed-storage)
- [Decode into existing storage](#decode-into-existing-storage)
- [Safe decoding](#safe-decoding)
- [Constant evaluation](#constant-evaluation)
- [Portable schemas](#portable-schemas)
- [Examples](#examples)

Use bite to serialize explicit schemas into caller-owned byte storage.
For a complete first program, see the [Quick Start](../README.md#quick-start).

## Why serialize fields instead of copying objects?

Copying a trivially copyable object's representation with `std::memcpy`
into byte storage is well-defined within its valid bounds. Access through
`char`, `unsigned char` or `std::byte` is also permitted by the aliasing
rules. Neither operation, however, defines a portable communication
format: struct padding, member layout, native endianness and scalar
representations may differ. Reading an inactive union member or accessing
an object through an incompatible typed pointer can additionally invoke
undefined behavior. See the C++ rules for
[object representations](https://eel.is/c++draft/basic.types.trivial),
[type-accessible access](https://eel.is/c++draft/basic.lval) and
[unions](https://eel.is/c++draft/class.union.general).

Bite describes the fields to transmit instead. The [Quick Start](../README.md#quick-start)
packet uses exactly nine bytes on supported targets, regardless of its
C++ object size. The [wire format](wire-format.md) specifies the little-endian
encoding, field order, and representation requirements. Caller-owned
buffers, compile-time sizes and explicit errors allow the same codec to
be used for a CAN or UDP payload without owning the transport.
The application still owns protocol versioning, framing and semantic validation.

## Choose an API

| Need | API or type | Example |
| --- | --- | --- |
| Fixed-size packet | `fixed_encoded_size_v`, `encode`, `decode` | [basic.cpp](../examples/basic.cpp) |
| Variable-size packet | `max_encoded_size_v` or `encoded_size`, then `encode` | [optional.cpp](../examples/optional.cpp), [variant.cpp](../examples/variant.cpp) |
| Existing or large destination | `decode_into` | [decode_into.cpp](../examples/decode_into.cpp) |
| Ordinary variable-count sequence or borrowed text (`uint16_t` count) | Dynamic `std::span`, `std::string_view` | [span.cpp](../examples/span.cpp), [string_view.cpp](../examples/string_view.cpp) |
| Ordinary variable count within owned fixed capacity | `std::inplace_vector` (optional C++26) | [inplace_vector.cpp](../examples/inplace_vector.cpp) |
| Compile-time packet | `constexpr` encode/decode | [constexpr.cpp](../examples/constexpr.cpp) |
| Register accessible fields without modifying a type | `bite::schema<T>::fields()` | [schema.cpp](../examples/schema.cpp) |
| Convert or validate a type while serializing | Custom `bite::schema<T>` codec | [custom_codec.cpp](../examples/custom_codec.cpp) |
| Custom count or count shared by multiple sequences | Custom codec with `a.bite_elements(sequence, count)` | [custom_count.cpp](../examples/custom_count.cpp) |
| Custom count with owned fixed-capacity storage (C++26) | `std::inplace_vector` and `a.bite_elements(sequence, count)` | [custom_inplace_vector.cpp](../examples/custom_inplace_vector.cpp) |

## Define a schema

For a user-defined type, start with `bite_fields()` if you can modify
the type, or `schema<T>::fields()` for accessible fields of an existing
type. See [Schemas](schemas.md#field-registration) for examples and
the complete contract. The ordinary APIs below work with either form.

### Custom codec

When field registration cannot express the required conversion,
validation or procedural representation, see
[custom codecs](schemas.md#custom-codecs) for the interface and contracts.

## Fixed-size packets

Use `fixed_encoded_size_v<T>` to allocate an exactly sized buffer for a
fixed-size schema such as `Position` from the
[external registration example](schemas.md#external-field-registration).
With that type and schema defined, and `<array>`, `<cstddef>` and
`<bite/bite.hpp>` included, the following code fits in an int-returning
function:

```cpp
static_assert(bite::encodable<Position>);
static_assert(bite::decodable<Position>);
static_assert(bite::fixed_encoded_size_v<Position> == 8);

const Position source{10, -20};
std::array<std::byte, bite::fixed_encoded_size_v<Position>> buffer{};
const auto written = bite::encode(source, buffer);
if (!written) {
  return 1;
}
const auto received = bite::decode<Position>(buffer);
if (!received) {
  return 1;
}
// Use received->x and received->y after application validation.
```

For fixed-size values an exact buffer can be passed directly to decode.
The codec ignores C++ object padding; do not allocate based on `sizeof(Position)`.
Larger buffers are also supported; send only the written prefix.

## Variable-size packets

Use `std::optional<T>` for a field that may be absent. An absent
`std::optional<std::uint16_t>` occupies one byte (the presence flag);
a present value occupies three (the flag and two payload bytes).

Use `std::variant` to select one of several payloads. A
`std::variant<std::uint8_t, std::uint32_t>` occupies two bytes when the
first alternative is active and five when the second is active. The
one-byte index identifies the alternative; its order is part of the
wire schema.

For bounded schemas, `max_encoded_size_v<T>` gives a buffer capacity
that accommodates every encodable value. It does not guarantee that a
particular value can be encoded or that the buffer fits your memory
budget. Use it only when appropriate for your application. For example, with `<optional>`, `<span>`, `<array>`,
`<cstdint>`, `<cstddef>` and `<bite/bite.hpp>` included in an int-returning
function:

```cpp
using Value = std::optional<std::uint16_t>;
const Value value = std::nullopt;
std::array<std::byte, bite::max_encoded_size_v<Value>> buffer{};
const auto written = bite::encode(value, buffer);
if (!written) {
  return 1;
}
const auto received = bite::decode<Value>(std::span{buffer}.first(*written));
if (!received) {
  return 1;
}
// The result is successful; the decoded optional is disengaged.
```

The buffer holds three bytes, but this value uses one. Pass only the
written prefix to the decoder, which requires exact input consumption.
`encode` already checks the required size. Use `encoded_size(value)`
when choosing a smaller buffer or enforcing an application limit;
check the result before using the size. Unbounded schemas have no
schema-derived static maximum; measure the actual value or use an application-sized
buffer. See the [size API table](api.md#encoded-size).

## Sequences and borrowed storage

The following table describes ordinary sequence encoding. For a different
count representation or a count shared across payloads, use a custom codec
with [count-free element processing](schemas.md#process-elements-without-a-wire-count).
See [custom_count.cpp](../examples/custom_count.cpp) for fixed-capacity
arrays and [custom_inplace_vector.cpp](../examples/custom_inplace_vector.cpp) for owned
variable-size storage (C++26).

| Type | Wire count | Receiving strategy |
| --- | --- | --- |
| `std::array` or built-in array | None | `decode` for `std::array`; `decode_into` for existing arrays |
| Static `std::span` | None | Writable view of matching extent |
| Dynamic `std::span` | `uint16_t` | Writable view of exactly received count |
| `std::string_view` | `uint16_t` | Writable dynamic char span; view itself is encode-only |
| `std::inplace_vector` | `uint16_t` | Owned fixed-capacity destination; size adjusted on decode |

Arrays own fixed-size storage; spans borrow live storage without
rebinding or allocating it during decode. A dynamic span must match the
received count exactly. String views are encode-only and contain no
implicit null terminator. Inplace vectors own their storage and adjust
their size within their capacity on decode.

Dynamic spans (except fixed zero-byte elements) and string views do not
provide a static maximum size. Choose an application-specific buffer
capacity and optionally use `encoded_size` to check the actual size
before encoding. Inplace-vector maxima use the lesser of their static
capacity and 65,535, the unchanged wire count limit.

When receiving a complete top-level dynamic sequence of unknown count,
read the two-byte prefix, check the count against the available live
storage and application limit, then decode into a view of that length.
For example, with `<array>`, `<cstdint>`, `<span>` and `<bite/bite.hpp>`
included, and `input` a byte span:

```cpp
std::array<std::uint16_t, 16> storage{};
if (input.size() < 2) {
  return 1;
}
const auto count = bite::decode<std::uint16_t>(input.first(2));
if (!count || *count > storage.size()) {
  return 1;
}
auto destination = std::span{storage}.first(*count);
if (!bite::decode_into(input, destination)) {
  return 1;
}
```

Pass the entire message, including the count, to `decode_into`.
The message boundary and count location must already be known.
Prepare nested destination views before decoding.
See the [API reference](api.md#supported-types) for borrowed and owned
type constraints.

## Decode into existing storage

Use `decode_into` when you already have a writable destination, want to
preserve receiver-local metadata, or want to avoid a separate value-returning
result for a large object. The object must already be constructed. For
example, inside a function receiving a complete four-byte packet in input:

```cpp
std::uint16_t values[2]{};
const auto result = bite::decode_into(input, values);
if (!result) {
  return 1;  // Discard or recover potentially partial state.
}
```

The same approach applies to registered objects: unlisted fields in
reused objects are preserved. Optional payloads, variant alternatives
and inplace-vector elements can be constructed or destroyed during decode.

## Safe decoding

Check the result of every codec operation before accessing its value.
On failure, `error().code` and `error().offset` describe the error and
byte position. Successful decoding checks the byte representation and any validation
explicitly implemented in a custom codec, not other application-specific
ranges, enum values or invariants.

For state-changing messages, decode into a separate candidate and
validate it before updating active state. For example, receive a motor's
target speed as a `std::uint16_t` in RPM, with an application-specific
limit of 3000 RPM (`<cstdint>` and `<bite/bite.hpp>` required):

```cpp
std::uint16_t target_rpm{};
const auto result = bite::decode_into(input, target_rpm);
if (!result) {
  return 1;  // Codec error.
}
if (target_rpm > 3000) {
  return 1;  // Application-specific validation.
}
// Apply target_rpm only after both checks succeed.
```

Here `input` is a complete, size-limited byte span. The function returns
an int status. For more complex schemas, check finite floating-point
values, named enum values and
cross-field constraints as appropriate.

`decode_into` is not transactional: a failure may leave fields partly
updated, change engagement, variant index or vector size, or report
trailing bytes after all fields were written. Discard or recover failed
state. If decoding into active state, synchronize access and prevent
consumers from observing partial or unvalidated values.

Limit both message size and sequence counts, and choose storage capacities
that fit the target. A valid count can trigger element construction or
destruction before a malformed payload is detected. Even zero-byte
elements may incur work. Zero-allocation does not guarantee constant
time, constant stack usage or real-time behavior.

Keep storage live and stable, avoid overlapping codec buffers and
objects, and synchronize concurrent access (including DMA and interrupts).
See [API guarantees](api.md#type-constraints-and-guarantees) for the
full contract.

## Constant evaluation

The codec supports constant evaluation when all executed operations and
the standard library permit it. Declare field enumerators `constexpr`
and use the codec in constant expressions to prepare packets or verify
round trips at compile time. See [constexpr.cpp](../examples/constexpr.cpp)
for a complete example.

## Portable schemas

Share the serialization type between sender and receiver whenever possible.
Use fixed-width integers and explicit enum underlying types, for example
`enum class Mode : std::uint8_t { idle, active };`. Agree on ordering,
static extents, optional/variant tags, dynamic counts and floating-point
representations. Check `encodable`, `decodable` or `decodable_into` and applicable
size constants on each target. Different storage types can share a wire
schema deliberately; equal size alone does not prove compatibility.
See [wire compatibility](wire-format.md#portable-wire-schemas).

Applications provide framing, integrity checks, message identity and
protocol versioning; bite supplies only the field representation.

## Examples

See the [complete example programs](../examples/README.md) for build and
run instructions and additional use cases.
