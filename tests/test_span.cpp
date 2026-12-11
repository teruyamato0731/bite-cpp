#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

namespace {

struct Packet {
  std::uint8_t prefix;
  std::span<std::uint16_t, 2> samples;
  bool suffix;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.samples, self.suffix);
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

}  // namespace

TEST(SpanTest, WireEquivalentToArrayAndWritesThrough) {
  const std::array<std::uint16_t, 2> source{0x1234, 0x5678};
  const std::span view{source};
  constexpr std::array expected{std::byte{0x34}, std::byte{0x12},
                                std::byte{0x78}, std::byte{0x56}};
  std::array<std::byte, 4> output{};
  const auto size = bite::encoded_size(view);
  const auto written = bite::encode(view, output);
  ASSERT_TRUE(size);
  ASSERT_TRUE(written);
  EXPECT_EQ(*size, expected.size());
  EXPECT_EQ(*written, *size);
  EXPECT_EQ(output, expected);

  std::array<std::uint16_t, 4> storage{0xAAAA, 0, 0, 0xBBBB};
  auto dest = std::span{storage}.subspan<1, 2>();
  auto* const original = dest.data();
  ASSERT_TRUE(bite::decode_into(output, dest));
  EXPECT_EQ(dest.data(), original);
  EXPECT_EQ(storage,
            (std::array<std::uint16_t, 4>{0xAAAA, 0x1234, 0x5678, 0xBBBB}));
  const auto array = bite::decode<std::array<std::uint16_t, 2>>(output);
  ASSERT_TRUE(array);
  EXPECT_EQ(*array, source);
  ASSERT_TRUE(bite::encode(source, output));
  EXPECT_EQ(output, expected);
}

TEST(SpanTest, EmptySpanConsumesNoBytes) {
  std::span<std::uint16_t, 0> empty;
  std::array output{std::byte{0xAA}};
  const auto size = bite::encoded_size(empty);
  const auto written = bite::encode(empty, output);
  ASSERT_TRUE(size);
  ASSERT_TRUE(written);
  EXPECT_EQ(*size, 0u);
  EXPECT_EQ(*written, 0u);
  EXPECT_EQ(output[0], std::byte{0xAA});
  ASSERT_TRUE(bite::decode_into({}, empty));
  const auto trailing = bite::decode_into(output, empty);
  ASSERT_FALSE(trailing);
  EXPECT_EQ(trailing.error(),
            (bite::error{bite::error_code::trailing_bytes, 0}));
}

TEST(SpanTest, NestedSchemaErrorsAndPartialUpdate) {
  std::array<std::uint16_t, 2> storage{0xAAAA, 0xBBBB};
  Packet dest{0, std::span{storage}, false};
  constexpr std::array expected{std::byte{0xAB}, std::byte{0x34},
                                std::byte{0x12}, std::byte{0x78},
                                std::byte{0x56}, std::byte{1}};
  std::array<std::byte, expected.size()> output{};
  const auto* const binding = dest.samples.data();
  ASSERT_TRUE(bite::decode_into(expected, dest));
  EXPECT_EQ(dest.samples.data(), binding);
  ASSERT_TRUE(bite::encode(dest, output));
  EXPECT_EQ(output, expected);
  for (std::size_t n = 0; n < expected.size(); ++n) {
    storage = {0xAAAA, 0xBBBB};
    dest.prefix = 0;
    dest.suffix = false;
    const auto result = bite::decode_into(std::span{expected}.first(n), dest);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::unexpected_end, n}));
    EXPECT_EQ(dest.prefix, n >= 1 ? 0xAB : 0);
    EXPECT_EQ(storage[0], n >= 3 ? 0x1234 : 0xAAAA);
    EXPECT_EQ(storage[1], n >= 5 ? 0x5678 : 0xBBBB);
    EXPECT_FALSE(dest.suffix);
    EXPECT_EQ(dest.samples.data(), binding);
  }
  auto invalid = expected;
  invalid.back() = std::byte{2};
  const auto bad = bite::decode_into(invalid, dest);
  ASSERT_FALSE(bad);
  EXPECT_EQ(bad.error(), (bite::error{bite::error_code::invalid_bool, 5}));
  EXPECT_FALSE(dest.suffix);
  EXPECT_EQ(dest.samples.data(), binding);
}

