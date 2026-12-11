#include <bite/bite.hpp>

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <inplace_vector>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <variant>

namespace {

struct Tracked {
  static inline unsigned constructed = 0;
  static inline unsigned destroyed = 0;
  std::uint16_t value{};
  int local{99};

  Tracked() noexcept { ++constructed; }
  ~Tracked() noexcept { ++destroyed; }
  Tracked(const Tracked&) = delete;
  Tracked(Tracked&&) = delete;

  auto bite_fields(this auto& self) noexcept { return std::tie(self.value); }
};

struct Counted {
  mutable unsigned calls{};
  std::uint16_t value{};
  auto bite_fields() noexcept { return std::tie(value); }
  auto bite_fields() const noexcept {
    ++calls;
    return std::tie(value);
  }
};

struct ThrowOnMove {
  std::uint16_t value{};
  ThrowOnMove() noexcept = default;
  ThrowOnMove(ThrowOnMove&&) { throw 1; }
  auto operator=(ThrowOnMove&&) noexcept -> ThrowOnMove& = default;

  auto bite_fields(this auto& self) noexcept { return std::tie(self.value); }
};

struct Packet {
  std::uint8_t id{};
  std::inplace_vector<bool, 3> flags;
  bool suffix{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.id, self.flags, self.suffix);
  }
};

template <std::size_t N>
struct RepeatedField {
  RepeatedField<N - 1> child;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.child, self.child);
  }
};

template <>
struct RepeatedField<0> {
  std::uint8_t value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

using Huge = RepeatedField<std::numeric_limits<std::size_t>::digits - 1>;

constexpr auto round_trip() -> bool {
  using Values = std::inplace_vector<std::uint16_t, 3>;
  Values source;
  source.emplace_back(0x1234);
  source.emplace_back(0x5678);
  std::array<std::byte, 6> output{};
  const auto size = bite::encoded_size(source);
  const auto written = bite::encode(source, output);
  constexpr std::array expected{std::byte{2},    std::byte{0},
                                std::byte{0x34}, std::byte{0x12},
                                std::byte{0x78}, std::byte{0x56}};
  if (!size || *size != 6 || !written || *written != 6 || output != expected) {
    return false;
  }
  const auto decoded = bite::decode<Values>(output);
  std::inplace_vector<std::uint16_t, 2> destination;
  destination.emplace_back(99);
  return decoded && decoded->size() == 2 && (*decoded)[0] == 0x1234 &&
         (*decoded)[1] == 0x5678 && bite::decode_into(output, destination) &&
         destination.size() == 2 && destination[1] == 0x5678;
}

static_assert(round_trip());

// The same compact unbounded element schema used in the audit probe.
using UnboundedElement = std::array<std::optional<Huge>, 2>;
using Zero = std::inplace_vector<UnboundedElement, 0>;
static_assert(bite::encodable<UnboundedElement>);
static_assert(!bite::is_bounded_size_v<UnboundedElement>);
static_assert(bite::encodable<Zero> && bite::decodable_into<Zero>);
static_assert(bite::decodable<Zero>);
static_assert(bite::fixed_encoded_size_v<Zero> == 2);
static_assert(bite::detail::validated_size_info_v<Zero>.needs_validation);

using Invalid = RepeatedField<std::numeric_limits<std::size_t>::digits>;
using InvalidZero = std::inplace_vector<Invalid, 0>;
static_assert(!bite::encodable<InvalidZero>);
static_assert(!bite::decodable_into<InvalidZero>);
static_assert(!bite::decodable<InvalidZero>);

struct ZeroPacket {
  std::uint8_t prefix{};
  Zero values;
  std::optional<std::uint16_t> suffix;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.values, self.suffix);
  }
};

static_assert(bite::is_bounded_size_v<ZeroPacket>);
static_assert(!bite::is_fixed_size_v<ZeroPacket>);
static_assert(bite::max_encoded_size_v<ZeroPacket> == 6);
static_assert(bite::decodable<ZeroPacket>);

