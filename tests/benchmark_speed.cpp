#include <benchmark/benchmark.h>

#include <array>
#include <bite/bite.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>

#include "benchmark_types.hpp"

namespace {

using bite_bench::Large;
using bite_bench::Small;

template <class T>
T make_value() {
  if constexpr (std::same_as<T, Small>) {
    return Small{0x12345678, 1.25F, true};
  } else {
    Large value{};
    value.header = make_value<Small>();
    for (std::size_t i = 0; i < value.samples.size(); ++i) {
      value.samples[i] = static_cast<std::uint32_t>(i) * 0x01020304u;
    }
    return value;
  }
}

template <class T>
using Buffer = std::array<std::byte, bite::fixed_encoded_size_v<T>>;

template <class T>
void report_throughput(benchmark::State& state) {
  state.SetItemsProcessed(state.iterations());
  state.SetBytesProcessed(
      state.iterations() *
      static_cast<std::int64_t>(bite::fixed_encoded_size_v<T>));
}

template <class T>
void BM_Encode(benchmark::State& state) {
  auto value = make_value<T>();
  Buffer<T> output{};
  auto* source = &value;
  auto* data = output.data();
  // Escape both buffers before timing; the barriers inside the loop
  // require fresh reads and make the output writes observable.
  benchmark::DoNotOptimize(source);
  benchmark::DoNotOptimize(data);

  for (auto _ : state) {
    benchmark::ClobberMemory();
    auto result = bite::encode(value, output);
    benchmark::DoNotOptimize(result);
    benchmark::ClobberMemory();
    if (!result) {
      state.SkipWithError("encode failed");
      break;
    }
  }
  report_throughput<T>(state);
}

template <class T>
void BM_Decode(benchmark::State& state) {
  Buffer<T> input{};
  if (!bite::encode(make_value<T>(), input)) {
    state.SkipWithError("input generation failed");
    return;
  }
  auto* data = input.data();
  benchmark::DoNotOptimize(data);

  for (auto _ : state) {
    benchmark::ClobberMemory();
    auto result = bite::decode<T>(input);
    benchmark::DoNotOptimize(result);
    benchmark::ClobberMemory();
    if (!result) {
      state.SkipWithError("decode failed");
      break;
    }
  }
  report_throughput<T>(state);
}

template <class T>
void BM_DecodeInto(benchmark::State& state) {
  Buffer<T> input{};
  if (!bite::encode(make_value<T>(), input)) {
    state.SkipWithError("input generation failed");
    return;
  }
  T destination{};
  auto* data = input.data();
  auto* target = &destination;
  benchmark::DoNotOptimize(data);
  benchmark::DoNotOptimize(target);

  for (auto _ : state) {
    benchmark::ClobberMemory();
    auto result = bite::decode_into(input, destination);
    benchmark::DoNotOptimize(result);
    benchmark::ClobberMemory();
    if (!result) {
      state.SkipWithError("decode_into failed");
      break;
    }
  }
  report_throughput<T>(state);
}

BENCHMARK_TEMPLATE(BM_Encode, Small)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Decode, Small)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_DecodeInto, Small)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Encode, Large)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Decode, Large)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_DecodeInto, Large)->Unit(benchmark::kNanosecond);

}  // namespace