TEST(SpanTest, VariableElementsAndBufferBoundaries) {
  using Element = std::optional<std::uint16_t>;
  const std::array<Element, 2> source{std::nullopt, Element{0x1234}};
  const std::span view{source};
  std::array<std::byte, bite::max_encoded_size_v<decltype(view)>> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(view);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 4u);
  for (std::size_t n = 0; n < *size; ++n) {
    const auto written = bite::encode(view, std::span{output}.first(n));
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(),
              (bite::error{bite::error_code::buffer_too_small, n}));
    EXPECT_EQ(output, original);
  }
  const auto written = bite::encode(view, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, *size);
  EXPECT_EQ(output,
            (std::array{std::byte{0}, std::byte{1}, std::byte{0x34},
                        std::byte{0x12}, std::byte{0xAA}, std::byte{0xAA}}));
  std::array<Element, 2> storage{Element{42}, std::nullopt};
  std::span dest{storage};
  const auto extra = bite::decode_into(output, dest);
  ASSERT_FALSE(extra);
  EXPECT_EQ(extra.error(), (bite::error{bite::error_code::trailing_bytes, 4}));
  EXPECT_EQ(storage, source);
  for (std::size_t n = 0; n < *size; ++n) {
    const auto short_input =
        bite::decode_into(std::span{output}.first(n), dest);
    ASSERT_FALSE(short_input);
    EXPECT_EQ(short_input.error(),
              (bite::error{bite::error_code::unexpected_end, n}));
  }
  output[1] = std::byte{2};
  storage = {Element{42}, Element{43}};
  const auto bad = bite::decode_into(std::span{output}.first(*size), dest);
  ASSERT_FALSE(bad);
  EXPECT_EQ(bad.error(), (bite::error{bite::error_code::invalid_bool, 1}));
  EXPECT_FALSE(storage[0]);
  EXPECT_EQ(storage[1], Element{43});
  output[1] = std::byte{1};
  ASSERT_TRUE(bite::decode_into(std::span{output}.first(*size), dest));
  EXPECT_EQ(storage, source);
}

TEST(SpanTest, BorrowedOptionalAndVariantAreEncodable) {
  const std::array<std::uint16_t, 2> values{0x1234, 0x5678};
  using View = std::span<const std::uint16_t, 2>;
  using Owned = std::array<std::uint16_t, 2>;
  using Borrowed = std::variant<std::monostate, std::optional<View>>;
  const Borrowed source{std::in_place_index<1>, View{values}};
  std::array<std::byte, bite::max_encoded_size_v<Borrowed>> output{};
  const auto size = bite::encoded_size(source);
  const auto written = bite::encode(source, output);
  ASSERT_TRUE(size);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, *size);
  EXPECT_EQ(output,
            (std::array{std::byte{1}, std::byte{1}, std::byte{0x34},
                        std::byte{0x12}, std::byte{0x78}, std::byte{0x56}}));
  using Receiver = std::variant<std::monostate, std::optional<Owned>>;
  const auto result = bite::decode<Receiver>(output);
  ASSERT_TRUE(result);
  ASSERT_EQ(result->index(), 1u);
  EXPECT_EQ(std::get<1>(*result), std::optional<Owned>{values});
}

TEST(SpanTest, FixedVariantElementsStillRequirePreflight) {
  using Element = std::variant<std::uint16_t, ThrowOnMove>;
  std::array<Element, 2> values{};
  Element source{std::in_place_index<1>};
  EXPECT_THROW(values[1] = std::move(source), int);
  ASSERT_TRUE(values[1].valueless_by_exception());
  const std::span view{values};
  static_assert(bite::fixed_encoded_size_v<decltype(view)> == 6);
  std::array<std::byte, 6> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(view);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::valueless_variant, 3}));
  for (std::size_t n = 0; n <= output.size(); ++n) {
    const auto written = bite::encode(view, std::span{output}.first(n));
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(), size.error());
    EXPECT_EQ(output, original);
  }
}