constexpr auto zero_capacity_round_trip() -> bool {
  const Zero source{};
  std::array<std::byte, 2> output{std::byte{0xAA}, std::byte{0xAA}};
  const auto size = bite::encoded_size(source);
  const auto written = bite::encode(source, output);
  constexpr std::array empty{std::byte{0}, std::byte{0}};
  Zero destination;
  const auto decoded = bite::decode<Zero>(output);
  if (!size || *size != 2 || !written || *written != 2 || output != empty ||
      !bite::decode_into(output, destination) || !destination.empty() ||
      !decoded || !decoded->empty()) {
    return false;
  }

  const ZeroPacket packet{7, {}, 0x1234};
  constexpr std::array expected{std::byte{7}, std::byte{0},    std::byte{0},
                                std::byte{1}, std::byte{0x34}, std::byte{0x12}};
  std::array<std::byte, expected.size()> bytes{};
  const auto packet_size = bite::encoded_size(packet);
  const auto packet_written = bite::encode(packet, bytes);
  ZeroPacket received{9, {}, std::nullopt};
  const auto result = bite::decode<ZeroPacket>(bytes);
  return packet_size && *packet_size == expected.size() && packet_written &&
         *packet_written == expected.size() && bytes == expected &&
         bite::decode_into(bytes, received) && received.prefix == 7 &&
         received.values.empty() && received.suffix == 0x1234 && result &&
         result->prefix == 7 && result->values.empty() &&
         result->suffix == 0x1234;
}

static_assert(zero_capacity_round_trip());

// libstdc++ 16 does not support constexpr inplace_vector storage for
// nontrivial element types such as string_view.
auto borrowed_elements() -> bool {
  using Text = std::inplace_vector<std::string_view, 2>;
  using EmptyText = std::inplace_vector<std::string_view, 0>;
  static_assert(!bite::is_bounded_size_v<Text>);
  static_assert(bite::fixed_encoded_size_v<EmptyText> == 2);
  static_assert(!bite::decodable_into<Text>);
  static_assert(!bite::decodable_into<EmptyText>);

  Text value;
  value.emplace_back("A");
  value.emplace_back("");
  std::array<std::byte, 7> output{};
  constexpr std::array expected{std::byte{2}, std::byte{0},    std::byte{1},
                                std::byte{0}, std::byte{0x41}, std::byte{0},
                                std::byte{0}};
  const auto size = bite::encoded_size(value);
  const auto written = bite::encode(value, output);
  if (!size || *size != expected.size() || !written || *written != *size ||
      output != expected) {
    return false;
  }
  std::array<std::byte, 2> empty{};
  const auto empty_size = bite::encoded_size(EmptyText{});
  const auto empty_written = bite::encode(EmptyText{}, empty);
  return empty_size && *empty_size == 2 && empty_written &&
         *empty_written == 2 && empty == std::array<std::byte, 2>{};
}

}  // namespace

TEST(InplaceVectorTest, BorrowedElements) { EXPECT_TRUE(borrowed_elements()); }

TEST(InplaceVectorTest, ZeroCapacityWithUnboundedElement) {
  EXPECT_TRUE(zero_capacity_round_trip());

  Zero value;
  std::array<std::byte, 3> output{std::byte{0xAA}, std::byte{0xAA},
                                  std::byte{0xAA}};
  const auto before = output;
  for (std::size_t n = 0; n < 2; ++n) {
    const auto result = bite::encode(value, std::span{output}.first(n));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::buffer_too_small, n}));
    EXPECT_EQ(output, before);
  }
  const auto written = bite::encode(value, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, 2u);
  EXPECT_EQ(output, (std::array{std::byte{0}, std::byte{0}, std::byte{0xAA}}));

  for (const auto count : {std::uint16_t{1}, std::uint16_t{65535}}) {
    const std::array input{static_cast<std::byte>(count & 0xFFu),
                           static_cast<std::byte>(count >> 8)};
    const auto direct = bite::decode_into(input, value);
    const auto owned = bite::decode<Zero>(input);
    ASSERT_FALSE(direct);
    ASSERT_FALSE(owned);
    EXPECT_EQ(direct.error(),
              (bite::error{bite::error_code::sequence_capacity_exceeded, 0}));
    EXPECT_EQ(owned.error(), direct.error());
    EXPECT_TRUE(value.empty());
  }
}

