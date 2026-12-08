#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <tuple>

namespace bite_test::embedded {

enum class Mode : std::uint8_t { idle, active };

struct Sample {
  std::int16_t count{};
  float position{};
  double velocity{};
  bool valid{};
  Mode mode{};
  std::array<std::uint32_t, 2> sensors{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.count, self.position, self.velocity, self.valid,
                    self.mode, self.sensors);
  }
};

static_assert(sizeof(void*) == 4);
static_assert(bite::encodable<Sample>);
static_assert(bite::decodable<Sample>);
static_assert(bite::fixed_encoded_size_v<Sample> == 24);
static_assert(bite::is_fixed_size_v<Sample>);
static_assert(bite::is_bounded_size_v<Sample>);
static_assert(bite::max_encoded_size_v<Sample> == 24);
static_assert(bite::encoded_size(Sample{}).value() == 24);

std::expected<std::size_t, bite::error> encoded_size_sample(
    const Sample& value) noexcept {
  return bite::encoded_size(value);
}

// External, non-constexpr entry points force runtime codec instantiation
// with caller-supplied values and buffers, rather than only constant
// evaluation.
std::expected<std::size_t, bite::error> encode_sample(
    const Sample& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}

std::expected<Sample, bite::error> decode_sample(
    std::span<const std::byte> input) noexcept {
  return bite::decode<Sample>(input);
}

std::expected<std::size_t, bite::error> encode_bitset(
    const std::bitset<65>& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}

std::expected<std::bitset<65>, bite::error> decode_bitset(
    std::span<const std::byte> input) noexcept {
  return bite::decode<std::bitset<65>>(input);
}

std::expected<void, bite::error> decode_sample_into(
    std::span<const std::byte> input, Sample& value) noexcept {
  return bite::decode_into(input, value);
}

std::expected<void, bite::error> decode_array_into(
    std::span<const std::byte> input, std::uint16_t (&value)[2][2]) noexcept {
  return bite::decode_into(input, value);
}

using OptionalSample = std::optional<Sample>;
static_assert(bite::max_encoded_size_v<OptionalSample> == 25);

std::expected<std::size_t, bite::error> encode_optional(
    const OptionalSample& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}

std::expected<OptionalSample, bite::error> decode_optional(
    std::span<const std::byte> input) noexcept {
  return bite::decode<OptionalSample>(input);
}

std::expected<void, bite::error> decode_optional_into(
    std::span<const std::byte> input, OptionalSample& value) noexcept {
  return bite::decode_into(input, value);
}

}  // namespace bite_test::embedded
