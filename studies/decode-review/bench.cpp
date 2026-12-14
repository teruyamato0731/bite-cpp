#include <benchmark/benchmark.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include "benchmark_schemas.hpp"

namespace {

template <class E>
E sample(std::size_t i) {
  if constexpr (std::same_as<E, std::byte>) {
    return static_cast<E>(i % 251);
  } else {
    return static_cast<E>(i % 97 + 1);
  }
}

template <std::size_t N, bool Dynamic>
void copy_case(benchmark::State& state) {
  std::array<std::byte, N> source{};
  std::array<std::byte, N + 1> storage{};
  for (std::size_t i = 0; i < N; ++i) {
    source[i] = sample<std::byte>(i);
  }
  std::size_t count = N;
  if constexpr (Dynamic) {
    count = static_cast<std::size_t>(state.range(0));
    benchmark::DoNotOptimize(count);
  }
  auto* src = source.data();
  auto* dst = storage.data();
  benchmark::DoNotOptimize(src);
  benchmark::DoNotOptimize(dst);
  for (auto _ : state) {
    benchmark::ClobberMemory();
    bite::writer cursor{std::span{storage}.subspan(1)};
    auto result = cursor.write(std::span{source}.first(count));
    benchmark::DoNotOptimize(result);
    benchmark::ClobberMemory();
    if (!result || cursor.offset() != count) {
      state.SkipWithError("writer failed");
      break;
    }
  }
  for (std::size_t i = 0; i < count; ++i) {
    if (source[i] != storage[i + 1]) {
      state.SkipWithError("writer bytes differ");
    }
  }
}

enum class Shape { Array, Static, Dynamic, Text };

template <class E, std::size_t N, Shape S, bool Decode>
void sequence(benchmark::State& state) {
  std::array<E, N> source{};
  std::array<E, N> dest{};
  for (std::size_t i = 0; i < N; ++i) {
    source[i] = sample<E>(i);
  }
  std::size_t count = N;
  if constexpr (S == Shape::Dynamic || S == Shape::Text) {
    count = static_cast<std::size_t>(state.range(0));
    benchmark::DoNotOptimize(count);
  }
  auto view = [&]<class T>(std::array<T, N>& a) -> decltype(auto) {
    if constexpr (S == Shape::Array) {
      return (a);
    } else if constexpr (S == Shape::Static) {
      return std::span{a};
    } else if constexpr (S == Shape::Dynamic) {
      return std::span<T>{a.data(), count};
    } else {
      return std::string_view{a.data(), count};
    }
  };
  decltype(auto) src = view(source);
  decltype(auto) dst = view(dest);
  std::array<std::byte, N * sizeof(E) + 3> storage{};
  const auto measured = bite::encoded_size(src);
  auto bytes = std::span{storage}.subspan(1);
  const auto initial = bite::encode(src, bytes);
  if (!initial || !measured || *initial != *measured) {
    state.SkipWithError("fixture failed");
    return;
  }
  bytes = bytes.first(*initial);
  const auto expected = storage;
  auto* source_ptr = &src;
  auto* dest_ptr = &dst;
  auto* buffer_ptr = bytes.data();
  benchmark::DoNotOptimize(source_ptr);
  benchmark::DoNotOptimize(dest_ptr);
  benchmark::DoNotOptimize(buffer_ptr);
  for (auto _ : state) {
    benchmark::ClobberMemory();
    if constexpr (Decode) {
      auto result = bite::decode_into(bytes, dst);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("decode_into failed");
        break;
      }
    } else {
      auto result = bite::encode(src, bytes);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result || *result != bytes.size()) {
        state.SkipWithError("encode failed");
        break;
      }
    }
  }
  if constexpr (Decode) {
    for (std::size_t i = 0; i < count; ++i) {
      if (source[i] != dest[i]) {
        state.SkipWithError("decoded value differs");
      }
    }
  } else {
    if (storage != expected) {
      state.SkipWithError("postflight failed");
    }
  }
}

