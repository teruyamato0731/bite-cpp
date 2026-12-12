#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <optional>
#include <span>
#include <tuple>
#include <variant>

struct A {};
struct B {};
struct Field {
  A a;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.a);
  }
};

template <>
struct bite::schema<A> {
  using size = bite::fixed_size<0>;
  static constexpr void encode(const A& v, auto& a) noexcept {
#if defined(DIRECT)
    a.bite(v);
#elif defined(MUTUAL)
    a.bite(B{});
#elif defined(TUPLE)
    a.bite(std::tuple{v});
#elif defined(OPTIONAL)
    a.bite(std::optional<A>{v});
#elif defined(VARIANT)
    a.bite(std::variant<bool, A>{v});
#elif defined(MIXED)
    a.bite(Field{v});
#else
    a.bite();
#endif
  }
  static constexpr void decode(A& v, auto& a) noexcept {
#if defined(DECODE_SELF)
    a.bite(v);
#elif defined(DECODE_CONST)
    const int value{};
    a.bite(value);
#elif defined(DECODE_VOLATILE)
    volatile int value{};
    a.bite(value);
#elif defined(DECODE_RVALUE)
    a.bite(int{});
#elif defined(DECODE_BORROW)
    std::array<int, 1> storage{};
    auto view = std::span{storage};
    a.bite(view);
#else
    a.bite();
#endif
  }
};

template <>
struct bite::schema<B> {
  using size = bite::fixed_size<0>;
  static constexpr void encode(const B&, auto& a) noexcept { a.bite(A{}); }
};

auto main() -> int {
  std::array<std::byte, 1> bytes{};
  A value{};
  return bite::encode(value, bytes) && bite::decode_into({}, value) ? 0 : 1;
}
