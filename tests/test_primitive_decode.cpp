#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <bite/bite.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <tuple>
#include <type_traits>

namespace bulk_test {

template <std::size_t N>
struct Local {
  std::array<std::uint16_t, 3> values{9, 9, 9};
  std::uint8_t following{99};
};

template <std::size_t P, std::size_t C>
struct Parent {
  std::uint8_t prefix{99};
  Local<C> child;
  std::uint8_t following{99};
};

}  // namespace bulk_test

template <std::size_t N>
struct bite::schema<bulk_test::Local<N>> {
  using size = bite::bounded_size<N>;
  static constexpr void encode(const bulk_test::Local<N>& v,
                               auto& a) noexcept {
    a.bite(v.values, v.following);
  }
  static constexpr void decode(bulk_test::Local<N>& v, auto& a) noexcept {
    a.bite(v.values, v.following);
    a.fail();
  }
};

template <std::size_t P, std::size_t C>
struct bite::schema<bulk_test::Parent<P, C>> {
  using size = bite::bounded_size<P>;
  static constexpr void encode(const bulk_test::Parent<P, C>& v,
                               auto& a) noexcept {
    a.bite(v.prefix, v.child, v.following);
  }
  static constexpr void decode(bulk_test::Parent<P, C>& v, auto& a) noexcept {
    a.bite(v.prefix, v.child, v.following);
  }
};