TEST(SpanTest, NestedSpansAndOrdinaryVariantElements) {
  using Element = std::variant<std::monostate, std::uint16_t>;
  std::array<Element, 2> first{Element{std::uint16_t{0x1234}}, Element{}};
  std::array<Element, 2> second{Element{}, Element{}};
  std::array views{std::span{first}, std::span{second}};
  auto dest = std::span{views};
  constexpr std::array input{std::byte{0},    std::byte{1}, std::byte{0x78},
                             std::byte{0x56}, std::byte{1}, std::byte{0x34},
                             std::byte{0x12}, std::byte{0}};
  ASSERT_TRUE(bite::decode_into(input, dest));
  EXPECT_EQ(first[0], Element{});
  EXPECT_EQ(first[1], Element{std::uint16_t{0x5678}});
  EXPECT_EQ(second[0], Element{std::uint16_t{0x1234}});
  EXPECT_EQ(second[1], Element{});
  EXPECT_EQ(views[0].data(), first.data());
  EXPECT_EQ(views[1].data(), second.data());
  std::array<std::byte, bite::max_encoded_size_v<decltype(dest)>> output{};
  const auto written = bite::encode(dest, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, input.size());
  for (std::size_t i = 0; i < input.size(); ++i) {
    EXPECT_EQ(output[i], input[i]);
  }
}

namespace {

struct DynamicPacket {
  std::uint8_t prefix;
  std::span<std::uint16_t> samples;
  bool suffix;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.samples, self.suffix);
  }
};

struct CountedElement {
  std::uint16_t value{};
  mutable unsigned calls{};
  auto bite_fields() noexcept { return std::tie(value); }
  auto bite_fields() const noexcept {
    ++calls;
    return std::tie(value);
  }
};

}  // namespace

TEST(DynamicSpanTest, CountPrefixAndExactDestination) {
  const std::array<std::uint16_t, 2> source{0x1234, 0x5678};
  const std::span<const std::uint16_t> view{source};
  constexpr std::array expected{std::byte{2},    std::byte{0},
                                std::byte{0x34}, std::byte{0x12},
                                std::byte{0x78}, std::byte{0x56}};
  std::array<std::byte, 7> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(view);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, expected.size());
  for (std::size_t n = 0; n < *size; ++n) {
    const auto result = bite::encode(view, std::span{output}.first(n));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::buffer_too_small, n}));
    EXPECT_EQ(output, original);
  }
  const auto written = bite::encode(view, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, *size);
  for (std::size_t i = 0; i < expected.size(); ++i) {
    EXPECT_EQ(output[i], expected[i]);
  }
  EXPECT_EQ(output.back(), std::byte{0xAA});

  std::array<std::uint16_t, 4> storage{1, 0, 0, 4};
  auto dest = std::span<std::uint16_t>{storage}.subspan(1, 2);
  const auto binding = dest.data();
  ASSERT_TRUE(bite::decode_into(expected, dest));
  EXPECT_EQ(storage, (std::array<std::uint16_t, 4>{1, 0x1234, 0x5678, 4}));
  EXPECT_EQ(dest.data(), binding);
  EXPECT_EQ(dest.size(), 2u);
  const auto trailing = bite::decode_into(output, dest);
  ASSERT_FALSE(trailing);
  EXPECT_EQ(trailing.error(),
            (bite::error{bite::error_code::trailing_bytes, 6}));

  for (std::size_t n : {0u, 1u, 3u, 4u}) {
    const auto before = storage;
    auto wrong = std::span<std::uint16_t>{storage}.first(n);
    const auto mismatch = bite::decode_into(expected, wrong);
    ASSERT_FALSE(mismatch);
    EXPECT_EQ(mismatch.error(),
              (bite::error{bite::error_code::sequence_count_mismatch, 0}));
    EXPECT_EQ(storage, before);
    EXPECT_EQ(wrong.size(), n);
    EXPECT_EQ(wrong.data(), storage.data());
  }
}