TEST(InplaceVectorTest, ZeroCapacityInBoundedComposite) {
  const ZeroPacket packet{7, {}, 0x1234};
  std::array<std::byte, 6> output{};
  output.fill(std::byte{0xAA});
  const auto before = output;
  for (std::size_t n = 0; n < output.size(); ++n) {
    const auto result = bite::encode(packet, std::span{output}.first(n));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::buffer_too_small, n}));
    EXPECT_EQ(output, before);
  }
  const auto written = bite::encode(packet, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, 6u);
  EXPECT_EQ(output,
            (std::array{std::byte{7}, std::byte{0}, std::byte{0}, std::byte{1},
                        std::byte{0x34}, std::byte{0x12}}));

  output[1] = std::byte{1};
  ZeroPacket destination{9, {}, 99};
  const auto direct = bite::decode_into(output, destination);
  const auto owned = bite::decode<ZeroPacket>(output);
  ASSERT_FALSE(direct);
  ASSERT_FALSE(owned);
  EXPECT_EQ(direct.error(),
            (bite::error{bite::error_code::sequence_capacity_exceeded, 1}));
  EXPECT_EQ(owned.error(), direct.error());
  EXPECT_EQ(destination.prefix, 7);
  EXPECT_TRUE(destination.values.empty());
  EXPECT_EQ(destination.suffix, 99);
}

TEST(InplaceVectorTest, GoldenBytesAndWireCompatibility) {
  using Values = std::inplace_vector<std::uint16_t, 3>;
  Values source{0x1234, 0x5678};
  constexpr std::array expected{std::byte{2},    std::byte{0},
                                std::byte{0x34}, std::byte{0x12},
                                std::byte{0x78}, std::byte{0x56}};
  std::array<std::byte, 8> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(source);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, expected.size());
  for (std::size_t n = 0; n < *size; ++n) {
    const auto result = bite::encode(source, std::span{output}.first(n));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::buffer_too_small, n}));
    EXPECT_EQ(output, original);
  }
  const auto written = bite::encode(source, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, expected.size());
  EXPECT_EQ(output[6], std::byte{0xAA});
  EXPECT_EQ(output[7], std::byte{0xAA});
  for (std::size_t i = 0; i < expected.size(); ++i) {
    EXPECT_EQ(output[i], expected[i]);
  }

  std::array<std::byte, 6> span_output{};
  const std::span<const std::uint16_t> view{source.data(), source.size()};
  ASSERT_TRUE(bite::encode(view, span_output));
  EXPECT_EQ(span_output, expected);
  std::array<std::uint16_t, 2> storage{};
  std::span<std::uint16_t> dest{storage};
  ASSERT_TRUE(bite::decode_into(expected, dest));
  EXPECT_EQ(storage, (std::array<std::uint16_t, 2>{0x1234, 0x5678}));

  using Other = std::inplace_vector<std::uint16_t, 2>;
  const auto decoded = bite::decode<Other>(span_output);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(*decoded, (Other{0x1234, 0x5678}));
  std::array<std::byte, 6> other_output{};
  ASSERT_TRUE(bite::encode(*decoded, other_output));
  EXPECT_EQ(other_output, expected);
}

