#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>

#include "archive_elements_cases.hpp"
#include "custom_codec_cases.hpp"

namespace elements_probe {

struct Shared {
  std::uint8_t count{};
  std::array<std::uint16_t, 3> words{};
  std::array<bool, 3> flags{};
};

struct Sticky {
  bool flag{};
  std::array<std::uint16_t, 2> values{99, 99};
};

}  // namespace elements_probe

template <>
struct bite::schema<elements_probe::Shared> {
  using size = bite::bounded_size<10>;
  static constexpr void encode(const elements_probe::Shared& v,
                               auto& a) noexcept {
    a.bite(v.count)
        .bite_elements(v.words, v.count)
        .bite_elements(v.flags, v.count);
  }
  static constexpr void decode(elements_probe::Shared& v, auto& a) noexcept {
    a.bite(v.count)
        .bite_elements(v.words, v.count)
        .bite_elements(v.flags, v.count);
  }
};

template <>
struct bite::schema<elements_probe::Sticky> {
  using size = bite::fixed_size<5>;
  static constexpr void encode(const elements_probe::Sticky& v,
                               auto& a) noexcept {
    a.bite(v.flag).bite_elements(v.values, 2);
  }
  static constexpr void decode(elements_probe::Sticky& v, auto& a) noexcept {
    a.bite(v.flag).bite_elements(v.values, -1).bite_elements(v.values, 2);
    a.fail();
  }
};

