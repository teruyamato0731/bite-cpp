#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <variant>

namespace {

struct Message {
  std::uint8_t id;
  std::optional<std::string_view> label;
  bool active;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.id, self.label, self.active);
  }
};

}  // namespace

TEST(StringViewTest, OrdinaryAndEmptyText) {
  constexpr std::string_view text{"abc"};
  constexpr std::array expected{std::byte{3}, std::byte{0}, std::byte{0},
                                std::byte{0}, std::byte{0x61},
                                std::byte{0x62}, std::byte{0x63}};
  std::array<std::byte, 7> output{};
  const auto size = bite::encoded_size(text);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, expected.size());
  const auto written = bite::encode(text, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, expected.size());
  EXPECT_EQ(output, expected);

  for (const auto empty : {std::string_view{}, std::string_view{""}}) {
    output.fill(std::byte{0xAA});
    const auto empty_size = bite::encoded_size(empty);
    ASSERT_TRUE(empty_size);
    EXPECT_EQ(*empty_size, 4u);
    const auto count = bite::encode(empty, output);
    ASSERT_TRUE(count);
    EXPECT_EQ(*count, 4u);
    EXPECT_EQ(output, (std::array{std::byte{0}, std::byte{0}, std::byte{0},
                                 std::byte{0}, std::byte{0xAA},
                                 std::byte{0xAA}, std::byte{0xAA}}));
  }
}

TEST(StringViewTest, AllByteValuesMatchCharSpan) {
  std::array<char, 256> chars{};
  for (std::size_t i = 0; i < chars.size(); ++i) {
    chars[i] = std::bit_cast<char>(static_cast<unsigned char>(i));
  }
  const std::string_view text{chars.data(), chars.size()};
  const std::span<const char> source{chars};
  std::array<std::byte, 260> output{};
  std::array<std::byte, 260> span_output{};
  ASSERT_EQ(bite::encoded_size(text), bite::encoded_size(source));
  const auto written = bite::encode(text, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, output.size());
  ASSERT_TRUE(bite::encode(source, span_output));
  EXPECT_EQ(output, span_output);
  EXPECT_EQ(output[0], std::byte{0});
  EXPECT_EQ(output[1], std::byte{1});
  EXPECT_EQ(output[2], std::byte{0});
  EXPECT_EQ(output[3], std::byte{0});
  for (std::size_t i = 0; i < chars.size(); ++i) {
    EXPECT_EQ(output[i + 4], static_cast<std::byte>(i));
  }
  std::array<char, 256> storage{};
  std::span<char> dest{storage};
  ASSERT_TRUE(bite::decode_into(output, dest));
  EXPECT_EQ(storage, chars);
}

TEST(StringViewTest, NestedSchemasAndCapacityPreflight) {
  using Value = std::variant<std::monostate, Message>;
  const Value value{Message{7, std::string_view{"A\0B", 3}, true}};
  constexpr std::array expected{std::byte{1}, std::byte{7}, std::byte{1},
                                std::byte{3}, std::byte{0}, std::byte{0},
                                std::byte{0}, std::byte{0x41}, std::byte{0},
                                std::byte{0x42}, std::byte{1}};
  std::array<std::byte, expected.size() + 1> output{};
  output.fill(std::byte{0xAA});
  const auto original = output;
  const auto size = bite::encoded_size(value);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, expected.size());
  for (std::size_t n = 0; n < *size; ++n) {
    const auto written = bite::encode(value, std::span{output}.first(n));
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(),
              (bite::error{bite::error_code::buffer_too_small, n}));
    EXPECT_EQ(output, original);
  }
  const auto written = bite::encode(value, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, expected.size());
  for (std::size_t i = 0; i < expected.size(); ++i) {
    EXPECT_EQ(output[i], expected[i]);
  }
  EXPECT_EQ(output.back(), std::byte{0xAA});

  const std::array texts{std::string_view{"X"}, std::string_view{}};
  const auto array_size = bite::encoded_size(texts);
  ASSERT_TRUE(array_size);
  EXPECT_EQ(*array_size, 9u);
  std::array<std::byte, 9> array_output{};
  ASSERT_TRUE(bite::encode(texts, array_output));
  EXPECT_EQ(array_output, (std::array{std::byte{1}, std::byte{0}, std::byte{0},
                                      std::byte{0}, std::byte{0x58},
                                      std::byte{0}, std::byte{0}, std::byte{0},
                                      std::byte{0}}));
}

TEST(StringViewTest, CheckedCountAndSizeBoundaries) {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  constexpr auto count_max = std::numeric_limits<std::uint32_t>::max();
  EXPECT_TRUE(bite::detail::validate_sequence_count(count_max, 3));
  if constexpr (maximum > count_max) {
    const auto count = bite::detail::validate_sequence_count(
        static_cast<std::size_t>(count_max) + 1, 3);
    ASSERT_FALSE(count);
    EXPECT_EQ(count.error(),
              (bite::error{bite::error_code::sequence_count_overflow, 3}));
  }

  const std::string_view text{"AB"};
  std::size_t offset = maximum - 6;
  ASSERT_TRUE(bite::detail::measure_value<true>(text, offset));
  EXPECT_EQ(offset, maximum);
  offset = maximum - 5;
  const auto payload = bite::detail::measure_value<true>(text, offset);
  ASSERT_FALSE(payload);
  EXPECT_EQ(payload.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 1}));
  EXPECT_EQ(offset, maximum - 1);
  offset = maximum - 3;
  const auto prefix = bite::detail::measure_value<true>(text, offset);
  ASSERT_FALSE(prefix);
  EXPECT_EQ(prefix.error(),
            (bite::error{bite::error_code::size_overflow, maximum - 3}));
  EXPECT_EQ(offset, maximum - 3);
}
