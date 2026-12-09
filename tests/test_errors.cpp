#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

#include "test_types.hpp"

TEST(EncodingErrorTest, TooSmallBufferDoesNotModifyOutput) {
  std::array<std::byte, 4> storage{};
  storage.fill(std::byte{0xAA});

  const auto result =
      bite::encode(std::uint32_t{0x12345678}, std::span{storage}.first<3>());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(),
            (bite::error{bite::error_code::buffer_too_small, 3}));
  EXPECT_EQ(storage, (std::array{
                         std::byte{0xAA},
                         std::byte{0xAA},
                         std::byte{0xAA},
                         std::byte{0xAA},
                     }));
}

TEST(DecodingErrorTest, ReportsUnexpectedEndOffset) {
  const std::array input{std::byte{0x34}, std::byte{0x12}};

  const auto result = bite::decode<std::uint32_t>(input);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::unexpected_end, 2}));
}

TEST(DecodingErrorTest, RejectsTrailingBytes) {
  const std::array input{
      std::byte{0x34},
      std::byte{0x12},
      std::byte{0xFF},
  };

  const auto result = bite::decode<std::uint16_t>(input);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::trailing_bytes, 2}));
}

TEST(DecodingErrorTest, ReportsInvalidBoolOffsetInStruct) {
  const std::array input{
      std::byte{0x34},
      std::byte{0x12},
      std::byte{0x02},
  };

  const auto result = bite::decode<bite_test::BoolPacket>(input);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 2}));
}

TEST(DecodingErrorTest, RejectsInvalidStandaloneBool) {
  const std::array input{std::byte{0x02}};

  const auto result = bite::decode<bool>(input);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 0}));
}

TEST(EncodingErrorTest, AllShortNestedBuffersRemainUnchanged) {
  const bite_test::RobotState value{
      .id = 0x12345678,
      .position = {.x = 1.0F, .y = -2.0F},
      .sensors = {1, -2, 300, -400},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<bite_test::RobotState>>
      storage{};
  storage.fill(std::byte{0xAA});
  const auto original = storage;

  for (std::size_t size = 0; size < storage.size(); ++size) {
    SCOPED_TRACE(size);
    const auto result = bite::encode(value, std::span{storage}.first(size));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::buffer_too_small, size}));
    EXPECT_EQ(storage, original);
  }
}

TEST(EncodingErrorTest, LargerOutputPreservesUnusedBytes) {
  std::array<std::byte, 6> storage{};
  storage.fill(std::byte{0xAA});

  const auto result =
      bite::encode(std::uint16_t{0x1234}, std::span{storage}.subspan(1, 4));
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(*result, 2u);
  EXPECT_EQ(storage, (std::array{
                         std::byte{0xAA},
                         std::byte{0x34},
                         std::byte{0x12},
                         std::byte{0xAA},
                         std::byte{0xAA},
                         std::byte{0xAA},
                     }));
}

TEST(DecodingErrorTest, ReportsEveryTruncatedNestedInputOffset) {
  const bite_test::RobotState value{
      .id = 0x12345678,
      .position = {.x = 1.0F, .y = -2.0F},
      .sensors = {1, -2, 300, -400},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<bite_test::RobotState>>
      input{};
  ASSERT_TRUE(bite::encode(value, input).has_value());

  for (std::size_t size = 0; size < input.size(); ++size) {
    SCOPED_TRACE(size);
    const auto result =
        bite::decode<bite_test::RobotState>(std::span{input}.first(size));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::unexpected_end, size}));
  }
}

TEST(DecodingErrorTest, RejectsEveryInvalidBoolByte) {
  for (unsigned int raw = 2; raw <= 255; ++raw) {
    SCOPED_TRACE(raw);
    const std::array input{static_cast<std::byte>(raw)};
    const auto result = bite::decode<bool>(input);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 0}));
  }
}

TEST(DecodingErrorTest, PropagatesInvalidBoolInNestedArrayAndTuple) {
  using Packet = std::tuple<std::uint16_t, std::array<bool, 3>>;
  constexpr std::array input{
      std::byte{0x34}, std::byte{0x12}, std::byte{0x01},
      std::byte{0xFF}, std::byte{0x00},
  };
  const auto result = bite::decode<Packet>(input);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 3}));
}