namespace {

using elements_probe::Packet;
using enum bite::error_code;
using E = bite::detail::encode_archive<probe::Angle>;
using D = bite::detail::decode_archive<probe::Angle>;
using Words = std::array<std::uint16_t, 3>;

template <class A, class T, class C>
concept accepts = requires(A& a, T&& v, C count) {
  { a.bite_elements(std::forward<T>(v), count) } noexcept -> std::same_as<A&>;
};

template <class A, class T>
concept accepts_without_count = requires(A& a, T& v) { a.bite_elements(v); };

enum class CountEnum : unsigned { one = 1 };
struct Convertible {
  constexpr operator int() const noexcept { return 1; }
};

static_assert(accepts<E, Words&, int> && accepts<E, const Words&, wchar_t>);
static_assert(accepts<E, Words, char8_t> && accepts<E, Words&, char16_t>);
static_assert(accepts<E, Words&, char32_t> &&
              accepts<E, Words&, std::uint64_t>);
static_assert(accepts<E, std::span<const int>, int>);
static_assert(accepts<E, std::span<int, 2>, int>);
static_assert(accepts<E, std::string_view, int>);
static_assert(accepts<D, Words&, int> && accepts<D, int (&)[2], int>);
static_assert(!accepts<D, Words, int> && !accepts<D, const Words&, int>);
static_assert(!accepts<D, volatile Words&, int>);
static_assert(!accepts<E, volatile Words&, int>);
static_assert(!accepts<D, std::span<int>&, int>);
static_assert(!accepts<D, std::span<int, 2>&, int>);
static_assert(!accepts<D, std::string_view&, int>);
static_assert(!accepts<D, std::array<std::span<int>, 2>&, int>);
static_assert(!accepts<D, std::array<std::optional<std::span<int>>, 2>&, int>);
static_assert(!accepts<D, std::array<const int, 2>&, int>);
static_assert(!accepts<D, std::array<probe::EncodeOnly, 2>&, int>);
static_assert(!accepts<E, std::array<probe::Angle, 2>&, int>);
static_assert(!accepts<D, std::array<probe::Angle, 2>&, int>);
static_assert(!accepts<E, int&, int> && !accepts<D, int&, int>);
static_assert(!accepts<E, Words&, bool> && !accepts<D, Words&, bool>);
static_assert(!accepts<E, Words&, double> && !accepts<D, Words&, double>);
static_assert(!accepts<E, Words&, CountEnum> && !accepts<D, Words&, CountEnum>);
static_assert(!accepts<E, Words&, Convertible>);
static_assert(!accepts_without_count<E, Words>);
static_assert(!accepts_without_count<D, Words>);
// The outer ordinary fixed sequence has an unrepresentable wire size.
// Its storage can still be used with a runtime prefix count.
static_assert(!bite::encodable<std::array<probe::Huge, 2>>);
static_assert(accepts<E, std::array<probe::Huge, 2>&, int>);

constexpr auto wide_count() -> bool {
  constexpr auto n = std::numeric_limits<std::uint64_t>::max();
  const auto result = bite::detail::validate_element_count(n, 3, 7);
  return !result &&
         result.error() ==
             bite::error{std::numeric_limits<std::size_t>::digits < 64
                             ? invalid_value
                             : sequence_capacity_exceeded,
                         7};
}
static_assert(wide_count());

constexpr auto round_trip() -> bool {
  Packet<Words> source{2, {0x1234, 0xabcd, 99}};
  std::array<std::byte, 5> bytes{};
  const std::array expected{std::byte{2}, std::byte{0x34}, std::byte{0x12},
                            std::byte{0xcd}, std::byte{0xab}};
  Packet<Words> dest{0, {99, 99, 99}};
  return bite::encoded_size(source) == 5 && bite::encode(source, bytes) == 5 &&
         bytes == expected && bite::decode_into(bytes, dest) &&
         dest.count == 2 && dest.values == Words{0x1234, 0xabcd, 99};
}
static_assert(round_trip());

TEST(ArchiveElementsTest, FixedArraysAndViews) {
  EXPECT_TRUE(round_trip());
  const std::array expected{std::byte{2}, std::byte{0x34}, std::byte{0x12},
                            std::byte{0xcd}, std::byte{0xab}};
  std::array<std::byte, 7> bytes{};
  Packet<std::uint16_t[3]> c_array{2, {0x1234, 0xabcd, 99}};
  EXPECT_EQ(bite::encode(c_array, bytes), 5u);
  EXPECT_TRUE(std::ranges::equal(std::span{bytes}.first(5), expected));
  Packet<std::uint16_t[3]> dest{0, {99, 99, 99}};
  ASSERT_TRUE(bite::decode_into(expected, dest));
  EXPECT_EQ(dest.values[2], 99);
  const Words words{0x1234, 0xabcd, 99};
  const Packet<std::span<const std::uint16_t, 3>> fixed{2, std::span{words}};
  EXPECT_EQ(bite::encode(fixed, bytes), 5u);
  EXPECT_TRUE(std::ranges::equal(std::span{bytes}.first(5), expected));
  const Packet<std::span<const std::uint16_t>> dynamic{2, std::span{words}};
  EXPECT_EQ(bite::encode(dynamic, bytes), 5u);
  EXPECT_TRUE(std::ranges::equal(std::span{bytes}.first(5), expected));
  EXPECT_EQ(bite::encode(Packet<std::string_view>{2, "abc"}, bytes), 3u);
  EXPECT_EQ(bytes[0], std::byte{2});
  EXPECT_EQ(bytes[1], std::byte{'a'});
  EXPECT_EQ(bytes[2], std::byte{'b'});
  for (std::uint8_t n = 0; n <= 3; ++n) {
    const auto written = bite::encode(Packet<Words>{n, words}, bytes);
    ASSERT_EQ(written, 1u + 2u * n);
    Packet<Words> target{0, {99, 99, 99}};
    ASSERT_TRUE(bite::decode_into(std::span{bytes}.first(*written), target));
    for (std::size_t i = 0; i < words.size(); ++i) {
      EXPECT_EQ(target.values[i], i < n ? words[i] : 99);
    }
  }
}

TEST(ArchiveElementsTest, CountErrorsAndPreflight) {
  std::array<std::byte, 16> bytes{};
  bytes.fill(std::byte{0xa5});
  const auto before = bytes;
  const Packet<Words, std::int32_t> negative{-1, {}};
  const auto invalid = bite::encode(negative, bytes);
  ASSERT_FALSE(invalid);
  EXPECT_EQ(invalid.error(), (bite::error{invalid_value, 4}));
  const auto excess = bite::encode(Packet<Words>{4, {}}, bytes);
  ASSERT_FALSE(excess);
  EXPECT_EQ(excess.error(), (bite::error{sequence_capacity_exceeded, 1}));
  EXPECT_EQ(bytes, before);
  const auto short_output =
      bite::encode(Packet<Words>{2, {}}, std::span{bytes}.first(4));
  ASSERT_FALSE(short_output);
  EXPECT_EQ(short_output.error(), (bite::error{buffer_too_small, 4}));
  EXPECT_EQ(bytes, before);
  Packet<Words> dest{0, {99, 99, 99}};
  const std::array bad{std::byte{4}};
  const auto decoded = bite::decode_into(bad, dest);
  ASSERT_FALSE(decoded);
  EXPECT_EQ(decoded.error(), (bite::error{sequence_capacity_exceeded, 1}));
  EXPECT_EQ(dest.values, (Words{99, 99, 99}));
  EXPECT_TRUE(wide_count());
}

TEST(ArchiveElementsTest, IndependentWideCount) {
  using Storage = std::array<std::byte, 65537>;
  Storage values{};
  values.front() = std::byte{0x12};
  values.back() = std::byte{0x34};
  std::array<std::byte, 65541> bytes{};
  for (const std::uint32_t n : {65535u, 65536u, 65537u}) {
    const Packet<std::span<const std::byte>, std::uint32_t> source{
        n, std::span{values}};
    const auto encoded = bite::encode(source, bytes);
    ASSERT_EQ(encoded, n + 4u);
    for (std::size_t i = 0; i < 4; ++i) {
      EXPECT_EQ(bytes[i], static_cast<std::byte>((n >> (8 * i)) & 0xffu));
    }
    EXPECT_TRUE(std::ranges::equal(std::span{bytes}.subspan(4, n),
                                   std::span{values}.first(n)));
    Packet<Storage, std::uint32_t> target{};
    target.values.fill(std::byte{0xa5});
    ASSERT_TRUE(bite::decode_into(std::span{bytes}.first(*encoded), target));
    EXPECT_EQ(target.count, n);
    EXPECT_TRUE(std::ranges::equal(std::span{target.values}.first(n),
                                   std::span{values}.first(n)));
    if (n < values.size()) {
      EXPECT_EQ(target.values[n], std::byte{0xa5});
    }
  }
}

TEST(ArchiveElementsTest, SharedCountAndNestedWire) {
  const elements_probe::Shared source{
      2, {0x1234, 0xabcd, 99}, {true, false, true}};
  const std::array expected{std::byte{2},    std::byte{0x34}, std::byte{0x12},
                            std::byte{0xcd}, std::byte{0xab}, std::byte{1},
                            std::byte{0}};
  std::array<std::byte, 32> bytes{};
  EXPECT_EQ(bite::encode(source, bytes), expected.size());
  for (std::size_t i = 0; i < expected.size(); ++i) {
    EXPECT_EQ(bytes[i], expected[i]) << "wire offset " << i;
  }
  EXPECT_TRUE(
      std::ranges::equal(std::span{bytes}.first(expected.size()), expected));
  elements_probe::Shared target{0, {99, 99, 99}, {false, true, true}};
  ASSERT_TRUE(bite::decode_into(expected, target));
  EXPECT_EQ(target.words, (Words{0x1234, 0xabcd, 99}));
  EXPECT_EQ(target.flags, (std::array{true, false, true}));

  using Inner = std::array<std::uint16_t, 2>;
  using Composite =
      std::tuple<bool, float, std::byte, CountEnum, char, std::optional<Inner>,
                 std::variant<std::monostate, probe::Percent>>;
  const Composite item{true,
                       1.0F,
                       std::byte{0x42},
                       CountEnum::one,
                       'x',
                       Inner{0x1234, 0xabcd},
                       probe::Percent{42}};
  const Packet<std::array<Composite, 2>> packet{1, {item, {}}};
  const auto encoded = bite::encode(packet, bytes);
  ASSERT_EQ(encoded, 19u);
  const std::array wire{
      std::byte{1},    std::byte{1},    std::byte{0},    std::byte{0},
      std::byte{0x80}, std::byte{0x3f}, std::byte{0x42}, std::byte{1},
      std::byte{0},    std::byte{0},    std::byte{0},    std::byte{'x'},
      std::byte{1},    std::byte{0x34}, std::byte{0x12}, std::byte{0xcd},
      std::byte{0xab}, std::byte{1},    std::byte{42}};
  EXPECT_TRUE(std::ranges::equal(std::span{bytes}.first(*encoded), wire));
  Packet<std::array<Composite, 2>> decoded{};
  ASSERT_TRUE(bite::decode_into(wire, decoded));
  EXPECT_EQ(std::get<1>(decoded.values[0]), 1.0F);
  EXPECT_EQ(std::get<5>(decoded.values[0]), (Inner{0x1234, 0xabcd}));
  EXPECT_EQ(std::get<probe::Percent>(std::get<6>(decoded.values[0])).value, 42);
}

TEST(ArchiveElementsTest, NestedDynamicAndZeroWidth) {
  const std::array<std::uint8_t, 2> inner{7, 8};
  const Packet<std::array<std::span<const std::uint8_t>, 1>> packet{
      1, {std::span{inner}}};
  std::array<std::byte, 8> bytes{};
  ASSERT_EQ(bite::encode(packet, bytes), 5u);
  const std::array wire{std::byte{1}, std::byte{2}, std::byte{0}, std::byte{7},
                        std::byte{8}};
  EXPECT_TRUE(std::ranges::equal(std::span{bytes}.first(5), wire));
  EXPECT_EQ(bite::encode(Packet<std::array<std::monostate, 4>>{4, {}}, bytes),
            1u);
  const std::array zero_wire{std::byte{4}};
  EXPECT_TRUE((bite::decode<Packet<std::array<std::monostate, 4>>>(zero_wire)));
}

TEST(ArchiveElementsTest, BoundaryPartialUpdateAndStickyError) {
  Packet<Words> target{0, {99, 99, 99}};
  const std::array truncated{std::byte{2}, std::byte{0x34}, std::byte{0x12},
                             std::byte{0xcd}};
  const auto result = bite::decode_into(truncated, target);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(), (bite::error{unexpected_end, 4}));
  EXPECT_EQ(target.values, (Words{0x1234, 99, 99}));

