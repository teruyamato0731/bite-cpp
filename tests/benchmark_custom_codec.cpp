#include <benchmark/benchmark.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "custom_codec_benchmark_types.hpp"

namespace {

using namespace custom_bench;

template <class T>
auto make_value() -> T {
  T value{};
  if constexpr (requires { value.values; }) {
    for (std::size_t i = 0; i < value.values.size(); ++i) {
      value.values[i] = static_cast<std::uint16_t>(i * 17);
    }
  } else {
    value.sequence = 0x12345678;
    value.value = 1.25F;
  }
  return value;
}

template <class T>
void BM_CustomSize(benchmark::State& state) {
  const auto value = make_value<T>();
  auto* source = &value;
  benchmark::DoNotOptimize(source);
  for (auto _ : state) {
    benchmark::ClobberMemory();
    auto result = bite::encoded_size(value);
    benchmark::DoNotOptimize(result);
    if (!result) {
      state.SkipWithError("size failed");
      break;
    }
  }
}

template <class T>
void BM_CustomEncode(benchmark::State& state) {
  const auto value = make_value<T>();
  std::array<std::byte, bite::fixed_encoded_size_v<T>> bytes{};
  auto* source = &value;
  auto* data = bytes.data();
  benchmark::DoNotOptimize(source);
  benchmark::DoNotOptimize(data);
  for (auto _ : state) {
    benchmark::ClobberMemory();
    auto result = bite::encode(value, bytes);
    benchmark::DoNotOptimize(result);
    benchmark::ClobberMemory();
    if (!result) {
      state.SkipWithError("encode failed");
      break;
    }
  }
}

template <class T>
void BM_CustomDecodeInto(benchmark::State& state) {
  std::array<std::byte, bite::fixed_encoded_size_v<T>> bytes{};
  if (!bite::encode(make_value<T>(), bytes)) {
    state.SkipWithError("input failed");
    return;
  }
  T destination{};
  auto* data = bytes.data();
  auto* target = &destination;
  benchmark::DoNotOptimize(data);
  benchmark::DoNotOptimize(target);
  for (auto _ : state) {
    benchmark::ClobberMemory();
    auto result = bite::decode_into(bytes, destination);
    benchmark::DoNotOptimize(result);
    benchmark::ClobberMemory();
    if (!result) {
      state.SkipWithError("decode failed");
      break;
    }
  }
}

#define BITE_CUSTOM_BENCHMARK(T)                                         \
  BENCHMARK_TEMPLATE(BM_CustomSize, T)->Unit(benchmark::kNanosecond);    \
  BENCHMARK_TEMPLATE(BM_CustomEncode, T)->Unit(benchmark::kNanosecond);  \
  BENCHMARK_TEMPLATE(BM_CustomDecodeInto, T)->Unit(benchmark::kNanosecond)

BITE_CUSTOM_BENCHMARK(MemberScalar);
BITE_CUSTOM_BENCHMARK(CustomScalar);
BITE_CUSTOM_BENCHMARK(MemberMatrix);
BITE_CUSTOM_BENCHMARK(CustomMatrix);
BITE_CUSTOM_BENCHMARK(CustomBulk);

#undef BITE_CUSTOM_BENCHMARK

}  // namespace
