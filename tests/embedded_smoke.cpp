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

#include "archive_elements_cases.hpp"
#include "custom_codec_cases.hpp"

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

auto encoded_size_sample(const Sample& value) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encoded_size(value);
}

// External, non-constexpr entry points force runtime codec instantiation
// with caller-supplied values and buffers, rather than only constant
// evaluation.
auto encode_sample(const Sample& value, std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto decode_sample(std::span<const std::byte> input) noexcept
    -> std::expected<Sample, bite::error> {
  return bite::decode<Sample>(input);
}

auto encode_bitset(const std::bitset<65>& value,
                   std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto decode_bitset(std::span<const std::byte> input) noexcept
    -> std::expected<std::bitset<65>, bite::error> {
  return bite::decode<std::bitset<65>>(input);
}

auto decode_sample_into(std::span<const std::byte> input,
                        Sample& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

auto decode_array_into(std::span<const std::byte> input,
                       std::uint16_t (&value)[2][2]) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

using OptionalSample = std::optional<Sample>;
static_assert(bite::max_encoded_size_v<OptionalSample> == 25);

auto encode_optional(const OptionalSample& value,
                     std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto decode_optional(std::span<const std::byte> input) noexcept
    -> std::expected<OptionalSample, bite::error> {
  return bite::decode<OptionalSample>(input);
}

auto decode_optional_into(std::span<const std::byte> input,
                          OptionalSample& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

using VariantSample = std::variant<std::monostate, OptionalSample, Sample>;
static_assert(bite::max_encoded_size_v<VariantSample> == 26);

auto encode_variant(const VariantSample& value,
                    std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto decode_variant(std::span<const std::byte> input) noexcept
    -> std::expected<VariantSample, bite::error> {
  return bite::decode<VariantSample>(input);
}

auto decode_variant_into(std::span<const std::byte> input,
                         VariantSample& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

using SpanSamples = std::span<std::optional<std::uint16_t>, 2>;
static_assert(bite::max_encoded_size_v<SpanSamples> == 6);
static_assert(!bite::decodable<SpanSamples>);

auto encode_span(const SpanSamples& value, std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto decode_span_into(std::span<const std::byte> input,
                      SpanSamples& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

// Exercise checked traversal at caller-supplied offsets.
auto measure_checked_span(const SpanSamples& value,
                          std::size_t& offset) noexcept
    -> std::expected<void, bite::error> {
  return bite::detail::measure_value<true>(value, offset);
}

auto checked_product(std::size_t count, std::size_t width) noexcept
    -> std::optional<std::size_t> {
  return bite::detail::checked_multiply(count, width);
}

using DynamicSamples = std::span<std::optional<std::uint16_t>>;
static_assert(bite::encodable<DynamicSamples>);
static_assert(!bite::is_bounded_size_v<DynamicSamples>);
static_assert(!bite::is_bounded_size_v<std::span<std::uint8_t>>);
static_assert(!bite::is_bounded_size_v<std::span<std::uint16_t>>);
static_assert(!bite::is_bounded_size_v<std::span<std::uint32_t>>);
static_assert(sizeof(std::size_t) == 4);
using NestedDynamic = std::span<std::span<std::uint8_t>>;
static_assert(bite::encodable<NestedDynamic>);
static_assert(bite::decodable_into<NestedDynamic>);
static_assert(!bite::is_bounded_size_v<NestedDynamic>);

auto encode_nested_dynamic(const NestedDynamic& value,
                           std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}
static_assert(bite::fixed_encoded_size_v<std::span<std::monostate>> == 2);

auto encode_dynamic_span(const DynamicSamples& value,
                         std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto decode_dynamic_span_into(std::span<const std::byte> input,
                              DynamicSamples& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

auto measure_dynamic_fixed_elements(
    std::span<const std::uint32_t> value) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encoded_size(value);
}

static_assert(bite::encodable<std::string_view>);
static_assert(!bite::decodable_into<std::string_view>);
static_assert(!bite::is_bounded_size_v<std::string_view>);

auto encode_string_view(std::string_view value,
                        std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto measure_string_view(std::string_view value) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encoded_size(value);
}

auto encode_custom_angle(const probe::Angle& value,
                         std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}

auto decode_custom_angle(std::span<const std::byte> input,
                         probe::Angle& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

// Verify the narrowing guard on actual 32-bit target compilation.
constexpr auto rejects_wide_count() noexcept -> bool {
  const auto result = bite::detail::validate_element_count(
      std::uint64_t{0x100000001}, 3, 7);
  return !result &&
         result.error() == bite::error{bite::error_code::invalid_value, 7};
}
static_assert(rejects_wide_count());

using CountFree = elements_probe::Packet<std::array<std::uint16_t, 8>>;
auto encode_count_free(const CountFree& value,
                       std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}
auto decode_count_free(std::span<const std::byte> input,
                       CountFree& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}

}  // namespace bite_test::embedded