namespace {

enum class Word : std::uint16_t {};

using bite::detail::bulk_decode_compatible;
static_assert(bulk_decode_compatible<std::byte>(std::endian::big));
static_assert(bulk_decode_compatible<char>(std::endian::big));
static_assert(bulk_decode_compatible<std::uint64_t>(std::endian::little));
static_assert(!bulk_decode_compatible<std::uint64_t>(std::endian::big));
static_assert(!bulk_decode_compatible<bool>());
static_assert(!bulk_decode_compatible<Word>());
static_assert(!bulk_decode_compatible<float>());
static_assert(!bulk_decode_compatible<double>());
static_assert(!bulk_decode_compatible<volatile std::uint32_t>());
static_assert(!bulk_decode_compatible<const std::uint32_t>());

template <class T>
using Bits = std::conditional_t<
    sizeof(T) == 1, std::uint8_t,
    std::conditional_t<sizeof(T) == 2, std::uint16_t,
                       std::conditional_t<sizeof(T) == 4, std::uint32_t,
                                          std::uint64_t>>>;

template <class T>
constexpr auto bits(T value) {
  return std::bit_cast<Bits<T>>(value);
}

template <class T>
constexpr auto sample() {
  return std::array{
      std::bit_cast<T>(static_cast<Bits<T>>(0x123456789abcdef0ULL)),
      std::bit_cast<T>(std::numeric_limits<Bits<T>>::max()), T{}};
}

template <class T>
constexpr auto constexpr_round_trip() -> bool {
  auto source = sample<T>();
  std::array<std::byte, 3 * sizeof(T)> wire{};
  auto encoded = bite::encode(source, wire);
  auto decoded = bite::decode<decltype(source)>(wire);
  T raw[3]{};
  std::span<T, 3> view{raw};
  return encoded && decoded && *decoded == source &&
         bite::decode_into(wire, view) && raw[0] == source[0] &&
         raw[1] == source[1] && raw[2] == source[2];
}

static_assert(constexpr_round_trip<std::byte>());
static_assert(constexpr_round_trip<std::uint32_t>());
static_assert(constexpr_round_trip<std::int64_t>());

template <class T>
void check_sequence() {
  constexpr auto values = sample<T>();
  constexpr auto sentinel = std::bit_cast<T>(static_cast<Bits<T>>(0x42));
  constexpr auto payload = 3 * sizeof(T);
  // A leading byte makes the input deliberately unaligned for wide scalars.
  std::array<std::byte, payload + 4> storage{};
  storage[1] = std::byte{3};
  for (std::size_t i = 0; i < values.size(); ++i) {
    for (std::size_t j = 0; j < sizeof(T); ++j) {
      storage[3 + i * sizeof(T) + j] =
          static_cast<std::byte>((bits(values[i]) >> (8 * j)) & 0xffu);
    }
  }
  for (bool dynamic : {false, true}) {
    const auto prefix = dynamic ? std::size_t{2} : std::size_t{0};
    const auto size = payload + prefix;
    const auto wire = std::span{storage}.subspan(3 - prefix, size + 1);
    for (std::size_t n = 0; n <= size + 1; ++n) {
      SCOPED_TRACE(n);
      std::array<T, 3> target{sentinel, sentinel, sentinel};
      T raw[3]{sentinel, sentinel, sentinel};
      std::span<T> view{target};
      std::span<T, 3> fixed{raw};
      const auto result =
          dynamic ? bite::decode_into(wire.first(n), view)
                  : bite::decode_into(wire.first(n), target);
      if (n == size) {
        ASSERT_TRUE(result);
      } else {
        ASSERT_FALSE(result);
        const auto code = n < size ? bite::error_code::unexpected_end
                                   : bite::error_code::trailing_bytes;
        EXPECT_EQ(result.error(), (bite::error{code, std::min(n, size)}));
      }
      const auto complete =
          n < prefix ? 0 : std::min(values.size(), (n - prefix) / sizeof(T));
      for (std::size_t i = 0; i < values.size(); ++i) {
        EXPECT_EQ(bits(target[i]), bits(i < complete ? values[i] : sentinel));
      }
      if (!dynamic) {
        EXPECT_EQ(bite::decode_into(wire.first(n), raw), result);
        for (std::size_t i = 0; i < values.size(); ++i) {
          EXPECT_EQ(bits(raw[i]), bits(target[i]));
          raw[i] = sentinel;
        }
        EXPECT_EQ(bite::decode_into(wire.first(n), fixed), result);
        for (std::size_t i = 0; i < values.size(); ++i) {
          EXPECT_EQ(bits(raw[i]), bits(target[i]));
        }
        const auto owned = bite::decode<std::array<T, 3>>(wire.first(n));
        ASSERT_EQ(bool(owned), bool(result));
        if (owned) {
          EXPECT_EQ(*owned, values);
        } else {
          EXPECT_EQ(owned.error(), result.error());
        }
      }
    }
  }
}

template <std::size_t P, std::size_t C>
void check_limits() {
  // Parent starts at absolute 1; child starts at absolute 2.
  constexpr std::array wire{
      std::byte{7}, std::byte{8}, std::byte{1}, std::byte{0},
      std::byte{2}, std::byte{0}, std::byte{3}, std::byte{0},
      std::byte{4}, std::byte{5}};
  constexpr auto local = std::min(1 + P, 2 + C);
  static_assert(local >= 2 && local < 8);
  for (std::size_t n = 0; n <= wire.size(); ++n) {
    SCOPED_TRACE(n);
    std::tuple<std::uint8_t, bulk_test::Parent<P, C>> fields{};
    auto& target = std::get<1>(fields);
    const auto result = bite::decode_into(std::span{wire}.first(n), fields);
    ASSERT_FALSE(result);
    const auto end = std::min(local, n);
    const auto code = n < local ? bite::error_code::unexpected_end
                                : bite::error_code::custom_size_mismatch;
    EXPECT_EQ(result.error(), (bite::error{code, end}));
    const auto complete = end < 2 ? 0 : (end - 2) / 2;
    for (std::size_t i = 0; i < 3; ++i) {
      EXPECT_EQ(target.child.values[i], i < complete ? i + 1 : 9);
    }
    EXPECT_EQ(target.prefix, n >= 2 ? 8 : 99);
    EXPECT_EQ(target.child.following, 99);
    EXPECT_EQ(target.following, 99);
  }
}

template <class T, class U, std::size_t N>
void check_float(const std::array<U, N>& patterns) {
  std::array<std::byte, N * sizeof(T)> wire{};
  for (std::size_t i = 0; i < N; ++i) {
    for (std::size_t j = 0; j < sizeof(T); ++j) {
      wire[i * sizeof(T) + j] =
          static_cast<std::byte>((patterns[i] >> (8 * j)) & 0xffu);
    }
  }
  std::array<T, N> dest{};
  ASSERT_TRUE(bite::decode_into(wire, dest));
  for (std::size_t i = 0; i < N; ++i) {
    const auto scalar = bite::decode<T>(
        std::span{wire}.subspan(i * sizeof(T), sizeof(T)));
    ASSERT_TRUE(scalar);
    // NaN payload preservation is not part of the existing wire contract.
    if (std::isnan(*scalar)) {
      EXPECT_TRUE(std::isnan(dest[i]));
    } else {
      EXPECT_EQ(std::bit_cast<U>(dest[i]), std::bit_cast<U>(*scalar));
      EXPECT_EQ(std::bit_cast<U>(dest[i]), patterns[i]);
    }
  }
}

}  // namespace

