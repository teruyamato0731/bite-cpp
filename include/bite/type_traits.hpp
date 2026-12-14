#ifndef BITE_TYPE_TRAITS_HPP
#define BITE_TYPE_TRAITS_HPP

#include <array>
#include <bite/error.hpp>
#include <bite/schema.hpp>
#include <bitset>
#include <climits>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <version>

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
#include <inplace_vector>
#endif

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
struct is_span : std::false_type {};

template <class T, std::size_t N>
struct is_span<std::span<T, N>> : std::true_type {};

// All count-prefixed sequences use the same wire count type.
using sequence_count_t = std::uint16_t;

template <class T>
struct is_dynamic_span : std::false_type {};

template <class T>
struct is_dynamic_span<std::span<T>> : std::true_type {};

template <class T>
inline constexpr bool is_dynamic_span_v =
    is_dynamic_span<unqualified_t<T>>::value;

template <class T>
struct is_inplace_vector : std::false_type {};

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
template <class T, std::size_t N>
struct is_inplace_vector<std::inplace_vector<T, N>> : std::true_type {};
#endif

template <class T>
inline constexpr bool is_inplace_vector_v =
    is_inplace_vector<unqualified_t<T>>::value;

template <class T>
inline constexpr bool is_dynamic_sequence_v =
    is_dynamic_span_v<T> || std::same_as<unqualified_t<T>, std::string_view> ||
    is_inplace_vector_v<T>;

template <class T>
inline constexpr bool is_fixed_sequence_v =
    is_std_array<unqualified_t<T>>::value || std::is_bounded_array_v<T> ||
    (is_span<unqualified_t<T>>::value && !is_dynamic_span_v<T>);

template <class T>
struct sequence_traits;

template <class T, std::size_t N>
struct sequence_traits<std::array<T, N>> {
  using value_type = T;
  static constexpr std::size_t size = N;
};

template <class T, std::size_t N>
struct sequence_traits<T[N]> {
  using value_type = T;
  static constexpr std::size_t size = N;
};

template <class T, std::size_t N>
struct sequence_traits<std::span<T, N>> {
  using value_type = T;
  static constexpr std::size_t size = N;
};

template <>
struct sequence_traits<std::string_view> {
  using value_type = const char;
};

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
template <class T, std::size_t N>
struct sequence_traits<std::inplace_vector<T, N>> {
  using value_type = T;
  static constexpr std::size_t capacity = N;
};
#endif

template <class T>
inline constexpr std::size_t sequence_max_count_v = [] {
  constexpr auto wire_max = std::numeric_limits<sequence_count_t>::max();
  if constexpr (is_inplace_vector_v<T>) {
    constexpr auto capacity = sequence_traits<unqualified_t<T>>::capacity;
    return capacity < wire_max ? capacity : static_cast<std::size_t>(wire_max);
  } else {
    return static_cast<std::size_t>(wire_max);
  }
}();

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
struct optional_traits : std::false_type {};

template <class T>
struct optional_traits<std::optional<T>> : std::true_type {
  using value_type = T;
};

template <class T>
struct variant_traits : std::false_type {};

template <class... T>
struct variant_traits<std::variant<T...>> : std::true_type {
  static constexpr std::size_t size = sizeof...(T);
};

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
inline constexpr bool has_external_schema_v =
    !requires { typename schema<T>::bite_default_schema; };

// Detect either lvalue call, including a malformed registration. Also catch
// an accessible, unambiguous member name even if it is not callable.
template <class T>
concept has_member_fields = requires(T& value) { value.bite_fields(); } ||
                            requires(const T& value) { value.bite_fields(); } ||
                            requires { &T::bite_fields; };

template <class T>
  requires(!has_external_schema_v<unqualified_t<T>>)
constexpr auto get_fields(T& value) noexcept(noexcept(value.bite_fields()))
    -> decltype(value.bite_fields()) {
  return value.bite_fields();
}

template <class T>
  requires has_external_schema_v<unqualified_t<T>>
