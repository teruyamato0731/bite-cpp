#include <gtest/gtest.h>

#include <array>
#include <bite/error.hpp>
#include <bite/reader.hpp>
#include <bite/writer.hpp>
#include <cstddef>
#include <limits>
#include <span>

TEST(ReaderTest, ReadsSequentialSpans) {
  constexpr std::array input{
      std::byte{0x12},
      std::byte{0x34},
      std::byte{0x56},
  };
  bite::reader cursor{input};
  EXPECT_EQ(cursor.offset(), 0u);
  EXPECT_EQ(cursor.remaining(), 3u);

  const auto first = cursor.read(1);
  ASSERT_TRUE(first.has_value());
  EXPECT_EQ(first->size(), 1u);
  EXPECT_EQ(first->data(), input.data());
  EXPECT_EQ((*first)[0], std::byte{0x12});
  EXPECT_EQ(cursor.offset(), 1u);
  EXPECT_EQ(cursor.remaining(), 2u);

  const auto rest = cursor.read(2);
  ASSERT_TRUE(rest.has_value());
  EXPECT_EQ(rest->size(), 2u);
  EXPECT_EQ(rest->data(), input.data() + 1);
  EXPECT_EQ((*rest)[0], std::byte{0x34});
  EXPECT_EQ((*rest)[1], std::byte{0x56});
  EXPECT_EQ(cursor.offset(), 3u);
  EXPECT_EQ(cursor.remaining(), 0u);

  const auto empty = cursor.read(0);
  ASSERT_TRUE(empty.has_value());
  EXPECT_TRUE(empty->empty());
  EXPECT_EQ(cursor.offset(), 3u);
}

TEST(ReaderTest, FailedReadDoesNotAdvanceCursor) {
  constexpr std::array input{std::byte{0x12}, std::byte{0x34}};
  bite::reader cursor{input};
  ASSERT_TRUE(cursor.read(1).has_value());

  const auto failure = cursor.read(std::numeric_limits<std::size_t>::max());
  ASSERT_FALSE(failure.has_value());
  EXPECT_EQ(failure.error(),
            (bite::error{bite::error_code::unexpected_end, 2}));
  EXPECT_EQ(cursor.offset(), 1u);
  EXPECT_EQ(cursor.remaining(), 1u);

  const auto retry = cursor.read(1);
  ASSERT_TRUE(retry.has_value());
  EXPECT_EQ((*retry)[0], std::byte{0x34});
  EXPECT_EQ(cursor.remaining(), 0u);
}

TEST(ReaderTest, HandlesEmptyInput) {
  bite::reader cursor{std::span<const std::byte>{}};
  const auto empty = cursor.read(0);
  ASSERT_TRUE(empty.has_value());
  EXPECT_TRUE(empty->empty());

  const auto failure = cursor.read(1);
  ASSERT_FALSE(failure.has_value());
  EXPECT_EQ(failure.error(),
            (bite::error{bite::error_code::unexpected_end, 0}));
  EXPECT_EQ(cursor.offset(), 0u);
  EXPECT_EQ(cursor.remaining(), 0u);
}

TEST(WriterTest, WritesSequentialSpans) {
  std::array<std::byte, 3> storage{};
  bite::writer cursor{storage};
  EXPECT_EQ(cursor.offset(), 0u);
  EXPECT_EQ(cursor.remaining(), 3u);

  constexpr std::array first{std::byte{0x12}};
  constexpr std::array rest{std::byte{0x34}, std::byte{0x56}};
  ASSERT_TRUE(cursor.write(first).has_value());
  EXPECT_EQ(cursor.offset(), 1u);
  EXPECT_EQ(cursor.remaining(), 2u);
  ASSERT_TRUE(cursor.write(rest).has_value());
  EXPECT_EQ(cursor.offset(), 3u);
  EXPECT_EQ(cursor.remaining(), 0u);
  EXPECT_EQ(storage, (std::array{
                         std::byte{0x12},
                         std::byte{0x34},
                         std::byte{0x56},
                     }));

  EXPECT_TRUE(cursor.write({}).has_value());
  EXPECT_EQ(cursor.offset(), 3u);
}

TEST(WriterTest, FailedWriteDoesNotModifyBufferOrCursor) {
  std::array<std::byte, 2> storage{};
  storage.fill(std::byte{0xAA});
  bite::writer cursor{storage};
  constexpr std::array first{std::byte{0x12}};
  constexpr std::array too_large{std::byte{0x34}, std::byte{0x56}};
  ASSERT_TRUE(cursor.write(first).has_value());
  const auto original = storage;

  const auto failure = cursor.write(too_large);
  ASSERT_FALSE(failure.has_value());
  EXPECT_EQ(failure.error(),
            (bite::error{bite::error_code::buffer_too_small, 2}));
  EXPECT_EQ(storage, original);
  EXPECT_EQ(cursor.offset(), 1u);
  EXPECT_EQ(cursor.remaining(), 1u);

  ASSERT_TRUE(cursor.write(std::span{too_large}.first(1)).has_value());
  EXPECT_EQ(storage, (std::array{std::byte{0x12}, std::byte{0x34}}));
  EXPECT_EQ(cursor.remaining(), 0u);
}

TEST(WriterTest, HandlesEmptyOutput) {
  bite::writer cursor{std::span<std::byte>{}};
  EXPECT_TRUE(cursor.write({}).has_value());

  constexpr std::array input{std::byte{0x12}};
  const auto failure = cursor.write(input);
  ASSERT_FALSE(failure.has_value());
  EXPECT_EQ(failure.error(),
            (bite::error{bite::error_code::buffer_too_small, 0}));
  EXPECT_EQ(cursor.offset(), 0u);
  EXPECT_EQ(cursor.remaining(), 0u);
}