TEST(InplaceVectorTest, EmptyZeroCapacityAndZeroByteElements) {
  constexpr std::array empty{std::byte{0}, std::byte{0}};
  std::inplace_vector<std::uint16_t, 0> zero;
  std::array<std::byte, 2> output{};
  const auto size = bite::encoded_size(zero);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 2u);
  ASSERT_TRUE(bite::encode(zero, output));
  EXPECT_EQ(output, empty);
  ASSERT_TRUE(bite::decode_into(empty, zero));
  ASSERT_TRUE(bite::decode<decltype(zero)>(empty));

  std::inplace_vector<std::uint16_t, 3> values{1, 2, 3};
  ASSERT_TRUE(bite::decode_into(empty, values));
  EXPECT_TRUE(values.empty());
  ASSERT_TRUE(bite::encode(values, output));
  EXPECT_EQ(output, empty);

  constexpr std::array three{std::byte{3}, std::byte{0}};
  std::inplace_vector<std::monostate, 3> monostates;
  ASSERT_TRUE(bite::decode_into(three, monostates));
  EXPECT_EQ(monostates.size(), 3u);
  ASSERT_TRUE(bite::encode(monostates, output));
  EXPECT_EQ(output, three);
  const auto exceeded = bite::decode_into(three, zero);
  ASSERT_FALSE(exceeded);
  EXPECT_EQ(exceeded.error(),
            (bite::error{bite::error_code::sequence_capacity_exceeded, 0}));
  EXPECT_TRUE(zero.empty());
}

TEST(InplaceVectorTest, CapacityAndTruncatedCountDoNotModifyContainer) {
  Packet destination{7, {true, false}, true};
  constexpr std::array input{std::byte{9}, std::byte{4}, std::byte{0}};
  for (std::size_t n = 1; n <= input.size(); ++n) {
    destination.id = 7;
    const auto result =
        bite::decode_into(std::span{input}.first(n), destination);
    ASSERT_FALSE(result);
    if (n == input.size()) {
      EXPECT_EQ(result.error(),
                (bite::error{bite::error_code::sequence_capacity_exceeded, 1}));
    } else {
      EXPECT_EQ(result.error(),
                (bite::error{bite::error_code::unexpected_end, n}));
    }
    EXPECT_EQ(destination.id, 9);
    EXPECT_EQ(destination.flags, (std::inplace_vector<bool, 3>{true, false}));
    EXPECT_TRUE(destination.suffix);
  }
}

TEST(InplaceVectorTest, ReuseConstructDestroyAndRepeat) {
  Tracked::constructed = 0;
  Tracked::destroyed = 0;
  {
    std::inplace_vector<Tracked, 3> values;
    values.emplace_back();
    values.emplace_back();
    values[0].local = 123;
    values[1].local = 456;
    const auto* first = &values[0];

    constexpr std::array grow{std::byte{3}, std::byte{0}, std::byte{1},
                              std::byte{0}, std::byte{2}, std::byte{0},
                              std::byte{3}, std::byte{0}};
    ASSERT_TRUE(bite::decode_into(grow, values));
    EXPECT_EQ(Tracked::constructed, 3u);
    EXPECT_EQ(Tracked::destroyed, 0u);
    EXPECT_EQ(&values[0], first);
    EXPECT_EQ(values[0].local, 123);
    EXPECT_EQ(values[1].local, 456);
    EXPECT_EQ(values[2].local, 99);
    EXPECT_EQ(values[2].value, 3);
    ASSERT_TRUE(bite::decode_into(grow, values));
    EXPECT_EQ(Tracked::constructed, 3u);
    EXPECT_EQ(Tracked::destroyed, 0u);

    constexpr std::array shrink{std::byte{1}, std::byte{0}, std::byte{4},
                                std::byte{0}};
    ASSERT_TRUE(bite::decode_into(shrink, values));
    EXPECT_EQ(values.size(), 1u);
    EXPECT_EQ(&values[0], first);
    EXPECT_EQ(values[0].local, 123);
    EXPECT_EQ(values[0].value, 4);
    EXPECT_EQ(Tracked::constructed, 3u);
    EXPECT_EQ(Tracked::destroyed, 2u);

    ASSERT_TRUE(bite::decode_into(grow, values));
    EXPECT_EQ(Tracked::constructed, 5u);
    EXPECT_EQ(Tracked::destroyed, 2u);
    EXPECT_EQ(values[1].local, 99);
  }
  EXPECT_EQ(Tracked::constructed, Tracked::destroyed);
}