constexpr auto get_fields(T& value) noexcept(
    noexcept(schema<unqualified_t<T>>::fields(value)))
    -> decltype(schema<unqualified_t<T>>::fields(value)) {
  return schema<unqualified_t<T>>::fields(value);
}

template <class T>
using fields_t = decltype(detail::get_fields(std::declval<T&>()));

// Writing checks an existing object, not construction of a decode result.
// owned_write also rejects spans during result construction and lifetime
// transitions, which cannot establish valid borrowed storage.
// Ancestors tracks the current schema path, rather than all visited types.
enum class access { read, write, owned_write };

constexpr auto owned_access(access mode) noexcept -> access {
  return mode == access::read ? access::read : access::owned_write;
}

template <class T, access Access, class... Ancestors>
consteval auto supports_value() -> bool;

// Reuse the result for repeated fields on the same schema path.
template <class T, access Access, class... Ancestors>
inline constexpr bool supports_value_v =
    detail::supports_value<T, Access, Ancestors...>();

template <class T, access Access, class... Ancestors>
consteval auto supports_owned_element() -> bool {
  if constexpr (detail::supports_value_v<T, Access, Ancestors...>) {
    return !std::is_abstract_v<T>;
  } else {
    return false;
  }
}

template <access Access, class... Ancestors, template <class...> class Tuple,
          class... T>
consteval auto supports_tuple(std::type_identity<Tuple<T...>>) -> bool {
  return (detail::supports_owned_element<T, Access, Ancestors...>() && ...);
}

template <access Access, class... Ancestors, class... T>
consteval auto supports_variant(std::type_identity<std::variant<T...>>)
    -> bool {
  if constexpr (sizeof...(T) == 0 || sizeof...(T) > 256) {
    return false;
  } else if constexpr (!(detail::supports_owned_element<
                             T, detail::owned_access(Access), Ancestors...>() &&
                         ...)) {
    return false;
  } else if constexpr (Access != access::read) {
    return ((std::is_nothrow_default_constructible_v<T> &&
             std::is_nothrow_destructible_v<T>) &&
            ...);
  } else {
    return true;
  }
}

template <class M, class C>
consteval auto matching_field_references() -> bool {
  using Mutable = std::remove_reference_t<M>;
  using Const = std::remove_reference_t<C>;
  return std::is_lvalue_reference_v<M> && std::is_lvalue_reference_v<C> &&
         !std::is_const_v<Mutable> && !std::is_volatile_v<Mutable> &&
         std::is_const_v<Const> && !std::is_volatile_v<Const> &&
         std::same_as<unqualified_t<M>, unqualified_t<C>>;
}

template <access Access, class... Ancestors, class... M, class... C>
consteval auto supports_fields(std::type_identity<std::tuple<M...>>,
                               std::type_identity<std::tuple<C...>>) -> bool {
  if constexpr (sizeof...(M) != sizeof...(C)) {
    return false;
  } else if constexpr (!(detail::matching_field_references<M, C>() && ...)) {
    return false;
  } else {
    return (detail::supports_value_v<std::remove_reference_t<M>, Access,
                                     Ancestors...> &&
            ...);
  }
}

// Signature-only probe: explicit void-returning generic codec bodies are
// checked when instantiated with the real archive, not by this probe.
struct archive_probe {
  template <class... T>
  auto bite(T&&...) noexcept -> archive_probe&;
  template <class T, supported_integer Count>
  auto bite_elements(T&&, Count) noexcept -> archive_probe&;
  explicit operator bool() const noexcept;
  void fail() noexcept;
  [[nodiscard]] auto result() const noexcept -> std::expected<void, error>;
};

template <class T>
concept has_custom_schema =
    has_external_schema_v<T> &&
    (requires { typename schema<T>::size; } ||
     requires(const T& value, archive_probe& a) { schema<T>::encode(value, a); } ||
     requires(T& value, archive_probe& a) { schema<T>::decode(value, a); } ||
     requires { &schema<T>::encode; } || requires { &schema<T>::decode; });

template <class T>
concept has_external_fields =
    requires(T& value) { schema<T>::fields(value); } ||
    requires(const T& value) { schema<T>::fields(value); } ||
    requires { &schema<T>::fields; };

