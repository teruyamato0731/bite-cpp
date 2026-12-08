#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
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
  ThrowOnMove& operator=(ThrowOnMove&&) noexcept = default;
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