TEST(InplaceVectorTest, TruncationMalformedPayloadAndTrailingBytes) {
  constexpr std::array input{std::byte{3}, std::byte{0}, std::byte{1},
                             std::byte{0}, std::byte{1}};
  for (std::size_t n = 0; n < input.size(); ++n) {
    std::inplace_vector<bool, 3> dest{false, true};
    const auto result = bite::decode_into(std::span{input}.first(n), dest);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::unexpected_end, n}));
    if (n < 2) {
      EXPECT_EQ(dest, (std::inplace_vector<bool, 3>{false, true}));
    } else {
      ASSERT_EQ(dest.size(), 3u);
      EXPECT_EQ(dest[0], n >= 3);
      EXPECT_EQ(dest[1], n < 4);
      EXPECT_FALSE(dest[2]);
    }
  }

  std::inplace_vector<bool, 3> dest{false, true, true};
  constexpr std::array invalid{std::byte{2}, std::byte{0}, std::byte{1},
                               std::byte{2}};
  const auto bad = bite::decode_into(invalid, dest);
  ASSERT_FALSE(bad);
  EXPECT_EQ(bad.error(), (bite::error{bite::error_code::invalid_bool, 3}));
  EXPECT_EQ(dest, (std::inplace_vector<bool, 3>{true, true}));

  constexpr std::array trailing{std::byte{1}, std::byte{0}, std::byte{0},
                                std::byte{0xAA}};
  const auto excess = bite::decode_into(trailing, dest);
  ASSERT_FALSE(excess);
  EXPECT_EQ(excess.error(), (bite::error{bite::error_code::trailing_bytes, 3}));
  EXPECT_EQ(dest, (std::inplace_vector<bool, 3>{false}));
}

TEST(InplaceVectorTest, NestedVariableElements) {
  using Values = std::inplace_vector<std::optional<std::uint16_t>, 2>;
  using Nested = std::inplace_vector<Values, 2>;
  using Value = std::tuple<std::variant<std::monostate, Nested>, bool>;
  Nested nested;
  nested.emplace_back().emplace_back(std::nullopt);
  nested.back().emplace_back(0x1234);
  nested.emplace_back();
  const Value source{
      std::variant<std::monostate, Nested>{std::in_place_index<1>, nested},
      true};
  constexpr std::array expected{std::byte{1}, std::byte{2},    std::byte{0},
                                std::byte{2}, std::byte{0},    std::byte{0},
                                std::byte{1}, std::byte{0x34}, std::byte{0x12},
                                std::byte{0}, std::byte{0},    std::byte{1}};
  std::array<std::byte, expected.size()> output{};
  const auto written = bite::encode(source, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, expected.size());
  EXPECT_EQ(output, expected);
  const auto decoded = bite::decode<Value>(output);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(*decoded, source);
}

TEST(InplaceVectorTest, FixedWidthMeasurementSkipsElements) {
  std::inplace_vector<Counted, 3> values;
  values.emplace_back();
  values.emplace_back();
  const auto size = bite::encoded_size(values);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, 6u);
  EXPECT_EQ(values[0].calls, 0u);
  EXPECT_EQ(values[1].calls, 0u);
  std::array<std::byte, 6> output{};
  const auto short_result = bite::encode(values, std::span{output}.first(5));
  ASSERT_FALSE(short_result);
  EXPECT_EQ(values[0].calls, 0u);
  EXPECT_EQ(values[1].calls, 0u);
  ASSERT_TRUE(bite::encode(values, output));
  EXPECT_EQ(values[0].calls, 1u);
  EXPECT_EQ(values[1].calls, 1u);
}