  elements_probe::Sticky sticky{};
  const std::array invalid{std::byte{2}, std::byte{1}, std::byte{0},
                           std::byte{2}, std::byte{0}};
  const auto stopped = bite::decode_into(invalid, sticky);
  ASSERT_FALSE(stopped);
  EXPECT_EQ(stopped.error(), (bite::error{invalid_bool, 0}));
  EXPECT_EQ(sticky.values, (std::array<std::uint16_t, 2>{99, 99}));

  using Limited = Packet<Words, std::uint8_t, bite::bounded_size<3>>;
  const std::array full{std::byte{2}, std::byte{0x34}, std::byte{0x12},
                        std::byte{0xcd}, std::byte{0xab}};
  Limited limited{0, {99, 99, 99}};
  const auto bounded = bite::decode_into(full, limited);
  ASSERT_FALSE(bounded);
  EXPECT_EQ(bounded.error(), (bite::error{custom_size_mismatch, 3}));
  EXPECT_EQ(limited.values, (Words{0x1234, 99, 99}));
  const auto measured = bite::encoded_size(Limited{2, {}});
  ASSERT_FALSE(measured);
  EXPECT_EQ(measured.error(), (bite::error{custom_size_mismatch, 3}));
  using Fixed = Packet<Words, std::uint8_t, bite::fixed_size<5>>;
  const auto short_fixed = bite::encoded_size(Fixed{1, {}});
  ASSERT_FALSE(short_fixed);
  EXPECT_EQ(short_fixed.error(), (bite::error{custom_size_mismatch, 3}));

