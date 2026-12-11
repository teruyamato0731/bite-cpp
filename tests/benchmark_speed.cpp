#include <benchmark/benchmark.h>

#include <array>
#include <bite/bite.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <variant>

#include "benchmark_types.hpp"

namespace {

using bite_bench::Large;
using bite_bench::Small;

using Variable =
    std::tuple<std::optional<std::uint32_t>,
               std::array<std::variant<std::monostate, std::uint16_t>, 32>>;
static_assert(bite::max_encoded_size_v<Variable> == 101);

template <class T>
auto make_value() -> T {
  if constexpr (std::same_as<T, Small>) {
    return Small{0x12345678, 1.25F, true};
  } else if constexpr (std::same_as<T, Variable>) {
    Variable value{};
    std::get<0>(value) = 0x12345678u;
    for (std::size_t i = 0; i < std::get<1>(value).size(); i += 2) {
      std::get<1>(value)[i].template emplace<1>(static_cast<std::uint16_t>(i));
    }
    return value;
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
using Buffer = std::array<std::byte, bite::max_encoded_size_v<T>>;

void report_throughput(benchmark::State& state, std::size_t wire_size) {
  state.SetItemsProcessed(state.iterations());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<std::int64_t>(wire_size));
}

template <class T>
void BM_Encode(benchmark::State& state) {
  auto value = make_value<T>();
  Buffer<T> storage{};
  const auto size = bite::encoded_size(value);
  if (!size) {
    state.SkipWithError("size measurement failed");
    return;
  }
  const auto output = std::span{storage}.first(*size);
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
  report_throughput(state, output.size());
}

template <class T>
void BM_Decode(benchmark::State& state) {
  Buffer<T> storage{};
  const auto written = bite::encode(make_value<T>(), storage);
  if (!written) {
    state.SkipWithError("input generation failed");
    return;
  }
  const auto input = std::span{storage}.first(*written);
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
  report_throughput(state, input.size());
}

template <class T>
void BM_DecodeInto(benchmark::State& state) {
  Buffer<T> storage{};
  const auto written = bite::encode(make_value<T>(), storage);
  if (!written) {
    state.SkipWithError("input generation failed");
    return;
  }
  const auto input = std::span{storage}.first(*written);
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
  report_throughput(state, input.size());
}

BENCHMARK_TEMPLATE(BM_Encode, Small)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Decode, Small)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_DecodeInto, Small)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Encode, Large)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Decode, Large)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_DecodeInto, Large)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Encode, Variable)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Decode, Variable)->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_DecodeInto, Variable)->Unit(benchmark::kNanosecond);

}  // namespace
