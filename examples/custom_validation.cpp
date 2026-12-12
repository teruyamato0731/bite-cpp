#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>

struct DutyCycle {
  int percent{};
};

// The protocol accepts only 0..100, encoded as one unsigned byte.
template <>
struct bite::schema<DutyCycle> {
  using size = bite::size_of<std::uint8_t>;

  static constexpr void encode(const DutyCycle& value, auto& a) noexcept {
    if (value.percent < 0 || value.percent > 100) {
      a.fail();
      return;
    }
    a.bite(static_cast<std::uint8_t>(value.percent));
  }

  static constexpr void decode(DutyCycle& value, auto& a) noexcept {
    std::uint8_t percent{};
    if (!a.bite(percent)) {
      return;
    }
    if (percent > 100) {
      a.fail();
      return;
    }
    value.percent = static_cast<int>(percent);
  }
};

auto main() -> int {
  const DutyCycle source{75};
  std::array<std::byte, bite::fixed_encoded_size_v<DutyCycle>> bytes{};
  const auto written = bite::encode(source, bytes);
  if (!written || *written != bytes.size() || bytes[0] != std::byte{75}) {
    return 1;
  }

  const auto received = bite::decode<DutyCycle>(bytes);
  if (!received || received->percent != source.percent) {
    return 1;
  }

  // Reject out-of-range input before writing or narrowing to uint8_t.
  const auto before = bytes;
  const DutyCycle invalid{300};
  const auto measured = bite::encoded_size(invalid);
  const auto rejected = bite::encode(invalid, bytes);
  const bite::error source_error{bite::error_code::invalid_value, 0};
  if (measured || measured.error() != source_error || rejected ||
      rejected.error() != source_error || bytes != before) {
    return 1;
  }

  // A structurally valid byte can still violate the application constraint.
  const std::array malformed{std::byte{101}};
  DutyCycle existing{75};
  const auto result = bite::decode_into(malformed, existing);
  const bite::error wire_error{bite::error_code::invalid_value, 1};
  return !result && result.error() == wire_error && existing.percent == 75
             ? 0
             : 1;
}