TEST(DynamicSpanTest, EmptyAndZeroByteElements) {
  std::span<std::uint16_t> empty;
  constexpr std::array empty_bytes{std::byte{0}, std::byte{0}};
  std::array<std::byte, 2> output{};
  const auto empty_size = bite::encoded_size(empty);
  ASSERT_TRUE(empty_size);
  EXPECT_EQ(*empty_size, 2u);
  ASSERT_TRUE(bite::encode(empty, output));
  EXPECT_EQ(output, empty_bytes);
  ASSERT_TRUE(bite::decode_into(empty_bytes, empty));

  std::array<std::monostate, 3> storage{};
  std::span<std::monostate> view{storage};
  const auto zero_size = bite::encoded_size(view);
  ASSERT_TRUE(zero_size);
  EXPECT_EQ(*zero_size, 2u);
  ASSERT_TRUE(bite::encode(view, output));
  EXPECT_EQ(output, (std::array{std::byte{3}, std::byte{0}}));
  ASSERT_TRUE(bite::decode_into(output, view));
  auto wrong = view.first(2);
  const auto mismatch = bite::decode_into(output, wrong);
  ASSERT_FALSE(mismatch);
  EXPECT_EQ(mismatch.error(),
            (bite::error{bite::error_code::sequence_count_mismatch, 0}));
  using Packet = std::tuple<bool, std::span<std::monostate>>;
  const Packet packet{true, view};
  static_assert(bite::fixed_encoded_size_v<Packet> == 3);
  std::array<std::byte, 3> nested{};
  ASSERT_TRUE(bite::encode(packet, nested));
  EXPECT_EQ(nested, (std::array{std::byte{1}, std::byte{3}, std::byte{0}}));
}

TEST(DynamicSpanTest, NestedOffsetsAndPartialUpdate) {
  constexpr std::array input{std::byte{0xAB}, std::byte{2},    std::byte{0},
                             std::byte{0x34}, std::byte{0x12}, std::byte{0x78},
                             std::byte{0x56}, std::byte{1}};
  std::array<std::uint16_t, 2> storage{};
  DynamicPacket dest{0, storage, false};
  for (std::size_t n = 0; n < input.size(); ++n) {
    storage = {0xAAAA, 0xBBBB};
    dest.prefix = 0;
    dest.suffix = false;
    const auto result = bite::decode_into(std::span{input}.first(n), dest);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::unexpected_end, n}));
    EXPECT_EQ(dest.prefix, n >= 1 ? 0xAB : 0);
    EXPECT_EQ(storage[0], n >= 5 ? 0x1234 : 0xAAAA);
    EXPECT_EQ(storage[1], n >= 7 ? 0x5678 : 0xBBBB);
    EXPECT_FALSE(dest.suffix);
  }
  auto invalid = input;
  for (std::size_t i = 1; i < 3; ++i) {
    invalid[i] = std::byte{0xFF};
  }
  storage = {0xAAAA, 0xBBBB};
  dest.prefix = 0;
  const auto mismatch = bite::decode_into(invalid, dest);
  ASSERT_FALSE(mismatch);
  EXPECT_EQ(mismatch.error(),
            (bite::error{bite::error_code::sequence_count_mismatch, 1}));
  EXPECT_EQ(dest.prefix, 0xAB);
  EXPECT_EQ(storage, (std::array<std::uint16_t, 2>{0xAAAA, 0xBBBB}));
  invalid = input;
  invalid.back() = std::byte{2};
  const auto bad = bite::decode_into(invalid, dest);
  ASSERT_FALSE(bad);
  EXPECT_EQ(bad.error(), (bite::error{bite::error_code::invalid_bool, 7}));
  ASSERT_TRUE(bite::decode_into(input, dest));
  std::array<std::byte, input.size()> output{};
  ASSERT_TRUE(bite::encode(dest, output));
  EXPECT_EQ(output, input);
  EXPECT_EQ(dest.samples.data(), storage.data());
}

TEST(DynamicSpanTest, VariableElementsAndMalformedPayload) {
  using Element = std::optional<std::uint16_t>;
  const std::array<Element, 2> source{std::nullopt, Element{0x1234}};
  const std::span<const Element> view{source};
  constexpr std::array expected{std::byte{2}, std::byte{0},    std::byte{0},
                                std::byte{1}, std::byte{0x34}, std::byte{0x12}};
  std::array<std::byte, expected.size()> output{};
  const auto size = bite::encoded_size(view);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, expected.size());
  ASSERT_TRUE(bite::encode(view, output));
  EXPECT_EQ(output, expected);
  std::array<Element, 2> storage{Element{42}, Element{43}};
  std::span<Element> dest{storage};
  output[3] = std::byte{2};
  const auto bad = bite::decode_into(output, dest);
  ASSERT_FALSE(bad);
  EXPECT_EQ(bad.error(), (bite::error{bite::error_code::invalid_bool, 3}));
  EXPECT_FALSE(storage[0]);
  EXPECT_EQ(storage[1], Element{43});
  ASSERT_TRUE(bite::decode_into(expected, dest));
  EXPECT_EQ(storage, source);
}

