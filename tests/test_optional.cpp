#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

namespace {

using Optional = std::optional<std::uint16_t>;

struct Packet {
  std::uint8_t prefix{};
  std::optional<std::tuple<std::uint16_t, bool>> payload{};
  std::uint8_t suffix{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.payload, self.suffix);
  }
};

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

}  // namespace

TEST(OptionalTest, AbsentAndPresentGoldenBytes) {
  std::array<std::byte, bite::max_encoded_size_v<Optional>> output{};
  output.fill(std::byte{0xAA});
  const auto absent = bite::encode(Optional{}, output);
  ASSERT_TRUE(absent);
  EXPECT_EQ(*absent, 1u);
  EXPECT_EQ(output,
            (std::array{std::byte{0}, std::byte{0xAA}, std::byte{0xAA}}));
  const auto decoded_absent =
      bite::decode<Optional>(std::span{output}.first(*absent));
  ASSERT_TRUE(decoded_absent);
  EXPECT_FALSE(decoded_absent->has_value());

  const auto present = bite::encode(Optional{0x1234}, output);
  ASSERT_TRUE(present);
  EXPECT_EQ(*present, 3u);
  EXPECT_EQ(output,
            (std::array{std::byte{1}, std::byte{0x34}, std::byte{0x12}}));
  const auto decoded_present = bite::decode<Optional>(output);
  ASSERT_TRUE(decoded_present);
  EXPECT_EQ(*decoded_present, Optional{0x1234});
}

TEST(OptionalTest, ZeroSizePayloadStillHasPresenceByte) {
  using Empty = std::optional<std::monostate>;
  std::array<std::byte, bite::fixed_encoded_size_v<Empty>> output{};
  ASSERT_TRUE(bite::encode(Empty{}, output));
  EXPECT_EQ(output[0], std::byte{0});
  const auto absent = bite::decode<Empty>(output);
  ASSERT_TRUE(absent);
  EXPECT_FALSE(absent->has_value());
  ASSERT_TRUE(bite::encode(Empty{std::in_place}, output));
  EXPECT_EQ(output[0], std::byte{1});
  const auto present = bite::decode<Empty>(output);
  ASSERT_TRUE(present);
  EXPECT_TRUE(present->has_value());
}

TEST(OptionalTest, NestedOptionalDistinguishesAllThreeStates) {
  using Nested = std::optional<Optional>;
  std::array<std::byte, bite::max_encoded_size_v<Nested>> output{};
  const std::array values{Nested{}, Nested{std::in_place},
                          Nested{Optional{0x1234}}};
  constexpr std::array sizes{1u, 2u, 4u};
  for (std::size_t i = 0; i < values.size(); ++i) {
    output.fill(std::byte{0xAA});
    const auto encoded = bite::encode(values[i], output);
    ASSERT_TRUE(encoded);
    EXPECT_EQ(*encoded, sizes[i]);
    EXPECT_EQ(output[0], i == 0 ? std::byte{0} : std::byte{1});
    if (i != 0) {
      EXPECT_EQ(output[1], i == 1 ? std::byte{0} : std::byte{1});
    }
    if (i == 2) {
      EXPECT_EQ(output[2], std::byte{0x34});
      EXPECT_EQ(output[3], std::byte{0x12});
    }
    const auto decoded =
        bite::decode<Nested>(std::span{output}.first(*encoded));
    ASSERT_TRUE(decoded);
    EXPECT_EQ(*decoded, values[i]);
  }
}

TEST(OptionalTest, CompositeGoldenBytesAndExactSize) {
  const Packet value{0xAB, std::tuple{std::uint16_t{0x1234}, true}, 0xCD};
  constexpr std::array expected{std::byte{0xAB}, std::byte{1}, std::byte{0x34},
                                std::byte{0x12}, std::byte{1}, std::byte{0xCD}};
  const auto size = bite::encoded_size(value);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, expected.size());
  std::array<std::byte, expected.size()> output{};
  ASSERT_TRUE(bite::encode(value, output));
  EXPECT_EQ(output, expected);
  const auto decoded = bite::decode<Packet>(output);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(decoded->prefix, value.prefix);
  EXPECT_EQ(decoded->payload, value.payload);
  EXPECT_EQ(decoded->suffix, value.suffix);
}

TEST(OptionalTest, ArraysAndPairsComposeVariableSizes) {
  const Optional values[2][2]{{Optional{1}, std::nullopt},
                              {std::nullopt, Optional{2}}};
  constexpr std::array expected{std::byte{1}, std::byte{1}, std::byte{0},
                                std::byte{0}, std::byte{0}, std::byte{1},
                                std::byte{2}, std::byte{0}};
  std::array<std::byte, expected.size()> output{};
  ASSERT_TRUE(bite::encode(values, output));
  EXPECT_EQ(output, expected);
  Optional dest[2][2]{};
  ASSERT_TRUE(bite::decode_into(output, dest));
  for (std::size_t i = 0; i < 2; ++i) {
    for (std::size_t j = 0; j < 2; ++j) {
      EXPECT_EQ(dest[i][j], values[i][j]);
    }
  }
  using Pair = std::pair<Optional, bool>;
  const Pair pair{std::nullopt, true};
  std::array<std::byte, 2> pair_bytes{};
  ASSERT_TRUE(bite::encode(pair, pair_bytes));
  EXPECT_EQ(pair_bytes, (std::array{std::byte{0}, std::byte{1}}));
  Pair decoded_pair{};
  ASSERT_TRUE(bite::decode_into(pair_bytes, decoded_pair));
  EXPECT_EQ(decoded_pair, pair);
}

