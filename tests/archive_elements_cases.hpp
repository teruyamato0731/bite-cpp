#ifndef BITE_TEST_ARCHIVE_ELEMENTS_CASES_HPP
#define BITE_TEST_ARCHIVE_ELEMENTS_CASES_HPP

#include <bite/bite.hpp>
#include <cstdint>

namespace elements_probe {

template <class Sequence, class Count = std::uint8_t,
          class Size = bite::unbounded_size>
struct Packet {
  Count count{};
  Sequence values{};
};

}  // namespace elements_probe

template <class Sequence, class Count, class Size>
struct bite::schema<elements_probe::Packet<Sequence, Count, Size>> {
  using Value = elements_probe::Packet<Sequence, Count, Size>;
  using size = Size;

  static constexpr void encode(const Value& v, auto& a) noexcept {
    a.bite(v.count).bite_elements(v.values, v.count);
  }

  static constexpr void decode(Value& v, auto& a) noexcept {
    a.bite(v.count).bite_elements(v.values, v.count);
  }
};

#endif  // BITE_TEST_ARCHIVE_ELEMENTS_CASES_HPP
