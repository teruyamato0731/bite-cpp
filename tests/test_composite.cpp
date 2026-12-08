#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

#include "test_types.hpp"

TEST(CompositeTest, EncodesArrayElementsInOrder) {
  const std::array<std::uint16_t, 3> value{0x0102, 0x0304, 0x0506};
  constexpr std::array expected{
      std::byte{0x02}, std::byte{0x01}, std::byte{0x04},
      std::byte{0x03}, std::byte{0x06}, std::byte{0x05},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<std::array<std::uint16_t, 3>>(buffer);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, EncodesArraysOfUserDefinedTypes) {
  const std::array<bite_test::Position, 2> value{
      bite_test::Position{1.0F, 2.0F},
      bite_test::Position{3.0F, 4.0F},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());

  const auto decoded = bite::decode<std::array<bite_test::Position, 2>>(buffer);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, EncodesTupleElementsInOrder) {
  const auto value =
      std::tuple{std::uint8_t{0x11}, std::uint16_t{0x2233}, true};
  constexpr std::array expected{
      std::byte{0x11},
      std::byte{0x33},
      std::byte{0x22},
      std::byte{0x01},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<std::remove_cv_t<decltype(value)>>(buffer);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, EncodesUserDefinedStructWithoutPadding) {
  const bite_test::Padded value{.a = 0x12, .b = 0x3456789A};
  constexpr std::array expected{
      std::byte{0x12}, std::byte{0x9A}, std::byte{0x78},
      std::byte{0x56}, std::byte{0x34},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<bite_test::Padded>> buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<bite_test::Padded>(buffer);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, RoundTripsNestedUserDefinedStruct) {
  const bite_test::RobotState value{
      .id = 0x12345678,
      .position = {.x = 1.0F, .y = -2.0F},
      .sensors = {1, -2, 300, -400},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<bite_test::RobotState>>
      buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, buffer.size());

  constexpr std::array expected{
      std::byte{0x78}, std::byte{0x56}, std::byte{0x34}, std::byte{0x12},
      std::byte{0x00}, std::byte{0x00}, std::byte{0x80}, std::byte{0x3F},
      std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0xC0},
      std::byte{0x01}, std::byte{0x00}, std::byte{0xFE}, std::byte{0xFF},
      std::byte{0x2C}, std::byte{0x01}, std::byte{0x70}, std::byte{0xFE},
  };
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<bite_test::RobotState>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, EncodesEmptyArrayAndTuple) {
  std::array<std::byte, 0> buffer{};
  using EmptyArray = std::array<std::uint16_t, 0>;

  const auto encoded_array = bite::encode(EmptyArray{}, buffer);
  ASSERT_TRUE(encoded_array.has_value());
  EXPECT_EQ(*encoded_array, 0u);
  const auto decoded_array = bite::decode<EmptyArray>(buffer);
  ASSERT_TRUE(decoded_array.has_value());
  EXPECT_EQ(*decoded_array, EmptyArray{});

  const auto encoded_tuple = bite::encode(std::tuple<>{}, buffer);
  ASSERT_TRUE(encoded_tuple.has_value());
  EXPECT_EQ(*encoded_tuple, 0u);
  const auto decoded_tuple = bite::decode<std::tuple<>>(buffer);
  ASSERT_TRUE(decoded_tuple.has_value());
  EXPECT_EQ(*decoded_tuple, std::tuple<>{});
}

TEST(CompositeTest, EmptyFieldsDoNotConsumeBytes) {
  using Packet = std::tuple<std::array<std::uint16_t, 0>, std::uint8_t,
                            std::tuple<>, bool>;
  const Packet value{{}, 0xAB, {}, true};
  constexpr std::array expected{std::byte{0xAB}, std::byte{0x01}};
  std::array<std::byte, bite::fixed_encoded_size_v<Packet>> buffer{};

  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(buffer, expected);

  const auto decoded = bite::decode<Packet>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, ByteArrayPreservesBytes) {
  constexpr std::array value{std::byte{0x00}, std::byte{0xFF}, std::byte{0x80}};
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, value.size());
  EXPECT_EQ(buffer, value);
  const auto decoded = bite::decode<std::array<std::byte, 3>>(value);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, PairMatchesTupleWireFormat) {
  using Pair = std::pair<std::uint8_t, std::uint16_t>;
  using Tuple = std::tuple<std::uint8_t, std::uint16_t>;
  const Pair value{0xAB, 0x1234};
  constexpr std::array expected{std::byte{0xAB}, std::byte{0x34},
                                std::byte{0x12}};
  std::array<std::byte, bite::fixed_encoded_size_v<Pair>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(buffer, expected);
  const auto decoded = bite::decode<Pair>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
  const auto tuple = bite::decode<Tuple>(buffer);
  ASSERT_TRUE(tuple.has_value());
  EXPECT_EQ(*tuple, (Tuple{0xAB, 0x1234}));
  const std::pair<const std::uint8_t, std::uint16_t> read_only{0xAB, 0x1234};
  buffer.fill(std::byte{0});
  ASSERT_TRUE(bite::encode(read_only, buffer).has_value());
  EXPECT_EQ(buffer, expected);
}

TEST(CompositeTest, MonostateDoesNotConsumeBytes) {
  std::array buffer{std::byte{0xAA}};
  const auto encoded = bite::encode(std::monostate{}, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, 0u);
  EXPECT_EQ(buffer[0], std::byte{0xAA});
  const auto decoded = bite::decode<std::monostate>(std::array<std::byte, 0>{});
  ASSERT_TRUE(decoded.has_value());

  using Empty = std::pair<std::monostate, std::array<std::monostate, 2>>;
  const auto pair = bite::encode(Empty{}, buffer);
  ASSERT_TRUE(pair.has_value());
  EXPECT_EQ(*pair, 0u);
  EXPECT_EQ(buffer[0], std::byte{0xAA});
  EXPECT_TRUE(bite::decode<Empty>(std::array<std::byte, 0>{}).has_value());
}

TEST(CompositeTest, NestedPairsAndMonostate) {
  using Item = std::pair<std::monostate, std::uint16_t>;
  using Packet = std::tuple<std::array<Item, 2>, std::pair<std::byte, bool>>;
  const Packet value{std::array{Item{{}, 0x1234}, Item{{}, 0x5678}},
                     std::pair{std::byte{0xAB}, true}};
  constexpr std::array expected{
      std::byte{0x34}, std::byte{0x12}, std::byte{0x78},
      std::byte{0x56}, std::byte{0xAB}, std::byte{0x01},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<Packet>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(buffer, expected);
  const auto decoded = bite::decode<Packet>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, RawArrayMatchesStdArrayWireFormat) {
  std::uint16_t value[3]{0x1234, 0x5678, 0x9ABC};
  constexpr std::array expected{
      std::byte{0x34}, std::byte{0x12}, std::byte{0x78},
      std::byte{0x56}, std::byte{0xBC}, std::byte{0x9A},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(buffer, expected);

  const std::array<std::uint16_t, 3> standard{0x1234, 0x5678, 0x9ABC};
  ASSERT_TRUE(bite::encode(standard, buffer).has_value());
  EXPECT_EQ(buffer, expected);
  const auto decoded = bite::decode<std::array<std::uint16_t, 3>>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, standard);
}

TEST(CompositeTest, RawCharArrayIncludesTerminator) {
  const char value[] = "AB";
  constexpr std::array expected{std::byte{0x41}, std::byte{0x42},
                                std::byte{0x00}};
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(buffer, expected);
}

TEST(CompositeTest, RawArraysInUserDefinedPacket) {
  const bite_test::RawArrayPacket value{
      .prefix = 0xAB,
      .samples = {{0x1234, 0x5678}, {0x9ABC, 0xDEF0}},
      .flags = {true, false},
  };
  constexpr std::array expected{
      std::byte{0xAB}, std::byte{0x34}, std::byte{0x12}, std::byte{0x78},
      std::byte{0x56}, std::byte{0xBC}, std::byte{0x9A}, std::byte{0xF0},
      std::byte{0xDE}, std::byte{0x01}, std::byte{0x00},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<bite_test::RawArrayPacket>>
      buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, expected.size());
  EXPECT_EQ(buffer, expected);
  const auto decoded = bite::decode<bite_test::RawArrayPacket>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, value);
}

TEST(CompositeTest, RawArraysOfUserDefinedAndZeroSizeElements) {
  const bite_test::Padded value[2]{{0x11, 0x12345678}, {0x22, 0x9ABCDEF0}};
  constexpr std::array expected{
      std::byte{0x11}, std::byte{0x78}, std::byte{0x56}, std::byte{0x34},
      std::byte{0x12}, std::byte{0x22}, std::byte{0xF0}, std::byte{0xDE},
      std::byte{0xBC}, std::byte{0x9A},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};
  ASSERT_TRUE(bite::encode(value, buffer).has_value());
  EXPECT_EQ(buffer, expected);
  const auto decoded = bite::decode<std::array<bite_test::Padded, 2>>(expected);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ((*decoded)[0], value[0]);
  EXPECT_EQ((*decoded)[1], value[1]);

  const std::monostate zero[2]{};
  std::array sentinel{std::byte{0xAA}};
  const auto encoded = bite::encode(zero, sentinel);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, 0u);
  EXPECT_EQ(sentinel[0], std::byte{0xAA});
  using Zero = std::array<std::monostate[2], 1>;
  EXPECT_TRUE(bite::decode<Zero>(std::array<std::byte, 0>{}).has_value());
}

namespace {

struct CountingFields {
  std::uint16_t value{};
  mutable unsigned calls{};

  auto bite_fields(this auto& self) noexcept {
    ++self.calls;
    return std::tie(self.value);
  }
};

}  // namespace

TEST(CompositeTest, EncodedSizeDoesNotReadFields) {
  std::array<CountingFields, 2> value{{{0x1234, 0}, {0x5678, 0}}};
  const auto size = bite::encoded_size(value);
  ASSERT_TRUE(size.has_value());
  EXPECT_EQ(*size, 4u);
  EXPECT_EQ(value[0].calls, 0u);
  EXPECT_EQ(value[1].calls, 0u);
  value[0].value = 0xFFFF;
  const auto changed = bite::encoded_size(std::as_const(value));
  ASSERT_TRUE(changed.has_value());
  EXPECT_EQ(*changed, *size);
  EXPECT_EQ(value[0].calls, 0u);
  EXPECT_EQ(value[1].calls, 0u);

  std::array<std::byte, bite::max_encoded_size_v<decltype(value)>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, *size);
  EXPECT_EQ(value[0].calls, 1u);
  EXPECT_EQ(value[1].calls, 1u);
}
