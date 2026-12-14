#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

template <class T>
using Bits = std::conditional_t<
    sizeof(T) == 1, std::uint8_t,
    std::conditional_t<
        sizeof(T) == 2, std::uint16_t,
        std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>>>;

template <class T>
void check_source(const T& value, std::span<const std::byte> expected) {
  std::vector<std::byte> storage(expected.size() + 3, std::byte{0xa5});
  const auto measured = bite::encoded_size(value);
  ASSERT_TRUE(measured);
  EXPECT_EQ(*measured, expected.size());
  for (std::size_t n = 0; n <= expected.size() + 1; ++n) {
    std::ranges::fill(storage, std::byte{0xa5});
    const auto result = bite::encode(value, std::span{storage}.subspan(1, n));
    if (n < expected.size()) {
      ASSERT_FALSE(result);
      EXPECT_EQ(result.error(),
                (bite::error{bite::error_code::buffer_too_small, n}));
      EXPECT_TRUE(std::ranges::all_of(
          storage, [](auto x) { return x == std::byte{0xa5}; }));
    } else {
      ASSERT_TRUE(result);
      EXPECT_EQ(*result, expected.size());
      EXPECT_TRUE(std::ranges::equal(
          expected, std::span{storage}.subspan(1, expected.size())));
      EXPECT_EQ(storage.front(), std::byte{0xa5});
      EXPECT_EQ(storage[expected.size() + 1], std::byte{0xa5});
      EXPECT_EQ(storage.back(), std::byte{0xa5});
    }
  }
}

template <class T>
void check_type() {
  const T raw[]{std::bit_cast<T>(static_cast<Bits<T>>(0x123456789abcdef0ULL)),
                std::bit_cast<T>(std::numeric_limits<Bits<T>>::max()), T{}};
  std::array<T, 3> array{raw[0], raw[1], raw[2]};
  std::array<std::byte, 2 + 3 * sizeof(T)> wire{};
  wire[0] = std::byte{3};
  for (std::size_t i = 0; i < array.size(); ++i) {
    const auto bits = std::bit_cast<Bits<T>>(array[i]);
    for (std::size_t j = 0; j < sizeof(T); ++j) {
      wire[2 + i * sizeof(T) + j] =
          static_cast<std::byte>((bits >> (8 * j)) & 0xffu);
    }
  }
  const auto payload = std::span{wire}.subspan(2);
  check_source(raw, payload);
  check_source(array, payload);
  check_source(std::span{raw}, payload);
  check_source(std::span<const T>{array}, wire);
  check_source(std::span<T>{array}, wire);
#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
  const std::inplace_vector<T, 4> vec{raw[0], raw[1], raw[2]};
  check_source(vec, wire);
#endif
}

constexpr bool constant_encode() {
  constexpr std::array<std::uint16_t, 2> source{0x1234, 0xabcd};
  std::array<std::byte, 6> output{};
  const auto result =
      bite::encode(std::span<const std::uint16_t>{source}, output);
  return result && *result == output.size() &&
         output == std::array{std::byte{2},    std::byte{0},
                              std::byte{0x34}, std::byte{0x12},
                              std::byte{0xcd}, std::byte{0xab}};
}

static_assert(constant_encode());

}  // namespace

TEST(PrimitiveEncode, IndependentWireBytes) {
  check_type<std::byte>();
  check_type<char>();
  check_type<std::int8_t>();
  check_type<std::uint8_t>();
  check_type<std::int16_t>();
  check_type<std::uint16_t>();
  check_type<std::int32_t>();
  check_type<std::uint32_t>();
  check_type<std::int64_t>();
  check_type<std::uint64_t>();
}

