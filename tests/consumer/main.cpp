#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <tuple>

struct Packet {
  std::uint16_t sequence;
  bool valid;
};

struct Percent {
  int value;
};

template <>
struct bite::schema<Packet> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.sequence, value.valid);
  }
};

template <>
struct bite::schema<Percent> {
  using size = bite::size_of<std::uint8_t>;

  static constexpr void encode(const Percent& value, auto& a) noexcept {
    if (value.value < 0 || value.value > 100) {
      a.fail();
      return;
    }
    a.bite(static_cast<std::uint8_t>(value.value));
  }

  static constexpr void decode(Percent& value, auto& a) noexcept {
    std::uint8_t wire{};
    if (a.bite(wire)) {
      if (wire > 100) {
        a.fail();
      } else {
        value.value = wire;
      }
    }
  }
};

static_assert(bite::fixed_encoded_size_v<std::uint16_t> == 2);
static_assert(bite::fixed_encoded_size_v<Packet> == 3);
static_assert(bite::fixed_encoded_size_v<Percent> == 1);

template <class T, std::size_t N, class Check>
auto round_trip(const T& source, const std::array<std::byte, N>& expected,
                T existing, Check check) -> bool {
  std::array<std::byte, N> buffer{};
  const auto encoded = bite::encode(source, buffer);
  const auto decoded = bite::decode<T>(expected);
  const auto updated = bite::decode_into(expected, existing);
  return encoded && *encoded == N && buffer == expected && decoded &&
         check(*decoded) && updated && check(existing);
}

auto main() -> int {
  constexpr std::array expected{std::byte{0x34}, std::byte{0x12}};
  const auto matches = [](auto value) { return value == 0x1234; };
  if (!round_trip(std::uint16_t{0x1234}, expected, std::uint16_t{0}, matches)) {
    return 1;
  }

  if (!round_trip(Packet{0x1234, true},
                  std::array{std::byte{0x34}, std::byte{0x12}, std::byte{1}},
                  Packet{0, false}, [](const Packet& value) {
                    return value.sequence == 0x1234 && value.valid;
                  })) {
    return 1;
  }

  if (!round_trip(Percent{75}, std::array{std::byte{75}}, Percent{0},
                  [](const Percent& value) { return value.value == 75; })) {
    return 1;
  }
  return 0;
}
