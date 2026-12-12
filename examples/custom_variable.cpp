#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

using Axes = std::array<std::int16_t, 3>;

struct SensorPacket {
  std::optional<Axes> acceleration;
  std::optional<Axes> angular_velocity;

  friend constexpr auto operator==(const SensorPacket&, const SensorPacket&)
      -> bool = default;
};

// One common flag byte followed by the present arrays in order.
// Two ordinary optionals would use two flag bytes.
template <>
struct bite::schema<SensorPacket> {
  static constexpr auto axes_size = bite::fixed_encoded_size_v<Axes>;
  using size = bite::bounded_size<1 + 2 * axes_size>;

  static constexpr void encode(const SensorPacket& value, auto& a) noexcept {
    const auto flags = static_cast<std::uint8_t>(
        (value.acceleration ? 1 : 0) | (value.angular_velocity ? 2 : 0));
    a.bite(flags);
    if (a && value.acceleration) {
      a.bite(*value.acceleration);
    }
    if (a && value.angular_velocity) {
      a.bite(*value.angular_velocity);
    }
  }

  static constexpr void decode(SensorPacket& value, auto& a) noexcept {
    std::uint8_t flags{};
    if (!a.bite(flags)) {
      return;
    }
    if (flags > 3) {
      a.fail();  // Reserved flag bits must be zero.
      return;
    }

    if ((flags & 1) != 0) {
      if (!value.acceleration) {
        value.acceleration.emplace();
      }
      a.bite(*value.acceleration);
    } else {
      value.acceleration.reset();
    }
    if (!a) {
      return;
    }
    if ((flags & 2) != 0) {
      if (!value.angular_velocity) {
        value.angular_velocity.emplace();
      }
      a.bite(*value.angular_velocity);
    } else {
      value.angular_velocity.reset();
    }
  }
};

static_assert(!bite::is_fixed_size_v<SensorPacket>);
static_assert(bite::max_encoded_size_v<SensorPacket> == 13);

auto main() -> int {
  constexpr Axes acceleration{1, 2, 3};
  constexpr Axes angular_velocity{4, 5, 6};
  const std::array packets{
      SensorPacket{acceleration, angular_velocity},
      SensorPacket{acceleration, std::nullopt},
      SensorPacket{std::nullopt, angular_velocity},
      SensorPacket{std::nullopt, std::nullopt},
  };
  constexpr std::array<std::size_t, 4> sizes{13, 7, 7, 1};
  constexpr std::array flags{std::byte{3}, std::byte{1}, std::byte{2},
                             std::byte{0}};
  std::array<std::byte, bite::max_encoded_size_v<SensorPacket>> bytes{};
  SensorPacket existing{};
  for (std::size_t i = 0; i < packets.size(); ++i) {
    const auto size = bite::encoded_size(packets[i]);
    const auto written = bite::encode(packets[i], bytes);
    if (!size || !written || *size != sizes[i] || *written != *size ||
        bytes[0] != flags[i]) {
      return 1;
    }
    const auto payload = std::span{bytes}.first(*written);
    const auto received = bite::decode<SensorPacket>(payload);
    // Reuse a destination to exercise clearing absent payloads as well.
    const auto updated = bite::decode_into(payload, existing);
    if (!received || *received != packets[i] || !updated ||
        existing != packets[i]) {
      return 1;
    }
  }

  const std::array malformed{std::byte{0x80}};
  const auto rejected = bite::decode<SensorPacket>(malformed);
  const bite::error invalid_flags{bite::error_code::invalid_value, 1};
  if (rejected || rejected.error() != invalid_flags) {
    return 1;
  }

  // One present array but only one byte of its first 16-bit element.
  const std::array truncated{std::byte{1}, std::byte{0}};
  const auto short_result = bite::decode<SensorPacket>(truncated);
  const bite::error short_input{bite::error_code::unexpected_end, 2};
  if (short_result || short_result.error() != short_input) {
    return 1;
  }
  return 0;
}
