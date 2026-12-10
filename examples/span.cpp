#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

int main() {
  const std::array<std::uint16_t, 4> samples{10, 20, 30, 40};
  const auto selected = std::span{samples}.subspan<1, 2>();
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(selected)>>
      buffer{};
  const auto written = bite::encode(selected, buffer);
  if (!written) {
    return 1;
  }

  // Decode into an existing slice; the other samples are left untouched.
  std::array<std::uint16_t, 4> received{100, 0, 0, 200};
  auto destination = std::span{received}.subspan<1, 2>();
  const auto result =
      bite::decode_into(std::span{buffer}.first(*written), destination);
  if (!result) {
    return 1;
  }
  if (received != std::array<std::uint16_t, 4>{100, 20, 30, 200}) {
    return 1;
  }

  // A runtime-sized slice carries a two-byte element count.
  const auto dynamic = std::span{samples}.subspan(1, 2);
  static_assert(bite::max_encoded_size_v<decltype(dynamic)> == 131072);
  // A small actual value does not require a maximum-sized buffer.
  std::array<std::byte, 16> dynamic_buffer{};
  const auto size = bite::encoded_size(dynamic);
  if (!size || *size != 6 || *size > dynamic_buffer.size()) {
    return 1;
  }
  const auto count_written = bite::encode(dynamic, dynamic_buffer);
  if (!count_written || *count_written != *size) {
    return 1;
  }

  // The receiver need not know the element count in advance. Inspect the
  // prefix of this complete, top-level dynamic sequence first.
  const auto input = std::span{dynamic_buffer}.first(*count_written);
  constexpr auto prefix_size = bite::fixed_encoded_size_v<std::uint16_t>;
  if (input.size() < prefix_size) {
    return 1;
  }
  const auto count = bite::decode<std::uint16_t>(input.first(prefix_size));

  received = {100, 0, 0, 200};
  auto available = std::span{received}.subspan(1, 2);
  if (!count || *count > available.size()) {
    return 1;  // Reject an untrusted count before creating a view.
  }
  auto dynamic_dest = available.first(*count);
  // Decode the full original message, including the count again.
  const auto decoded = bite::decode_into(input, dynamic_dest);
  return decoded && received == std::array<std::uint16_t, 4>{100, 20, 30, 200}
             ? 0
             : 1;
}
