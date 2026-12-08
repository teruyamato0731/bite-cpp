#ifndef BITE_TESTS_BENCHMARK_TYPES_HPP
#define BITE_TESTS_BENCHMARK_TYPES_HPP

#include <array>
#include <bite/bite.hpp>
#include <cstdint>
#include <tuple>

namespace bite_bench {

struct Small {
  std::uint32_t sequence{};
  float position{};
  bool valid{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.sequence, self.position, self.valid);
  }
};

struct Large {
  Small header{};
  std::array<std::uint32_t, 256> samples{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.header, self.samples);
  }
};

static_assert(bite::fixed_encoded_size_v<Small> == 9);
static_assert(bite::fixed_encoded_size_v<Large> == 1033);

}  // namespace bite_bench

#endif  // BITE_TESTS_BENCHMARK_TYPES_HPP
