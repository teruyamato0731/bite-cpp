#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>

struct SensorReading {
  std::uint16_t sequence;
  std::optional<std::int16_t> temperature;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.sequence, self.temperature);
  }
};

auto main() -> int {
  // Reuse one maximum-sized buffer whether the sensor has a reading or not.
  std::array<std::byte, bite::max_encoded_size_v<SensorReading>> buffer{};
  const std::array readings{SensorReading{1, std::nullopt},
                            SensorReading{2, std::int16_t{23}}};

  for (const auto& reading : readings) {
    const auto size = bite::encoded_size(reading);
    if (!size) {
      return 1;
    }
    const auto written = bite::encode(reading, buffer);
    if (!written || *written != *size) {
      return 1;
    }

    // Send only the encoded prefix, not the full buffer capacity.
    const auto payload = std::span{buffer}.first(*written);
    const auto received = bite::decode<SensorReading>(payload);
    if (!received || received->sequence != reading.sequence ||
        received->temperature != reading.temperature) {
      return 1;
    }
  }
  return 0;
}