template <class T, bool Decode>
void object_case(benchmark::State& state) {
  T source{};
  if constexpr (requires { source.values; }) {
    for (std::size_t i = 0; i < source.values.size(); ++i) {
      source.values[i] = static_cast<std::uint16_t>(i + 1);
    }
  } else {
    source = sample<T>(5);
  }
  T dest{};
  std::array<std::byte, bite::fixed_encoded_size_v<T>> bytes{};
  if (!bite::encode(source, bytes)) {
    state.SkipWithError("fixture failed");
    return;
  }
  auto* src = &source;
  auto* dst = &dest;
  auto* data = bytes.data();
  benchmark::DoNotOptimize(src);
  benchmark::DoNotOptimize(dst);
  benchmark::DoNotOptimize(data);
  for (auto _ : state) {
    benchmark::ClobberMemory();
    if constexpr (Decode) {
      auto result = bite::decode_into(bytes, dest);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("object decode failed");
        break;
      }
    } else {
      auto result = bite::encode(source, bytes);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      if (!result) {
        state.SkipWithError("object encode failed");
        break;
      }
    }
  }
  if constexpr (Decode) {
    if constexpr (requires { dest.values; }) {
      if (dest.values != source.values) {
        state.SkipWithError("matrix differs");
      }
    } else if (dest != source) {
      state.SkipWithError("scalar differs");
    }
  }
}

template <std::size_t N>
void register_copy() {
  const auto name = std::to_string(N);
  benchmark::RegisterBenchmark(("copy/fixed/" + name).c_str(), copy_case<N, false>)
      ->Unit(benchmark::kNanosecond);
  benchmark::RegisterBenchmark(("copy/dynamic" + std::string{"/"} + name).c_str(),
                               copy_case<4096, true>)
      ->Arg(N)
      ->Unit(benchmark::kNanosecond);
}

template <class E, std::size_t N, Shape S>
void register_sequence(const char* name) {
  auto* enc = benchmark::RegisterBenchmark(
      (std::string{name} + "/encode").c_str(), sequence<E, N, S, false>);
  enc->Unit(benchmark::kNanosecond);
  if constexpr (S == Shape::Dynamic || S == Shape::Text) {
    enc->Arg(4)->Arg(64)->Arg(N);
  }
  if constexpr (S != Shape::Text) {
    auto* dec = benchmark::RegisterBenchmark(
        (std::string{name} + "/into").c_str(), sequence<E, N, S, true>);
    dec->Unit(benchmark::kNanosecond);
    if constexpr (S == Shape::Dynamic) {
      dec->Arg(4)->Arg(64)->Arg(N);
    }
  }
}

template <class T>
void register_object(const char* name) {
  benchmark::RegisterBenchmark((std::string{name} + "/encode").c_str(),
                               object_case<T, false>)
      ->Unit(benchmark::kNanosecond);
  benchmark::RegisterBenchmark((std::string{name} + "/into").c_str(),
                               object_case<T, true>)
      ->Unit(benchmark::kNanosecond);
}

}  // namespace

int main(int argc, char** argv) {
  register_copy<1>();
  register_copy<4>();
  register_copy<8>();
  register_copy<16>();
  register_copy<64>();
  register_copy<256>();
  register_copy<1024>();
  register_copy<4096>();
  register_object<std::uint16_t>("scalar/u16");
  register_object<std::uint32_t>("scalar/u32");
  register_object<std::uint64_t>("scalar/u64");
  register_object<float>("scalar/f32");
  register_object<double>("scalar/f64");
  register_sequence<std::uint32_t, 4, Shape::Array>("seq/u32/array4");
  register_sequence<std::uint32_t, 256, Shape::Array>("seq/u32/array256");
  register_sequence<std::uint32_t, 256, Shape::Static>("seq/u32/static256");
  register_sequence<std::uint32_t, 1024, Shape::Dynamic>("seq/u32/span");
  register_sequence<std::uint16_t, 1024, Shape::Dynamic>("seq/u16/span");
  register_sequence<std::uint64_t, 1024, Shape::Dynamic>("seq/u64/span");
  register_sequence<std::uint8_t, 1024, Shape::Dynamic>("seq/u8/span");
  register_sequence<std::byte, 1024, Shape::Dynamic>("seq/byte/span");
  register_sequence<char, 1024, Shape::Dynamic>("seq/char/span");
  register_sequence<char, 1024, Shape::Text>("seq/text");
  register_sequence<float, 1024, Shape::Dynamic>("seq/f32/span");
  register_sequence<double, 1024, Shape::Dynamic>("seq/f64/span");
  register_object<bite_bench::MemberMatrix>("matrix/member");
  register_object<bite_bench::BulkMatrix>("matrix/bulk");
  register_object<bite_bench::ElementMatrix>("matrix/element");
  benchmark::Initialize(&argc, argv);
  if (benchmark::ReportUnrecognizedArguments(argc, argv)) {
    return 1;
  }
  benchmark::RunSpecifiedBenchmarks();
  benchmark::Shutdown();
}
