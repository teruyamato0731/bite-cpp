#ifndef BITE_TYPE_TRAITS_HPP
#define BITE_TYPE_TRAITS_HPP

#include <array>
#include <bitset>
#include <climits>
#include <concepts>
#include <cstddef>
#include <limits>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace bite {
namespace detail {

static_assert(CHAR_BIT == 8, "bite requires 8-bit bytes");

template <class T>
using unqualified_t = std::remove_cvref_t<T>;

template <class T>
struct is_std_array : std::false_type {};

template <class T, std::size_t N>
struct is_std_array<std::array<T, N>> : std::true_type {};

template <class T>
inline constexpr bool is_fixed_array_v =
    is_std_array<unqualified_t<T>>::value || std::is_bounded_array_v<T>;

template <class T>
struct array_traits;

template <class T, std::size_t N>
struct array_traits<std::array<T, N>> {
  using value_type = T;
  static constexpr std::size_t size = N;
};

template <class T, std::size_t N>
struct array_traits<T[N]> {
  using value_type = T;
  static constexpr std::size_t size = N;
};

template <class T>
struct is_std_tuple : std::false_type {};

template <class... T>
struct is_std_tuple<std::tuple<T...>> : std::true_type {};

template <class T>
inline constexpr bool is_std_tuple_v = is_std_tuple<unqualified_t<T>>::value;

template <class T>
struct is_std_pair : std::false_type {};

template <class T, class U>
struct is_std_pair<std::pair<T, U>> : std::true_type {};

template <class T>
inline constexpr bool is_std_pair_v = is_std_pair<unqualified_t<T>>::value;

template <class T>
struct bitset_traits : std::false_type {};

template <std::size_t N>
struct bitset_traits<std::bitset<N>> : std::true_type {
  static constexpr std::size_t wire_size = N / 8 + (N % 8 != 0);
};

template <class T>
concept supported_integer =
    std::integral<unqualified_t<T>> && !std::same_as<unqualified_t<T>, bool>;

// Direct-list initialization from the underlying integer is available only
// for enums with a fixed underlying type.
template <class T>
concept fixed_underlying_enum =
    std::is_enum_v<T> &&
    requires(std::underlying_type_t<T> value) { T{value}; };

template <class T>
using bite_fields_t = decltype(std::declval<T&>().bite_fields());

template <class T>
using const_bite_fields_t = decltype(std::declval<const T&>().bite_fields());

// Writable checks an existing object, not the construction of a decode result.
// Ancestors tracks the current schema path, rather than all visited types.
template <class T, bool Writable, class... Ancestors>
consteval bool supports_value();

// Reuse the result for repeated fields on the same schema path.
template <class T, bool Writable, class... Ancestors>
inline constexpr bool supports_value_v =
    detail::supports_value<T, Writable, Ancestors...>();

template <class T, bool Writable, class... Ancestors>
consteval bool supports_owned_element() {
  if constexpr (detail::supports_value_v<T, Writable, Ancestors...>) {
    return !std::is_abstract_v<T>;
  } else {
    return false;
  }
}

template <bool Writable, class... Ancestors, template <class...> class Tuple,
          class... T>
consteval bool supports_tuple(std::type_identity<Tuple<T...>>) {
  return (detail::supports_owned_element<T, Writable, Ancestors...>() && ...);
}

template <class M, class C>
consteval bool matching_field_references() {
  using Mutable = std::remove_reference_t<M>;
  using Const = std::remove_reference_t<C>;
  return std::is_lvalue_reference_v<M> && std::is_lvalue_reference_v<C> &&
         !std::is_const_v<Mutable> && !std::is_volatile_v<Mutable> &&
         std::is_const_v<Const> && !std::is_volatile_v<Const> &&
         std::same_as<unqualified_t<M>, unqualified_t<C>>;
}

template <bool Writable, class... Ancestors, class... M, class... C>
consteval bool supports_fields(std::type_identity<std::tuple<M...>>,
                               std::type_identity<std::tuple<C...>>) {
  if constexpr (sizeof...(M) != sizeof...(C)) {
    return false;
  } else if constexpr (!(detail::matching_field_references<M, C>() && ...)) {
    return false;
  } else {
    return (detail::supports_value_v<std::remove_reference_t<M>, Writable,
                                     Ancestors...> &&
            ...);
  }
}

template <class T, bool Writable, class... Ancestors>
consteval bool supports_user_type() {
  if constexpr (!requires { sizeof(T); }) {
    return false;
  } else if constexpr (!requires {
                         typename bite_fields_t<T>;
                         typename const_bite_fields_t<T>;
                       }) {
    return false;
  } else {
    using M = bite_fields_t<T>;
    using C = const_bite_fields_t<T>;
    // Only unqualified std::tuple values are valid field views.
    if constexpr (!is_std_tuple<M>::value || !is_std_tuple<C>::value) {
      return false;
    } else if constexpr (!detail::supports_fields<Writable, Ancestors..., T>(
                             std::type_identity<M>{},
                             std::type_identity<C>{})) {
      return false;
    } else {
      return noexcept(std::declval<T&>().bite_fields()) &&
             noexcept(std::declval<const T&>().bite_fields());
    }
  }
}

template <class T, bool Writable, class... Ancestors>
consteval bool supports_value() {
  using U = unqualified_t<T>;
  if constexpr (std::is_reference_v<T> || std::is_volatile_v<T> ||
                (Writable && std::is_const_v<T>)) {
    return false;
  } else if constexpr ((std::same_as<U, Ancestors> || ...)) {
    return false;
  } else if constexpr (std::same_as<U, bool> ||
                       std::same_as<U, std::monostate> ||
                       bitset_traits<U>::value) {
    return true;
  } else if constexpr (supported_integer<U>) {
    return std::numeric_limits<U>::digits + std::is_signed_v<U> ==
           sizeof(U) * CHAR_BIT;
  } else if constexpr (std::same_as<U, float>) {
    return sizeof(U) == 4 && std::numeric_limits<U>::is_iec559;
  } else if constexpr (std::same_as<U, double>) {
    return sizeof(U) == 8 && std::numeric_limits<U>::is_iec559;
  } else if constexpr (std::is_enum_v<U>) {
    using Base = std::underlying_type_t<U>;
    return fixed_underlying_enum<U> && supported_integer<Base> &&
           detail::supports_value_v<Base, Writable>;
  } else if constexpr (is_fixed_array_v<U>) {
    return detail::supports_owned_element<typename array_traits<U>::value_type,
                                          Writable, Ancestors..., U>();
  } else if constexpr (is_std_tuple_v<U> || is_std_pair_v<U>) {
    return detail::supports_tuple<Writable, Ancestors..., U>(
        std::type_identity<U>{});
  } else if constexpr (std::is_class_v<U> || std::is_union_v<U>) {
    return detail::supports_user_type<U, Writable, Ancestors...>();
  } else {
    return false;
  }
}

// Size calculation is only instantiated after structural validation.
constexpr std::optional<std::size_t> checked_add(std::size_t a,
                                                 std::size_t b) noexcept {
  if (b > std::numeric_limits<std::size_t>::max() - a) {
    return std::nullopt;
  }
  return a + b;
}

constexpr std::optional<std::size_t> checked_multiply(std::size_t a,
                                                      std::size_t b) noexcept {
  if (a != 0 && b > std::numeric_limits<std::size_t>::max() / a) {
    return std::nullopt;
  }
  return a * b;
}

template <class T>
consteval std::optional<std::size_t> checked_fixed_encoded_size();

template <class T>
inline constexpr auto checked_fixed_encoded_size_v =
    detail::checked_fixed_encoded_size<T>();

template <template <class...> class Tuple, class... T>
consteval std::optional<std::size_t> checked_tuple_size(
    std::type_identity<Tuple<T...>>) {
  std::size_t size = 0;
  if constexpr (sizeof...(T) != 0) {
    const auto add = [&size](std::optional<std::size_t> element) {
      if (!element) {
        return false;
      }
      const auto sum = detail::checked_add(size, *element);
      if (!sum) {
        return false;
      }
      size = *sum;
      return true;
    };
    if (!(add(detail::checked_fixed_encoded_size_v<unqualified_t<T>>) && ...)) {
      return std::nullopt;
    }
  }
  return size;
}

template <class T>
consteval std::optional<std::size_t> checked_fixed_encoded_size() {
  using U = unqualified_t<T>;

  if constexpr (std::same_as<U, std::monostate>) {
    return 0;
  } else if constexpr (bitset_traits<U>::value) {
    return bitset_traits<U>::wire_size;
  } else if constexpr (std::same_as<U, bool>) {
    return 1;
  } else if constexpr (supported_integer<U>) {
    return sizeof(U);
  } else if constexpr (std::same_as<U, float>) {
    return 4;
  } else if constexpr (std::same_as<U, double>) {
    return 8;
  } else if constexpr (std::is_enum_v<U>) {
    return detail::checked_fixed_encoded_size_v<std::underlying_type_t<U>>;
  } else if constexpr (is_fixed_array_v<U>) {
    using traits = array_traits<U>;
    constexpr auto element = detail::checked_fixed_encoded_size_v<
        unqualified_t<typename traits::value_type>>;
    if (!element) {
      return std::nullopt;
    }
    return detail::checked_multiply(traits::size, *element);
  } else if constexpr (is_std_tuple_v<U> || is_std_pair_v<U>) {
    return detail::checked_tuple_size(std::type_identity<U>{});
  } else {
    return detail::checked_fixed_encoded_size_v<bite_fields_t<U>>;
  }
}

// Called only after the writable schema and its size have been validated.
template <class T>
consteval bool supports_decode_result() {
  // std::expected cannot hold a built-in array as its value type.
  if constexpr (std::is_array_v<T>) {
    return false;
  } else if constexpr (!requires {
                         {
                           T {}
                         } noexcept;
                       }) {
    return false;
  } else {
    // Match T value{} and direct construction of expected's value from T&&.
    return std::is_nothrow_constructible_v<T, T&&> &&
           std::is_nothrow_destructible_v<T>;
  }
}

}  // namespace detail

template <class T>
concept encodable =
    detail::supports_value_v<std::remove_reference_t<T>, false> &&
    detail::checked_fixed_encoded_size_v<detail::unqualified_t<T>>.has_value();

template <class T>
concept decodable_into = detail::supports_value_v<T, true> &&
                         detail::checked_fixed_encoded_size_v<T>.has_value();

template <class T>
concept decodable = decodable_into<T> && detail::supports_decode_result<T>();

}  // namespace bite

#endif  // BITE_TYPE_TRAITS_HPP