TEST(DynamicSpanTest, NestedViewsAndBorrowedAlternatives) {
  std::array<std::uint16_t, 1> first{0x1234};
  std::array<std::uint16_t, 0> second{};
  std::array views{std::span<std::uint16_t>{first},
                   std::span<std::uint16_t>{second}};
  std::span<std::span<std::uint16_t>> view{views};
  constexpr std::array expected{std::byte{2}, std::byte{0},    std::byte{1},
                                std::byte{0}, std::byte{0x34}, std::byte{0x12},
                                std::byte{0}, std::byte{0}};
  std::array<std::byte, expected.size()> output{};
  ASSERT_TRUE(bite::encode(view, output));
  EXPECT_EQ(output, expected);
  first[0] = 0;
  ASSERT_TRUE(bite::decode_into(expected, view));
  EXPECT_EQ(first[0], 0x1234);
  EXPECT_EQ(views[0].data(), first.data());
  EXPECT_EQ(views[1].size(), 0u);

  using Borrowed = std::variant<std::monostate, std::optional<decltype(view)>>;
  const Borrowed value{std::in_place_index<1>, view};
  const auto size = bite::encoded_size(value);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, expected.size() + 2);
  std::array<std::byte, expected.size() + 2> nested{};
  ASSERT_TRUE(bite::encode(value, nested));
  EXPECT_EQ(nested[0], std::byte{1});
  EXPECT_EQ(nested[1], std::byte{1});
  for (std::size_t i = 0; i < expected.size(); ++i) {
    EXPECT_EQ(nested[i + 2], expected[i]);
  }
}

TEST(DynamicSpanTest, FixedWidthMeasurementSkipsElements) {
  std::array<CountedElement, 2> values{};
  const std::span<const CountedElement> view{values};
  const auto size = bite::encoded_size(view);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 6u);
  std::array<std::byte, 6> output{};
  const auto short_result = bite::encode(view, std::span{output}.first(5));
  ASSERT_FALSE(short_result);
  EXPECT_EQ(values[0].calls, 0u);
  EXPECT_EQ(values[1].calls, 0u);
  ASSERT_TRUE(bite::encode(view, output));
  EXPECT_EQ(values[0].calls, 1u);
  EXPECT_EQ(values[1].calls, 1u);
}

TEST(DynamicSpanTest, ValuelessElementFailsBeforeWriting) {
  using Element = std::variant<std::uint16_t, ThrowOnMove>;
  std::array<Element, 2> values{};
  Element source{std::in_place_index<1>};
  EXPECT_THROW(values[1] = std::move(source), int);
  ASSERT_TRUE(values[1].valueless_by_exception());
  const std::span<const Element> view{values};
  std::array<std::byte, 8> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(view);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::valueless_variant, 5}));
  for (std::size_t n = 0; n <= output.size(); ++n) {
    const auto result = bite::encode(view, std::span{output}.first(n));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), size.error());
    EXPECT_EQ(output, original);
  }
}

