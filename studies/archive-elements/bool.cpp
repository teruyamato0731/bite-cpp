#include <bite/bite.hpp>
#include <array>
#include <cstdio>
#include <cstdint>
#include <span>

struct Shared {
  std::uint8_t count{};
  std::array<std::uint16_t, 3> words{};
  std::array<bool, 3> flags{};
};
template <>
struct bite::schema<Shared> {
  using size = bite::bounded_size<10>;
  static constexpr void encode(const Shared& v, auto& a) noexcept {
    a.bite(v.count).bite_elements(v.words, v.count).bite_elements(v.flags, v.count);
  }
  static constexpr void decode(Shared& v, auto& a) noexcept {
    a.bite(v.count).bite_elements(v.words, v.count).bite_elements(v.flags, v.count);
  }
};

template <class T>
bool check(const char* label, const T& v, std::span<const std::byte> expected) {
  std::array<std::byte, 32> bytes{};
  const auto result = bite::encode(v, bytes);
  const bool ok = result && *result == expected.size() &&
      std::ranges::equal(std::span{bytes}.first(expected.size()), expected);
  std::printf("%s %s: ", label, ok ? "PASS" : "FAIL");
  for (std::size_t i = 0; i < expected.size(); ++i) {
    std::printf("%02x ", std::to_integer<unsigned>(bytes[i]));
  }
  std::printf("\n");
  return ok;
}
int main() {
  const Shared v{2, {0x1234, 0xabcd, 99}, {true, false, true}};
  const std::array wire{std::byte{2},std::byte{0x34},std::byte{0x12},std::byte{0xcd},
      std::byte{0xab},std::byte{1},std::byte{0}};
  const std::array flags{std::byte{1},std::byte{0},std::byte{1}};
  bool ok = check("shared", v, wire);
  ok = check("ordinary fixed bool", v.flags, flags) && ok;
  const std::span<const bool> view{v.flags};
  const std::array spanwire{std::byte{3},std::byte{0},std::byte{1},std::byte{0},std::byte{1}};
  ok = check("ordinary dynamic bool", view, spanwire) && ok;
  return ok ? 0 : 1;
}
