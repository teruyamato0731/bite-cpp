#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace {

using Duplicate = std::variant<std::uint16_t, std::uint16_t>;
using Variable = std::variant<std::monostate, std::uint16_t, bool>;

struct Immovable {
  std::uint16_t value{};
  int omitted{42};
  Immovable() noexcept = default;
  Immovable(const Immovable&) = delete;
  Immovable(Immovable&&) = delete;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct ThrowOnMove {
  std::uint16_t value{};
  ThrowOnMove() noexcept = default;
  ThrowOnMove(ThrowOnMove&&) { throw 42; }
  auto operator=(ThrowOnMove&&) noexcept -> ThrowOnMove& = default;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

using Fixed = std::variant<std::uint16_t, ThrowOnMove>;
using Unequal = std::variant<std::monostate, ThrowOnMove>;

template <class V>
void make_valueless(V& dest) {
  dest.template emplace<0>();
  V source{std::in_place_index<1>};
  // A throwing move construction during type-changing move assignment
  // guarantees valueless_by_exception, unlike arbitrary throwing emplace.
  EXPECT_THROW(dest = std::move(source), int);
  ASSERT_TRUE(dest.valueless_by_exception());
}

struct Nested {
  std::optional<std::uint16_t> prefix;
  std::array<Fixed, 2> variants;
  Fixed suffix;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.variants, self.suffix);
  }
};

template <std::size_t>
using RepeatedMonostate = std::monostate;

template <std::size_t... I>
auto repeated_variant(std::index_sequence<I...>)
    -> std::variant<RepeatedMonostate<I>...>;

}  // namespace

TEST(VariantTest, DuplicateTypesUseIndexAndGoldenBytes) {
  std::array<std::byte, bite::fixed_encoded_size_v<Duplicate>> output{};
  for (const auto value : {Duplicate{std::in_place_index<0>, 0x1234},
                           Duplicate{std::in_place_index<1>, 0x1234}}) {
    const auto written = bite::encode(value, output);
    ASSERT_TRUE(written);
    EXPECT_EQ(*written, 3u);
    EXPECT_EQ(output, (std::array{static_cast<std::byte>(value.index()),
                                  std::byte{0x34}, std::byte{0x12}}));
    const auto decoded = bite::decode<Duplicate>(output);
    ASSERT_TRUE(decoded);
    EXPECT_EQ(*decoded, value);
  }
}

TEST(VariantTest, VariableSizeAlternativesAndTrailingBytes) {
  std::array<std::byte, bite::max_encoded_size_v<Variable>> output{};
  const std::array values{Variable{}, Variable{std::uint16_t{0x1234}},
                          Variable{true}};
  const std::array sizes{1u, 3u, 2u};
  for (std::size_t i = 0; i < values.size(); ++i) {
    output.fill(std::byte{0xAA});
    const auto size = bite::encoded_size(values[i]);
    const auto written = bite::encode(values[i], output);
    ASSERT_TRUE(size);
    ASSERT_TRUE(written);
    EXPECT_EQ(*size, sizes[i]);
    EXPECT_EQ(*written, *size);
    EXPECT_EQ(output[0], static_cast<std::byte>(i));
    const auto decoded =
        bite::decode<Variable>(std::span{output}.first(*written));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(*decoded, values[i]);
    if (*written < output.size()) {
      EXPECT_EQ(output[*written], std::byte{0xAA});
      const auto trailing = bite::decode<Variable>(output);
      ASSERT_FALSE(trailing);
      EXPECT_EQ(trailing.error(),
                (bite::error{bite::error_code::trailing_bytes, *written}));
    }
  }
}

TEST(VariantTest, Index255IsSupported) {
  using Value = decltype(repeated_variant(std::make_index_sequence<256>{}));
  static_assert(bite::fixed_encoded_size_v<Value> == 1);
  Value value{std::in_place_index<255>};
  std::array<std::byte, 1> output{};
  ASSERT_TRUE(bite::encode(value, output));
  EXPECT_EQ(output[0], std::byte{0xFF});
  Value dest{};
  ASSERT_TRUE(bite::decode_into(output, dest));
  EXPECT_EQ(dest.index(), 255u);
}

TEST(VariantTest, CapacityFailureLeavesOutputUntouched) {
  const std::tuple<bool, Variable, std::uint8_t> value{
      true, Variable{std::uint16_t{0x1234}}, 0xAB};
  std::array<std::byte, 7> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(value);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 5u);
  for (std::size_t n = 0; n < *size; ++n) {
    const auto result = bite::encode(value, std::span{output}.subspan(1, n));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::buffer_too_small, n}));
    EXPECT_EQ(output, original);
  }
}