TEST(DecodingErrorTest, EmptyTupleRejectsTrailingBytes) {
  constexpr std::array input{std::byte{0x00}};
  const auto result = bite::decode<std::tuple<>>(input);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::trailing_bytes, 0}));
}

TEST(EncodingErrorTest, PairTooSmallBufferDoesNotModifyOutput) {
  const std::pair value{std::uint16_t{0x1234}, true};
  std::array buffer{std::byte{0xAA}, std::byte{0xAA}};
  const auto result = bite::encode(value, buffer);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(),
            (bite::error{bite::error_code::buffer_too_small, 2}));
  EXPECT_EQ(buffer, (std::array{std::byte{0xAA}, std::byte{0xAA}}));
}

TEST(DecodingErrorTest, PairWithMonostatePreservesErrorOffsets) {
  using Packet = std::pair<std::pair<std::uint16_t, std::monostate>, bool>;
  const std::array invalid{std::byte{0x34}, std::byte{0x12}, std::byte{0x02}};
  const auto truncated = bite::decode<Packet>(std::span{invalid}.first<2>());
  ASSERT_FALSE(truncated.has_value());
  EXPECT_EQ(truncated.error(),
            (bite::error{bite::error_code::unexpected_end, 2}));
  const auto bad_bool = bite::decode<Packet>(invalid);
  ASSERT_FALSE(bad_bool.has_value());
  EXPECT_EQ(bad_bool.error(), (bite::error{bite::error_code::invalid_bool, 2}));
  const std::array trailing{std::byte{0x34}, std::byte{0x12}, std::byte{0x01},
                            std::byte{0xFF}};
  const auto extra = bite::decode<Packet>(trailing);
  ASSERT_FALSE(extra.has_value());
  EXPECT_EQ(extra.error(), (bite::error{bite::error_code::trailing_bytes, 3}));
}

TEST(DecodingErrorTest, MonostateRejectsNonemptyInput) {
  const std::array input{std::byte{0x00}};
  const auto result = bite::decode<std::monostate>(input);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::trailing_bytes, 0}));
}

TEST(EncodingErrorTest, RawArrayTooSmallBufferDoesNotModifyOutput) {
  const std::uint16_t value[2][2]{{0x1234, 0x5678}, {0x9ABC, 0xDEF0}};
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> storage{};
  storage.fill(std::byte{0xAA});
  const auto original = storage;
  for (std::size_t size = 0; size < storage.size(); ++size) {
    SCOPED_TRACE(size);
    const auto result = bite::encode(value, std::span{storage}.first(size));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::buffer_too_small, size}));
    EXPECT_EQ(storage, original);
  }
}

TEST(DecodingErrorTest, RawArrayFieldsPreserveErrorOffsets) {
  using Packet = bite_test::RawArrayPacket;
  std::array<std::byte, bite::fixed_encoded_size_v<Packet> + 1> input{};
  for (std::size_t size = 0; size < bite::fixed_encoded_size_v<Packet>;
       ++size) {
    SCOPED_TRACE(size);
    const auto result = bite::decode<Packet>(std::span{input}.first(size));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::unexpected_end, size}));
  }
  const auto extra = bite::decode<Packet>(input);
  ASSERT_FALSE(extra.has_value());
  EXPECT_EQ(extra.error(), (bite::error{bite::error_code::trailing_bytes, 11}));

  input[10] = std::byte{0x02};
  const auto invalid = bite::decode<Packet>(std::span{input}.first<11>());
  ASSERT_FALSE(invalid.has_value());
  EXPECT_EQ(invalid.error(), (bite::error{bite::error_code::invalid_bool, 10}));
}

TEST(DecodingErrorTest, FirstFieldErrorTakesPrecedenceOverLengthErrors) {
  using Packet = std::tuple<bool, std::bitset<10>, std::uint16_t>;
  static_assert(bite::fixed_encoded_size_v<Packet> == 5);
  constexpr std::array input{
      std::byte{0x02}, std::byte{0x05}, std::byte{0xFF},
      std::byte{0x34}, std::byte{0x12}, std::byte{0x00},
  };

  for (const std::size_t size : std::array<std::size_t, 3>{1, 3, 6}) {
    SCOPED_TRACE(size);
    const auto result = bite::decode<Packet>(std::span{input}.first(size));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 0}));
  }
}

