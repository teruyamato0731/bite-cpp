#include <gtest/gtest.h>

#include "custom_codec_cases.hpp"

namespace {

TEST(CustomCodec, RoundTrips) { EXPECT_TRUE(probe::normal()); }

TEST(CustomCodec, RejectsInvalidSourceBeforeWrite) {
  EXPECT_TRUE(probe::invalid());
}

TEST(CustomCodec, DecodeErrorsAndPartialUpdates) {
  EXPECT_TRUE(probe::decode_errors());
}

TEST(CustomCodec, SequenceErrors) { EXPECT_TRUE(probe::sequence_errors()); }

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
TEST(CustomCodec, InplaceVector) {
  EXPECT_TRUE(probe::vector_errors());
  std::inplace_vector<probe::Percent, 3> values;
  static_cast<void>(values.try_emplace_back(probe::Percent{42}));
  EXPECT_TRUE(probe::round_trip(values));
}
#endif

TEST(CustomCodec, SizeOverflow) { EXPECT_TRUE(probe::overflow()); }

TEST(CustomCodec, NestedBoundsAndErrorPrecedence) {
  EXPECT_TRUE(probe::additional_contracts());
}

TEST(CustomCodec, PublicCursorContract) {
  EXPECT_TRUE(probe::cursor_contract());
}

TEST(CustomCodec, UnstableSourcePhysicalAndEqualLimits) {
  EXPECT_TRUE(probe::divergent_boundaries());
}

TEST(CustomCodec, UnstableSourceInheritedLimit) {
  EXPECT_TRUE(probe::divergence());
}

TEST(CustomCodec, EncodeOnlyAndCapacity) {
  std::array bytes{std::byte{0xA5}, std::byte{0xA5}};
  const probe::EncodeOnly value{0x1234};
  const auto short_result = bite::encode(value, std::span{bytes}.first(1));
  ASSERT_FALSE(short_result);
  EXPECT_EQ(short_result.error(),
            (bite::error{bite::error_code::buffer_too_small, 1}));
  EXPECT_EQ(bytes, (std::array{std::byte{0xA5}, std::byte{0xA5}}));
  EXPECT_EQ(bite::encoded_size(value), 2);
  EXPECT_EQ(bite::encode(value, bytes), 2);
  EXPECT_EQ(bytes, (std::array{std::byte{0x34}, std::byte{0x12}}));
}

TEST(CustomCodec, ArrayAndBorrowedDestination) {
  const std::array source{probe::Percent{12}, probe::Percent{34}};
  EXPECT_TRUE(probe::round_trip(source));

  std::array<std::byte, 4> bytes{};
  const auto size = bite::encode(std::span{source}.subspan(0), bytes);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, bytes.size());
  std::array<probe::Percent, 2> target{};
  auto view = std::span{target}.subspan(0);
  ASSERT_TRUE(bite::decode_into(bytes, view));
  EXPECT_EQ(target[0].value, 12);
  EXPECT_EQ(target[1].value, 34);
}

}  // namespace
