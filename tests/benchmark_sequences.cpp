#include <benchmark/benchmark.h>

#include <array>
#include <bite/bite.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <version>

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
#include <inplace_vector>
#endif

namespace {

constexpr std::size_t count = 256;
using WordArray = std::array<std::uint32_t, count>;
using StaticSpan = std::span<std::uint32_t, count>;
using DynamicSpan = std::span<std::uint32_t>;
using CharSpan = std::span<char>;
using Text = std::string_view;
using OptionalSpan = std::span<std::optional<std::uint16_t>>;
#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
using WordVector = std::inplace_vector<std::uint32_t, count>;
using OptionalVector = std::inplace_vector<std::optional<std::uint16_t>, count>;
#endif

enum class Operation { Encode, Decode, DecodeInto, Size };

template <class T, class E>
auto make_sequence(std::array<E, count>& storage) -> T {
  if constexpr (std::same_as<T, std::array<E, count>>) {
    return storage;
  } else if constexpr (std::same_as<T, Text>) {
    return T{storage.data(), storage.size()};
  } else if constexpr (requires { T{storage}; }) {
    return T{storage};
  } else {
    T value;
    for (const auto& item : storage) {
      value.emplace_back(item);
    }
    return value;
  }
}

template <class T, Operation Op>
void BM_Sequence(benchmark::State& state) {
  using E = std::remove_const_t<typename T::value_type>;
  std::array<E, count> backing{};
  for (std::size_t i = 0; i < backing.size(); ++i) {
    if constexpr (std::same_as<E, std::optional<std::uint16_t>>) {
      if (i % 2 == 0) {
        backing[i] = static_cast<std::uint16_t>(i);
      }
    } else if constexpr (std::same_as<E, char>) {
      backing[i] = static_cast<char>('a' + i % 26);
    } else {
      backing[i] = static_cast<E>(i) * 0x01020304u;
    }
  }
  auto source = make_sequence<T>(backing);
  std::array<E, count> destination_backing{};
  auto destination = make_sequence<T>(destination_backing);

  // An application-sized buffer for these actual values.
  // Input generation is outside the timed loop.
  std::array<std::byte, 2048> storage{};
  const auto measured = bite::encoded_size(source);
  const auto written = bite::encode(source, storage);
  if (!measured || !written || *measured != *written) {
    state.SkipWithError("input generation failed");
    return;
  }
  if constexpr (bite::is_bounded_size_v<T>) {
    if (*written > bite::max_encoded_size_v<T>) {
      state.SkipWithError("static size bound exceeded");
      return;
    }
  }
  const auto bytes = std::span{storage}.first(*written);

  auto* source_ptr = &source;
  auto* destination_ptr = &destination;
  auto* data = bytes.data();
  benchmark::DoNotOptimize(source_ptr);
  benchmark::DoNotOptimize(destination_ptr);
  benchmark::DoNotOptimize(data);

  for (auto _ : state) {
    benchmark::ClobberMemory();
    if constexpr (Op == Operation::Encode) {
      const auto result = bite::encode(source, bytes);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("encode failed");
        break;
      }
    } else if constexpr (Op == Operation::Decode) {
      const auto result = bite::decode<T>(bytes);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("decode failed");
        break;
      }
    } else if constexpr (Op == Operation::DecodeInto) {
      const auto result = bite::decode_into(bytes, destination);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("decode_into failed");
        break;
      }
    } else {
      const auto result = bite::encoded_size(source);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("encoded_size failed");
        break;
      }
    }
  }
  state.SetItemsProcessed(state.iterations());
  if constexpr (Op != Operation::Size) {
    state.SetBytesProcessed(state.iterations() *
                            static_cast<std::int64_t>(bytes.size()));
  }
  state.counters["wire_bytes"] = static_cast<double>(bytes.size());
  state.counters["elements"] = static_cast<double>(count);
}

BENCHMARK_TEMPLATE(BM_Sequence, WordArray, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, WordArray, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, WordArray, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, WordArray, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, StaticSpan, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, StaticSpan, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, StaticSpan, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, DynamicSpan, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, DynamicSpan, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, DynamicSpan, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, CharSpan, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, CharSpan, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, CharSpan, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, Text, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, Text, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, OptionalSpan, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, OptionalSpan, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, OptionalSpan, Operation::Size)
    ->Unit(benchmark::kNanosecond);
#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
BENCHMARK_TEMPLATE(BM_Sequence, WordVector, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, WordVector, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, WordVector, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, WordVector, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, OptionalVector, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, OptionalVector, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, OptionalVector, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Sequence, OptionalVector, Operation::Size)
    ->Unit(benchmark::kNanosecond);
#endif

}  // namespace