TEST(VariantTest, MissingOrInvalidIndexPreservesDestination) {
  Duplicate value{std::in_place_index<1>, 0x1234};
  const auto missing = bite::decode_into({}, value);
  ASSERT_FALSE(missing);
  EXPECT_EQ(missing.error(),
            (bite::error{bite::error_code::unexpected_end, 0}));
  const auto invalid = bite::decode_into(std::array{std::byte{0xFF}}, value);
  ASSERT_FALSE(invalid);
  EXPECT_EQ(invalid.error(),
            (bite::error{bite::error_code::invalid_variant_index, 0}));
  EXPECT_EQ(value.index(), 1u);
  EXPECT_EQ(std::get<1>(value), 0x1234);
}

TEST(VariantTest, ReusesOrEmplacesImmovableAlternative) {
  std::variant<std::monostate, Immovable> value{std::in_place_index<1>};
  std::get<1>(value).omitted = 99;
  constexpr std::array input{std::byte{1}, std::byte{0x34}, std::byte{0x12}};
  ASSERT_TRUE(bite::decode_into(input, value));
  EXPECT_EQ(std::get<1>(value).value, 0x1234);
  EXPECT_EQ(std::get<1>(value).omitted, 99);
  ASSERT_TRUE(bite::decode_into(std::array{std::byte{0}}, value));
  ASSERT_TRUE(bite::decode_into(input, value));
  EXPECT_EQ(std::get<1>(value).value, 0x1234);
  EXPECT_EQ(std::get<1>(value).omitted, 42);
}

TEST(VariantTest, ChangedIndexAndPartialPayloadRemainOnFailure) {
  using Value = std::variant<std::monostate, std::tuple<std::uint16_t, bool>>;
  Value value{};
  constexpr std::array invalid{std::byte{1}, std::byte{0x34}, std::byte{0x12},
                               std::byte{2}};
  const auto result = bite::decode_into(invalid, value);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 3}));
  ASSERT_EQ(value.index(), 1u);
  EXPECT_EQ(std::get<0>(std::get<1>(value)), 0x1234);
  EXPECT_FALSE(std::get<1>(std::get<1>(value)));
  const auto returned = bite::decode<Value>(invalid);
  ASSERT_FALSE(returned);
  EXPECT_EQ(returned.error(), result.error());
  ASSERT_TRUE(bite::decode_into(std::array{std::byte{0}}, value));
  const auto short_input = bite::decode_into(std::array{std::byte{1}}, value);
  ASSERT_FALSE(short_input);
  EXPECT_EQ(short_input.error(),
            (bite::error{bite::error_code::unexpected_end, 1}));
  EXPECT_EQ(value.index(), 1u);
}

TEST(VariantTest, NestedInvalidIndexReportsWireOffset) {
  std::pair<bool, Variable> value{false, Variable{true}};
  constexpr std::array input{std::byte{1}, std::byte{3}, std::byte{0xAA}};
  const auto result = bite::decode_into(input, value);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(),
            (bite::error{bite::error_code::invalid_variant_index, 1}));
  EXPECT_TRUE(value.first);
  EXPECT_EQ(value.second, Variable{true});
}

TEST(VariantTest, FixedVariantValuelessPrecedesCapacityAndWritesNothing) {
  static_assert(bite::fixed_encoded_size_v<Fixed> == 3);
  Fixed value{};
  make_valueless(value);
  ASSERT_TRUE(value.valueless_by_exception());
  const auto size = bite::encoded_size(value);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::valueless_variant, 0}));
  std::array<std::byte, 3> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  for (std::size_t n = 0; n <= output.size(); ++n) {
    const auto encoded = bite::encode(value, std::span{output}.first(n));
    ASSERT_FALSE(encoded);
    EXPECT_EQ(encoded.error(), size.error());
    EXPECT_EQ(output, original);
  }
  ASSERT_TRUE(bite::decode_into(
      std::array{std::byte{0}, std::byte{0x34}, std::byte{0x12}}, value));
  EXPECT_EQ(std::get<0>(value), 0x1234);
}

