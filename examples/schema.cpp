#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <tuple>

// This type can come from a header that does not depend on bite.
struct Position {
  float x;
  float y;
};

template <>
struct bite::schema<Position> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.x, value.y);
  }
};

static_assert(bite::encodable<Position>);
static_assert(bite::decodable_into<Position>);
static_assert(bite::decodable<Position>);
static_assert(bite::fixed_encoded_size_v<Position> == 8);

constexpr auto round_trip() -> bool {
  const Position source{1.0F, -2.0F};
  std::array<std::byte, bite::fixed_encoded_size_v<Position>> bytes{};
  const auto size = bite::encoded_size(source);
  const auto encoded = bite::encode(source, bytes);
  const auto decoded = bite::decode<Position>(bytes);
  return size && *size == bytes.size() && encoded && *encoded == bytes.size() &&
         decoded && decoded->x == source.x && decoded->y == source.y;
}

static_assert(round_trip());

auto main() -> int { return round_trip() ? 0 : 1; }