TEST(PrimitiveEncode, EmptyAndText) {
  constexpr std::array zero{std::byte{0}, std::byte{0}};
  constexpr std::array<std::uint16_t, 0> empty{};
  check_source(empty, {});
  check_source(std::span{empty}, {});
  check_source(std::span<const std::uint16_t>{}, zero);
  check_source(std::string_view{}, zero);
  constexpr std::array wire{std::byte{3}, std::byte{0}, std::byte{65},
                            std::byte{0}, std::byte{66}};
  check_source(std::string_view{"A\0B", 3}, wire);
}

TEST(PrimitiveEncode, MaximumCountAndPreflight) {
  std::vector<std::uint16_t> source(65536, 0x1234);
  std::vector<std::byte> output(2 + 65535 * 2, std::byte{0xa5});
  const auto max = std::span{source}.first(65535);
  const auto short_result =
      bite::encode(max, std::span{output}.first(output.size() - 1));
  ASSERT_FALSE(short_result);
  EXPECT_EQ(
      short_result.error(),
      (bite::error{bite::error_code::buffer_too_small, output.size() - 1}));
  EXPECT_TRUE(
      std::ranges::all_of(output, [](auto x) { return x == std::byte{0xa5}; }));
  const auto too_many = bite::encode(std::span{source}, output);
  ASSERT_FALSE(too_many);
  EXPECT_EQ(too_many.error(),
            (bite::error{bite::error_code::sequence_count_overflow, 0}));
  EXPECT_TRUE(
      std::ranges::all_of(output, [](auto x) { return x == std::byte{0xa5}; }));
  const auto result = bite::encode(max, output);
  ASSERT_TRUE(result);
  EXPECT_EQ(*result, output.size());
  EXPECT_EQ(output[0], std::byte{0xff});
  EXPECT_EQ(output[1], std::byte{0xff});
  for (std::size_t i = 2; i < output.size(); i += 2) {
    ASSERT_EQ(output[i], std::byte{0x34});
    ASSERT_EQ(output[i + 1], std::byte{0x12});
  }
}

// Direct internal cursor exercise: public preflight would reject these
// insufficient buffers before any write. Preserve the existing defensive
// behavior of root and nested bounded cursors even in this situation.
TEST(PrimitiveEncode, EffectiveCursorBoundaries) {
  constexpr std::array<std::uint16_t, 3> source{0x1234, 0xabcd, 0x5678};
  constexpr std::array wire{std::byte{0x34}, std::byte{0x12}, std::byte{0xcd},
                            std::byte{0xab}, std::byte{0x78}, std::byte{0x56}};
  using bite::detail::bounded_writer;
  using bite::detail::size_kind;
  for (std::size_t physical = 0; physical <= 6; ++physical) {
    for (std::size_t parent = 0; parent <= 6; ++parent) {
      for (std::size_t child = 0; child <= 6; ++child) {
        std::array<std::byte, 8> output{};
        output.fill(std::byte{0xa5});
        bite::writer root{std::span{output}.first(physical + 1)};
        ASSERT_TRUE(root.write(std::span{wire}.first(1)));
        bounded_writer outer{root, {size_kind::bounded, parent, false}};
        bounded_writer inner{outer, {size_kind::bounded, child, false}};
        const auto result = bite::detail::encode_value(source, inner);
        const auto limit = std::min({physical, parent, child});
        const auto complete = (limit / 2) * 2;
        if (limit == wire.size()) {
          ASSERT_TRUE(result);
        } else {
          ASSERT_FALSE(result);
          const auto code = physical < std::min(parent, child)
                                ? bite::error_code::buffer_too_small
                                : bite::error_code::custom_size_mismatch;
          EXPECT_EQ(result.error(), (bite::error{code, 1 + limit}));
        }
        EXPECT_EQ(root.offset(), 1 + complete);
        EXPECT_TRUE(std::ranges::equal(std::span{wire}.first(complete),
                                       std::span{output}.subspan(1, complete)));
        EXPECT_TRUE(
            std::ranges::all_of(std::span{output}.subspan(1 + complete),
                                [](auto x) { return x == std::byte{0xa5}; }));
      }
    }
  }
}
