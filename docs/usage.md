# Usage

[Documentation](README.md) | [Installation](installation.md) | [API reference](api.md)

## Contents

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

## Choose an API

| Need | API or type | Example |
| --- | --- | --- |
| Register a type without modifying it | `bite::schema<T>` | [schema.cpp](../examples/schema.cpp) |
| Convert or validate a type while serializing | Custom `bite::schema<T>` codec | [Custom codec](#custom-codec) |
| Fixed-size packet | `fixed_encoded_size_v`, `encode`, `decode` | [basic.cpp](../examples/basic.cpp) |
| Variable-size packet | `max_encoded_size_v` or `encoded_size`, then `encode` | [optional.cpp](../examples/optional.cpp), [variant.cpp](../examples/variant.cpp) |
| Existing or large destination | `decode_into` | [decode_into.cpp](../examples/decode_into.cpp) |
| Borrowed slice or text | `std::span`, `std::string_view` | [span.cpp](../examples/span.cpp), [string_view.cpp](../examples/string_view.cpp) |
| Variable count within owned fixed capacity | `std::inplace_vector` (optional C++26) | [inplace_vector.cpp](../examples/inplace_vector.cpp) |
| Compile-time packet | `constexpr` encode/decode | [constexpr.cpp](../examples/constexpr.cpp) |


## Define a schema

Register fields explicitly with either a public `bite_fields()` member or
an external `bite::schema<T>` specialization. With
C++23 explicit object parameters, one function can enumerate both const
source and mutable destination fields.

```cpp
#include <cstdint>
#include <tuple>

struct Position {
  std::int32_t x;
  std::int32_t y;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.x, self.y);
  }
};
```

For a type you cannot modify, use the external form instead:

```cpp
#include <bite/schema.hpp>
#include <cstdint>
#include <tuple>

// For example, a type declared by another library.
struct Position {
  std::int32_t x;
  std::int32_t y;
};

template <>
struct bite::schema<Position> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.x, value.y);
  }
};
```

Define the specialization at namespace scope before using the type with
bite (including concept and size queries). Put it in a shared header if
multiple translation units use the type. Include `<bite/bite.hpp>` for
the codec APIs. Choose exactly one registration form per type; neither
changes the wire representation of built-in supported types.

Tuple order is wire order, and fields may be nested. Unlisted fields are
not serialized. Keep the enumeration stable and side-effect-free.
The [schema contract](api.md#user-defined-structs) specifies the field
registration requirements.

### Custom codec

Prefer field registration when the wire representation is a list of
existing fields. Use a custom codec when an explicit conversion or
validation is required. For example:

```cpp
#include <bite/bite.hpp>

class Angle {
 public:
  constexpr Angle() noexcept = default;
  constexpr explicit Angle(float radians) noexcept : radians_(radians) {}
  constexpr auto radians() const noexcept -> float { return radians_; }

 private:
  float radians_{};
};

template <>
struct bite::schema<Angle> {
  using size = bite::size_of<float>;

  static constexpr void encode(const Angle& value, auto& a) noexcept {
    a.bite(value.radians());
  }

  static constexpr void decode(Angle& value, auto& a) noexcept {
    float radians{};
    if (a.bite(radians)) {
      value = Angle{radians};
    }
  }
};
```

Use the ordinary encode, encoded_size, decode and decode_into APIs.
The declared size describes only the size, not the representation;
the typed archive calls define the wire order. Keep encode stable
between counting and writing, and check the archive and final codec
results before using decoded values. See the [custom codec contract](api.md#custom-codecs)
for validation, size limits and partial-update behavior.

## Fixed-size packets

Use `fixed_encoded_size_v<T>` to allocate an exactly sized buffer for a
fixed-size schema such as `Position`. With `<array>`, `<cstddef>` and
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
byte position. Successful decoding checks the byte representation, not
application-specific ranges, enum values or other invariants.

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
