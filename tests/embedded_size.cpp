#include <bite/bite.hpp>
#include <cstddef>
#include <expected>
#include <span>

#include "benchmark_types.hpp"

#ifdef BITE_BENCH_CUSTOM_SCHEMA
#include "benchmark_schemas.hpp"
#endif

namespace bite_bench {

#if defined(BITE_BENCH_CUSTOM_SCHEMA)
using Packet = BITE_BENCH_CUSTOM_SCHEMA;
#elif defined(BITE_BENCH_LARGE)
using Packet = Large;
#else
using Packet = Small;
#endif

// Compile one external entry point per object file. Caller-supplied
// buffers/values and observable return values prevent constant folding
// of the whole operation. The codec is free to inline normally.
#if defined(BITE_BENCH_SIZE)
auto measure_size(const Packet& value) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encoded_size(value);
}
#elif defined(BITE_BENCH_ENCODE)
auto measure_encode(const Packet& value, std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, bite::error> {
  return bite::encode(value, output);
}
#elif defined(BITE_BENCH_DECODE)
auto measure_decode(std::span<const std::byte> input) noexcept
    -> std::expected<Packet, bite::error> {
  return bite::decode<Packet>(input);
}
#elif defined(BITE_BENCH_DECODE_INTO)
auto measure_decode_into(std::span<const std::byte> input,
                         Packet& value) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, value);
}
#else
#error Select a benchmark operation
#endif

}  // namespace bite_bench
