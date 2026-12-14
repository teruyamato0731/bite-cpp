#include <algorithm>
#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <inplace_vector>
#include <span>
#include <utility>

using Samples = std::inplace_vector<std::uint16_t, 4>;

struct CountedSamples {
  Samples samples;
};

// A custom wire representation with a one-byte count instead of two.
template <>
struct bite::schema<CountedSamples> {
  using size = bite::bounded_size<1 + 4 * 2>;

  static constexpr void encode(const CountedSamples& value, auto& a) noexcept {
    // Check before narrowing, even though this example's capacity is four.
    if (!std::in_range<std::uint8_t>(value.samples.size())) {
      a.fail();
      return;
    }
    const auto count = static_cast<std::uint8_t>(value.samples.size());
    a.bite(count).bite_elements(value.samples, count);
  }

  static constexpr void decode(CountedSamples& value, auto& a) noexcept {
    std::uint8_t count{};
    a.bite(count).bite_elements(value.samples, count);
  }
};

static_assert(bite::max_encoded_size_v<CountedSamples> == 9);

auto main() -> int {
  // Ordinary inplace_vector encoding includes a uint16_t count.
  static_assert(bite::max_encoded_size_v<Samples> == 10);

  Samples source;
  source.emplace_back(10);
  source.emplace_back(20);
  std::array<std::byte, bite::max_encoded_size_v<Samples>> buffer{};
  const auto written = bite::encode(source, buffer);
  if (!written || *written != 6) {
    return 1;
  }

  const auto input = std::span{buffer}.first(*written);
  auto decoded = bite::decode<Samples>(input);
  if (!decoded || *decoded != source) {
    return 1;
  }

  // The received count adjusts the destination size, not its capacity.
  std::inplace_vector<std::uint16_t, 3> destination;
  destination.emplace_back(99);
  const auto result = bite::decode_into(input, destination);
  if (!result || destination.size() != 2 || destination[0] != 10 ||
      destination[1] != 20) {
    return 1;
  }

  std::inplace_vector<std::uint16_t, 1> too_small;
  too_small.emplace_back(99);
  const auto rejected = bite::decode_into(input, too_small);
  if (rejected ||
      rejected.error() !=
          bite::error{bite::error_code::sequence_capacity_exceeded, 0} ||
      too_small.size() != 1 || too_small[0] != 99) {
    return 1;
  }

  // The same samples with a custom uint8_t count.
  const CountedSamples custom{source};
  constexpr std::array expected{std::byte{2}, std::byte{10}, std::byte{0},
                                std::byte{20}, std::byte{0}};
  std::array<std::byte, bite::max_encoded_size_v<CountedSamples>>
      custom_buffer{};
  const auto custom_written = bite::encode(custom, custom_buffer);
  if (!custom_written || *custom_written != expected.size()) {
    return 1;
  }
  const auto custom_input = std::span{custom_buffer}.first(*custom_written);
  if (!std::ranges::equal(custom_input, expected)) {
    return 1;
  }

  // The custom count grows the owned destination from one to two elements.
  CountedSamples custom_destination{};
  custom_destination.samples.emplace_back(99);
  if (!bite::decode_into(custom_input, custom_destination) ||
      custom_destination.samples != source) {
    return 1;
  }

  // A subsequent zero count clears the vector.
  constexpr std::array empty{std::byte{0}};
  return bite::decode_into(empty, custom_destination) &&
                 custom_destination.samples.empty()
             ? 0
             : 1;
}
