#ifndef BITE_SCHEMA_HPP
#define BITE_SCHEMA_HPP

#include <cstddef>
#include <type_traits>

namespace bite {

template <class T>
struct size_of : std::type_identity<T> {};

template <std::size_t N>
struct fixed_size : std::integral_constant<std::size_t, N> {};

template <std::size_t N>
struct bounded_size : std::integral_constant<std::size_t, N> {};

struct unbounded_size {};

// Specialize for an unqualified user-defined type to register its fields
// or define a custom codec.
template <class T>
struct schema {
  // Reserved marker distinguishing the primary template from even an empty
  // or incomplete specialization.
  using bite_default_schema = void;
};

}  // namespace bite

#endif  // BITE_SCHEMA_HPP