template <class S>
struct size_declaration : std::false_type {};
template <class T>
struct size_declaration<size_of<T>> : std::true_type {
  using referenced_type = T;
};
template <std::size_t N>
struct size_declaration<fixed_size<N>> : std::true_type {};
template <std::size_t N>
struct size_declaration<bounded_size<N>> : std::true_type {};
template <>
struct size_declaration<unbounded_size> : std::true_type {};

// Distinguish the execution path from the independent size dependency graph.
struct archive_path {};

template <class T, class... Ancestors>
consteval auto supports_custom_size() -> bool {
  if constexpr (!requires { typename schema<T>::size; }) {
    return false;
  } else {
    using S = typename schema<T>::size;
    if constexpr (!size_declaration<S>::value) {
      return false;
    } else if constexpr (requires {
                           typename size_declaration<S>::referenced_type;
                         }) {
      using R = typename size_declaration<S>::referenced_type;
      if constexpr ((std::same_as<archive_path, Ancestors> || ...)) {
        return detail::supports_value_v<std::remove_reference_t<R>,
                                        access::read, T>;
      } else {
        return detail::supports_value_v<std::remove_reference_t<R>,
                                        access::read, Ancestors..., T>;
      }
    } else {
      return true;
    }
  }
}

template <class T, access Access, class... Ancestors>
consteval auto supports_custom() -> bool {
  if constexpr (has_external_fields<T> ||
                !detail::supports_custom_size<T, Ancestors...>()) {
    return false;
  } else if constexpr (!requires(const T& value, archive_probe& a) {
                         {
                           schema<T>::encode(value, a)
                         } noexcept -> std::same_as<void>;
                       }) {
    return false;
  } else if constexpr (Access == access::read) {
    return true;
  } else {
    return requires(T& value, archive_probe& a) {
      { schema<T>::decode(value, a) } noexcept -> std::same_as<void>;
    };
  }
}

template <class T, access Access, class... Ancestors>
consteval auto supports_user_type() -> bool {
  if constexpr (!requires { sizeof(T); }) {
    return false;
  } else if constexpr (has_external_schema_v<T> && has_member_fields<T>) {
    return false;
  } else if constexpr (has_custom_schema<T>) {
    return detail::supports_custom<T, Access, Ancestors...>();
  } else if constexpr (!requires {
                         typename fields_t<T>;
                         typename fields_t<const T>;
                       }) {
    return false;
  } else {
    using M = fields_t<T>;
    using C = fields_t<const T>;
    // Only unqualified std::tuple values are valid field views.
    if constexpr (!is_std_tuple<M>::value || !is_std_tuple<C>::value) {
      return false;
    } else if constexpr (!detail::supports_fields<Access, Ancestors..., T>(
                             std::type_identity<M>{},
                             std::type_identity<C>{})) {
      return false;
    } else {
      return noexcept(detail::get_fields(std::declval<T&>())) &&
             noexcept(detail::get_fields(std::declval<const T&>()));
    }
  }
}

