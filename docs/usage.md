# Usage

[Documentation](README.md) | [Installation](installation.md) | [API reference](api.md)

Use bite to serialize explicit schemas into caller-owned byte storage.
It does not provide a transport, framing, automatic schema discovery or
application-level validation. See the [Quick Start](../README.md#quick-start)
for a complete first program; the snippets here illustrate individual
choices, with complete programs linked throughout.

## Choose an API

| Need | Use | Example |
| --- | --- | --- |
| Fixed-size packet | `fixed_encoded_size_v`, encode, decode | [basic](../examples/basic.cpp) |
| Variable-size packet | `max_encoded_size_v` or `encoded_size`, then encode | [optional](../examples/optional.cpp), [variant](../examples/variant.cpp) |
| Existing or large destination | `decode_into` | [decode_into](../examples/decode_into.cpp) |
| Borrowed slice or text | span, string_view; writable span for receiving | [span](../examples/span.cpp), [string_view](../examples/string_view.cpp) |
| Variable count within owned fixed capacity | inplace_vector (conditional C++26) | [inplace_vector](../examples/inplace_vector.cpp) |
| Compile-time packet | `constexpr` encode/decode | [constexpr](../examples/constexpr.cpp) |

## Define a schema

Register fields explicitly with a public `bite_fields()` member. With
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

Tuple order is wire order, and fields may be nested. Unlisted fields are
not serialized. Keep the enumeration stable and side-effect-free.
See the [schema contract](api.md#user-defined-structs) and
[composite example](../examples/composite.cpp) for arrays, enums and bitsets.

## Fixed-size packets

For Position above, include `<array>`, `<cstddef>` and `<bite/bite.hpp>` and use
an exactly sized buffer in a function returning int:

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

Use optional when a field may be absent, or variant when a message
selects one of several payloads. Alternative order is part of the protocol;
duplicate types can be selected by index. Both add a one-byte tag, so
actual wire size may vary. See [variant.cpp](../examples/variant.cpp) for
dispatch by active alternative.

A representable maximum is not a required allocation or a memory budget.
Use a maximum-sized buffer only if appropriate for the target, or measure
the value and check its actual size against available capacity and protocol
limits. For example, inside an int-returning function with `<optional>`,
`<span>`, `<array>`, `<cstdint>`, `<cstddef>` and `<bite/bite.hpp>`:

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

Here the capacity is three bytes but the absent optional uses one.
`encode` already measures and validates as needed, so no separate
measurement is required here. Use `encoded_size` when choosing a smaller
buffer or checking the actual size against an application limit before
encoding; check its result before using the size. Decode requires the exact message, not spare buffer capacity.
See [size categories](api.md#encoded-size) for valid unbounded schemas
where no maximum constant is available.

## Sequences and borrowed storage

| Type | Wire count | Receiving strategy |
| --- | --- | --- |
| `std::array` or built-in array | None | decode for `std::array`; `decode_into` for existing arrays |
| Static span | None | Writable view of matching extent |
| Dynamic span | `uint16_t` | Writable view of exactly received count |
| string_view | `uint16_t` | Writable dynamic char span; view itself is encode-only |
| inplace_vector | `uint16_t` | Owned fixed-capacity destination; size adjusted on decode |

Choose array for fixed-size owned storage and span for an existing slice.
Both span forms borrow existing live storage; decoding writes through the
view, never rebinds it or borrows bytes from the packet. For a dynamic span
the received count must exactly match destination size. A string view
serializes its character bytes without a terminating null or text conversion.
A C++26 inplace_vector owns its elements, and can accept varying counts
within its declared capacity. See [access constraints](api.md#supported-types).

For an unknown count in a complete top-level dynamic sequence, first
ensure two bytes are available. Decode the count with
`bite::decode<std::uint16_t>(input.first(2))`, check the result and the
count against application limits and the live storage's capacity, then
construct a dynamic span of exactly that length. Call `decode_into` with
the entire original input, including the count. This is not a framing API;
the message boundary and field location must already be known, and nested
views must be prepared by the caller. See [span.cpp](../examples/span.cpp)
for a complete checked example, [string_view.cpp](../examples/string_view.cpp)
for text, and [inplace_vector.cpp](../examples/inplace_vector.cpp) for
capacity adjustment.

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

The same approach applies to registered objects; see
[decode_into.cpp](../examples/decode_into.cpp). Optional/variant/inplace-vector
payloads can be constructed or destroyed, and reused elements retain
unlisted fields. See [lifetime transitions](api.md#lifetime-transitions).

## Safe decoding

Check each expected result before accessing it; `error().code` and
`error().offset` identify the failure and byte position. The
[error reference](api.md#errors) specifies the codes and priority.
Successful decoding establishes structural validity, not application
validity: enums may contain unnamed values, floating-point values may
be non-finite, and commands may violate ranges or cross-field invariants.

For control commands or other state-changing messages:

1. Reject messages exceeding the application's byte and element-count
   limits; choose destination capacities and storage within target budgets.
2. Decode into separate candidate storage (which may be preallocated).
3. Reject failed decoding and validate ranges, enum values, finite floats
   and cross-field invariants before applying or publishing the candidate.

For example, with the Quick Start's `MotorCommand`, include `<cmath>` and
stage the update before changing active state (limits are illustrative):

```cpp
MotorCommand candidate{};
if (!bite::decode_into(input, candidate) ||
    !std::isfinite(candidate.velocity) ||
    !std::isfinite(candidate.torque) ||
    std::abs(candidate.velocity) > 2.0F ||
    std::abs(candidate.torque) > 1.0F || candidate.mode > 2) {
  return 1;
}
// Apply candidate only here, under the application's synchronization.
```

Here `input` is a complete, size-limited message and the function returns
an int status. The application defines valid ranges and mode values.

Direct decoding into active state is not transactional. A failed update
can change fields, engagement, alternative or vector size; even trailing
bytes can be detected after all fields were updated. If active-state
decoding is necessary, synchronize consumers, DMA and interrupts so that
partial/unvalidated state is not observed, and define explicit recovery.

A valid large sequence count can trigger construction or destruction
before a malformed payload is detected; byte length alone does not bound
work (zero-byte elements are possible). Zero-allocation does not imply
constant time, constant stack usage or real-time guarantees. Measure
execution time and stack on the actual target, including user code and
caller storage. See [guarantees](api.md#type-constraints-and-guarantees)
and [benchmark limitations](benchmarks.md#code-size-and-stack-usage).

Keep referenced storage live and stable; do not overlap codec input/output
with decoded/encoded object storage. See [buffer requirements](api.md#buffer-requirements).

## Constant evaluation

The codec can generate and decode constant packets if the executed
operations and standard library permit it. The
[constexpr example](../examples/constexpr.cpp) constructs a request buffer,
checks its bytes and decodes it with `static_assert`. Declare your field
enumerator `constexpr` when needed; not every type or execution path
is constant-evaluable.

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