TEST(VariantTest, VariableVariantValuelessAndInactivePayload) {
  std::optional<Unequal> value{std::in_place};
  make_valueless(*value);
  ASSERT_TRUE(value->valueless_by_exception());
  const auto size = bite::encoded_size(value);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::valueless_variant, 1}));
  std::array<std::byte, 4> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto result = bite::encode(value, output);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(), size.error());
  EXPECT_EQ(output, original);
  value.reset();
  ASSERT_TRUE(bite::encode(value, output));
  EXPECT_EQ(output[0], std::byte{0});
}

TEST(VariantTest, NestedValuelessUsesActualPrefixAndFirstError) {
  Nested value{};
  value.prefix = 0x1234;
  make_valueless(value.variants[1]);
  make_valueless(value.suffix);
  ASSERT_TRUE(value.variants[1].valueless_by_exception());
  ASSERT_TRUE(value.suffix.valueless_by_exception());
  std::array<std::byte, bite::max_encoded_size_v<Nested>> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  for (const auto offset : {6u, 4u}) {
    const auto size = bite::encoded_size(value);
    ASSERT_FALSE(size);
    EXPECT_EQ(size.error(),
              (bite::error{bite::error_code::valueless_variant, offset}));
    const auto result = bite::encode(value, output);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), size.error());
    EXPECT_EQ(output, original);
    value.prefix.reset();
  }
}

TEST(VariantTest, FixedNestedSchemaChecksValuelessBeforeWriting) {
  std::tuple<std::uint16_t, std::array<Fixed, 1>> value{};
  static_assert(bite::fixed_encoded_size_v<decltype(value)> == 5);
  auto& nested = std::get<1>(value)[0];
  make_valueless(nested);
  ASSERT_TRUE(nested.valueless_by_exception());
  std::array<std::byte, 5> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(value);
  const auto encoded = bite::encode(value, output);
  ASSERT_FALSE(size);
  ASSERT_FALSE(encoded);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::valueless_variant, 2}));
  EXPECT_EQ(encoded.error(), size.error());
  EXPECT_EQ(output, original);
}

namespace {

using Choice = std::variant<std::monostate, std::optional<Duplicate>,
                            std::tuple<std::uint8_t, bool>>;
using Item = std::optional<Choice>;

struct MixedPacket {
  std::uint8_t prefix{};
  std::array<Item, 2> items{};
  bool suffix{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.items, self.suffix);
  }

  friend auto operator==(const MixedPacket&, const MixedPacket&)
      -> bool = default;
};

static_assert(bite::max_encoded_size_v<Item> == 6);
static_assert(bite::max_encoded_size_v<MixedPacket> == 14);
static_assert(!bite::is_fixed_size_v<MixedPacket>);
static_assert(bite::is_bounded_size_v<MixedPacket>);

struct ItemCase {
  Item value;
  std::array<std::byte, 6> bytes;
  std::size_t size;
};

struct Counted {
  std::uint16_t value{};
  mutable unsigned calls{};

  auto bite_fields(this auto& self) noexcept {
    ++self.calls;
    return std::tie(self.value);
  }
};

}  // namespace

