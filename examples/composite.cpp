#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <tuple>

enum class Mode : std::uint8_t { idle, active };

struct Position {
  std::int32_t x;
  std::int32_t y;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.x, self.y);
  }
};

struct Telemetry {
  Mode mode;
  Position position;
  std::array<std::uint16_t, 3> samples;
  std::bitset<8> alarms;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.mode, self.position, self.samples, self.alarms);
  }
};

auto main() -> int {
  const Telemetry telemetry{.mode = Mode::active,
                            .position = {120, -40},
                            .samples = {100, 200, 300},
                            .alarms = std::bitset<8>{0b00000101}};
  std::array<std::byte, bite::fixed_encoded_size_v<Telemetry>> buffer{};

  if (!bite::encode(telemetry, buffer)) {
    return 1;
  }
  const auto received = bite::decode<Telemetry>(buffer);
  if (!received) {
    return 1;
  }

  // Inspect nested fields and individual alarm bits after decoding.
  if (received->mode != Mode::active || received->position.x != 120 ||
      received->position.y != -40 || received->samples[2] != 300 ||
      !received->alarms.test(2)) {
    return 1;
  }
  return 0;
}
