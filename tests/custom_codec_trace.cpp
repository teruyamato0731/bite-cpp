#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <tuple>

namespace trace_probe {

struct Leaf {
  std::uint16_t value{};
#ifndef BITE_TRACE_CUSTOM
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
#endif
};

template <int N>
struct Parent {
  Leaf value{};
#ifndef BITE_TRACE_CUSTOM
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
#endif
};

using Packet = std::tuple<std::array<Parent<1>, 4>, Parent<2>, Parent<3>>;

}  // namespace trace_probe

#ifdef BITE_TRACE_CUSTOM
template <>
struct bite::schema<trace_probe::Leaf> {
  using size = bite::fixed_size<2>;
  static constexpr void encode(const trace_probe::Leaf& v, auto& a) noexcept {
    a.bite(v.value);
  }
  static constexpr void decode(trace_probe::Leaf& v, auto& a) noexcept {
    a.bite(v.value);
  }
};

template <int N>
struct bite::schema<trace_probe::Parent<N>> {
  using size = bite::size_of<trace_probe::Leaf>;
  static constexpr void encode(const trace_probe::Parent<N>& v,
                               auto& a) noexcept {
    a.bite(v.value);
  }
  static constexpr void decode(trace_probe::Parent<N>& v, auto& a) noexcept {
    a.bite(v.value);
  }
};
#endif

namespace trace_probe {

static_assert(bite::fixed_encoded_size_v<Packet> == 12);

auto probe_encode(const Packet& v, std::span<std::byte> bytes) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(v, bytes);
}

auto probe_decode(std::span<const std::byte> bytes, Packet& v) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(bytes, v);
}

}  // namespace trace_probe
