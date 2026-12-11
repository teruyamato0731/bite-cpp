#include <bite/bite.hpp>
#include <array>
#include <limits>
#include <optional>
#include <span>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
void require(bool ok) { if (!ok) std::abort(); }
int main() {
  using T = std::optional<std::uint16_t>;
  constexpr auto max = std::numeric_limits<std::size_t>::max();
  static_assert(!bite::is_bounded_size_v<std::span<T>>);
  // Compare all small counts, presence patterns, and starting offsets near SIZE_MAX
  // to an independent wire-order oracle. Include prefix and per-contribution failures.
  unsigned tests=0;
  for (unsigned count=0;count<=8;++count) {
    for (unsigned mask=0;mask<(1u<<count);++mask) {
      std::array<T,8> data{};
      for(unsigned i=0;i<count;++i) if(mask&(1u<<i)) data[i]=42;
      auto span=std::span{data}.first(count);
      for(unsigned room=0;room<=30;++room) {
        std::size_t expected=max-room, actual=expected;
        bool ok=true;
        auto advance=[&](std::size_t n){ if(n>max-expected) return false; expected+=n; return true; };
        ok=advance(2);
        for (const auto& x:span) {
          if(!ok) break;
          ok=advance(1);
          if(ok && x) ok=advance(2);
        }
        auto result=bite::detail::measure_value<true>(span,actual);
        require(bool(result)==ok && actual==expected);
        if(!ok) require(result.error()==bite::error{bite::error_code::size_overflow,expected});
        ++tests;
      }
    }
  }
  std::array<T,65536> too_many{};
  std::size_t offset=max;
  auto result=bite::detail::measure_value<true>(std::span<T>{too_many},offset);
  require(!result && result.error()==bite::error{bite::error_code::sequence_count_overflow,max} && offset==max);
  std::printf("Passed %u offset/state cases and count-priority case\n",tests);
}
