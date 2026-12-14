#include "benchmark_schemas.hpp"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <bite/bite.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

using namespace bite_bench;

enum class Operation { Encode, Decode, DecodeInto, Size };

template <class T>
auto make_value() -> T {
  if constexpr (std::same_as<T, Small> || std::same_as<T, ExternalSmall> ||
                std::same_as<T, CustomSmall>) {
    return T{0x12345678, 1.25F, true};
  } else if constexpr (std::same_as<T, CheckedPercent>) {
    return T{75};
  } else if constexpr (std::same_as<T, SensorPacket>) {
    return T{Axes{1, -2, 3}, Axes{4, -5, 6}};
  } else {
    T value{};
    if constexpr (std::same_as<T, PrefixElementMatrix> ||
                  std::same_as<T, PrefixElementsMatrix>) {
      value.count = 48;
    }
    for (std::size_t i = 0; i < value.values.size(); ++i) {
      value.values[i] = static_cast<std::uint16_t>(i * 257);
    }
    return value;
  }
}

// Construct expected bytes independently of bite and compare all equivalent
// representations against the same fixture, outside the timed loop.
template <class T>
auto expected_wire() {
  if constexpr (std::same_as<T, Small> || std::same_as<T, ExternalSmall> ||
                std::same_as<T, CustomSmall>) {
    using Wire = std::array<std::uint8_t, 9>;
    return Wire{0x78, 0x56, 0x34, 0x12, 0, 0, 0xA0, 0x3F, 1};
  } else if constexpr (std::same_as<T, CheckedPercent>) {
    return std::array<std::uint8_t, 1>{75};
  } else if constexpr (std::same_as<T, SensorPacket>) {
    using Wire = std::array<std::uint8_t, 13>;
    return Wire{3, 1, 0, 0xFE, 0xFF, 3, 0, 4, 0, 0xFB, 0xFF, 6, 0};
  } else if constexpr (std::same_as<T, PrefixElementMatrix> ||
                       std::same_as<T, PrefixElementsMatrix>) {
    std::array<std::uint8_t, 97> bytes{};
    bytes[0] = 48;
    for (std::size_t i = 0; i < 48; ++i) {
      bytes[1 + 2 * i] = bytes[2 + 2 * i] = static_cast<std::uint8_t>(i);
    }
    return bytes;
  } else {
    std::array<std::uint8_t, 128> bytes{};
    for (std::size_t i = 0; i < 64; ++i) {
      bytes[2 * i] = bytes[2 * i + 1] = static_cast<std::uint8_t>(i);
    }
    return bytes;
  }
}

template <class T>
using Buffer = std::array<std::byte, bite::max_encoded_size_v<T>>;

template <class T>
auto matches(const T& value, std::span<const std::byte> expected) -> bool {
  Buffer<T> bytes{};
  const auto size = bite::encoded_size(value);
  const auto result = bite::encode(value, bytes);
  return size && result && *size == expected.size() &&
         *result == expected.size() &&
         std::ranges::equal(std::span{bytes}.first(*result), expected);
}

template <class T, Operation Op>
void BM_Schema(benchmark::State& state) {
  auto value = make_value<T>();
  const auto fixture = expected_wire<T>();
  const auto expected = std::as_bytes(std::span{fixture});
  Buffer<T> storage{};
  const auto written = bite::encode(value, storage);
  if (!written || !matches(value, expected)) {
    state.SkipWithError("invalid fixture or encoded size");
    return;
  }
  auto bytes = std::span{storage}.first(*written);
  auto decoded = bite::decode<T>(bytes);
  T destination{};
  if (!decoded || !matches(*decoded, expected) ||
      !bite::decode_into(bytes, destination) ||
      !matches(destination, expected)) {
    state.SkipWithError("fixture round trip failed");
    return;
  }

  auto* source = &value;
  auto* target = &destination;
  auto* data = bytes.data();
  benchmark::DoNotOptimize(source);
  benchmark::DoNotOptimize(target);
  benchmark::DoNotOptimize(data);
  for (auto _ : state) {
    benchmark::ClobberMemory();
    if constexpr (Op == Operation::Encode) {
      auto result = bite::encode(value, bytes);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result || *result != bytes.size()) {
        state.SkipWithError("encode failed");
        break;
      }
    } else if constexpr (Op == Operation::Decode) {
      auto result = bite::decode<T>(bytes);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("decode failed");
        break;
      }
    } else if constexpr (Op == Operation::DecodeInto) {
      auto result = bite::decode_into(bytes, destination);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("decode_into failed");
        break;
      }
    } else {
      auto result = bite::encoded_size(value);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result || *result != bytes.size()) {
        state.SkipWithError("encoded_size failed");
        break;
      }
    }
  }
  if (!std::ranges::equal(bytes, expected) || !matches(destination, expected)) {
    state.SkipWithError("output changed unexpectedly");
  }
  state.SetItemsProcessed(state.iterations());
  if constexpr (Op != Operation::Size) {
    state.SetBytesProcessed(state.iterations() *
                            static_cast<std::int64_t>(bytes.size()));
  }
  state.counters["wire_bytes"] = static_cast<double>(bytes.size());
}

BENCHMARK_TEMPLATE(BM_Schema, Small, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, Small, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, Small, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, Small, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, ExternalSmall, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, ExternalSmall, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, ExternalSmall, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, ExternalSmall, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, CustomSmall, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, CustomSmall, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, CustomSmall, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, CustomSmall, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, MemberMatrix, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, MemberMatrix, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, MemberMatrix, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, MemberMatrix, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, BulkMatrix, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, BulkMatrix, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, BulkMatrix, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, BulkMatrix, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, ElementMatrix, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, ElementMatrix, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, ElementMatrix, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, ElementMatrix, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, PrefixElementMatrix, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, PrefixElementMatrix, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, PrefixElementMatrix, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, PrefixElementsMatrix, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, PrefixElementsMatrix, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, PrefixElementsMatrix, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, CheckedPercent, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, CheckedPercent, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, CheckedPercent, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, CheckedPercent, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

BENCHMARK_TEMPLATE(BM_Schema, SensorPacket, Operation::Size)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, SensorPacket, Operation::Encode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, SensorPacket, Operation::Decode)
    ->Unit(benchmark::kNanosecond);
BENCHMARK_TEMPLATE(BM_Schema, SensorPacket, Operation::DecodeInto)
    ->Unit(benchmark::kNanosecond);

}  // namespace