TEST(PrimitiveDecode, IntegerRepresentationsAndTruncation) {
  check_sequence<std::byte>();
  check_sequence<char>();
  check_sequence<std::int8_t>();
  check_sequence<std::uint8_t>();
  check_sequence<std::int16_t>();
  check_sequence<std::uint16_t>();
  check_sequence<std::int32_t>();
  check_sequence<std::uint32_t>();
  check_sequence<std::int64_t>();
  check_sequence<std::uint64_t>();
}

TEST(PrimitiveDecode, NestedEffectiveLimits) {
  check_limits<4, 5>();
  check_limits<6, 3>();
  check_limits<4, 3>();
  check_limits<6, 5>();
}

TEST(PrimitiveDecode, CountMismatchAndEmptyStorage) {
  std::array<std::uint32_t, 2> target{9, 9};
  std::span<std::uint32_t> view{target};
  constexpr std::array wire{std::byte{3}, std::byte{0}};
  const auto result = bite::decode_into(wire, view);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(),
            (bite::error{bite::error_code::sequence_count_mismatch, 0}));
  EXPECT_EQ(target, (std::array<std::uint32_t, 2>{9, 9}));
  std::array<std::uint32_t, 0> empty{};
  EXPECT_TRUE(bite::decode_into({}, empty));
  std::span<std::uint32_t, 0> fixed{};
  EXPECT_TRUE(bite::decode_into({}, fixed));
  std::span<std::uint32_t> dynamic{};
  constexpr std::array zero{std::byte{0}, std::byte{0}};
  EXPECT_TRUE(bite::decode_into(zero, dynamic));
}

TEST(PrimitiveDecode, FloatingPointUsesScalarPath) {
  check_float<float>(std::array<std::uint32_t, 8>{
      0, 0x80000000u, 1, 0x3f800000u, 0x7f800000u, 0xff800000u,
      0x7fc12345u, 0x7f812345u});
  check_float<double>(std::array<std::uint64_t, 8>{
      0, 0x8000000000000000ULL, 1, 0x3ff0000000000000ULL,
      0x7ff0000000000000ULL, 0xfff0000000000000ULL,
      0x7ff8123456789abcULL, 0x7ff0123456789abcULL});
}

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
TEST(PrimitiveDecode, InplaceVectorLifetimeAndPartialUpdate) {
  constexpr std::array wire{std::byte{3}, std::byte{0}, std::byte{1},
                            std::byte{0}, std::byte{2}, std::byte{0},
                            std::byte{3}, std::byte{0}};
  for (std::size_t n = 0; n <= wire.size(); ++n) {
    std::inplace_vector<std::uint16_t, 4> values{9, 8};
    const auto result =
        bite::decode_into(std::span{wire}.first(n), values);
    if (n == wire.size()) {
      ASSERT_TRUE(result);
    } else {
      ASSERT_FALSE(result);
      EXPECT_EQ(result.error(),
                (bite::error{bite::error_code::unexpected_end, n}));
    }
    if (n < 2) {
      EXPECT_EQ(values, (std::inplace_vector<std::uint16_t, 4>{9, 8}));
    } else {
      ASSERT_EQ(values.size(), 3u);
      EXPECT_EQ(values[0], n >= 4 ? 1 : 9);
      EXPECT_EQ(values[1], n >= 6 ? 2 : 8);
      EXPECT_EQ(values[2], n >= 8 ? 3 : 0);
    }
  }
  std::inplace_vector<std::uint16_t, 2> small{9};
  const auto result = bite::decode_into(wire, small);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error(),
            (bite::error{bite::error_code::sequence_capacity_exceeded, 0}));
  EXPECT_EQ(small, (std::inplace_vector<std::uint16_t, 2>{9}));
}
#endif