TEST(BoundedSchemaTest, AllStatePairsAndBufferBoundaries) {
  // Independent wire fixtures for every active path, including both
  // indices of the duplicate-type inner variant.
  using std::byte;
  const std::array cases{
      ItemCase{std::nullopt, {byte{0}}, 1},
      ItemCase{Choice{}, {byte{1}, byte{0}}, 2},
      ItemCase{Choice{std::in_place_index<1>}, {byte{1}, byte{1}, byte{0}}, 3},
      ItemCase{Choice{std::in_place_index<1>,
                      Duplicate{std::in_place_index<0>, 0x1234}},
               {byte{1}, byte{1}, byte{1}, byte{0}, byte{0x34}, byte{0x12}},
               6},
      ItemCase{Choice{std::in_place_index<1>,
                      Duplicate{std::in_place_index<1>, 0x5678}},
               {byte{1}, byte{1}, byte{1}, byte{1}, byte{0x78}, byte{0x56}},
               6},
      ItemCase{Choice{std::in_place_index<2>, std::uint8_t{0x56}, true},
               {byte{1}, byte{2}, byte{0x56}, byte{1}},
               4},
  };

  constexpr auto maximum = bite::max_encoded_size_v<MixedPacket>;
  for (std::size_t i = 0; i < cases.size(); ++i) {
    SCOPED_TRACE(i);
    for (std::size_t j = 0; j < cases.size(); ++j) {
      SCOPED_TRACE(j);
      const auto& a = cases[i];
      const auto& b = cases[j];
      const MixedPacket value{0xAB, {a.value, b.value}, true};
      const auto size = a.size + b.size + 2;

      std::array<byte, maximum + 2> output{};
      output.fill(byte{0xAA});
      const auto original = output;
      auto expected = original;
      expected[1] = byte{0xAB};
      for (std::size_t k = 0; k < a.size; ++k) {
        expected[2 + k] = a.bytes[k];
      }
      for (std::size_t k = 0; k < b.size; ++k) {
        expected[2 + a.size + k] = b.bytes[k];
      }
      expected[size] = byte{1};

      const auto measured = bite::encoded_size(value);
      ASSERT_TRUE(measured);
      EXPECT_EQ(*measured, size);
      EXPECT_LE(*measured, maximum);

      const auto input = std::span{expected}.subspan(1, size);
      for (std::size_t n = 0; n < size; ++n) {
        SCOPED_TRACE(n);
        const auto encoded =
            bite::encode(value, std::span{output}.subspan(1, n));
        ASSERT_FALSE(encoded);
        EXPECT_EQ(encoded.error(),
                  (bite::error{bite::error_code::buffer_too_small, n}));
        EXPECT_EQ(output, original);

        const auto decoded = bite::decode<MixedPacket>(input.first(n));
        MixedPacket dest{};
        const auto into = bite::decode_into(input.first(n), dest);
        ASSERT_FALSE(decoded);
        ASSERT_FALSE(into);
        EXPECT_EQ(decoded.error(),
                  (bite::error{bite::error_code::unexpected_end, n}));
        EXPECT_EQ(into.error(), decoded.error());
      }

      const auto encoded =
          bite::encode(value, std::span{output}.subspan(1, maximum));
      ASSERT_TRUE(encoded);
      EXPECT_EQ(*encoded, *measured);
      EXPECT_EQ(output, expected);
      output = original;
      const auto exact =
          bite::encode(value, std::span{output}.subspan(1, size));
      ASSERT_TRUE(exact);
      EXPECT_EQ(*exact, size);
      EXPECT_EQ(output, expected);

      const auto decoded = bite::decode<MixedPacket>(input);
      ASSERT_TRUE(decoded);
      EXPECT_EQ(*decoded, value);
      MixedPacket dest{0xFF, {cases.back().value, cases.back().value}, false};
      ASSERT_TRUE(bite::decode_into(input, dest));
      EXPECT_EQ(dest, value);

      const auto extra = std::span{expected}.subspan(1, size + 1);
      const auto trailing = bite::decode<MixedPacket>(extra);
      dest = {};
      const auto into = bite::decode_into(extra, dest);
      ASSERT_FALSE(trailing);
      ASSERT_FALSE(into);
      EXPECT_EQ(trailing.error(),
                (bite::error{bite::error_code::trailing_bytes, size}));
      EXPECT_EQ(into.error(), trailing.error());
      EXPECT_EQ(dest, value);
    }
  }
}

TEST(BoundedSchemaTest, NestedInvalidTagsAndWireOrder) {
  using bite::error_code;
  using std::byte;
  constexpr std::array valid{byte{0xAB}, byte{1},    byte{1},    byte{1},
                             byte{1},    byte{0x34}, byte{0x12}, byte{1},
                             byte{2},    byte{0x56}, byte{1},    byte{0}};
  constexpr std::array errors{
      bite::error{error_code::invalid_bool, 1},
      bite::error{error_code::invalid_variant_index, 2},
      bite::error{error_code::invalid_bool, 3},
      bite::error{error_code::invalid_variant_index, 4},
      bite::error{error_code::invalid_bool, 7},
      bite::error{error_code::invalid_variant_index, 8},
      bite::error{error_code::invalid_bool, 10},
      bite::error{error_code::invalid_bool, 11},
  };
  for (const auto error : errors) {
    SCOPED_TRACE(error.offset);
    auto input = valid;
    input[error.offset] = byte{0xFF};
    input.back() = byte{0xFF};
    for (const auto n : {error.offset + 1, input.size()}) {
      const auto prefix = std::span{input}.first(n);
      MixedPacket dest{};
      const auto into = bite::decode_into(prefix, dest);
      const auto decoded = bite::decode<MixedPacket>(prefix);
      ASSERT_FALSE(into);
      ASSERT_FALSE(decoded);
      EXPECT_EQ(into.error(), error);
      EXPECT_EQ(decoded.error(), error);
    }
  }
}