TEST(OptionalTest, CapacityCheckedBeforeAnyWrite) {
  for (const Packet value :
       {Packet{0xAB, std::nullopt, 0xCD},
        Packet{0xAB, std::tuple{std::uint16_t{0x1234}, true}, 0xCD}}) {
    const auto size = bite::encoded_size(value);
    ASSERT_TRUE(size);
    std::array<std::byte, bite::max_encoded_size_v<Packet> + 2> output{};
    output.fill(std::byte{0xAA});
    const auto original = output;
    for (std::size_t n = 0; n < *size; ++n) {
      const auto result = bite::encode(value, std::span{output}.subspan(1, n));
      ASSERT_FALSE(result);
      EXPECT_EQ(result.error(),
                (bite::error{bite::error_code::buffer_too_small, n}));
      EXPECT_EQ(output, original);
    }
    const auto result =
        bite::encode(value, std::span{output}.subspan(1, *size));
    ASSERT_TRUE(result);
    EXPECT_EQ(*result, *size);
    EXPECT_EQ(output.front(), std::byte{0xAA});
    EXPECT_EQ(output[1 + *size], std::byte{0xAA});
  }
}

TEST(OptionalTest, InvalidOrMissingFlagPreservesDestination) {
  Optional value{0xFFFF};
  for (const auto byte : {std::byte{2}, std::byte{0xFF}}) {
    const auto result = bite::decode_into(std::array{byte}, value);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 0}));
    EXPECT_EQ(value, Optional{0xFFFF});
  }
  const auto missing = bite::decode_into({}, value);
  ASSERT_FALSE(missing);
  EXPECT_EQ(missing.error(),
            (bite::error{bite::error_code::unexpected_end, 0}));
  EXPECT_EQ(value, Optional{0xFFFF});
}

TEST(OptionalTest, FlagErrorsPrecedeLaterReadsAndTrailingBytes) {
  Packet value{0xFF, std::tuple{std::uint16_t{0xFFFF}, false}, 0xEE};
  constexpr std::array input{std::byte{0xAB}, std::byte{2}, std::byte{0xCD}};
  for (std::size_t n = 2; n <= input.size(); ++n) {
    const auto prefix = std::span{input}.first(n);
    const auto result = bite::decode_into(prefix, value);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), (bite::error{bite::error_code::invalid_bool, 1}));
    const auto returned = bite::decode<Packet>(prefix);
    ASSERT_FALSE(returned);
    EXPECT_EQ(returned.error(), result.error());
    EXPECT_EQ(value.prefix, 0xAB);
    ASSERT_TRUE(value.payload);
    EXPECT_EQ(std::get<0>(*value.payload), 0xFFFF);
    EXPECT_EQ(value.suffix, 0xEE);
  }
}

TEST(OptionalTest, TruncatedPayloadAndInnerErrorPermitPartialUpdates) {
  using Value = std::optional<std::tuple<std::uint16_t, bool>>;
  Value value{};
  constexpr std::array short_input{std::byte{1}, std::byte{0x34},
                                   std::byte{0x12}};
  const auto result = bite::decode_into(short_input, value);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(), (bite::error{bite::error_code::unexpected_end, 3}));
  ASSERT_TRUE(value);
  EXPECT_EQ(std::get<0>(*value), 0x1234);
  EXPECT_FALSE(std::get<1>(*value));

  constexpr std::array invalid{std::byte{1}, std::byte{0x78}, std::byte{0x56},
                               std::byte{2}};
  std::get<1>(*value) = true;
  const auto bad = bite::decode_into(invalid, value);
  ASSERT_FALSE(bad);
  EXPECT_EQ(bad.error(), (bite::error{bite::error_code::invalid_bool, 3}));
  EXPECT_EQ(std::get<0>(*value), 0x5678);
  EXPECT_TRUE(std::get<1>(*value));
}

TEST(OptionalTest, TrailingBytesReportedAfterResetOrPayloadDecode) {
  Optional value{0xFFFF};
  const auto absent =
      bite::decode_into(std::array{std::byte{0}, std::byte{0xAA}}, value);
  ASSERT_FALSE(absent);
  EXPECT_EQ(absent.error(), (bite::error{bite::error_code::trailing_bytes, 1}));
  EXPECT_FALSE(value);

  const auto present =
      bite::decode_into(std::array{std::byte{1}, std::byte{0x34},
                                   std::byte{0x12}, std::byte{0xAA}},
                        value);
  ASSERT_FALSE(present);
  EXPECT_EQ(present.error(),
            (bite::error{bite::error_code::trailing_bytes, 3}));
  EXPECT_EQ(value, Optional{0x1234});
}

TEST(OptionalTest, ReusesEngagedImmovablePayloadAndResetsWhenAbsent) {
  std::optional<Immovable> value{std::in_place};
  value->omitted = 99;
  constexpr std::array present{std::byte{1}, std::byte{0x34}, std::byte{0x12}};
  ASSERT_TRUE(bite::decode_into(present, value));
  ASSERT_TRUE(value);
  EXPECT_EQ(value->value, 0x1234);
  EXPECT_EQ(value->omitted, 99);
  ASSERT_TRUE(bite::decode_into(std::array{std::byte{0}}, value));
  EXPECT_FALSE(value);
  ASSERT_TRUE(bite::decode_into(present, value));
  ASSERT_TRUE(value);
  EXPECT_EQ(value->value, 0x1234);
  EXPECT_EQ(value->omitted, 42);
}
