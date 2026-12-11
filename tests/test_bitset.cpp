#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>

namespace {

template <std::size_t N, std::size_t Bytes>
void expect_zero_and_ones(const std::array<std::byte, Bytes>& ones) {
  SCOPED_TRACE(N);
  static_assert(bite::fixed_encoded_size_v<std::bitset<N>> == Bytes);
  std::array<std::byte, Bytes> buffer{};
  const std::array<std::byte, Bytes> zeros{};
  buffer.fill(std::byte{0xAA});
  std::bitset<N> value{};
  const auto encoded_zero = bite::encode(value, buffer);
  ASSERT_TRUE(encoded_zero.has_value());
  EXPECT_EQ(*encoded_zero, Bytes);
  EXPECT_EQ(buffer, zeros);
  const auto decoded_zero = bite::decode<std::bitset<N>>(zeros);
  ASSERT_TRUE(decoded_zero.has_value());
  EXPECT_EQ(*decoded_zero, value);

  value.set();
  const auto encoded_ones = bite::encode(value, buffer);
  ASSERT_TRUE(encoded_ones.has_value());
  EXPECT_EQ(*encoded_ones, Bytes);
  EXPECT_EQ(buffer, ones);
  const auto decoded_ones = bite::decode<std::bitset<N>>(ones);
  ASSERT_TRUE(decoded_ones.has_value());
  EXPECT_EQ(*decoded_ones, value);
}

struct Packet {
  std::uint16_t prefix{};
  std::array<std::bitset<10>, 2> bits{std::bitset<10>{0x3FF},
                                      std::bitset<10>{0x3FF}};
  std::bitset<0> empty{};
  bool tail{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.bits, self.empty, self.tail);
  }

  friend constexpr auto operator==(const Packet&, const Packet&)
      -> bool = default;
};

}  // namespace

TEST(BitsetTest, ZeroAndAllOnesAtSizeBoundaries) {
  expect_zero_and_ones<0>(std::array<std::byte, 0>{});
  expect_zero_and_ones<1>(std::array{std::byte{0x01}});
  expect_zero_and_ones<7>(std::array{std::byte{0x7F}});
  expect_zero_and_ones<8>(std::array{std::byte{0xFF}});
  expect_zero_and_ones<9>(std::array{std::byte{0xFF}, std::byte{0x01}});
  expect_zero_and_ones<63>(std::array{
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0x7F},
  });
  std::array<std::byte, 8> full{};
  full.fill(std::byte{0xFF});
  expect_zero_and_ones<64>(full);
  expect_zero_and_ones<65>(std::array{
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0x01},
  });
  std::array<std::byte, 16> wide{};
  wide.fill(std::byte{0xFF});
  expect_zero_and_ones<128>(wide);
}

