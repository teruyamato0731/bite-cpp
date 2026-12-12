# Custom codecs

[Documentation](README.md) | [Usage](usage.md) | [API reference](api.md#custom-codecs)

## Contents

- [Choose the simplest schema](#choose-the-simplest-schema)
- [Define a custom codec](#define-a-custom-codec)
- [Declare the encoded size](#declare-the-encoded-size)
- [Use the archive](#use-the-archive)
- [Counting and preflight](#counting-and-preflight)
- [Decode safely](#decode-safely)
- [Performance and resource budgets](#performance-and-resource-budgets)
- [Common mistakes](#common-mistakes)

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
interface, or implementing an existing protocol with a different count
width. In some cases the codec can process values directly without
constructing a large intermediate representation object.

Use exactly one registration form for a type. See the [field registration
contract](api.md#user-defined-structs) and [schema selection](usage.md#define-a-schema).

## Define a custom codec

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
scope after the type definition but before any codec, concept or size
query that uses it. Normally put it in a shared header.

Both callbacks return `void` and must be `noexcept`. Use `constexpr`
when the operations support constant evaluation. The archive type is
deduced; do not depend on its internal name or try to copy it.

The same public functions are used as for field registration:
`encoded_size(value)` measures the actual wire size, `encode(value, output)`
writes to a caller-owned buffer, `decode<T>(input)` returns an owned
value, and `decode_into(input, value)` updates an existing object.
Always check the returned `std::expected`. Use static size constants
to select buffer capacity and send only the successfully encoded prefix.

For an encode-only type, omit the decode callback. It can still be used
in readable schemas and measured/encoded; decoding APIs do not accept
it on a writable path. The [API reference](api.md#custom-codecs) defines
the callback signatures and requirements.

## Declare the encoded size

Declare `using size = ...;` in the specialization. Prefer `size_of<T>`
when an existing valid readable schema provides the appropriate size
information; it avoids duplicating size arithmetic.

| Declaration | Use |
| --- | --- |
| `size_of<T>` | Derive fixed, bounded or unbounded size information from T |
| `fixed_size<N>` | Every successful encoding and decoding consumes exactly N bytes |
| `bounded_size<N>` | Successful operations consume at most N bytes |
| `unbounded_size` | No static maximum is declared; use runtime measurement and an application-defined buffer budget |

The size declaration is a constraint, not a wire representation.
For instance, `size_of<float>` specifies four bytes but does not require
the callback to bite a float. Encode and decode must independently agree
on the actual types, order and conditional fields.

The [variable-length example](../examples/custom_variable.cpp) uses
an 8-bit count followed by that many 16-bit samples in a fixed-capacity
array. A four-element capacity gives a nine-byte maximum, but two
samples consume only five bytes. Its custom representation is needed
because built-in dynamic sequences use a 16-bit count.

A fixed declaration is checked for exact consumption at successful
callback completion; a bounded declaration limits consumption without
requiring equality. An overrun or fixed underconsumption reports
`custom_size_mismatch`. During counting, an operand's own failure takes
precedence over checking the enclosing limit after successful measurement.
During I/O, the first effective physical or declared boundary wins
(declared boundary wins on a tie). See [error detection order](api.md#error-detection-order).

`fixed_size<0>` and `bounded_size<0>` both describe fixed zero-byte
values; they still execute custom validation when processed. Zero
bytes do not mean the callback can be skipped. Unbounded does not
remove physical limits or checked size arithmetic.

A bounded maximum is not a frame, a length prefix or an instruction to
skip unused bytes. Encode and decode must explicitly agree on how to
identify the actual end of the value. Use protocol framing outside bite
where appropriate. See [wire format](wire-format.md#custom-codecs).

## Use the archive

`a.bite(value)` processes a supported typed operand. You can write
`a.bite(x, y).bite(z)`, or an empty `a.bite()`; the archive is returned
by reference. Arguments are processed in order, with no raw byte
access, seeking or rewinding.

| Operation | Use |
| --- | --- |
| `if (a.bite(value))` | Read/write and check the archive before using a result |
| `if (!a) return;` | Stop your callback on the first error |
| `a.result()` | Inspect the current expected result and error offset |
| `a.fail()` | Report an application-specific invalid value at the current offset |

The first error is retained, including across later bite and fail calls.
After failure, subsequent typed operations do nothing. **Normal C++
argument evaluation and user code still execute.** For example,
`a.bite(compute_value())` calls compute_value even if a has failed.
Use an explicit branch or loop condition when further computation
depends on success.

The [validation example](../examples/custom_validation.cpp) checks
a decoded byte before assigning a duty cycle, and rejects an invalid
source before narrowing it to uint8_t. Its public API checks demonstrate
both invalid source and invalid wire errors.

## Counting and preflight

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

## Decode safely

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

Read and validate counts or discriminators before indexing, creating
payloads or using decoded values. Preserve object invariants as required
by its operations, and use live storage throughout the callback.
Where possible, decode into small locals, check the archive and validate
values before assigning. The variable-length example instead decodes
directly into fixed storage after checking capacity, without making a
second array.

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

## Performance and resource budgets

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
validation or a protocol-specific representation, as in the
variable-length example.

Keep all required range and size checks. Measure the actual schema on
the target if runtime, flash or stack budgets are important.
The [prototype measurements](benchmarks.md#custom-codec-study) illustrate
the difference between bulk and per-element processing; they are not
guarantees for other programs.

## Common mistakes

| Mistake | Prefer |
| --- | --- |
| Reimplementing a simple field list in two callbacks | Use member or external field registration |
| Declaring size from sizeof(object), or assuming size_of selects a representation | Derive the actual wire size; choose the operand types explicitly |
| Using a decoded value after a failed archive operation | Check archive status, validate, then check the final public result |
| Narrowing an unchecked integer | Check the valid range before conversion |
| Different types or order in encode and decode | Define a shared wire contract and verify bytes and round trips |
| Passing the custom object itself to its archive | Pass its supported representation or constituent values |
| Treating bounded_size as an encoded length | Explicitly encode/decode the required count or discriminator |
| Encoding from changing input or state | Snapshot first; keep callbacks stable across measurement and writing |

See the [complete programs and build instructions](../examples/README.md)
for runnable examples. The [API reference](api.md#custom-codecs) remains
the source of the formal contracts.
