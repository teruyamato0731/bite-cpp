#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <variant>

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

using VariantSample = std::variant<std::monostate, OptionalSample, Sample>;
static_assert(bite::max_encoded_size_v<VariantSample> == 26);

std::expected<std::size_t, bite::error> encode_variant(
    const VariantSample& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}

std::expected<VariantSample, bite::error> decode_variant(
    std::span<const std::byte> input) noexcept {
  return bite::decode<VariantSample>(input);
}

std::expected<void, bite::error> decode_variant_into(
    std::span<const std::byte> input, VariantSample& value) noexcept {
  return bite::decode_into(input, value);
}

using SpanSamples = std::span<std::optional<std::uint16_t>, 2>;
static_assert(bite::max_encoded_size_v<SpanSamples> == 6);
static_assert(!bite::decodable<SpanSamples>);

std::expected<std::size_t, bite::error> encode_span(
    const SpanSamples& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}

std::expected<void, bite::error> decode_span_into(
    std::span<const std::byte> input, SpanSamples& value) noexcept {
  return bite::decode_into(input, value);
}

// Exercise checked traversal at caller-supplied offsets.
std::expected<void, bite::error> measure_checked_span(
    const SpanSamples& value, std::size_t& offset) noexcept {
  return bite::detail::measure_value<true>(value, offset);
}

std::optional<std::size_t> checked_product(std::size_t count,
                                           std::size_t width) noexcept {
  return bite::detail::checked_multiply(count, width);
}

using DynamicSamples = std::span<std::optional<std::uint16_t>>;
static_assert(bite::encodable<DynamicSamples>);
static_assert(bite::max_encoded_size_v<DynamicSamples> == 196607);
static_assert(bite::max_encoded_size_v<std::span<std::uint8_t>> == 65537);
static_assert(bite::max_encoded_size_v<std::span<std::uint16_t>> == 131072);
static_assert(bite::max_encoded_size_v<std::span<std::uint32_t>> == 262142);
static_assert(sizeof(std::size_t) == 4);
using NestedDynamic = std::span<std::span<std::uint8_t>>;
static_assert(bite::encodable<NestedDynamic>);
static_assert(bite::decodable_into<NestedDynamic>);
static_assert(!bite::is_bounded_size_v<NestedDynamic>);

std::expected<std::size_t, bite::error> encode_nested_dynamic(
    const NestedDynamic& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}
static_assert(bite::fixed_encoded_size_v<std::span<std::monostate>> == 2);

std::expected<std::size_t, bite::error> encode_dynamic_span(
    const DynamicSamples& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}

std::expected<void, bite::error> decode_dynamic_span_into(
    std::span<const std::byte> input, DynamicSamples& value) noexcept {
  return bite::decode_into(input, value);
}

std::expected<std::size_t, bite::error> measure_dynamic_fixed_elements(
    std::span<const std::uint32_t> value) noexcept {
  return bite::encoded_size(value);
}

static_assert(bite::encodable<std::string_view>);
static_assert(!bite::decodable_into<std::string_view>);
static_assert(bite::max_encoded_size_v<std::string_view> == 65537);

std::expected<std::size_t, bite::error> encode_string_view(
    std::string_view value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}

std::expected<std::size_t, bite::error> measure_string_view(
    std::string_view value) noexcept {
  return bite::encoded_size(value);
}

}  // namespace bite_test::embedded
