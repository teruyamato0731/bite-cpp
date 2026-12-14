# User-defined schemas

[Documentation](README.md) | [Usage](usage.md) | [API reference](api.md)

A schema defines a user-defined type's wire representation. Start with
a list of existing fields; use a custom codec only when that list cannot
express the required representation or behavior.

## Contents

- [Field registration](#field-registration)
  - [Member field registration](#member-field-registration)
  - [External field registration](#external-field-registration)
  - [Field registration contract](#field-registration-contract)
- [Choose the simplest schema](#choose-the-simplest-schema)
- [Custom codecs](#custom-codecs)
  - [Define a custom codec](#define-a-custom-codec)
  - [Declare the encoded size](#declare-the-encoded-size)
  - [Use the archive](#use-the-archive)
  - [Process elements without a wire count](#process-elements-without-a-wire-count)
  - [Counting and preflight](#counting-and-preflight)
  - [Decode safely](#decode-safely)
  - [Performance and resource budgets](#performance-and-resource-budgets)
- [Common mistakes](#common-mistakes)

## Field registration

A single field list defines encoding and decoding, with size information
derived from field types. Fields can be nested supported types, including
other registered types, arrays, optional and variant. See
[wire order](wire-format.md#field-order) for the byte representation.

### Member field registration

If you can change the type, use a public `bite_fields()` member.
C++23 explicit object parameters allow one function to enumerate const
sources and mutable destinations. Include `<tuple>` and `<cstdint>`:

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

`std::tie` returns a tuple of references, not copies. See
[basic.cpp](../examples/basic.cpp) and [composite.cpp](../examples/composite.cpp)
for full programs, and [Usage](usage.md) for the ordinary codec APIs.

### External field registration

If the type cannot be modified or should not depend on bite, register
its accessible fields in an external specialization. Include
`<bite/schema.hpp>` and `<tuple>`:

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

The same field contract and derived size apply. The complete
[schema.cpp](../examples/schema.cpp) checks concepts, size and constexpr
round trips.

### Field registration contract

**Function and tuple requirements.** Both forms support const and mutable
lvalue calls:

| Requirement | Mutable object | Const object |
| --- | --- | --- |
| Call | `value.bite_fields()` or `schema<T>::fields(value)` | Same |
| Return | Unqualified `std::tuple` by value | Unqualified `std::tuple` by value |
| Elements | Non-const, non-volatile lvalue references | Const, non-volatile lvalue references |
| Exception specification | `noexcept` | `noexcept` |

The member or static fields function must be public. The two tuples must
have identical arity and corresponding types after removing cv/ref
qualifiers, with recursively valid fields and no schema cycles. Empty
tuples are valid.

**Registration and visibility.** These rules also apply to custom codecs.

- Define `bite::schema<T>` for an unqualified user-defined class or union
  at namespace scope, before any use that instantiates it (including
  concept and size queries). Keep definitions and visibility consistent
  across translation units, normally via a shared header.
- Choose exactly one registration form. An external specialization is
  selected by its presence, not its validity; empty, incomplete or
  malformed specializations do not fall back to member registration.
- If either lvalue member call is well formed, or an accessible
  unambiguous member name is detectable by taking its address, a
  simultaneous external specialization is rejected. Inaccessible or
  non-detectable names and ill-formed deduced-return bodies cannot in
  general be identified safely by concepts.
- The primary template's `bite_default_schema` marker is reserved; do not
  provide or inherit it in a specialization.
- Built-in supported categories (including scalars, arrays, spans,
  tuple/pair and optional/variant) retain built-in dispatch; their
  `schema<T>` specializations are not consulted and cannot override
  their wire representations.

**Field identity and lifetime.**

- References must designate live fields of the object or its subobjects
  (only active union members). Field identity and order must match across
  const and mutable calls and across values.
- Enumeration must be side-effect-free, not invalidate references or
  select different fields based on data written during decode. Source
  bindings, values, optional engagement and variant state must remain
  stable between measurement and writing. These are caller contracts,
  not properties proved by type checking.
- Only listed fields are serialized. Value-returning decode starts with
  `T{}`; omitted fields retain their initial state subject to user
  operations including result transfer. Direct decoding preserves
  omitted fields in reused objects. Repeated or aliased fields are
  processed in order; later writes can replace earlier ones.

The caller is responsible for invariants and round-trip semantics. See
[general type and storage requirements](api.md#type-constraints-and-guarantees).

## Choose the simplest schema

Field registration is the default, not a restricted version of a custom
codec. Choose a custom codec only when a field list cannot express the
intended representation or operation.

| Approach | Choose when | Trade-off |
| --- | --- | --- |
| `bite_fields()` | You can modify the type and its fields already express the wire schema | One field list for both directions; adds a member to the type |
| `schema<T>::fields()` | The type cannot be modified but accessible fields express the wire schema | Same field contract and derived size, without changing the type; requires a visible specialization |
| Custom `schema<T>` | Conversion, validation, getter/setter access or a procedural representation is required | Explicit size and separate callbacks; more responsibility, possible additional runtime and compile-time cost |

For example, a packet of integers and floats, including nested arrays,
optionals and variants, normally needs only field registration. Writing
two callbacks that bite the same existing fields in the same order adds
maintenance work without changing the representation.

Good reasons for a custom codec include converting a wide internal integer
to a fixed-width protocol value, validating a restricted value range on
both encode and decode, accessing a private value through its public
interface, or implementing a protocol that combines payload presence flags. In some cases the codec can process values directly without
constructing a large intermediate representation object.

For ordinary packets, start with field registration. Use the custom
interface below only when it adds required behavior.

## Custom codecs

### Define a custom codec

The [Angle example](../examples/custom_codec.cpp) uses a getter and
constructor rather than exposing private storage:

```cpp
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

Include `<bite/bite.hpp>` and define the specialization at namespace
scope following the [registration and visibility rules](#field-registration-contract).
Do not also define member or external fields for the type.

The public static callbacks return `void` and must be `noexcept`. Use `constexpr`
when the operations support constant evaluation. The archive type is
deduced and is neither copyable nor movable; do not depend on its internal name.

The same public functions are used as for field registration:
`encoded_size(value)` measures the actual wire size, `encode(value, output)`
writes to a caller-owned buffer, `decode<T>(input)` returns an owned
value, and `decode_into(input, value)` updates an existing object.
Always check the returned `std::expected`. Use static size constants
to select buffer capacity and send only the successfully encoded prefix.

For an encode-only type, omit the decode callback. It can still be used
in readable schemas and measured/encoded; decoding APIs do not accept
it on a writable path.

### Declare the encoded size

Declare `using size = ...;` in the specialization using the types in
`<bite/schema.hpp>`. Prefer `size_of<T>`
when an existing valid readable schema provides the appropriate size
information; it avoids duplicating size arithmetic. Size dependencies
must be acyclic.

| Declaration | Use |
| --- | --- |
| `size_of<T>` | Derive fixed, bounded or unbounded size information from T |
| `fixed_size<N>` | Every successful encoding and decoding consumes exactly N bytes |
| `bounded_size<N>` | Successful operations consume at most N bytes |
| `unbounded_size` | No static maximum is declared; use runtime measurement and an application-defined buffer budget |

`size_of<T>::type` exposes T without evaluating its size. Both
`fixed_size<N>::value` and `bounded_size<N>::value` expose N; the two
descriptors remain distinct types. Only bite's size descriptors are
accepted, not arbitrary standard-library or derived types.

The size declaration is a constraint, not a wire representation.
For instance, `size_of<float>` specifies four bytes but does not require
the callback to bite a float. Encode and decode must independently agree
on the actual types, order and conditional fields.

The [variable-length example](../examples/custom_variable.cpp) uses
one common flag byte followed by present accelerometer and gyroscope
arrays (three 16-bit values each). The wire size is one, seven or thirteen
bytes. Ordinary registration of two optionals would write a separate
presence byte for each; the custom codec instead validates and shares
one flag byte, then processes each present array in one call.

A fixed declaration is checked for exact consumption at successful
callback completion; a bounded declaration limits consumption without
requiring equality. An overrun or fixed underconsumption reports
`custom_size_mismatch`. See [error detection order](api.md#error-detection-order) for precise
precedence and offsets when measurement, local and physical limits compete.

`fixed_size<0>` and `bounded_size<0>` both describe fixed zero-byte
values; they still execute custom validation when processed. Zero
bytes do not mean the callback can be skipped. Unbounded does not
remove physical limits or checked size arithmetic.

A bounded maximum is not a frame, a length prefix or an instruction to
skip unused bytes. Encode and decode must explicitly agree on how to
identify the actual end of the value. Use protocol framing outside bite
where appropriate. See [wire format](wire-format.md#custom-codecs).

### Use the archive

`a.bite(value)` processes a supported typed operand. You can write
`a.bite(x, y).bite(z)`, or an empty `a.bite()`; the archive is returned
by reference. Arguments are processed in order, with no raw byte
access, seeking or rewinding. All archive operations are `constexpr`
and `noexcept`.

| Operation | Use |
| --- | --- |
| `a.bite(values...)` | Process zero or more operands in order; return the same archive by reference |
| `a.bite_elements(sequence, count)` | Process the first count elements without an outer wire count; return the same archive by reference |
| `explicit operator bool()` | True if no error is recorded; use `if (a.bite(value))` or `if (!a) return;` |
| `a.result()` | Return the current `std::expected<void, error>` by value |
| `a.fail()` | Record `invalid_value` at the current absolute (or planned) byte offset unless an earlier error exists |

The first error is retained, including across later bite and fail calls.
After failure, remaining operands in the same call and subsequent typed
operations do nothing. **Normal C++
argument evaluation and user code still execute.** For example,
`a.bite(compute_value())` calls compute_value even if a has failed.
Use an explicit branch or loop condition when further computation
depends on success.

The [validation example](../examples/custom_validation.cpp) checks
a decoded byte before assigning a duty cycle, and rejects an invalid
source before narrowing it to uint8_t. Its public API checks demonstrate
both invalid source and invalid wire errors.

### Process elements without a wire count

Use `a.bite_elements(sequence, count)` when the protocol supplies length
information separately, for example an 8-bit count or a count shared by
several payloads. Unlike `bite(sequence)`, it never adds the outer
sequence's count prefix. Each selected element keeps its normal wire
representation (including any nested count, optional flag or variant
index). The explicit count is required; the operation is constexpr and
noexcept, returns the archive by reference and obeys its sticky error.

| Storage | Encode | Decode |
| --- | --- | --- |
| std::array, built-in array | Prefix of existing elements | Update prefix, leave remaining elements unchanged |
| Static or dynamic std::span, std::string_view | Prefix of existing elements | Not supported |
| std::inplace_vector (when available) | Prefix up to current size | Resize to count within capacity, then decode |

Count must be an integer other than bool; no implicit conversion from an
enum, floating-point or user-defined type is accepted. Negative or
size_t-unrepresentable values report `invalid_value`; a count exceeding
the available size or destination capacity reports
`sequence_capacity_exceeded`. Both use the operation's starting absolute
(or planned) byte offset. No storage access or resize occurs before
validation. There is no outer uint16_t limit. Existing element errors,
checked size arithmetic and custom size boundaries apply.

For a minimal schema, include `<bite/bite.hpp>`, `<array>` and `<cstdint>`:

```cpp
struct Packet {
  std::uint8_t count{};
  std::array<std::uint16_t, 8> words{};
};

template <>
struct bite::schema<Packet> {
  using size = bite::bounded_size<17>;

  static constexpr void encode(const Packet& v, auto& a) noexcept {
    a.bite(v.count).bite_elements(v.words, v.count);
  }

  static constexpr void decode(Packet& v, auto& a) noexcept {
    a.bite(v.count).bite_elements(v.words, v.count);
  }
};
```

A count of two and words 0x1234 and 0xabcd produce
`02 34 12 cd ab`, with no second count. When starting from a larger
internal count (such as size()), check its representability in the
chosen wire integer before narrowing and writing it. The archive cannot
recover information lost by a caller's earlier cast.

For complete programs, see [custom_count.cpp](../examples/custom_count.cpp),
which shares an 8-bit count across motor IDs and target velocities, and
[custom_inplace_vector.cpp](../examples/custom_inplace_vector.cpp), which checks `size()`
before narrowing to an 8-bit count and demonstrates owned storage resizing.

Decode is nontransactional: a successfully read count, earlier elements
and any completed resize remain changed after a later error. A zero
count leaves fixed storage unchanged and clears an inplace_vector.
Borrowed storage (including nested borrowed elements) is still rejected
by the public Decode Archive; internal views do not relax this rule.
Subsequent operations on a failed archive do nothing, including resize
and count validation, though ordinary C++ argument evaluation still runs.

### Counting and preflight

A successful encode first measures and validates custom operations, then
checks output capacity and performs actual writing. The encode callback
is used for both Counting and Encoding, with the same archive type for
a given call path. Calling encoded_size separately also invokes counting.
Even a fixed-size custom codec needs this validation; ordinary fixed
schemas can skip measurement only when their children do not need it.

Write callbacks so that each invocation sees stable input and produces
the same typed operations, values, sizes and validation decisions.
Do not mutate the input, use an invocation counter, read a changing
sensor or clock, consume an iterator or otherwise depend on state that
changes between invocations. Snapshot changing input before encoding.
Check a value's range before narrowing; use explicit supported wire types.

Under these contracts, a preflight or insufficient-capacity error
leaves the entire output buffer unchanged. If user code violates the
stability contract, a later encoding error may leave partially written
bytes. The library protects its typed operations against exceeding
effective bounds and overflowing size arithmetic; it cannot detect
every contract violation or undo arbitrary side effects.

### Decode safely

Use `decode<T>` for a new owned value where the existing construction,
transfer (move or copy from an rvalue) and destruction requirements are
met. Use `decode_into` for existing storage, large objects, or objects
that cannot be default-constructed, copied or moved. The custom
destination itself need not be assigned as a whole; its callback can
update members or use setters directly.

Within a decode archive, operands must be non-const, non-volatile
lvalues with recursively owned writable schemas. Temporaries and
borrowed spans (including nested spans) are rejected. String views
are encode-only. These restrictions apply even within decode_into;
the public decode_into API can still decode supported borrowed
storage through ordinary registered schemas. Nested optional,
variant and inplace-vector lifetime transitions retain their
[existing requirements](api.md#lifetime-transitions). Encoding can
accept readable temporaries and supported borrowed views.

Read and validate flags, counts or discriminators before indexing, creating
payloads or using decoded values. Preserve object invariants as required
by its operations, and use live storage throughout the callback.
Where possible, decode into small locals, check the archive and validate
values before assigning. The variable-length example instead decodes
directly into owned optional arrays after checking the flag byte,
without creating intermediate arrays.

Archive success only means no error has been recorded so far. The final
fixed-size verification happens after the callback returns, and the
public API also checks trailing bytes. Always check the public result
before exposing a decoded value. decode_into is nontransactional:
even a callback that commits values only on archive success may be
followed by a size or trailing-byte error. Decode into a separate
candidate when application state must remain unchanged on failure,
or discard/recover partial state.

The archive rejects recursive invocation of a custom type already in
the active custom call path, including through nested composites.
Size dependencies must also be acyclic. Concepts check detectable
declarations and signatures, not arbitrary callback template bodies:
some invalid operations fail only on instantiation. The library cannot
guarantee the safety, lifetime, termination, allocation behavior or
side effects of arbitrary user code. Respect the buffer and noexcept
contracts in the [API reference](api.md#type-constraints-and-guarantees).

### Performance and resource budgets

Prefer field registration when it describes the wire schema. It derives
size information and shares a single field list. It can also avoid
traversing validation-free fixed subtrees. Custom codecs add callback
execution during measurement, archive error state and local boundary
checks. Code size, stack usage, runtime and template instantiation work
can increase, depending on the schema and compiler. Neither a universal
slowdown nor a fixed resource penalty is implied.

When the representation permits, bite an existing array, tuple or
other composite as one operand rather than calling bite for each
element. This permits the ordinary composite measurement and encoding
paths to be reused. Do not copy a large array into a temporary just to
group operations; account for that storage and copying. Elementwise
processing is appropriate where each element needs conversion,
validation or a protocol-specific representation. The variable-length
example groups each present array into one archive operation instead.
For a separately supplied count, prefer `bite_elements` over repeated
per-element `bite` calls when the ordinary element representation suffices.

Keep all required range and size checks. Measure the actual schema on
the target if runtime, flash or stack budgets are important.
The [historical prototype study (#63)](https://github.com/teruyamato0731/bite-cpp/pull/63)
illustrates that bulk and per-element calls can differ substantially
for a particular schema and compiler; it does not establish a general
performance ratio. See [Benchmarks](benchmarks.md) for measurement methods.

## Common mistakes

| Mistake | Prefer |
| --- | --- |
| Returning fields by value or references to locals | Return a tuple of references to live fields |
| Registering both member and external fields | Choose exactly one form |
| Changing the enumerated fields during decode | Keep field identity and order stable |
| Reimplementing a simple field list in two callbacks | Use member or external field registration |
| Declaring size from sizeof(object), or assuming size_of selects a representation | Derive the actual wire size; choose the operand types explicitly |
| Taking the decode destination by value | Use `T&` for decode and `const T&` for encode |
| Using a decoded value after a failed archive operation | Check archive status, validate, then check the final public result |
| Narrowing an unchecked integer | Check the valid range before conversion |
| Different types or order in encode and decode | Define a shared wire contract and verify bytes and round trips |
| Passing the custom object itself to its archive | Pass its supported representation or constituent values |
| Treating bounded_size as an encoded length | Explicitly encode/decode the required count or discriminator |
| Encoding from changing input or state | Snapshot first; keep callbacks stable across measurement and writing |

For example, `decode(T value, auto& a) noexcept` can consume the
correct bytes while updating only a copy. Both public decode APIs can
then report success without updating the intended destination. Concepts
check callability, the return type and noexcept, not exact parameter
reference types or the callback's semantic effects. Follow the reference
signatures above and test decoded values, not only result status.

See the [complete programs and build instructions](../examples/README.md)
for runnable examples. See the [API reference](api.md) for public codec
operations, general type constraints and error definitions.
