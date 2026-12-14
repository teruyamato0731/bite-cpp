#include <algorithm>
#include <array>
#include <bit>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>

#include "benchmark_schemas.hpp"

namespace {
void require(bool ok) {
  if (!ok) {
    std::abort();
  }
}

template <class T>
using Bits = std::conditional_t<
    sizeof(T) == 1, std::uint8_t,
    std::conditional_t<sizeof(T) == 2, std::uint16_t,
                       std::conditional_t<sizeof(T) == 4, std::uint32_t,
                                          std::uint64_t>>>;

template <class T>
constexpr T from_bits(Bits<T> bits) {
  return std::bit_cast<T>(bits);
}

template <class T>
constexpr auto bits(T v) {
  return std::bit_cast<Bits<T>>(v);
}

template <class T>
constexpr auto fixture() {
  return std::array<T, 3>{
      from_bits<T>(static_cast<Bits<T>>(0x123456789abcdef0ULL)),
      from_bits<T>(std::numeric_limits<Bits<T>>::max()), T{}};
}

template <class T>
constexpr bool constant_test() {
  std::array<T, 3> value{T{1}, T{}, T{2}};
  std::array<std::byte, 3 * sizeof(T)> wire{};
  auto e = bite::encode(value, wire);
  auto d = bite::decode<decltype(value)>(wire);
  if (!e || *e != wire.size() || !d) {
    return false;
  }
  for (std::size_t i = 0; i < value.size(); ++i) {
    if (bits(value[i]) != bits((*d)[i])) {
      return false;
    }
  }
  return true;
}

template <class T>
void test_type() {
  const auto value = fixture<T>();
  const auto sentinel = from_bits<T>(static_cast<Bits<T>>(0x42));
  constexpr auto n = 3 * sizeof(T);
  std::array<std::byte, n + 4> golden{};
  golden[0] = std::byte{3};
  golden[1] = std::byte{0};
  for (std::size_t i = 0; i < 3; ++i) {
    for (std::size_t j = 0; j < sizeof(T); ++j) {
      golden[2 + i * sizeof(T) + j] =
          static_cast<std::byte>((bits(value[i]) >> (8 * j)) & 0xffu);
    }
  }
  for (bool dynamic : {false, true}) {
    const auto prefix = dynamic ? std::size_t{2} : std::size_t{0};
    const auto size = n + prefix;
    const auto expected = std::span{golden}.subspan(2 - prefix, size);
    for (std::size_t capacity = 0; capacity <= size; ++capacity) {
      std::array<std::byte, n + 4> output{};
      output.fill(std::byte{0xcc});
      auto bytes = std::span{output}.subspan(1, capacity);
      auto e = dynamic ? bite::encode(std::span<const T>{value}, bytes)
                       : bite::encode(value, bytes);
      if (capacity < size) {
        require(!e && e.error() ==
                          bite::error{bite::error_code::buffer_too_small, capacity});
        for (auto x : output) {
          require(x == std::byte{0xcc});
        }
      } else {
        require(e && *e == size);
        require(std::equal(expected.begin(), expected.end(), bytes.begin()));
        require(output.front() == std::byte{0xcc} &&
                output.back() == std::byte{0xcc});
      }
    }
    for (std::size_t length = 0; length <= size; ++length) {
      std::array<T, 3> dest{sentinel, sentinel, sentinel};
      std::span<T> view{dest};
      auto result = dynamic ? bite::decode_into(expected.first(length), view)
                            : bite::decode_into(expected.first(length), dest);
      if (length == size) {
        require(bool(result));
      } else {
        require(!result && result.error() ==
                               bite::error{bite::error_code::unexpected_end, length});
      }
      const auto complete = length < prefix ? 0 : (length - prefix) / sizeof(T);
      for (std::size_t i = 0; i < 3; ++i) {
        require(bits(dest[i]) == bits(i < complete ? value[i] : sentinel));
      }
    }
    std::array<T, 3> dest{};
    std::span<T, 3> fixed{dest};
    require(bool(bite::decode_into(std::span{golden}.subspan(2, n), fixed)));
    for (std::size_t i = 0; i < 3; ++i) {
      require(bits(dest[i]) == bits(value[i]));
    }
  }
}

struct Local {
  std::array<std::uint16_t, 2> values{9, 9};
};
}  // namespace

template <>
struct bite::schema<Local> {
  using size = bite::bounded_size<3>;
  static constexpr void encode(const Local& v, auto& a) noexcept {
    a.bite(v.values);
  }
  static constexpr void decode(Local& v, auto& a) noexcept {
    a.bite(v.values);
  }
};

int main() {
  static_assert(constant_test<std::uint16_t>());
  static_assert(constant_test<std::byte>());
  static_assert(constant_test<float>());
  test_type<std::byte>();
  test_type<char>();
  test_type<std::int8_t>();
  test_type<std::uint8_t>();
  test_type<std::int16_t>();
  test_type<std::uint16_t>();
  test_type<std::int32_t>();
  test_type<std::uint32_t>();
  test_type<std::int64_t>();
  test_type<std::uint64_t>();
  test_type<float>();
  test_type<double>();
  constexpr std::array wire{std::byte{1}, std::byte{0}, std::byte{2},
                            std::byte{0}, std::byte{0}};
  for (std::size_t length : {2u, 3u, 5u}) {
    Local v;
    auto result = bite::decode_into(std::span{wire}.first(length), v);
    require(!result);
    const auto code = length < 3 ? bite::error_code::unexpected_end
                                 : bite::error_code::custom_size_mismatch;
    require(result.error() == bite::error{code, std::min(length, std::size_t{3})});
    require(v.values == std::array<std::uint16_t, 2>{1, 9});
  }
  std::array<std::byte, 8> output{};
  output.fill(std::byte{0xcc});
  auto e = bite::encode(Local{}, output);
  require(!e && e.error().code == bite::error_code::custom_size_mismatch);
  for (auto x : output) {
    require(x == std::byte{0xcc});
  }
  std::span<const std::uint16_t> empty{};
  require(bool(bite::encode(empty, output)));
  std::span<std::uint16_t> empty_dest{};
  require(bool(bite::decode_into(std::span{output}.first(2), empty_dest)));
  bite::writer cursor{output};
  require(bool(cursor.write(std::span{wire}.first(3))));
  auto fail = cursor.write(wire);
  require(bool(fail) && cursor.offset() == 8);
  fail = cursor.write(wire);
  require(!fail && cursor.offset() == 8);
  require(bool(cursor.write({})));
  constexpr std::string_view text{"A\0B", 3};
  require(bool(bite::encode(text, output)));
  require(output[0] == std::byte{3} && output[1] == std::byte{0} &&
          output[2] == std::byte{65} && output[3] == std::byte{0} &&
          output[4] == std::byte{66});
  std::array<bool, 2> flags{false, false};
  constexpr std::array invalid{std::byte{1}, std::byte{2}};
  auto d = bite::decode_into(invalid, flags);
  require(!d && d.error().code == bite::error_code::invalid_bool && flags[0]);
}
