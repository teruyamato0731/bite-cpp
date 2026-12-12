#include <cstddef>
#include <expected>
#include <span>

#include "custom_codec_benchmark_types.hpp"

namespace custom_bench {

#if defined(BITE_CUSTOM_MATRIX)
using Packet = CustomMatrix;
#elif defined(BITE_CUSTOM_BULK)
using Packet = CustomBulk;
#elif defined(BITE_CUSTOM_SCALAR)
using Packet = CustomScalar;
#elif defined(BITE_MEMBER_MATRIX)
using Packet = MemberMatrix;
#else
using Packet = MemberScalar;
#endif

#if defined(BITE_BENCH_ENCODE)
auto measure_encode(const Packet& value, std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}
#elif defined(BITE_BENCH_DECODE_INTO)
auto measure_decode_into(std::span<const std::byte> input,
                         Packet& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}
#else
auto measure_size(const Packet& value) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encoded_size(value);
}
#endif

}  // namespace custom_bench
