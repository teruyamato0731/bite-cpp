#ifndef BITE_TESTS_CUSTOM_CODEC_BENCHMARK_TYPES_HPP
#define BITE_TESTS_CUSTOM_CODEC_BENCHMARK_TYPES_HPP

#include <array>
#include <bite/bite.hpp>
#include <cstdint>
#include <tuple>

namespace custom_bench {

struct MemberScalar {
  std::uint32_t sequence{};
  float value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.sequence, self.value);
  }
};

struct CustomScalar {
  std::uint32_t sequence{};
  float value{};
};

struct MemberMatrix {
  std::array<std::uint16_t, 64> values{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.values);
  }
};

struct CustomMatrix {
  std::array<std::uint16_t, 64> values{};
};

struct CustomBulk {
  std::array<std::uint16_t, 64> values{};
};

}  // namespace custom_bench

template <>
struct bite::schema<custom_bench::CustomScalar> {
  using size = bite::size_of<custom_bench::MemberScalar>;
  static constexpr void encode(const custom_bench::CustomScalar& v,
                               auto& a) noexcept {
    a.bite(v.sequence, v.value);
  }
  static constexpr void decode(custom_bench::CustomScalar& v,
                               auto& a) noexcept {
    a.bite(v.sequence, v.value);
  }
};

template <>
struct bite::schema<custom_bench::CustomMatrix> {
  using size = bite::size_of<custom_bench::MemberMatrix>;
  static constexpr void encode(const custom_bench::CustomMatrix& v,
                               auto& a) noexcept {
    for (const auto x : v.values) {
      a.bite(x);
    }
  }
  static constexpr void decode(custom_bench::CustomMatrix& v,
                               auto& a) noexcept {
    for (auto& x : v.values) {
      a.bite(x);
    }
  }
};

template <>
struct bite::schema<custom_bench::CustomBulk> {
  using size = bite::size_of<custom_bench::MemberMatrix>;
  static constexpr void encode(const custom_bench::CustomBulk& v,
                               auto& a) noexcept {
    a.bite(v.values);
  }
  static constexpr void decode(custom_bench::CustomBulk& v,
                               auto& a) noexcept {
    a.bite(v.values);
  }
};

static_assert(bite::fixed_encoded_size_v<custom_bench::MemberScalar> == 8);
static_assert(bite::fixed_encoded_size_v<custom_bench::CustomScalar> == 8);
static_assert(bite::fixed_encoded_size_v<custom_bench::MemberMatrix> == 128);
static_assert(bite::fixed_encoded_size_v<custom_bench::CustomMatrix> == 128);
static_assert(bite::fixed_encoded_size_v<custom_bench::CustomBulk> == 128);

#endif  // BITE_TESTS_CUSTOM_CODEC_BENCHMARK_TYPES_HPP
