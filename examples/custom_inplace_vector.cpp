#include <algorithm>
#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <inplace_vector>
#include <span>
#include <utility>

struct SensorPacket {
  static constexpr std::size_t capacity = 4;
  std::inplace_vector<std::uint16_t, capacity> samples;
};

// Wire: one uint8_t count followed by that many uint16_t samples.
template <>
struct bite::schema<SensorPacket> {
  using size = bite::bounded_size<1 + SensorPacket::capacity * 2>;

  static constexpr void encode(const SensorPacket& value, auto& a) noexcept {
    // Check before narrowing, even though this example's capacity is four.
    if (!std::in_range<std::uint8_t>(value.samples.size())) {
      a.fail();
      return;
    }
    const auto count = static_cast<std::uint8_t>(value.samples.size());
    a.bite(count).bite_elements(value.samples, count);
  }

  static constexpr void decode(SensorPacket& value, auto& a) noexcept {
    std::uint8_t count{};
    a.bite(count).bite_elements(value.samples, count);
  }
};

static_assert(bite::max_encoded_size_v<SensorPacket> == 9);

auto main() -> int {
  const SensorPacket source{{10, 20}};
  constexpr std::array expected{std::byte{2}, std::byte{10}, std::byte{0},
                                std::byte{20}, std::byte{0}};
  std::array<std::byte, bite::max_encoded_size_v<SensorPacket>> buffer{};
  const auto written = bite::encode(source, buffer);
  if (!written || *written != expected.size()) {
    return 1;
  }
  const auto input = std::span{buffer}.first(*written);
  if (!std::ranges::equal(input, expected)) {
    return 1;
  }

  // Decode grows the owned destination from one to two elements.
  SensorPacket destination{{99}};
  if (!bite::decode_into(input, destination) ||
      destination.samples != source.samples) {
    return 1;
  }

  // A subsequent zero count clears the vector.
  constexpr std::array empty{std::byte{0}};
  return bite::decode_into(empty, destination) && destination.samples.empty()
             ? 0
             : 1;
}
