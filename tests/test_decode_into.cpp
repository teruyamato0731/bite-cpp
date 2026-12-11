#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

namespace {

struct ImmovablePacket {
  std::uint16_t value;
  const int context;
  explicit ImmovablePacket(std::uint16_t v, int c) noexcept
      : value(v), context(c) {}
  ImmovablePacket(const ImmovablePacket&) = delete;
  ImmovablePacket(ImmovablePacket&&) = delete;
  auto operator=(const ImmovablePacket&) -> ImmovablePacket& = delete;
  auto operator=(ImmovablePacket&&) -> ImmovablePacket& = delete;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct Packet {
  std::uint16_t prefix{};
  std::bitset<10> bits{};
  bool flag{};
  std::uint32_t omitted{0xDEADBEEF};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.bits, self.flag);
  }
};

}  // namespace

TEST(DecodeIntoTest, ScalarAndCompositeGoldenBytes) {
  constexpr std::array integer{std::byte{0x34}, std::byte{0x12}};
  std::uint16_t scalar = 0xFFFF;
  ASSERT_TRUE(bite::decode_into(integer, scalar).has_value());
  EXPECT_EQ(scalar, 0x1234);

  constexpr std::array input{std::byte{0x34}, std::byte{0x12}, std::byte{0x01},
                             std::byte{0xFE}, std::byte{0xFF}};
  std::tuple<std::pair<std::uint16_t, bool>, std::array<std::int16_t, 1>> value{
      {0, false}, {0}};
  ASSERT_TRUE(bite::decode_into(input, value).has_value());
  EXPECT_EQ(std::get<0>(value).first, 0x1234);
  EXPECT_TRUE(std::get<0>(value).second);
  EXPECT_EQ(std::get<1>(value)[0], -2);
  const auto returned = bite::decode<decltype(value)>(input);
  ASSERT_TRUE(returned.has_value());
  EXPECT_EQ(*returned, value);
}

TEST(DecodeIntoTest, DoesNotConstructMoveCopyOrAssignDestination) {
  static_assert(bite::decodable_into<ImmovablePacket>);
  static_assert(!bite::decodable<ImmovablePacket>);
  ImmovablePacket value{0xFFFF, 42};
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}};
  ASSERT_TRUE(bite::decode_into(input, value).has_value());
  EXPECT_EQ(value.value, 0x1234);
  EXPECT_EQ(value.context, 42);
}

TEST(DecodeIntoTest, BuiltInArraysAndEquivalentStdArray) {
  constexpr std::array input{
      std::byte{0x34}, std::byte{0x12}, std::byte{0x78}, std::byte{0x56},
      std::byte{0xBC}, std::byte{0x9A}, std::byte{0xF0}, std::byte{0xDE},
  };
  std::uint16_t flat[4]{};
  std::uint16_t nested[2][2]{};
  ASSERT_TRUE(bite::decode_into(input, flat).has_value());
  ASSERT_TRUE(bite::decode_into(input, nested).has_value());
  const auto returned =
      bite::decode<std::array<std::array<std::uint16_t, 2>, 2>>(input);
  ASSERT_TRUE(returned.has_value());
  for (std::size_t row = 0; row < 2; ++row) {
    for (std::size_t col = 0; col < 2; ++col) {
      EXPECT_EQ(nested[row][col], (*returned)[row][col]);
      EXPECT_EQ(flat[row * 2 + col], nested[row][col]);
    }
  }
  std::array<std::byte, input.size()> encoded{};
  ASSERT_TRUE(bite::encode(nested, encoded).has_value());
  EXPECT_EQ(encoded, input);
}