TEST(BitsetTest, EncodesGoldenBytesAndPreservesUnusedOutput) {
  std::bitset<10> value{};
  value[0] = true;
  value[2] = true;
  value[9] = true;
  constexpr std::array expected{std::byte{0x05}, std::byte{0x02}};
  std::array storage{std::byte{0xAA}, std::byte{0xFF}, std::byte{0xFF},
                     std::byte{0xAA}};
  const auto encoded = bite::encode(value, std::span{storage}.subspan(1));
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(storage, (std::array{std::byte{0xAA}, std::byte{0x05},
                                 std::byte{0x02}, std::byte{0xAA}}));
  const auto decoded = bite::decode<std::bitset<10>>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(BitsetTest, EveryEightBitPattern) {
  for (unsigned int raw = 0; raw <= 255; ++raw) {
    SCOPED_TRACE(raw);
    const std::bitset<8> value{raw};
    const std::array expected{static_cast<std::byte>(raw)};
    std::array<std::byte, 1> buffer{};
    const auto encoded = bite::encode(value, buffer);
    ASSERT_TRUE(encoded.has_value());
    EXPECT_EQ(*encoded, 1u);
    EXPECT_EQ(buffer, expected);
    const auto decoded = bite::decode<std::bitset<8>>(expected);
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(*decoded, value);
  }
}

TEST(BitsetTest, WideBitIndices) {
  std::bitset<128> value{};
  value[0] = true;
  value[63] = true;
  value[64] = true;
  value[127] = true;
  constexpr std::array expected{
      std::byte{0x01}, std::byte{0}, std::byte{0}, std::byte{0},
      std::byte{0},    std::byte{0}, std::byte{0}, std::byte{0x80},
      std::byte{0x01}, std::byte{0}, std::byte{0}, std::byte{0},
      std::byte{0},    std::byte{0}, std::byte{0}, std::byte{0x80},
  };
  std::array<std::byte, 16> buffer{};
  ASSERT_TRUE(bite::encode(value, buffer).has_value());
  EXPECT_EQ(buffer, expected);
  const auto decoded = bite::decode<std::bitset<128>>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(BitsetTest, ValidatesEveryFinalByteForTenBits) {
  for (unsigned int raw = 0; raw <= 255; ++raw) {
    SCOPED_TRACE(raw);
    const std::array input{std::byte{0x05}, static_cast<std::byte>(raw)};
    const auto decoded = bite::decode<std::bitset<10>>(input);
    if (raw < 4) {
      ASSERT_TRUE(decoded.has_value());
      EXPECT_EQ(*decoded, std::bitset<10>{5u | (raw << 8)});
    } else {
      ASSERT_FALSE(decoded.has_value());
      EXPECT_EQ(decoded.error(),
                (bite::error{bite::error_code::invalid_bitset_padding, 1}));
    }
  }
}

TEST(BitsetTest, RejectsPaddingAtOtherBoundaries) {
  const std::array one{std::byte{0x02}};
  const auto bad_one = bite::decode<std::bitset<1>>(one);
  ASSERT_FALSE(bad_one.has_value());
  EXPECT_EQ(bad_one.error(),
            (bite::error{bite::error_code::invalid_bitset_padding, 0}));
  const std::array seven{std::byte{0x80}};
  const auto bad_seven = bite::decode<std::bitset<7>>(seven);
  ASSERT_FALSE(bad_seven.has_value());
  EXPECT_EQ(bad_seven.error(),
            (bite::error{bite::error_code::invalid_bitset_padding, 0}));
  std::array<std::byte, 9> wide{};
  wide.back() = std::byte{0x80};
  const auto bad_wide = bite::decode<std::bitset<65>>(wide);
  ASSERT_FALSE(bad_wide.has_value());
  EXPECT_EQ(bad_wide.error(),
            (bite::error{bite::error_code::invalid_bitset_padding, 8}));
}

TEST(BitsetTest, RejectsEveryShortBuffer) {
  const std::bitset<65> value{0xAB};
  std::array<std::byte, 9> storage{};
  storage.fill(std::byte{0xAA});
  const auto original = storage;
  const std::array<std::byte, 9> input{};
  for (std::size_t size = 0; size < storage.size(); ++size) {
    SCOPED_TRACE(size);
    const auto encoded = bite::encode(value, std::span{storage}.first(size));
    ASSERT_FALSE(encoded.has_value());
    EXPECT_EQ(encoded.error(),
              (bite::error{bite::error_code::buffer_too_small, size}));
    EXPECT_EQ(storage, original);
    const auto decoded =
        bite::decode<std::bitset<65>>(std::span{input}.first(size));
    ASSERT_FALSE(decoded.has_value());
    EXPECT_EQ(decoded.error(),
              (bite::error{bite::error_code::unexpected_end, size}));
  }
}

TEST(BitsetTest, EmptyAndTrailingBytes) {
  std::array buffer{std::byte{0xAA}};
  const auto encoded = bite::encode(std::bitset<0>{}, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, 0u);
  EXPECT_EQ(buffer[0], std::byte{0xAA});
  const auto empty = bite::decode<std::bitset<0>>(buffer);
  ASSERT_FALSE(empty.has_value());
  EXPECT_EQ(empty.error(), (bite::error{bite::error_code::trailing_bytes, 0}));
  constexpr std::array extra{std::byte{0x05}, std::byte{0x02}, std::byte{0xFF}};
  const auto decoded = bite::decode<std::bitset<10>>(extra);
  ASSERT_FALSE(decoded.has_value());
  EXPECT_EQ(decoded.error(),
            (bite::error{bite::error_code::trailing_bytes, 2}));
}

TEST(BitsetTest, NestedFieldsAndNonzeroDestinationDefaults) {
  const Packet value{
      .prefix = 0x1234,
      .bits = {std::bitset<10>{0x205}, std::bitset<10>{0x102}},
      .tail = true,
  };
  constexpr std::array expected{
      std::byte{0x34}, std::byte{0x12}, std::byte{0x05}, std::byte{0x02},
      std::byte{0x02}, std::byte{0x01}, std::byte{0x01},
  };
  static_assert(bite::fixed_encoded_size_v<Packet> == expected.size());
  std::array<std::byte, expected.size()> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(buffer, expected);
  const auto decoded = bite::decode<Packet>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(BitsetTest, NestedPaddingErrorUsesInputRelativeOffset) {
  const std::array input{
      std::byte{0xAA}, std::byte{0x34}, std::byte{0x12}, std::byte{0x05},
      std::byte{0x02}, std::byte{0x02}, std::byte{0xFF}, std::byte{0x02},
  };
  const auto decoded = bite::decode<Packet>(std::span{input}.subspan(1));
  ASSERT_FALSE(decoded.has_value());
  EXPECT_EQ(decoded.error(),
            (bite::error{bite::error_code::invalid_bitset_padding, 5}));
}