template <class T, access Access, class... Ancestors>
consteval auto supports_value() -> bool {
  using U = unqualified_t<T>;
  if constexpr (std::is_reference_v<T> || std::is_volatile_v<T> ||
                (Access != access::read && std::is_const_v<T>)) {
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
           detail::supports_value_v<Base, Access>;
  } else if constexpr (variant_traits<U>::value) {
    return detail::supports_variant<Access, Ancestors..., U>(
        std::type_identity<U>{});
  } else if constexpr (optional_traits<U>::value) {
    using Element = typename optional_traits<U>::value_type;
    if constexpr (!detail::supports_owned_element<Element,
                                                  detail::owned_access(Access),
                                                  Ancestors..., U>()) {
      return false;
    } else if constexpr (Access != access::read) {
      // A disengaged destination may need emplace(), and an engaged one
      // may need reset(). Neither operation needs a copy or move.
      return std::is_nothrow_default_constructible_v<Element> &&
             std::is_nothrow_destructible_v<Element>;
    } else {
      return true;
    }
  } else if constexpr (is_inplace_vector_v<U>) {
    using Element = typename sequence_traits<U>::value_type;
    if constexpr (!detail::supports_owned_element<Element,
                                                  detail::owned_access(Access),
                                                  Ancestors..., U>()) {
      return false;
    } else if constexpr (Access != access::read) {
      // Growing constructs new elements in place; shrinking destroys them.
      // No move or copy is needed by decode_into.
      return std::is_nothrow_default_constructible_v<Element> &&
             std::is_nothrow_destructible_v<Element>;
    } else {
      return true;
    }
  } else if constexpr (is_fixed_sequence_v<U> || is_dynamic_sequence_v<U>) {
    if constexpr (Access == access::owned_write && is_span<U>::value) {
      return false;
    } else {
      return detail::supports_owned_element<
          typename sequence_traits<U>::value_type, Access, Ancestors..., U>();
    }
  } else if constexpr (is_std_tuple_v<U> || is_std_pair_v<U>) {
    return detail::supports_tuple<Access, Ancestors..., U>(
        std::type_identity<U>{});
  } else if constexpr (std::is_class_v<U> || std::is_union_v<U>) {
    return detail::supports_user_type<U, Access, Ancestors...>();
  } else {
    return false;
  }
}

// Size calculation is only instantiated after structural validation.
constexpr auto checked_add(std::size_t a, std::size_t b) noexcept
    -> std::optional<std::size_t> {
  if (b > std::numeric_limits<std::size_t>::max() - a) {
    return std::nullopt;
  }
  return a + b;
}

constexpr auto checked_multiply(std::size_t a, std::size_t b) noexcept
    -> std::optional<std::size_t> {
  if (a != 0 && b > std::numeric_limits<std::size_t>::max() / a) {
    return std::nullopt;
  }
  return a * b;
}

// Fixed and bounded schemas have a representable schema-derived maximum.
// Unbounded schemas are valid but have no such maximum. Fixed-size
// overflow and invalid children remain invalid.
enum class size_kind { invalid, fixed, bounded, unbounded };

struct size_info {
  size_kind kind = size_kind::invalid;
  // Meaningful only for fixed and bounded sizes.
  std::size_t max_size = 0;
  // Fixed wire size does not imply a valid runtime state (e.g. variant or
  // count).
  bool needs_validation = false;
};

constexpr auto add_sizes(size_info a, size_info b) noexcept -> size_info {
  if (a.kind == size_kind::invalid || b.kind == size_kind::invalid) {
    return {};
  }
  if (a.kind == size_kind::unbounded || b.kind == size_kind::unbounded) {
    return {size_kind::unbounded, 0, a.needs_validation || b.needs_validation};
  }
  const auto kind = a.kind == size_kind::fixed && b.kind == size_kind::fixed
                        ? size_kind::fixed
                        : size_kind::bounded;
  const bool needs_validation = a.needs_validation || b.needs_validation;
  const auto sum = detail::checked_add(a.max_size, b.max_size);
  if (!sum) {
    return kind == size_kind::fixed
               ? size_info{}
               : size_info{size_kind::unbounded, 0, needs_validation};
  }
  return {kind, *sum, needs_validation};
}

constexpr auto multiply_size(size_info element, std::size_t count) noexcept
    -> size_info {
  if (element.kind == size_kind::invalid) {
    return {};
  }
  if (count == 0) {
    return {size_kind::fixed, 0};
  }
  if (element.kind == size_kind::unbounded) {
    return {size_kind::unbounded, 0, element.needs_validation};
  }
  const auto product = detail::checked_multiply(element.max_size, count);
  if (!product) {
    return element.kind == size_kind::fixed
               ? size_info{}
               : size_info{size_kind::unbounded, 0, element.needs_validation};
  }
  return {element.kind, *product, element.needs_validation};
}

template <class T>
consteval auto calculate_size_info() -> size_info;

template <class T>
inline constexpr auto size_info_v = detail::calculate_size_info<T>();

