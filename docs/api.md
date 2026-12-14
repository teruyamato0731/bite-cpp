# API reference

[Documentation](README.md) | [Usage](usage.md) | [Wire format](wire-format.md)

## Contents

- [Codec API](#codec-api)
  - [Decoding into an existing object](#decoding-into-an-existing-object)
  - [Encoded size](#encoded-size)
- [Supported types](#supported-types)
  - [Fixed-extent spans](#fixed-extent-spans)
  - [Dynamic-extent spans](#dynamic-extent-spans)
  - [String views](#string-views)
  - [Inplace vectors](#inplace-vectors)
  - [Lifetime transitions](#lifetime-transitions)
  - [User-defined structs](#user-defined-structs)
  - [Custom codecs](#custom-codecs)
- [Type constraints and guarantees](#type-constraints-and-guarantees)
  - [Buffer requirements](#buffer-requirements)
- [Errors](#errors)
  - [Error detection order](#error-detection-order)
- [Buffer cursors](#buffer-cursors)
- [Current limitations](#current-limitations)

This reference defines the public C++ interface and its contracts. All
names below are in namespace `bite`. Include `<bite/bite.hpp>` for the
complete interface.

## Codec API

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
[[nodiscard]] constexpr auto encoded_size(const T& value) noexcept
    -> std::expected<std::size_t, error>;

template <encodable T>
[[nodiscard]] constexpr auto encode(
    const T& value, std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, error>;

template <decodable_into T>
[[nodiscard]] constexpr auto decode_into(
    std::span<const std::byte> input, T& value) noexcept
    -> std::expected<void, error>;

template <decodable T>
[[nodiscard]] constexpr auto decode(std::span<const std::byte> input) noexcept
    -> std::expected<T, error>;

}  // namespace bite
```

| Operation | Success | Failure |
| --- | --- | --- |
| `encoded_size(value)` | Exact wire byte count; no encoding | Size/state error |
| `encode(value, output)` | Actual byte count; writes only that prefix | Preflight error or insufficient capacity; entire output unchanged under the caller contracts |
| `decode<T>(input)` | Newly constructed T; entire input consumed | Error; no partial result exposed |
| `decode_into(input, value)` | Updates existing object; entire input consumed | Error; destination may be partially updated |

Encode validates source state and measures the exact size as needed before
checking capacity or writing. A larger output buffer is allowed; a zero-byte
value needs no output storage. Preflight errors precede capacity errors.
The unchanged-output guarantee assumes all caller contracts are met.
Both decode operations stop at the first error in wire order; neither
prechecks total input length. A short input or trailing bytes cannot succeed.
All four functions return `std::expected`; check it before using its value.

### Decoding into an existing object

The destination must be a live writable object. It is not constructed,
copied, moved, assigned as a whole or destroyed by this API. Existing
elements are reused where possible, preserving omitted fields, subject to
the schema and object invariants. Newly created payloads, alternatives and
elements are value-initialized (see [lifetime transitions](#lifetime-transitions)).

**Failure is not transactional.** Successful fields are written immediately
in wire order; a composite field may itself be partially updated, including
bitsets and sequences. For `trailing_bytes`, all fields have already been
decoded. There is no temporary destination or rollback, including of
external side effects from user code. The caller must discard or recover
failed state. See [safe decoding](usage.md#safe-decoding).

### Encoded size

The size APIs support caller-owned buffer management. Fixed and bounded
schemas have a representable static size or maximum derived from the
type and its schema constraints, rather than the protocol count limit
alone. Fixed is included in `is_bounded_size_v<T>`.

| Category | `encodable` | `is_fixed_size_v` | `is_bounded_size_v` | `fixed_encoded_size_v` | `max_encoded_size_v` | `encoded_size` |
| --- | --- | --- | --- | --- | --- | --- |
| Fixed | true | true | true | Yes | Yes | Yes |
| Bounded (variable) | true | false | true | No | Yes | Yes |
| Unbounded | true | false | false | No | No | Yes |
| Invalid | false | false | false | No | No | No |

Unbounded means a valid schema without a representable schema-derived
maximum, not a mathematically infinite size. Dynamic spans (except fixed zero-byte element
schemas) and string views are unbounded even if their theoretical wire
maximum fits in `std::size_t`. A variable maximum that overflows also gives an
unbounded schema; unsupported schemas and overflowing fixed sizes are
invalid.

For successful measurement of fixed-size values, the actual size and
both constants agree, including zero. A static maximum does not establish
value validity or guarantee that a buffer fits the application's memory
budget. Counts and variant state are validated independently; actual
sizes must fit in `std::size_t`.

Fixed-size subtrees not requiring state validation are measured without
inspecting values, invoking a field enumerator or traversing arrays, even
with non-`constexpr` enumerators. Fixed size does not establish value validity:
active variants must not be valueless and dynamic counts must be valid,
including fixed-size dynamic sequences. Other subtrees are measured in
wire order, visiting only active payloads and necessary elements.
Fixed-width, validation-free dynamic sequence elements are measured in
constant time after count validation. Bounded roots use their static maximum
to ensure arithmetic fits; unbounded roots use checked runtime arithmetic
unless a dynamic sequence's payload maximum is proven to fit the remaining
size range. State validation is unchanged. See [size calculation](wire-format.md#size-calculation)
for recursive rules and [errors](#errors) for offsets.

## Supported types

| Type | Schema and access requirements |
| --- | --- |
| Signed/unsigned integers | No padding bits; actual type width |
| `bool` | One-byte valid values 0 and 1 |
| `float`, `double` | IEEE 754 binary32/binary64, compatible integer bit layout |
| Enum, `std::byte` | Fixed supported non-bool integer underlying type; all underlying values accepted |
| `std::monostate`, `std::bitset<N>` | Zero-byte value or fixed bit count (including N=0 and N>64) |
| `std::array<T,N>`, built-in `T[N]` | Recursively supported elements; known bound for built-in arrays |
| `std::tuple<T...>`, `std::pair<T,U>` | Recursively supported non-reference elements |
| `std::optional<T>`, `std::variant<T...>` | Readable payloads/alternatives; 1–256 alternatives; [lifetime rules](#lifetime-transitions) for decoding |
| `std::span<T,N>` | Static or dynamic extent; encode or write through existing view; no value-returning decode |
| `std::string_view` | Standard char alias only; encode-only |
| `std::inplace_vector<T,N>` | Conditional C++26 feature; [lifetime rules](#lifetime-transitions) for decoding |
| User-defined type | Valid [field schema](#user-defined-structs) or [custom codec](#custom-codecs) |

Enums without fixed underlying types are rejected; a scoped enum without an
explicit underlying type has fixed int. Unnamed underlying values are valid.
For byte representations, including zero-size schemas, see the
[wire format](wire-format.md). Built-in arrays cannot be returned in
`std::expected`; use `decode_into` or a wire-equivalent `std::array`. Nested
arrays are supported; pointers, unknown bounds and zero-length built-in
array extensions are not.

### Fixed-extent spans

Static spans encode with readable mutable or const elements. For direct
decoding, the span object and elements must be writable and non-const;
volatile elements are unsupported. No view is rebound, allocated or made
to refer to input bytes. The same constraints apply to dynamic spans.
Spans may occur recursively in arrays, tuples, pairs and registered fields,
including spans of writable ordinary optional or variant elements.
The caller provides live referents of the declared extent and keeps all
bindings stable. Value-returning decode excludes any registered span, even
at extent zero or in an inactive payload. For ownership restrictions see
[lifetime transitions](#lifetime-transitions).

### Dynamic-extent spans

A source count above 65,535 fails preflight with `sequence_count_overflow`.
On `decode_into` the received count must equal `span.size()`, not merely fit
within it. A truncated or mismatching count leaves that span's elements
unchanged; with a matching count, later payload errors can leave partial
updates. Earlier fields may already have changed. No resizing or rebinding
occurs. See [preparing a destination view](usage.md#sequences-and-borrowed-storage).

### String views

Only the standard `std::string_view` alias is supported (not other character
types or custom traits). Neither decoding API accepts it, recursively even
in inactive payloads or zero-element arrays. Count validation, overflow,
offsets and output preservation follow the dynamic sequence rules.
Measurement is constant time. The characters must remain live, readable,
stable and nonoverlapping with output. A writable dynamic char span is
a compatible receiver with a matching count.

### Inplace vectors

Support is conditional on `__cpp_lib_inplace_vector >= 202406L` in
`<version>`; no compiler-version check or external container is required.
A source count above 65,535 fails preflight even if capacity is larger.
Decoding validates the complete count against N before changing the container.
A valid count adjusts its size before decoding elements; see
[lifetime transitions](#lifetime-transitions).

### Lifetime transitions

Encoding requires only readable schemas, not construction or transfer.
Decoding optional payloads, variant alternatives and inplace-vector
elements requires recursively writable owned schemas, with
`std::is_nothrow_default_constructible_v<T>` and
`std::is_nothrow_destructible_v<T>` for each payload, every alternative or
the element type. Registered spans and string views are rejected within
these owned subtrees, even when inactive, empty or capacity zero. Direct
decoding does not require copying or moving these values. Value-returning
decode additionally requires the complete result contract below.

| Type | After valid flag/index/count | Invalid or incomplete flag/index/count |
| --- | --- | --- |
| Optional | Reset if absent; emplace if present and empty; otherwise reuse payload | Optional unchanged |
| Variant | Reuse same index; otherwise emplace selected alternative (including valueless destination) | Variant unchanged |
| Inplace vector | Reuse existing prefix, destroy excess tail, default-construct missing elements in place | Container unchanged |

A later payload or trailing-byte error can leave a changed engagement,
index or size and partially updated elements. Earlier fields are not
rolled back. No allocation, element move/copy or assignment is required
for vector size adjustment. References to destroyed objects must not be
used as later fields. A valid large count may incur substantial work even
if the subsequent payload is malformed; see [resource limits](usage.md#safe-decoding).

### User-defined structs

Member field registration (`<tuple>` and `<cstdint>`):

```cpp
struct MotorCommand {
  float velocity;
  float torque;
  std::uint8_t mode;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.velocity, self.torque, self.mode);
  }
};
```

External field registration (`<bite/schema.hpp>` and `<tuple>`):

```cpp
struct Position {
  float x;
  float y;
};

template <>
struct bite::schema<Position> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.x, value.y);
  }
};
```

Both forms enumerate const and mutable lvalue fields in wire order.
Size information is derived from the registered fields. Choose exactly
one registration form per type. See the [field registration contract](schemas.md#field-registration-contract)
for the complete reference, lifetime, specialization and recursion rules.

### Custom codecs

Specialize `bite::schema<T>` for an unqualified user-defined type
(declared in [`<bite/schema.hpp>`](../include/bite/schema.hpp)).
Declare `using size = ...;` and public static callbacks:

```cpp
static constexpr void encode(const T& value, auto& a) noexcept;
static constexpr void decode(T& value, auto& a) noexcept;  // Optional.
```

The size declarations are `size_of<T>`, `fixed_size<N>`,
`bounded_size<N>` and `unbounded_size`. The deduced archive provides
`bite(values...)`, `bite_elements(sequence, count)`, explicit bool conversion,
`result()` and `fail()`.

See [custom codecs](schemas.md#custom-codecs) for a complete example,
[size declarations](schemas.md#declare-the-encoded-size),
[archive operations](schemas.md#use-the-archive) for signatures and constraints,
[count-free elements](schemas.md#process-elements-without-a-wire-count),
[counting and preflight](schemas.md#counting-and-preflight) and
[safe decoding](schemas.md#decode-safely) for caller contracts.
The [error reference](#errors) defines error codes and offsets.

## Type constraints and guarantees

The public concepts and classification flags are defined in
[`<bite/type_traits.hpp>`](../include/bite/type_traits.hpp); the codec and
size constants are in [`<bite/codec.hpp>`](../include/bite/codec.hpp).

| Concept | Requirements |
| --- | --- |
| `encodable<T>` | Valid readable schema; top-level const/reference accepted, never volatile; no construction, move, copy or destruction requirement |
| `decodable_into<T>` | Valid recursively writable schema; non-cv, non-reference type; existing lvalue via `T&`; no construction, move, copy or destruction requirement on destination itself |
| `decodable<T>` | Additionally no array result or registered spans/string views; non-throwing `T{}`, construction from `T&&` (may copy) and destruction of complete result |

The classification flags use the same read-schema validation as `encodable`.
Ordinary tuple/pair elements cannot be references; const value elements
are encode-only and volatile values are rejected recursively. A nested
field need not independently meet result construction/transfer requirements
unless a lifetime transition requires it. No aggregate, standard-layout,
trivially copyable or copy-assignable requirement exists. Standard-library
exception specifications matter: e.g. libstdc++ 14's pair default constructor
is not `noexcept`; an existing writable pair can still be decoded into.
Query concepts for complete types. Malformed definitions, invalid standard
library specializations or ill-formed deduced-return bodies can still
produce compiler errors.

All codec and cursor operations are declared `constexpr` and `noexcept`.
Constant evaluation requires the executed path, arguments, standard
library and user operations to permit it. Insufficient output for a validation-free fixed schema can
be rejected in constant evaluation without invoking a non-`constexpr`
enumerator. Decode constructs `T{}` even for malformed or empty input,
calls `decode_into`, then constructs the expected result from the rvalue.
The codec itself does not allocate dynamically, throw or require RTTI;
user-defined callbacks, enumeration, construction, transfer and destruction may
allocate or have side effects even if `noexcept`. Violating `noexcept` may
terminate the program. These APIs do not catch user exceptions or recover
from invalid C++ preconditions. Zero-allocation does not establish constant
time, constant stack use or real-time suitability: work depends on schema,
active payloads, counts and lifetime transitions, including user code.
Value-returning decode needs result storage; assess budgets on the target.

### Buffer requirements

Spans are non-owning. Provide live readable input or writable output of
the stated extent for the operation; empty spans are valid. Byte buffers
need only byte alignment; objects must satisfy their own alignment and
lifetime requirements. Output must not overlap source objects or referenced
storage; input must not overlap a `decode_into` destination or referenced
storage. Overlap is unsupported and not detected. Keep source fields,
input bytes and bindings stable; synchronize access including interrupts
and DMA. The codec itself retains no buffer views after returning (user
code may retain its own).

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
  invalid_value = 11,
  custom_size_mismatch = 12,
};

struct error {
  error_code code;
  std::size_t offset;

  friend constexpr auto operator==(const error&, const error&) -> bool = default;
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
| `sequence_capacity_exceeded` | Received sequence count exceeds destination inplace-vector capacity, or bite_elements count exceeds available size/capacity | Start of the count field for ordinary Decode; operation start for bite_elements |
| `invalid_value` | Custom codec called fail(), or bite_elements count is negative or not representable as size_t | Current absolute (or planned) byte offset |
| `custom_size_mismatch` | Custom codec exceeded its declared size, or ended short of its fixed size | Declared boundary on overrun; current offset on fixed underconsumption |

### Error detection order

Encode checks the source state and calculates the size as needed, then
checks total output capacity, before writing any byte. Measurement visits
contributions in wire order and stops on the first error. For a variant,
the valueless-state check precedes measuring its index byte. Both decoding APIs traverse the schema in
wire order, stopping at the first failed read or invalid field value. They
do not precheck the total input size: an invalid earlier field can take
precedence over a missing later field. Each read must succeed before its
bytes are interpreted (bitsets are read one byte at a time). Trailing bytes
are checked only after every field has decoded successfully.

For custom codecs, Counting propagates an unsuccessful typed operand
measurement before checking the enclosing size limit. A successfully
measured operand that exceeds that limit reports custom_size_mismatch.
During actual I/O the earlier physical or inherited/custom boundary
determines the error; custom_size_mismatch wins if boundaries coincide.
A successful fixed-size callback that consumes too little reports
custom_size_mismatch at its final offset. The first recorded error wins.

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

The explicitly assigned values 0–10 are preserved; custom codec codes 11 and 12 are appended. Error codes and offsets
describe codec failures, not general validation of application data.
They are C++ API values, not protocol metadata.

## Buffer cursors

The public [`bite::reader`](../include/bite/reader.hpp) and
[`bite::writer`](../include/bite/writer.hpp) operate on non-owning byte
spans. Both start at offset zero.

Public members (private storage omitted):

```cpp
class reader {
 public:
  constexpr explicit reader(std::span<const std::byte> input) noexcept;
  [[nodiscard]] constexpr auto offset() const noexcept -> std::size_t;
  [[nodiscard]] constexpr auto remaining() const noexcept -> std::size_t;
  [[nodiscard]] constexpr auto read(std::size_t count) noexcept
      -> std::expected<std::span<const std::byte>, error>;
};

class writer {
 public:
  constexpr explicit writer(std::span<std::byte> output) noexcept;
  [[nodiscard]] constexpr auto offset() const noexcept -> std::size_t;
  [[nodiscard]] constexpr auto remaining() const noexcept -> std::size_t;
  [[nodiscard]] constexpr auto write(std::span<const std::byte> bytes) noexcept
      -> std::expected<void, error>;
};
```

`offset()` reports bytes consumed or written; `remaining()` reports
the number of bytes left in the span.

Successful operations advance by the requested size, including zero-length
operations which leave the offset unchanged. A failed read returns `unexpected_end` at the input size; a failed write
returns `buffer_too_small` at the output size. Both leave the cursor
unchanged; a failed write also leaves the output unchanged.
The span returned by `read` refers to the original input storage, which
must remain live for as long as that span is used. The backing buffers
must remain valid while the cursors are used. A successful `write` copies
bytes in increasing index order; its source span must not overlap the
written destination range. Overlapping copies are not supported (this is
not `memmove`), and overlap is not checked. Failure guarantees apply to each
individual cursor operation, not to a sequence of operations as a transaction.

Both constructors are explicit; all constructors and methods listed here
are `constexpr` and `noexcept`. Methods are `[[nodiscard]]`.

## Current limitations

The [supported types](#supported-types) table and public concepts define
the codec's scope. Unsupported types include pointers, arrays of unknown
bound, reference elements in ordinary tuples/pairs, volatile values,
`long double`, enums without a fixed underlying type or with a bool
underlying type, `std::vector`, owning strings, other character-view
types and other unregistered containers. User-defined types must satisfy
the explicit field-registration or custom codec contract; there is no generic object
memory dump.

The codec does not provide named-enumerator validation, general bit
packing across fields, CRC, framing, message IDs, protocol versioning,
COBS/SLIP, transport abstractions, ROS/STM32 HAL integration, custom
endianness or zero-copy decode views.

See [wire format](wire-format.md) for representation and portability details.