  Packet<std::array<bool, 3>> flags{0, {false, false, true}};
  const std::array malformed{std::byte{3}, std::byte{1}, std::byte{2},
                             std::byte{0}};
  const auto bad_flag = bite::decode_into(malformed, flags);
  ASSERT_FALSE(bad_flag);
  EXPECT_EQ(bad_flag.error(), (bite::error{invalid_bool, 2}));
  EXPECT_EQ(flags.values, (std::array{true, false, true}));
}

TEST(ArchiveElementsTest, CheckedMeasurementAndStickyCounting) {
  auto offset = std::numeric_limits<std::size_t>::max() - 1;
  const auto start = offset;
  E a{offset, {bite::detail::size_kind::unbounded, 0, true}};
  const Words words{1, 2, 3};
  EXPECT_FALSE(a.bite_elements(words, 1));
  EXPECT_EQ(a.result().error(), (bite::error{size_overflow, start}));
  a.bite_elements(words, -1).bite(std::uint8_t{1});
  EXPECT_EQ(a.result().error(), (bite::error{size_overflow, start}));
  EXPECT_EQ(offset, start);
}

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
using Vector = std::inplace_vector<std::uint16_t, 3>;
static_assert(accepts<E, Vector&, int> && accepts<D, Vector&, int>);
static_assert(!accepts<D, std::inplace_vector<probe::Immovable, 2>&, int>);
static_assert(!accepts<D, std::inplace_vector<std::span<int>, 2>&, int>);
TEST(ArchiveElementsTest, InplaceVectorResize) {
  Packet<Vector> source{2, {0x1234, 0xabcd, 99}};
  std::array<std::byte, 7> bytes{};
  ASSERT_EQ(bite::encode(source, bytes), 5u);
  const std::array wire{std::byte{2}, std::byte{0x34}, std::byte{0x12},
                        std::byte{0xcd}, std::byte{0xab}};
  EXPECT_TRUE(std::ranges::equal(std::span{bytes}.first(5), wire));
  Packet<Vector> target{0, {99}};
  ASSERT_TRUE(bite::decode_into(wire, target));
  EXPECT_EQ(target.values, (Vector{0x1234, 0xabcd}));
  const std::array shrink{std::byte{1}, std::byte{7}, std::byte{0}};
  ASSERT_TRUE(bite::decode_into(shrink, target));
  EXPECT_EQ(target.values, (Vector{7}));
  const std::array excess{std::byte{4}};
  const auto bad = bite::decode_into(excess, target);
  ASSERT_FALSE(bad);
  EXPECT_EQ(bad.error(), (bite::error{sequence_capacity_exceeded, 1}));
  EXPECT_EQ(target.values, (Vector{7}));
  const std::array empty{std::byte{0}};
  ASSERT_TRUE(bite::decode_into(empty, target));
  EXPECT_TRUE(target.values.empty());
  const std::array truncated{std::byte{2}, std::byte{7}, std::byte{0}};
  const auto short_read = bite::decode_into(truncated, target);
  ASSERT_FALSE(short_read);
  EXPECT_EQ(short_read.error(), (bite::error{unexpected_end, 3}));
  EXPECT_EQ(target.values, (Vector{7, 0}));
}
#endif

}  // namespace
