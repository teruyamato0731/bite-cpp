#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <tuple>

namespace bite_bench {

struct Small {
  std::uint32_t sequence{};
  float position{};
  bool valid{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.sequence, self.position, self.valid);
  }
};

struct Large {
  Small header{};
  std::array<std::uint32_t, 256> samples{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.header, self.samples);
  }
};

static_assert(bite::fixed_encoded_size_v<Small> == 9);
static_assert(bite::fixed_encoded_size_v<Large> == 1033);

#ifdef BITE_BENCH_LARGE
using Packet = Large;
#else
using Packet = Small;
#endif

// Compile one external entry point per object file. Caller-supplied
// buffers/values and observable return values prevent constant folding
// of the whole operation. The codec is free to inline normally.
#if defined(BITE_BENCH_ENCODE)
std::expected<std::size_t, bite::error> measure_encode(
    const Packet& value, std::span<std::byte> output) noexcept {
  return bite::encode(value, output);
}
#elif defined(BITE_BENCH_DECODE)
std::expected<Packet, bite::error> measure_decode(
    std::span<const std::byte> input) noexcept {
  return bite::decode<Packet>(input);
}
#elif defined(BITE_BENCH_DECODE_INTO)
std::expected<void, bite::error> measure_decode_into(
    std::span<const std::byte> input, Packet& value) noexcept {
  return bite::decode_into(input, value);
}
#else
#error Select a benchmark operation
#endif

}  // namespace bite_bench