// Determine the entire composite's variability before adding maxima.
// An overflowing fixed subtotal is not an invalid child schema.
constexpr auto sum_sizes(std::span<const size_info> elements) noexcept
    -> size_info {
  bool unbounded = false;
  bool variable = false;
  bool needs_validation = false;
  for (const auto element : elements) {
    if (element.kind == size_kind::invalid) {
      return {};
    }
    unbounded |= element.kind == size_kind::unbounded;
    variable |= element.kind != size_kind::fixed;
    needs_validation |= element.needs_validation;
  }
  if (unbounded) {
    return {size_kind::unbounded, 0, needs_validation};
  }

  size_info result{variable ? size_kind::bounded : size_kind::fixed, 0,
                   needs_validation};
  for (const auto element : elements) {
    result = detail::add_sizes(result, element);
    if (result.kind == size_kind::invalid ||
        result.kind == size_kind::unbounded) {
      break;
    }
  }
  return result;
}

template <template <class...> class Tuple, class... T>
consteval auto tuple_size_info(std::type_identity<Tuple<T...>>) -> size_info {
  constexpr std::array<size_info, sizeof...(T)> elements{
      detail::size_info_v<unqualified_t<T>>...};
  return detail::sum_sizes(elements);
}

template <class... T>
consteval auto variant_size_info(std::type_identity<std::variant<T...>>)
    -> size_info {
  constexpr std::array alternatives{detail::size_info_v<unqualified_t<T>>...};
  auto result = alternatives.front();
  for (const auto alternative : alternatives) {
    if (result.kind == size_kind::invalid ||
        alternative.kind == size_kind::invalid) {
      return {};
    }
    if (result.kind == size_kind::unbounded ||
        alternative.kind == size_kind::unbounded) {
      result = {size_kind::unbounded, 0};
    } else {
      if (result.kind != size_kind::fixed ||
          alternative.kind != size_kind::fixed ||
          result.max_size != alternative.max_size) {
        result.kind = size_kind::bounded;
      }
      if (alternative.max_size > result.max_size) {
        result.max_size = alternative.max_size;
      }
    }
  }
  result.needs_validation = true;
  return detail::add_sizes({size_kind::fixed, 1}, result);
}

template <class T>
consteval auto custom_size_info(size_of<T>) -> size_info {
  auto info = detail::size_info_v<unqualified_t<T>>;
  info.needs_validation = true;
  return info;
}

template <std::size_t N>
consteval auto custom_size_info(fixed_size<N>) -> size_info {
  return {size_kind::fixed, N, true};
}

template <std::size_t N>
consteval auto custom_size_info(bounded_size<N>) -> size_info {
  return {N == 0 ? size_kind::fixed : size_kind::bounded, N, true};
}

consteval auto custom_size_info(unbounded_size) -> size_info {
  return {size_kind::unbounded, 0, true};
}

