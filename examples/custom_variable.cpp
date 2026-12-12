#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

struct Samples {
  static constexpr std::size_t capacity = 4;
  std::array<std::uint16_t, capacity> values{};
  std::size_t count{};
};

// An existing protocol uses an 8-bit count followed by that many samples.
// Built-in dynamic sequences instead use a 16-bit count.
template <>
struct bite::schema<Samples> {
  using size = bite::bounded_size<
      bite::fixed_encoded_size_v<std::uint8_t> +
      Samples::capacity * bite::fixed_encoded_size_v<std::uint16_t>>;

  static constexpr void encode(const Samples& value, auto& a) noexcept {
    if (value.count > value.values.size()) {
      a.fail();
      return;
    }
    a.bite(static_cast<std::uint8_t>(value.count));
    for (std::size_t i = 0; a && i < value.count; ++i) {
      a.bite(value.values[i]);
    }
  }

  static constexpr void decode(Samples& value, auto& a) noexcept {
    std::uint8_t count{};
    if (!a.bite(count)) {
      return;
    }
    if (count > value.values.size()) {
      a.fail();
      return;
    }
    for (std::size_t i = 0; a && i < count; ++i) {
      a.bite(value.values[i]);
    }
    if (a) {
      value.count = count;
    }
  }
};

static_assert(!bite::is_fixed_size_v<Samples>);
static_assert(bite::max_encoded_size_v<Samples> == 9);

auto main() -> int {
  const Samples source{.values = {0x1234, 0x5678}, .count = 2};
  std::array<std::byte, bite::max_encoded_size_v<Samples>> bytes{};
  const auto size = bite::encoded_size(source);
  const auto written = bite::encode(source, bytes);
  if (!size || !written || *size != 5 || *written != *size) {
    return 1;
  }

  const auto payload = std::span{bytes}.first(*written);
  const auto received = bite::decode<Samples>(payload);
  if (!received || received->count != source.count ||
      received->values != source.values || bytes[0] != std::byte{2} ||
      bytes[1] != std::byte{0x34} || bytes[2] != std::byte{0x12}) {
    return 1;
  }

  // Validate a received count before indexing the fixed-capacity storage.
  const std::array malformed{std::byte{5}};
  const auto rejected = bite::decode<Samples>(malformed);
  if (rejected ||
      rejected.error() != bite::error{bite::error_code::invalid_value, 1}) {
    return 1;
  }

  const auto truncated = bite::decode<Samples>(payload.first(4));
  return !truncated &&
                 truncated.error() ==
                     bite::error{bite::error_code::unexpected_end, 4}
             ? 0
             : 1;
}
