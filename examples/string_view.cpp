#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <span>
#include <string_view>

auto main() -> int {
  // A view borrows text; the terminating null is not part of the view.
  constexpr std::string_view label{"motor"};
  static_assert(!bite::is_bounded_size_v<std::string_view>);
  // The application provides its own buffer capacity.
  std::array<std::byte, 32> buffer{};
  const auto written = bite::encode(label, buffer);
  if (!written || *written != 7) {
    return 1;
  }

  // A two-byte count followed by five char bytes; identical to a dynamic span.
  // Supply existing storage of the expected length on the receiver.
  std::array<char, 5> storage{};
  std::span<char> destination{storage};
  const auto decoded =
      bite::decode_into(std::span{buffer}.first(*written), destination);
  if (!decoded) {
    return 1;
  }
  return std::string_view{storage.data(), storage.size()} == label ? 0 : 1;
}