TEST(InplaceVectorTest, ValuelessElementPreflight) {
  using Element = std::variant<std::uint16_t, ThrowOnMove>;
  std::inplace_vector<Element, 2> values;
  values.emplace_back();
  values.emplace_back();
  Element source{std::in_place_index<1>};
  EXPECT_THROW(values[1] = std::move(source), int);
  ASSERT_TRUE(values[1].valueless_by_exception());
  std::array<std::byte, 8> output{};
  output.fill(std::byte{0xAA});
  const auto before = output;
  const auto size = bite::encoded_size(values);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::valueless_variant, 5}));
  for (std::size_t n = 0; n <= output.size(); ++n) {
    const auto failed = bite::encode(values, std::span{output}.first(n));
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error(), size.error());
    EXPECT_EQ(output, before);
  }
}

TEST(InplaceVectorTest, ProtocolCountBoundary) {
  std::inplace_vector<std::uint8_t, 65536> values;
  for (std::size_t i = 0; i < 65535; ++i) {
    values.emplace_back(0xA5);
  }
  std::array<std::byte, 65537> output{};
  const auto size = bite::encoded_size(values);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, output.size());
  ASSERT_TRUE(bite::encode(values, output));
  EXPECT_EQ(output[0], std::byte{0xFF});
  EXPECT_EQ(output[1], std::byte{0xFF});
  EXPECT_EQ(output.back(), std::byte{0xA5});
  std::inplace_vector<std::uint8_t, 65535> dest;
  ASSERT_TRUE(bite::decode_into(output, dest));
  EXPECT_EQ(dest.size(), 65535u);
  EXPECT_EQ(dest.back(), 0xA5);
  values.emplace_back(0);
  const auto overflow = bite::encoded_size(values);
  ASSERT_FALSE(overflow);
  EXPECT_EQ(overflow.error(),
            (bite::error{bite::error_code::sequence_count_overflow, 0}));
  const auto before = output;
  for (const auto n : {std::size_t{0}, output.size()}) {
    const auto failed = bite::encode(values, std::span{output}.first(n));
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error(), overflow.error());
    EXPECT_EQ(output, before);
  }

  std::inplace_vector<std::monostate, 65536> zeros;
  for (std::size_t i = 0; i < 65535; ++i) {
    zeros.emplace_back();
  }
  std::array<std::byte, 2> zero_output{};
  ASSERT_TRUE(bite::encode(zeros, zero_output));
  EXPECT_EQ(zero_output, (std::array{std::byte{0xFF}, std::byte{0xFF}}));
  zeros.emplace_back();
  const auto zero_before = zero_output;
  const auto zero_failed = bite::encode(zeros, zero_output);
  ASSERT_FALSE(zero_failed);
  EXPECT_EQ(zero_failed.error(), overflow.error());
  EXPECT_EQ(zero_output, zero_before);

  // A bounded zero-byte element vector still requires count validation
  // when reached through the outer dynamic span's guard.
  const std::span outer{&zeros, 1};
  std::size_t offset = 0;
  const auto nested = bite::detail::measure_value<true>(outer, offset);
  ASSERT_FALSE(nested);
  EXPECT_EQ(offset, 2u);
  EXPECT_EQ(nested.error(),
            (bite::error{bite::error_code::sequence_count_overflow, 2}));
}

TEST(InplaceVectorTest, UnrepresentableMaximumAndActualOverflow) {
  using Values = std::inplace_vector<std::optional<Huge>, 2>;
  static_assert(!bite::is_bounded_size_v<Values>);
  Values values;
  values.emplace_back();
  values.emplace_back();
  std::array<std::byte, 4> output{};
  ASSERT_TRUE(bite::encode(values, output));
  EXPECT_EQ(output, (std::array{std::byte{2}, std::byte{0}, std::byte{0},
                                std::byte{0}}));
  ASSERT_TRUE(bite::decode_into(output, values));

  values[0].emplace();
  values[1].emplace();
  constexpr auto half = bite::fixed_encoded_size_v<Huge>;
  const auto size = bite::encoded_size(values);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(),
            (bite::error{bite::error_code::size_overflow, half + 4}));
  const auto before = output;
  const auto failed = bite::encode(values, output);
  ASSERT_FALSE(failed);
  EXPECT_EQ(failed.error(), size.error());
  EXPECT_EQ(output, before);
}

#endif
