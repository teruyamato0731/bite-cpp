#include <array>
#include <bite/bite.hpp>
#include <cstddef>

class Angle {
 public:
  constexpr Angle() noexcept = default;
  constexpr explicit Angle(float radians) noexcept : radians_(radians) {}
  constexpr auto radians() const noexcept -> float { return radians_; }

 private:
  float radians_{};
};

// The wire representation is a float, accessed through the public interface.
template <>
struct bite::schema<Angle> {
  using size = bite::size_of<float>;

  static constexpr void encode(const Angle& value, auto& a) noexcept {
    a.bite(value.radians());
  }

  static constexpr void decode(Angle& value, auto& a) noexcept {
    float radians{};
    if (a.bite(radians)) {
      value = Angle{radians};
    }
  }
};

static_assert(bite::encodable<Angle>);
static_assert(bite::decodable<Angle>);
static_assert(bite::fixed_encoded_size_v<Angle> == 4);
static_assert(bite::max_encoded_size_v<Angle> == 4);

constexpr auto round_trip() -> bool {
  const Angle source{1.0F};
  std::array<std::byte, bite::fixed_encoded_size_v<Angle>> bytes{};
  const auto size = bite::encoded_size(source);
  const auto written = bite::encode(source, bytes);
  if (!size || !written || *size != bytes.size() || *written != *size) {
    return false;
  }

  // Verify the declared wire representation independently of the Angle codec.
  const auto wire = bite::decode<float>(bytes);
  const auto received = bite::decode<Angle>(bytes);
  Angle existing{};
  const auto updated = bite::decode_into(bytes, existing);
  return wire && *wire == source.radians() && received &&
         received->radians() == source.radians() && updated &&
         existing.radians() == source.radians();
}

static_assert(round_trip());

auto main() -> int { return round_trip() ? 0 : 1; }