TEST(DecodingErrorTest, PaddingErrorPrecedesLaterErrorsAndTrailingBytes) {
  using Packet = std::tuple<bool, std::bitset<10>, std::uint16_t>;
  std::array input{
      std::byte{0x01}, std::byte{0x05}, std::byte{0xFF},
      std::byte{0x34}, std::byte{0x12}, std::byte{0x00},
  };
  const auto missing_padding =
      bite::decode<Packet>(std::span{input}.first<2>());
  ASSERT_FALSE(missing_padding.has_value());
  EXPECT_EQ(missing_padding.error(),
            (bite::error{bite::error_code::unexpected_end, 2}));

  for (const std::size_t size : std::array<std::size_t, 2>{3, 6}) {
    SCOPED_TRACE(size);
    const auto result = bite::decode<Packet>(std::span{input}.first(size));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::invalid_bitset_padding, 2}));
  }

  input[2] = std::byte{0x02};
  const auto short_input = bite::decode<Packet>(std::span{input}.first<4>());
  ASSERT_FALSE(short_input.has_value());
  EXPECT_EQ(short_input.error(),
            (bite::error{bite::error_code::unexpected_end, 4}));
  const auto extra = bite::decode<Packet>(input);
  ASSERT_FALSE(extra.has_value());
  EXPECT_EQ(extra.error(), (bite::error{bite::error_code::trailing_bytes, 5}));
}

TEST(RuntimeSizeTest, CheckedArithmeticBoundaries) {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  using bite::detail::checked_add;
  using bite::detail::checked_multiply;
  EXPECT_EQ(checked_add(maximum - 1, 1), maximum);
  EXPECT_FALSE(checked_add(maximum, 1));
  EXPECT_EQ(checked_multiply(maximum, 0), 0u);
  EXPECT_EQ(checked_multiply(0, maximum), 0u);
  EXPECT_EQ(checked_multiply(maximum, 1), maximum);
  EXPECT_EQ(checked_multiply(maximum / 2, 2), maximum - 1);
  EXPECT_FALSE(checked_multiply(maximum / 2 + 1, 2));
  EXPECT_FALSE(checked_multiply(2, maximum / 2 + 1));
}

TEST(RuntimeSizeTest, CheckedMeasurementReportsContributionOffset) {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  std::size_t offset = maximum - 1;
  const auto overflow = bite::detail::checked_advance_size(offset, 2);
  ASSERT_FALSE(overflow);
  EXPECT_EQ(overflow.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 1}));
  EXPECT_EQ(offset, maximum - 1);

  // Exercise the checked traversal with finite subtrees at large offsets;
  // no huge object, invalid view or unbounded public schema is needed.
  const std::array<std::optional<std::uint16_t>, 2> values{std::nullopt,
                                                           std::uint16_t{42}};
  offset = maximum - 3;
  const auto nested = bite::detail::measure_value<true>(values, offset);
  ASSERT_FALSE(nested);
  EXPECT_EQ(nested.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 1}));
  EXPECT_EQ(offset, maximum - 1);

  offset = maximum;
  const auto flag =
      bite::detail::measure_value<true>(std::optional<std::uint16_t>{}, offset);
  ASSERT_FALSE(flag);
  EXPECT_EQ(flag.error(),
            (bite::error{bite::error_code::size_overflow, maximum}));
  const auto index =
      bite::detail::measure_value<true>(std::variant<std::monostate>{}, offset);
  ASSERT_FALSE(index);
  EXPECT_EQ(index.error(), flag.error());
  EXPECT_EQ(offset, maximum);
}

TEST(RuntimeSizeTest, CheckedAndBoundedMeasurementsAgree) {
  using Value = std::variant<std::monostate, std::optional<std::uint16_t>>;
  const std::array values{Value{}, Value{std::in_place_index<1>},
                          Value{std::in_place_index<1>, std::uint16_t{42}}};
  const std::span view{values};
  std::size_t offset = 0;
  const auto checked = bite::detail::measure_value<true>(view, offset);
  const auto ordinary = bite::encoded_size(view);
  ASSERT_TRUE(checked);
  ASSERT_TRUE(ordinary);
  EXPECT_EQ(offset, *ordinary);
  std::array<std::byte, bite::max_encoded_size_v<decltype(view)>> output{};
  const auto written = bite::encode(view, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, offset);
}