TEST(BoundedSchemaTest, PartialUpdateAcrossNestedLifetimeChanges) {
  using std::byte;
  constexpr std::array input{byte{0xAB}, byte{1},    byte{1},    byte{1},
                             byte{1},    byte{0x34}, byte{0x12}, byte{1},
                             byte{2},    byte{0x56}, byte{2},    byte{0}};
  MixedPacket dest{
      0xFF,
      {std::nullopt, Choice{std::in_place_index<2>, std::uint8_t{0xEE}, true}},
      true};
  const auto result = bite::decode_into(input, dest);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 10}));
  EXPECT_EQ(dest.prefix, 0xAB);
  ASSERT_TRUE(dest.items[0]);
  ASSERT_EQ(dest.items[0]->index(), 1u);
  const auto& payload = std::get<1>(*dest.items[0]);
  ASSERT_TRUE(payload);
  ASSERT_EQ(payload->index(), 1u);
  EXPECT_EQ(std::get<1>(*payload), 0x1234);
  ASSERT_TRUE(dest.items[1]);
  ASSERT_EQ(dest.items[1]->index(), 2u);
  EXPECT_EQ(std::get<2>(*dest.items[1]),
            (std::tuple<std::uint8_t, bool>{0x56, true}));
  EXPECT_TRUE(dest.suffix);
}

TEST(BoundedSchemaTest, PreflightSkipsFixedSubtrees) {
  std::tuple<std::array<Counted, 2>, std::optional<Duplicate>> value{};
  std::get<1>(value).emplace(std::in_place_index<1>, 0x1234);
  auto& fields = std::get<0>(value);
  const auto size = bite::encoded_size(value);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 8u);
  std::array<std::byte, 8> output{};
  const auto short_output = bite::encode(value, std::span{output}.first(7));
  ASSERT_FALSE(short_output);
  EXPECT_EQ(short_output.error(),
            (bite::error{bite::error_code::buffer_too_small, 7}));
  EXPECT_EQ(fields[0].calls, 0u);
  EXPECT_EQ(fields[1].calls, 0u);
  const auto encoded = bite::encode(value, output);
  ASSERT_TRUE(encoded);
  EXPECT_EQ(*encoded, *size);
  EXPECT_EQ(fields[0].calls, 1u);
  EXPECT_EQ(fields[1].calls, 1u);
}

TEST(BoundedSchemaTest, FixedVariantInsideActiveVariant) {
  using Outer = std::variant<std::array<std::byte, 3>, Fixed>;
  using Value = std::tuple<std::uint8_t, Outer>;
  static_assert(bite::fixed_encoded_size_v<Value> == 5);
  static_assert(bite::max_encoded_size_v<Value> == 5);
  Value value{};
  auto& outer = std::get<1>(value);
  outer.emplace<1>();
  make_valueless(std::get<1>(outer));
  ASSERT_TRUE(std::get<1>(outer).valueless_by_exception());
  ASSERT_FALSE(outer.valueless_by_exception());

  std::array<std::byte, 5> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(value);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::valueless_variant, 2}));
  for (std::size_t n = 0; n <= output.size(); ++n) {
    const auto encoded = bite::encode(value, std::span{output}.first(n));
    ASSERT_FALSE(encoded);
    EXPECT_EQ(encoded.error(), size.error());
    EXPECT_EQ(output, original);
  }

  outer.emplace<0>();
  const auto recovered = bite::encoded_size(value);
  ASSERT_TRUE(recovered);
  EXPECT_EQ(*recovered, output.size());
  const auto encoded = bite::encode(value, output);
  ASSERT_TRUE(encoded);
  EXPECT_EQ(*encoded, *recovered);
}

TEST(RuntimeSizeTest, CheckedTraversalPreservesErrorOrder) {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  std::tuple<std::uint16_t, Fixed> value{};
  auto& variant = std::get<1>(value);
  make_valueless(variant);
  ASSERT_TRUE(variant.valueless_by_exception());

  // The first field fails before the invalid variant can be visited.
  std::size_t offset = maximum - 1;
  const auto first = bite::detail::measure_value<true>(value, offset);
  ASSERT_FALSE(first);
  EXPECT_EQ(first.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 1}));
  EXPECT_EQ(offset, maximum - 1);

  // Once the prefix fits, report the valueless state before its index
  // byte could overflow.
  offset = maximum - 2;
  const auto second = bite::detail::measure_value<true>(value, offset);
  ASSERT_FALSE(second);
  EXPECT_EQ(second.error(),
            (bite::error{bite::error_code::valueless_variant, maximum}));
  EXPECT_EQ(offset, maximum);
}
