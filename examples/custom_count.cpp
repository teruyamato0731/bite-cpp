#include <algorithm>
#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

struct MotorTargets {
  static constexpr std::size_t capacity = 4;
  std::uint8_t count{};
  std::array<std::uint8_t, capacity> motor_ids{};
  // Target angular velocities in milliradians per second.
  std::array<std::int16_t, capacity> velocities{};
};

// Wire: one count, count motor IDs, then count target velocities.
// The unused slots are not serialized.
template <>
struct bite::schema<MotorTargets> {
  using size = bite::bounded_size<1 + MotorTargets::capacity * 3>;

  static constexpr void encode(const MotorTargets& value, auto& a) noexcept {
    a.bite(value.count)
        .bite_elements(value.motor_ids, value.count)
        .bite_elements(value.velocities, value.count);
  }

  static constexpr void decode(MotorTargets& value, auto& a) noexcept {
    a.bite(value.count)
        .bite_elements(value.motor_ids, value.count)
        .bite_elements(value.velocities, value.count);
  }
};

static_assert(bite::max_encoded_size_v<MotorTargets> == 13);

auto main() -> int {
  const MotorTargets source{2, {3, 7, 0, 0}, {1000, -500, 0, 0}};
  // Independent wire expectation: 02 | 03 07 | e8 03 0c fe.
  constexpr std::array expected{
      std::byte{2},    std::byte{3},    std::byte{7},   std::byte{0xe8},
      std::byte{0x03}, std::byte{0x0c}, std::byte{0xfe}};
  std::array<std::byte, bite::max_encoded_size_v<MotorTargets>> buffer{};
  const auto measured = bite::encoded_size(source);
  const auto written = bite::encode(source, buffer);
  if (!measured || !written || *measured != expected.size() ||
      *written != *measured) {
    return 1;
  }

  const auto input = std::span{buffer}.first(*written);
  if (!std::ranges::equal(input, expected)) {
    return 1;
  }

  // Decode updates only the selected prefix of each array.
  MotorTargets destination{0, {0, 0, 99, 99}, {0, 0, 42, 42}};
  constexpr std::array<std::int16_t, 4> velocities{1000, -500, 42, 42};
  if (!bite::decode_into(input, destination) || destination.count != 2 ||
      destination.motor_ids != std::array<std::uint8_t, 4>{3, 7, 99, 99} ||
      destination.velocities != velocities) {
    return 1;
  }

  // An untrusted count larger than either array is rejected by the archive.
  constexpr std::array malformed{std::byte{5}};
  const auto rejected = bite::decode<MotorTargets>(malformed);
  const bite::error capacity_error{bite::error_code::sequence_capacity_exceeded,
                                   1};
  return !rejected && rejected.error() == capacity_error ? 0 : 1;
}