TEST(DecodeIntoTest, PreservesOmittedFieldsAndClearsExistingBits) {
  Packet value{.prefix = 0xFFFF,
               .bits = std::bitset<10>{0x3FF},
               .flag = true,
               .omitted = 123};
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}, std::byte{0x05},
                             std::byte{0x02}, std::byte{0x00}};
  ASSERT_TRUE(bite::decode_into(input, value).has_value());
  EXPECT_EQ(value.prefix, 0x1234);
  EXPECT_EQ(value.bits, std::bitset<10>{0x205});
  EXPECT_FALSE(value.flag);
  EXPECT_EQ(value.omitted, 123u);
}

TEST(DecodeIntoTest, TruncationLeavesOnlyCompletedFieldsUpdated) {
  std::uint16_t values[2]{0xAAAA, 0xBBBB};
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}, std::byte{0x78}};
  const auto result = bite::decode_into(input, values);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::unexpected_end, 3}));
  EXPECT_EQ(values[0], 0x1234);
  EXPECT_EQ(values[1], 0xBBBB);
}

TEST(DecodeIntoTest, InvalidPaddingLeavesEarlierBitsetByteUpdated) {
  Packet value{.prefix = 0xFFFF,
               .bits = std::bitset<10>{0x3FF},
               .flag = true,
               .omitted = 123};
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}, std::byte{0x05},
                             std::byte{0xFF}, std::byte{0x00}};
  const auto result = bite::decode_into(input, value);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(),
            (bite::error{bite::error_code::invalid_bitset_padding, 3}));
  EXPECT_EQ(value.prefix, 0x1234);
  EXPECT_EQ(value.bits, std::bitset<10>{0x305});
  EXPECT_TRUE(value.flag);
  EXPECT_EQ(value.omitted, 123u);
}

TEST(DecodeIntoTest, InvalidBoolDoesNotUpdateItOrLaterFields) {
  std::tuple<std::uint8_t, bool, std::uint8_t> value{0xAA, true, 0xBB};
  constexpr std::array input{std::byte{0x12}, std::byte{0x02}, std::byte{0x34}};
  const auto result = bite::decode_into(input, value);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 1}));
  EXPECT_EQ(value,
            (std::tuple<std::uint8_t, bool, std::uint8_t>{0x12, true, 0xBB}));
}

TEST(DecodeIntoTest, TrailingBytesLeaveAllFieldsUpdated) {
  std::uint16_t value = 0xFFFF;
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}, std::byte{0xAA}};
  const auto result = bite::decode_into(input, value);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::trailing_bytes, 2}));
  EXPECT_EQ(value, 0x1234);
}

TEST(DecodeIntoTest, ZeroSizeSchemasRequireEmptyInput) {
  std::tuple<std::monostate, std::bitset<0>, std::array<std::uint16_t, 0>>
      value{};
  ASSERT_TRUE(bite::decode_into({}, value).has_value());
  constexpr std::array input{std::byte{0xAA}};
  const auto result = bite::decode_into(input, value);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::trailing_bytes, 0}));
}

TEST(DecodeIntoTest, MatchesReturningDecodeErrorOrderAndOffsets) {
  using Value = std::tuple<bool, std::bitset<10>, std::uint16_t>;
  std::array storage{std::byte{0xAA}, std::byte{0x01}, std::byte{0x05},
                     std::byte{0x02}, std::byte{0x34}, std::byte{0x12},
                     std::byte{0xBB}};
  for (const auto flag : {std::byte{0x01}, std::byte{0x02}}) {
    for (const auto last : {std::byte{0x02}, std::byte{0xFF}}) {
      storage[1] = flag;
      storage[3] = last;
      for (std::size_t size = 0; size <= 6; ++size) {
        SCOPED_TRACE(size);
        const auto input = std::span{storage}.subspan(1, size);
        Value value{};
        const auto into = bite::decode_into(input, value);
        const auto returned = bite::decode<Value>(input);
        ASSERT_EQ(into.has_value(), returned.has_value());
        if (into) {
          EXPECT_EQ(value, *returned);
        } else {
          EXPECT_EQ(into.error(), returned.error());
        }
      }
    }
  }
}
