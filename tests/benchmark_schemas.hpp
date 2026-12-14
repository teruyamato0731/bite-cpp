#ifndef BITE_TESTS_BENCHMARK_SCHEMAS_HPP
#define BITE_TESTS_BENCHMARK_SCHEMAS_HPP

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>

#include "benchmark_types.hpp"

namespace bite_bench {

struct ExternalSmall {
  std::uint32_t sequence{};
  float position{};
  bool valid{};
};

struct CustomSmall {
  std::uint32_t sequence{};
  float position{};
  bool valid{};
};

using Matrix = std::array<std::uint16_t, 64>;

struct MemberMatrix {
  Matrix values{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.values);
  }
};

struct BulkMatrix {
  Matrix values{};
};

struct ElementMatrix {
  Matrix values{};
};

// Identical one-byte count and integer payload; only Archive operation differs.
template <bool Bulk>
struct PrefixMatrix {
  std::uint8_t count{};
  Matrix values{};
};

using PrefixElementMatrix = PrefixMatrix<false>;
using PrefixElementsMatrix = PrefixMatrix<true>;

struct CheckedPercent {
  int value{};
};

using Axes = std::array<std::int16_t, 3>;

struct SensorPacket {
  std::optional<Axes> acceleration;
  std::optional<Axes> angular_velocity;
};

}  // namespace bite_bench

template <>
struct bite::schema<bite_bench::ExternalSmall> {
  static constexpr auto fields(auto& v) noexcept {
    return std::tie(v.sequence, v.position, v.valid);
  }
};

template <>
struct bite::schema<bite_bench::CustomSmall> {
  using size = bite::size_of<bite_bench::Small>;

  static constexpr void encode(const bite_bench::CustomSmall& v,
                               auto& a) noexcept {
    a.bite(v.sequence, v.position, v.valid);
  }

  static constexpr void decode(bite_bench::CustomSmall& v, auto& a) noexcept {
    a.bite(v.sequence, v.position, v.valid);
  }
};

template <>
struct bite::schema<bite_bench::BulkMatrix> {
  using size = bite::size_of<bite_bench::Matrix>;

  static constexpr void encode(const bite_bench::BulkMatrix& v,
                               auto& a) noexcept {
    a.bite(v.values);
  }

  static constexpr void decode(bite_bench::BulkMatrix& v, auto& a) noexcept {
    a.bite(v.values);
  }
};

template <>
struct bite::schema<bite_bench::ElementMatrix> {
  using size = bite::size_of<bite_bench::Matrix>;

  static constexpr void encode(const bite_bench::ElementMatrix& v,
                               auto& a) noexcept {
    for (const auto& item : v.values) {
      a.bite(item);
    }
  }

  static constexpr void decode(bite_bench::ElementMatrix& v, auto& a) noexcept {
    for (auto& item : v.values) {
      a.bite(item);
    }
  }
};

template <bool Bulk>
struct bite::schema<bite_bench::PrefixMatrix<Bulk>> {
  using Value = bite_bench::PrefixMatrix<Bulk>;
  using size = bite::bounded_size<129>;

  static constexpr void encode(const Value& v, auto& a) noexcept {
    if (v.count > v.values.size()) {
      a.fail();
      return;
    }
    a.bite(v.count);
    if constexpr (Bulk) {
      a.bite_elements(v.values, v.count);
    } else {
      for (std::size_t i = 0; i < v.count; ++i) {
        a.bite(v.values[i]);
      }
    }
  }

  static constexpr void decode(Value& v, auto& a) noexcept {
    if (!a.bite(v.count)) {
      return;
    }
    if (v.count > v.values.size()) {
      a.fail();
      return;
    }
    if constexpr (Bulk) {
      a.bite_elements(v.values, v.count);
    } else {
      for (std::size_t i = 0; i < v.count; ++i) {
        a.bite(v.values[i]);
      }
    }
  }
};

template <>
struct bite::schema<bite_bench::CheckedPercent> {
  using size = bite::size_of<std::uint8_t>;

  static constexpr void encode(const bite_bench::CheckedPercent& v,
                               auto& a) noexcept {
    if (v.value < 0 || v.value > 100) {
      a.fail();
      return;
    }
    a.bite(static_cast<std::uint8_t>(v.value));
  }

  static constexpr void decode(bite_bench::CheckedPercent& v,
                               auto& a) noexcept {
    std::uint8_t value{};
    if (a.bite(value)) {
      if (value > 100) {
        a.fail();
      } else {
        v.value = value;
      }
    }
  }
};

template <>
struct bite::schema<bite_bench::SensorPacket> {
  using Axes = bite_bench::Axes;
  static constexpr auto axes_size = bite::fixed_encoded_size_v<Axes>;
  using size = bite::bounded_size<1 + 2 * axes_size>;

  static constexpr void encode(const bite_bench::SensorPacket& v,
                               auto& a) noexcept {
    const auto accel = v.acceleration ? 1 : 0;
    const auto gyro = v.angular_velocity ? 2 : 0;
    const auto flags = static_cast<std::uint8_t>(accel | gyro);
    a.bite(flags);
    if (a && v.acceleration) {
      a.bite(*v.acceleration);
    }
    if (a && v.angular_velocity) {
      a.bite(*v.angular_velocity);
    }
  }

  static constexpr void decode(bite_bench::SensorPacket& v, auto& a) noexcept {
    std::uint8_t flags{};
    if (!a.bite(flags)) {
      return;
    }
    if (flags > 3) {
      a.fail();
      return;
    }
    if ((flags & 1) != 0) {
      if (!v.acceleration) {
        v.acceleration.emplace();
      }
      a.bite(*v.acceleration);
    } else {
      v.acceleration.reset();
    }
    if (!a) {
      return;
    }
    if ((flags & 2) != 0) {
      if (!v.angular_velocity) {
        v.angular_velocity.emplace();
      }
      a.bite(*v.angular_velocity);
    } else {
      v.angular_velocity.reset();
    }
  }
};

static_assert(bite::fixed_encoded_size_v<bite_bench::ExternalSmall> == 9);
static_assert(bite::fixed_encoded_size_v<bite_bench::CustomSmall> == 9);
static_assert(bite::fixed_encoded_size_v<bite_bench::MemberMatrix> == 128);
static_assert(bite::fixed_encoded_size_v<bite_bench::BulkMatrix> == 128);
static_assert(bite::fixed_encoded_size_v<bite_bench::ElementMatrix> == 128);
static_assert(bite::fixed_encoded_size_v<bite_bench::CheckedPercent> == 1);
static_assert(bite::max_encoded_size_v<bite_bench::SensorPacket> == 13);

#endif  // BITE_TESTS_BENCHMARK_SCHEMAS_HPP
