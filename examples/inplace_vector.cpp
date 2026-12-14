#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <inplace_vector>
#include <span>

auto main() -> int {
  using Samples = std::inplace_vector<std::uint16_t, 4>;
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
  return !rejected &&
                 rejected.error() ==
                     bite::error{bite::error_code::sequence_capacity_exceeded,
                                 0} &&
                 too_small.size() == 1 && too_small[0] == 99
             ? 0
             : 1;
}
