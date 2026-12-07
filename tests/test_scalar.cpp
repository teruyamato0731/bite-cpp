#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

#include "test_types.hpp"

namespace {

template <class Float, class Bits>
void expect_float_bits(Bits bits,
                       const std::array<std::uint8_t, sizeof(Float)>& wire) {
  SCOPED_TRACE(bits);
  const auto value = std::bit_cast<Float>(bits);
  std::array<std::byte, sizeof(Float)> expected{};
  for (std::size_t i = 0; i < wire.size(); ++i) {
    expected[i] = static_cast<std::byte>(wire[i]);
  }

  std::array<std::byte, sizeof(Float)> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, buffer.size());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<Float>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(std::bit_cast<Bits>(*decoded), bits);
}

enum class SignedMode : std::int16_t {
  reverse = -2,
};

}  // namespace

TEST(ScalarTest, BoolRoundTripsFalseAndTrue) {
  for (const bool value : std::array{false, true}) {
    std::array<std::byte, 1> buffer{};

    const auto encoded = bite::encode(value, buffer);
    ASSERT_TRUE(encoded.has_value());
    EXPECT_EQ(*encoded, 1u);
    EXPECT_EQ(buffer[0], value ? std::byte{0x01} : std::byte{0x00});

    const auto decoded = bite::decode<bool>(buffer);
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(*decoded, value);
  }
}

TEST(ScalarTest, EncodesFloatAsIeee754Binary32LittleEndian) {
  constexpr float value = 1.0F;
  constexpr std::array expected{
      std::byte{0x00},
      std::byte{0x00},
      std::byte{0x80},
      std::byte{0x3F},
  };
  std::array<std::byte, 4> buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<float>(buffer);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(std::bit_cast<std::uint32_t>(*decoded),
            std::bit_cast<std::uint32_t>(value));
}

TEST(ScalarTest, EncodesDoubleAsIeee754Binary64LittleEndian) {
  constexpr double value = 1.0;
  constexpr std::array expected{
      std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
      std::byte{0x00}, std::byte{0x00}, std::byte{0xF0}, std::byte{0x3F},
  };
  std::array<std::byte, 8> buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<double>(buffer);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(std::bit_cast<std::uint64_t>(*decoded),
            std::bit_cast<std::uint64_t>(value));
}

TEST(ScalarTest, EncodesEnumUsingItsUnderlyingType) {
  std::array<std::byte, 2> buffer{};

  const auto encoded = bite::encode(bite_test::Mode::active, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(buffer, (std::array{std::byte{0x34}, std::byte{0x12}}));

  const auto decoded = bite::decode<bite_test::Mode>(buffer);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, bite_test::Mode::active);
}

TEST(ScalarTest, PreservesSpecialFloatBitPatterns) {
  expect_float_bits<float>(std::uint32_t{0x00000000}, {0, 0, 0, 0});
  expect_float_bits<float>(std::uint32_t{0x80000000}, {0, 0, 0, 0x80});
  expect_float_bits<float>(std::uint32_t{0x7F800000}, {0, 0, 0x80, 0x7F});
  expect_float_bits<float>(std::uint32_t{0xFF800000}, {0, 0, 0x80, 0xFF});
  expect_float_bits<float>(std::uint32_t{0x7FC01234}, {0x34, 0x12, 0xC0, 0x7F});
  expect_float_bits<float>(std::uint32_t{0x00000001}, {1, 0, 0, 0});
}

TEST(ScalarTest, PreservesSpecialDoubleBitPatterns) {
  expect_float_bits<double>(std::uint64_t{0x0000000000000000},
                            {0, 0, 0, 0, 0, 0, 0, 0});
  expect_float_bits<double>(std::uint64_t{0x8000000000000000},
                            {0, 0, 0, 0, 0, 0, 0, 0x80});
  expect_float_bits<double>(std::uint64_t{0x7FF0000000000000},
                            {0, 0, 0, 0, 0, 0, 0xF0, 0x7F});
  expect_float_bits<double>(std::uint64_t{0xFFF0000000000000},
                            {0, 0, 0, 0, 0, 0, 0xF0, 0xFF});
  expect_float_bits<double>(std::uint64_t{0x7FF8000000001234},
                            {0x34, 0x12, 0, 0, 0, 0, 0xF8, 0x7F});
  expect_float_bits<double>(std::uint64_t{0x0000000000000001},
                            {1, 0, 0, 0, 0, 0, 0, 0});
}

TEST(ScalarTest, EncodesSignedEnum) {
  constexpr std::array expected{std::byte{0xFE}, std::byte{0xFF}};
  std::array<std::byte, 2> buffer{};

  const auto encoded = bite::encode(SignedMode::reverse, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, buffer.size());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<SignedMode>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, SignedMode::reverse);
}

TEST(ScalarTest, FixedEnumAcceptsEveryUnderlyingByte) {
  enum class ByteMode : std::uint8_t { zero, one };

  for (unsigned int raw = 0; raw <= 255; ++raw) {
    SCOPED_TRACE(raw);
    const std::array input{static_cast<std::byte>(raw)};
    const auto decoded = bite::decode<ByteMode>(input);
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(std::to_underlying(*decoded), raw);

    std::array<std::byte, 1> output{};
    const auto encoded = bite::encode(*decoded, output);
    ASSERT_TRUE(encoded.has_value());
    EXPECT_EQ(*encoded, 1u);
    EXPECT_EQ(output, input);
  }
}

TEST(ScalarTest, SignedFixedEnumAcceptsUnderlyingExtremes) {
  constexpr std::array minimum{std::byte{0x00}, std::byte{0x80}};
  constexpr std::array maximum{std::byte{0xFF}, std::byte{0x7F}};
  const auto low = bite::decode<SignedMode>(minimum);
  const auto high = bite::decode<SignedMode>(maximum);
  ASSERT_TRUE(low.has_value());
  ASSERT_TRUE(high.has_value());
  EXPECT_EQ(std::to_underlying(*low), std::numeric_limits<std::int16_t>::min());
  EXPECT_EQ(std::to_underlying(*high),
            std::numeric_limits<std::int16_t>::max());

  std::array<std::byte, 2> output{};
  ASSERT_TRUE(bite::encode(*low, output).has_value());
  EXPECT_EQ(output, minimum);
  ASSERT_TRUE(bite::encode(*high, output).has_value());
  EXPECT_EQ(output, maximum);
}

TEST(ScalarTest, ByteRoundTripsEveryValue) {
  for (unsigned int raw = 0; raw <= 255; ++raw) {
    SCOPED_TRACE(raw);
    const auto value = static_cast<std::byte>(raw);
    std::array<std::byte, 1> buffer{};
    const auto encoded = bite::encode(value, buffer);
    ASSERT_TRUE(encoded.has_value());
    EXPECT_EQ(*encoded, 1u);
    EXPECT_EQ(buffer[0], value);
    const auto decoded = bite::decode<std::byte>(buffer);
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(*decoded, value);
  }
}