TEST(DynamicSpanTest, CountAndArithmeticLimitsWithoutFakeViews) {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  constexpr auto count_max = std::numeric_limits<std::uint16_t>::max();
  EXPECT_TRUE(bite::detail::validate_sequence_count(0, 7));
  EXPECT_TRUE(bite::detail::validate_sequence_count(
      static_cast<std::size_t>(count_max), 7));
  if constexpr (maximum > count_max) {
    const auto count = bite::detail::validate_sequence_count(
        static_cast<std::size_t>(count_max) + 1, 7);
    ASSERT_FALSE(count);
    EXPECT_EQ(count.error(),
              (bite::error{bite::error_code::sequence_count_overflow, 7}));
  }
  std::size_t offset = 4;
  const auto product =
      bite::detail::measure_sequence_payload(maximum / 2 + 1, 2, offset);
  ASSERT_FALSE(product);
  EXPECT_EQ(product.error(), (bite::error{bite::error_code::size_overflow, 4}));
  EXPECT_EQ(offset, 4u);
  offset = maximum - 3;
  const auto sum = bite::detail::measure_sequence_payload(2, 2, offset);
  ASSERT_FALSE(sum);
  EXPECT_EQ(sum.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 3}));
  EXPECT_EQ(offset, maximum - 3);
  EXPECT_TRUE(bite::detail::measure_sequence_payload(3, 1, offset));
  EXPECT_EQ(offset, maximum);
  EXPECT_TRUE(bite::detail::measure_sequence_payload(maximum, 0, offset));

  const std::array<std::uint16_t, 1> data{42};
  const std::span<const std::uint16_t> view{data};
  offset = maximum - 3;
  const auto payload = bite::detail::measure_value<true>(view, offset);
  ASSERT_FALSE(payload);
  EXPECT_EQ(payload.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 1}));
  EXPECT_EQ(offset, maximum - 1);
  offset = maximum - 1;
  const auto prefix = bite::detail::measure_value<true>(view, offset);
  ASSERT_FALSE(prefix);
  EXPECT_EQ(prefix.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 1}));
}

namespace {

// Repeated field references double wire size, not object size. Only
// preflight runs for this synthetic but valid schema.
template <std::size_t N>
struct RepeatedWireField {
  RepeatedWireField<N - 1> child;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.child, self.child);
  }
};

template <>
struct RepeatedWireField<0> {
  std::uint8_t value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

}  // namespace

namespace {

constexpr auto empty_unbounded_sequences() -> bool {
  using Huge = RepeatedWireField<std::numeric_limits<std::size_t>::digits - 1>;
  using Element = std::array<std::optional<Huge>, 2>;
  using Array = std::array<Element, 0>;
  using Static = std::span<Element, 0>;
  using Dynamic = std::span<Element>;
  static_assert(bite::encodable<Element>);
  static_assert(!bite::is_bounded_size_v<Element>);
  static_assert(bite::fixed_encoded_size_v<Array> == 0);
  static_assert(bite::fixed_encoded_size_v<Static> == 0);
  static_assert(!bite::is_bounded_size_v<Dynamic>);

  Array array{};
  Static fixed{};
  Dynamic dynamic{};
  std::array<std::byte, 0> empty{};
  const auto array_size = bite::encoded_size(array);
  const auto array_written = bite::encode(array, empty);
  const auto fixed_size = bite::encoded_size(fixed);
  const auto fixed_written = bite::encode(fixed, empty);
  if (!array_size || *array_size != 0 || !array_written ||
      *array_written != 0 || !fixed_size || *fixed_size != 0 ||
      !fixed_written || *fixed_written != 0 ||
      !bite::decode_into(empty, array) || !bite::decode<Array>(empty) ||
      !bite::decode_into(empty, fixed)) {
    return false;
  }

  std::array<std::byte, 2> output{std::byte{0xAA}, std::byte{0xAA}};
  const auto size = bite::encoded_size(dynamic);
  const auto written = bite::encode(dynamic, output);
  return size && *size == 2 && written && *written == 2 &&
         output == std::array{std::byte{0}, std::byte{0}} &&
         bite::decode_into(output, dynamic);
}

static_assert(empty_unbounded_sequences());

}  // namespace

TEST(SpanTest, EmptySequencesWithUnboundedElements) {
  EXPECT_TRUE(empty_unbounded_sequences());
}

TEST(DynamicSpanTest, PublicSizeOverflowLeavesOutputUnchanged) {
  using Huge = RepeatedWireField<std::numeric_limits<std::size_t>::digits - 1>;
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  static_assert(bite::fixed_encoded_size_v<Huge> == maximum / 2 + 1);
  std::array<Huge, 2> values{};
  const std::span<const Huge> view{values};
  const auto size = bite::encoded_size(view);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(), (bite::error{bite::error_code::size_overflow, 2}));
  std::array<std::byte, 8> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  for (std::size_t n = 0; n <= output.size(); ++n) {
    const auto written = bite::encode(view, std::span{output}.first(n));
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(), size.error());
    EXPECT_EQ(output, original);
  }
}

