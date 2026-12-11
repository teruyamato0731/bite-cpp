#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>

static_assert(bite::fixed_encoded_size_v<std::uint16_t> == 2);

auto main() -> int {
  constexpr std::array expected{std::byte{0x34}, std::byte{0x12}};
  std::array<std::byte, 2> buffer{};
  const auto encoded = bite::encode(std::uint16_t{0x1234}, buffer);
  const auto decoded = bite::decode<std::uint16_t>(expected);
  return encoded && *encoded == buffer.size() && buffer == expected &&
                 decoded && *decoded == 0x1234
             ? 0
             : 1;
}