template <class T>
consteval auto calculate_size_info() -> size_info {
  using U = unqualified_t<T>;

  if constexpr (std::same_as<U, std::monostate>) {
    return {size_kind::fixed, 0};
  } else if constexpr (bitset_traits<U>::value) {
    return {size_kind::fixed, bitset_traits<U>::wire_size};
  } else if constexpr (std::same_as<U, bool>) {
    return {size_kind::fixed, 1};
  } else if constexpr (supported_integer<U>) {
    return {size_kind::fixed, sizeof(U)};
  } else if constexpr (std::same_as<U, float>) {
    return {size_kind::fixed, 4};
  } else if constexpr (std::same_as<U, double>) {
    return {size_kind::fixed, 8};
  } else if constexpr (std::is_enum_v<U>) {
    return detail::size_info_v<std::underlying_type_t<U>>;
  } else if constexpr (variant_traits<U>::value) {
    return detail::variant_size_info(std::type_identity<U>{});
  } else if constexpr (optional_traits<U>::value) {
    using Element = typename optional_traits<U>::value_type;
    constexpr auto payload = detail::size_info_v<unqualified_t<Element>>;
    // A nonempty fixed payload makes an optional variable-size before
    // adding the presence byte, including when that addition overflows.
    constexpr auto flag_kind =
        payload.kind == size_kind::fixed && payload.max_size == 0
            ? size_kind::fixed
            : size_kind::bounded;
    return detail::add_sizes({flag_kind, 1}, payload);
  } else if constexpr (is_dynamic_sequence_v<U>) {
    using Element = typename sequence_traits<U>::value_type;
    constexpr auto element = detail::size_info_v<unqualified_t<Element>>;
    if constexpr (element.kind == size_kind::invalid) {
      return {};
    } else if constexpr (sequence_max_count_v<U> == 0 ||
                         (element.kind == size_kind::fixed &&
                          element.max_size == 0)) {
      return {size_kind::fixed, sizeof(sequence_count_t), true};
    } else if constexpr (!is_inplace_vector_v<U>) {
      // Borrowed sequences have no static capacity in their schema.
      return {size_kind::unbounded, 0, true};
    } else {
      // Use the lesser of static capacity and the wire count limit.
      // Mark the payload variable before multiplying to preserve overflow
      // classification.
      auto payload = element;
      if (payload.kind == size_kind::fixed) {
        payload.kind = size_kind::bounded;
      }
      return detail::add_sizes(
          {size_kind::fixed, sizeof(sequence_count_t), true},
          detail::multiply_size(payload, sequence_max_count_v<U>));
    }
  } else if constexpr (is_fixed_sequence_v<U>) {
    using traits = sequence_traits<U>;
    return detail::multiply_size(
        detail::size_info_v<unqualified_t<typename traits::value_type>>,
        traits::size);
  } else if constexpr (is_std_tuple_v<U> || is_std_pair_v<U>) {
    return detail::tuple_size_info(std::type_identity<U>{});
  } else if constexpr (has_custom_schema<U>) {
    return detail::custom_size_info(typename schema<U>::size{});
  } else {
    return detail::size_info_v<fields_t<U>>;
  }
}

// Preserve top-level const/reference acceptance and reject volatile before
// normalizing the type. Never instantiate size calculation for invalid schemas.
template <class T>
inline constexpr size_info validated_size_info_v = [] {
  if constexpr (detail::supports_value_v<std::remove_reference_t<T>,
                                         access::read>) {
    return detail::size_info_v<unqualified_t<T>>;
  } else {
    return size_info{};
  }
}();

// The outer sequence is storage, not a count-prefixed wire operand.
// Validate its structure and access mode, but classify only the element.
template <class T, access Access, class... Ancestors>
consteval auto supports_archive_elements() -> bool {
  using U = unqualified_t<T>;
  if constexpr (!(is_fixed_sequence_v<U> || is_dynamic_sequence_v<U>) ||
                (Access != access::read &&
                 (is_span<U>::value || std::same_as<U, std::string_view>))) {
    return false;
  } else if constexpr (!detail::supports_value_v<T, Access, archive_path,
                                                 Ancestors...>) {
    return false;
  } else {
    using Element = typename sequence_traits<U>::value_type;
    return detail::validated_size_info_v<Element>.kind != size_kind::invalid;
  }
}

// Called only after the writable schema and its size have been validated.
template <class T>
consteval auto supports_decode_result() -> bool {
  // std::expected cannot hold a built-in array as its value type.
  if constexpr (std::is_array_v<T> ||
                !detail::supports_value_v<T, access::owned_write>) {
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
    detail::validated_size_info_v<T>.kind != detail::size_kind::invalid;

template <class T>
inline constexpr bool is_fixed_size_v =
    detail::validated_size_info_v<T>.kind == detail::size_kind::fixed;

template <class T>
inline constexpr bool is_bounded_size_v =
    is_fixed_size_v<T> ||
    detail::validated_size_info_v<T>.kind == detail::size_kind::bounded;

template <class T>
concept decodable_into =
    detail::supports_value_v<T, detail::access::write> &&
    detail::validated_size_info_v<T>.kind != detail::size_kind::invalid;

template <class T>
concept decodable = decodable_into<T> && detail::supports_decode_result<T>();

}  // namespace bite

#endif  // BITE_TYPE_TRAITS_HPP