TEST(DynamicSpanTest, PublicCountBoundary) {
  std::array<std::uint8_t, 65536> storage{};
  storage.fill(0xA5);
  std::span<std::uint8_t> all{storage};
  auto maximum = all.first(65535);
  std::array<std::byte, 65537> output{};
  const auto size = bite::encoded_size(maximum);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, output.size());
  const auto written = bite::encode(maximum, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, output.size());
  EXPECT_EQ(output[0], std::byte{0xFF});
  EXPECT_EQ(output[1], std::byte{0xFF});
  EXPECT_EQ(output.back(), std::byte{0xA5});
  storage.fill(0);
  ASSERT_TRUE(bite::decode_into(output, maximum));
  EXPECT_EQ(storage[0], 0xA5);
  EXPECT_EQ(storage[65534], 0xA5);
  EXPECT_EQ(storage[65535], 0);
  const auto mismatch = bite::decode_into(output, all);
  ASSERT_FALSE(mismatch);
  EXPECT_EQ(mismatch.error(),
            (bite::error{bite::error_code::sequence_count_mismatch, 0}));
  const auto overflow = bite::encoded_size(all);
  ASSERT_FALSE(overflow);
  EXPECT_EQ(overflow.error(),
            (bite::error{bite::error_code::sequence_count_overflow, 0}));
  const auto before = output;
  for (const auto capacity : {std::size_t{0}, output.size()}) {
    const auto failed = bite::encode(all, std::span{output}.first(capacity));
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error(), overflow.error());
    EXPECT_EQ(output, before);
  }
}

TEST(DynamicSpanTest, ZeroByteCountValidationIsNotSkipped) {
  std::array<std::monostate, 65536> storage{};
  std::span<std::monostate> all{storage};
  auto maximum = all.first(65535);
  std::array<std::byte, 2> output{};
  const auto size = bite::encoded_size(maximum);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 2u);
  ASSERT_TRUE(bite::encode(maximum, output));
  EXPECT_EQ(output, (std::array{std::byte{0xFF}, std::byte{0xFF}}));
  ASSERT_TRUE(bite::decode_into(output, maximum));

  using Packet = std::tuple<bool, std::span<std::monostate>>;
  static_assert(bite::fixed_encoded_size_v<Packet> == 3);
  const Packet packet{true, all};
  const auto overflow = bite::encoded_size(packet);
  ASSERT_FALSE(overflow);
  EXPECT_EQ(overflow.error(),
            (bite::error{bite::error_code::sequence_count_overflow, 1}));
  std::array<std::byte, 3> buffer{};
  buffer.fill(std::byte{0xAA});
  const auto before = buffer;
  for (std::size_t n = 0; n <= buffer.size(); ++n) {
    const auto failed = bite::encode(packet, std::span{buffer}.first(n));
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error(), overflow.error());
    EXPECT_EQ(buffer, before);
  }
}

TEST(DynamicSpanTest, UnrepresentableMaximumWithSmallValues) {
  using Huge = RepeatedWireField<std::numeric_limits<std::size_t>::digits - 1>;
  using Element = std::optional<Huge>;
  std::array<Element, 2> storage{};
  std::span<Element> view{storage};
  static_assert(bite::encodable<decltype(view)>);
  static_assert(!bite::is_bounded_size_v<decltype(view)>);
  std::array<std::byte, 4> output{};
  const auto size = bite::encoded_size(view);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 4u);
  const auto written = bite::encode(view, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, 4u);
  EXPECT_EQ(output, (std::array{std::byte{2}, std::byte{0}, std::byte{0},
                                std::byte{0}}));
  ASSERT_TRUE(bite::decode_into(output, view));
  EXPECT_FALSE(storage[0]);
  EXPECT_FALSE(storage[1]);

  // The same variable-size schema can exceed size_t for another value.
  storage[0].emplace();
  storage[1].emplace();
  constexpr auto half = bite::fixed_encoded_size_v<Huge>;
  const auto overflow = bite::encoded_size(view);
  ASSERT_FALSE(overflow);
  EXPECT_EQ(overflow.error(),
            (bite::error{bite::error_code::size_overflow, half + 4}));
  const auto before = output;
  const auto failed = bite::encode(view, output);
  ASSERT_FALSE(failed);
  EXPECT_EQ(failed.error(), overflow.error());
  EXPECT_EQ(output, before);
}
