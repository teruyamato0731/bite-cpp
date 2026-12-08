#include <bite/bite.hpp>
#include <cstddef>
#include <expected>
#include <span>

#include "benchmark_types.hpp"

namespace bite_bench {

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
