#ifndef BITE_CODEC_HPP
#define BITE_CODEC_HPP

#include <algorithm>
#include <array>
#include <bit>
#include <bite/error.hpp>
#include <bite/reader.hpp>
#include <bite/type_traits.hpp>
#include <bite/writer.hpp>
#include <bitset>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace bite {
namespace detail {

template <class... Ancestors, class T>
[[nodiscard]] constexpr auto encode_value(const T& value, auto& output) noexcept
    -> std::expected<void, error>;

template <class... Ancestors, class T>
[[nodiscard]] constexpr auto decode_value(T& value, auto& input) noexcept
    -> std::expected<void, error>;

template <bool Checked, class... Ancestors, class T>
constexpr auto measure_value(const T& value, std::size_t& offset) noexcept
    -> std::expected<void, error>;

template <bool Checked, class... Ancestors, class T>
constexpr auto measure_elements(const T& value, std::size_t& offset) noexcept
    -> std::expected<void, error>;

template <class... Ancestors, class T>
[[nodiscard]] constexpr auto encode_elements(const T& value,
                                             auto& output) noexcept
    -> std::expected<void, error>;

template <class... Ancestors, class T>
[[nodiscard]] constexpr auto decode_elements(T& value, auto& input) noexcept
    -> std::expected<void, error>;

// Validate the original integer before narrowing, including character types
// (which std::in_range does not necessarily accept).
template <supported_integer Count>
constexpr auto validate_element_count(Count count, std::size_t capacity,
                                      std::size_t offset) noexcept
    -> std::expected<std::size_t, error> {
  if constexpr (std::is_signed_v<Count>) {
    if (count < 0) {
      return std::unexpected(error{error_code::invalid_value, offset});
    }
  }
  if constexpr (std::numeric_limits<Count>::digits >
                std::numeric_limits<std::size_t>::digits) {
    if (count > static_cast<Count>(std::numeric_limits<std::size_t>::max())) {
      return std::unexpected(error{error_code::invalid_value, offset});
    }
  }
  const auto size = static_cast<std::size_t>(count);
  if (size > capacity) {
    return std::unexpected(
        error{error_code::sequence_capacity_exceeded, offset});
  }
  return size;
}

// The caller has validated capacity and the schema's lifetime constraints.
template <class T>
constexpr void resize_sequence(T& value, std::size_t count) noexcept {
  if constexpr (sequence_traits<T>::capacity != 0) {
    while (value.size() > count) {
      value.pop_back();
    }
    while (value.size() < count) {
      static_cast<void>(value.try_emplace_back());
    }
  }
}

// A custom-only view of the original cursor. Nested views refer directly to
// the same root cursor, not to the previous view, and inherit its effective
// end and boundary error. Ordinary codecs continue to use reader/writer.
template <class Cursor>
class bounded_cursor {
 public:
  constexpr bounded_cursor(Cursor& root, size_info info) noexcept
      : root_(root),
        end_(root.offset() + root.remaining()),
        boundary_error_(std::same_as<Cursor, writer>
                            ? error_code::buffer_too_small
                            : error_code::unexpected_end) {
    restrict(info);
  }

  constexpr bounded_cursor(const bounded_cursor& parent,
                           size_info info) noexcept
      : root_(parent.root_),
        end_(parent.end_),
        boundary_error_(parent.boundary_error_) {
    restrict(info);
  }

  [[nodiscard]] constexpr auto offset() const noexcept -> std::size_t {
    return root_.offset();
  }
  [[nodiscard]] constexpr auto remaining() const noexcept -> std::size_t {
    return end_ - offset();
  }

  [[nodiscard]] constexpr auto write(std::span<const std::byte> bytes) noexcept
      -> std::expected<void, error>
    requires std::same_as<Cursor, writer>
  {
    if (bytes.size() > remaining()) {
      return std::unexpected(error{boundary_error_, end_});
    }
    return root_.write(bytes);
  }

  auto write_sequence(std::span<const std::byte> bytes) noexcept
      -> std::expected<void, error>
    requires std::same_as<Cursor, writer>
  {
    if (bytes.size() > remaining()) {
      return std::unexpected(error{boundary_error_, end_});
    }
    return sequence_writer::write(root_, bytes);
  }

  [[nodiscard]] constexpr auto read(std::size_t count) noexcept
      -> std::expected<std::span<const std::byte>, error>
    requires std::same_as<Cursor, reader>
  {
    if (count > remaining()) {
      return std::unexpected(error{boundary_error_, end_});
    }
    return root_.read(count);
  }

 private:
  constexpr void restrict(size_info info) noexcept {
    if (info.kind != size_kind::unbounded && info.max_size <= remaining()) {
      end_ = offset() + info.max_size;
      boundary_error_ = error_code::custom_size_mismatch;
    }
  }

  Cursor& root_;
  std::size_t end_;
  error_code boundary_error_;
};

// A byte copy is valid only when the existing scalar codec's wire
// representation is the object's representation. Do not include bool,
// general enums, floating-point values (NaN behavior), or composite types.
template <class T>
constexpr auto bulk_wire_compatible(
    std::endian order = std::endian::native) noexcept -> bool {
  if constexpr (std::is_const_v<T> || std::is_volatile_v<T>) {
    return false;
  } else if constexpr (std::same_as<T, std::byte>) {
    return true;
  } else if constexpr (supported_integer<T>) {
    return std::numeric_limits<T>::digits + std::is_signed_v<T> ==
               sizeof(T) * CHAR_BIT &&
           (sizeof(T) == 1 || order == std::endian::little);
  } else {
    return false;
  }
}

template <class T>
auto decode_primitive_sequence(T& value, auto& input) noexcept
    -> std::expected<void, error> {
  using Element = typename sequence_traits<T>::value_type;
  const auto count = std::size(value);
  const auto complete = std::min(count, input.remaining() / sizeof(Element));
  if (complete != 0) {
    // Only existing complete objects are modified. Division before
    // multiplication also rules out byte-count overflow.
    const auto bytes = input.read(complete * sizeof(Element));
    if (!bytes) {
      return std::unexpected(bytes.error());
    }
    std::memcpy(std::data(value), bytes->data(), bytes->size());
  }
  if (complete != count) {
    // Fewer than sizeof(Element) bytes remain. Let the same cursor report
    // the failed next element, preserving its effective boundary and
    // absolute offset without consuming the partial element.
    const auto next = input.read(sizeof(Element));
    return std::unexpected(next.error());
  }
  return {};
}

using bounded_writer = bounded_cursor<writer>;
using bounded_reader = bounded_cursor<reader>;

constexpr auto check_custom_size(size_info info, std::size_t start,
                                 std::size_t end, bool final) noexcept
    -> std::expected<void, error> {
  const auto consumed = end - start;
  if (info.kind != size_kind::unbounded && consumed > info.max_size) {
    return std::unexpected(
        error{error_code::custom_size_mismatch, start + info.max_size});
  }
  if (final && info.kind == size_kind::fixed && consumed != info.max_size) {
    return std::unexpected(error{error_code::custom_size_mismatch, end});
  }
  return {};
}

// One concrete type per custom ancestry, shared by counting and encoding.
// The private mode is not part of the user interface.
template <class... Ancestors>
class encode_archive {
 public:
  constexpr encode_archive(std::size_t& count, size_info info) noexcept
      : count_(&count), info_(info), start_(count) {}
  constexpr encode_archive(bounded_writer& output, size_info info) noexcept
      : output_(&output), info_(info), start_(output.offset()) {}
  encode_archive(const encode_archive&) = delete;
  auto operator=(const encode_archive&) -> encode_archive& = delete;
  encode_archive(encode_archive&&) = delete;
  auto operator=(encode_archive&&) -> encode_archive& = delete;

  template <class... T>
    requires((detail::supports_value_v<std::remove_reference_t<T>, access::read,
                                       archive_path, Ancestors...> &&
              detail::validated_size_info_v<T>.kind != size_kind::invalid) &&
             ...)
  constexpr auto bite(T&&... values) noexcept -> encode_archive& {
    (one(values), ...);
    return *this;
  }

  template <class T, supported_integer Count>
    requires(detail::supports_archive_elements<std::remove_reference_t<T>,
                                               access::read, Ancestors...>())
  constexpr auto bite_elements(T&& sequence, Count count) noexcept
      -> encode_archive& {
    if (!result_) {
      return *this;
    }
    const auto size =
        detail::validate_element_count(count, std::size(sequence), position());
    if (!size) {
      result_ = std::unexpected(size.error());
      return *this;
    }
    if (*size != 0) {
      const std::span elements{std::data(sequence), *size};
      if (output_) {
        result_ = detail::encode_elements<Ancestors...>(elements, *output_);
      } else {
        result_ =
            detail::measure_elements<true, Ancestors...>(elements, *count_);
      }
    }
    if (result_) {
      result_ = detail::check_custom_size(info_, start_, position(), false);
    }
    return *this;
  }

  constexpr explicit operator bool() const noexcept { return bool(result_); }
  [[nodiscard]] constexpr auto result() const noexcept
      -> std::expected<void, error> {
    return result_;
  }
  constexpr void fail() noexcept {
    if (result_) {
      result_ = std::unexpected(error{error_code::invalid_value, position()});
    }
  }

 private:
  constexpr auto position() const noexcept -> std::size_t {
    return output_ ? output_->offset() : *count_;
  }
  template <class T>
  constexpr void one(const T& value) noexcept {
    if (!result_) {
      return;
    }
    if (output_) {
      result_ = detail::encode_value<Ancestors...>(value, *output_);
    } else {
      result_ = detail::measure_value<true, Ancestors...>(value, *count_);
    }
    if (result_) {
      result_ = detail::check_custom_size(info_, start_, position(), false);
    }
  }

  std::size_t* count_{};
  bounded_writer* output_{};
  size_info info_;
  std::size_t start_;
  std::expected<void, error> result_{};
};

template <class... Ancestors>
class decode_archive {
 public:
  constexpr explicit decode_archive(bounded_reader& input) noexcept
      : input_(input) {}
  decode_archive(const decode_archive&) = delete;
  auto operator=(const decode_archive&) -> decode_archive& = delete;
  decode_archive(decode_archive&&) = delete;
  auto operator=(decode_archive&&) -> decode_archive& = delete;

  template <class... T>
    requires((std::is_lvalue_reference_v<T &&> &&
              detail::supports_value_v<std::remove_reference_t<T>,
                                       access::owned_write, archive_path,
                                       Ancestors...> &&
              detail::validated_size_info_v<T>.kind != size_kind::invalid) &&
             ...)
  constexpr auto bite(T&&... values) noexcept -> decode_archive& {
    (one(values), ...);
    return *this;
  }

  template <class T, supported_integer Count>
    requires(std::is_lvalue_reference_v<T &&> &&
             detail::supports_archive_elements<std::remove_reference_t<T>,
                                               access::owned_write,
                                               Ancestors...>())
  constexpr auto bite_elements(T&& sequence, Count count) noexcept
      -> decode_archive& {
    if (!result_) {
      return *this;
    }
    using U = unqualified_t<T>;
    const auto capacity = [&] {
      if constexpr (is_inplace_vector_v<U>) {
        return sequence_traits<U>::capacity;
      } else {
        return std::size(sequence);
      }
    }();
    const auto size =
        detail::validate_element_count(count, capacity, input_.offset());
    if (!size) {
      result_ = std::unexpected(size.error());
      return *this;
    }
    if constexpr (is_inplace_vector_v<U>) {
      detail::resize_sequence(sequence, *size);
    }
    if (*size != 0) {
      std::span elements{std::data(sequence), *size};
      result_ = detail::decode_elements<Ancestors...>(elements, input_);
    }
    return *this;
  }

  constexpr explicit operator bool() const noexcept { return bool(result_); }
  [[nodiscard]] constexpr auto result() const noexcept
      -> std::expected<void, error> {
    return result_;
  }
  constexpr void fail() noexcept {
    if (result_) {
      result_ =
          std::unexpected(error{error_code::invalid_value, input_.offset()});
    }
  }

 private:
  template <class T>
  constexpr void one(T& value) noexcept {
    if (result_) {
      result_ = detail::decode_value<Ancestors...>(value, input_);
    }
  }
  bounded_reader& input_;
  std::expected<void, error> result_{};
};

template <class... Ancestors, class T>
constexpr auto measure_custom(const T& value, std::size_t& offset) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  constexpr auto info = detail::size_info_v<U>;
  auto local = offset;
  encode_archive<Ancestors..., U> a{local, info};
  static_assert(noexcept(schema<U>::encode(value, a)) &&
                std::same_as<decltype(schema<U>::encode(value, a)), void>);
  schema<U>::encode(value, a);
  if (const auto result = a.result(); !result) {
    return result;
  }
  const auto result = detail::check_custom_size(info, offset, local, true);
  if (result) {
    offset = local;
  }
  return result;
}

template <class... Ancestors, class T>
constexpr auto encode_custom(const T& value, auto& output) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  constexpr auto info = detail::size_info_v<U>;
  const auto start = output.offset();
  bounded_writer local{output, info};
  encode_archive<Ancestors..., U> a{local, info};
  schema<U>::encode(value, a);
  if (const auto result = a.result(); !result) {
    return result;
  }
  return detail::check_custom_size(info, start, local.offset(), true);
}

template <class... Ancestors, class T>
constexpr auto decode_custom(T& value, auto& input) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  constexpr auto info = detail::size_info_v<U>;
  const auto start = input.offset();
  bounded_reader local{input, info};
  decode_archive<Ancestors..., U> a{local};
  static_assert(noexcept(schema<U>::decode(value, a)) &&
                std::same_as<decltype(schema<U>::decode(value, a)), void>);
  schema<U>::decode(value, a);
  if (const auto result = a.result(); !result) {
    return result;
  }
  return detail::check_custom_size(info, start, local.offset(), true);
}

// Advance a planned wire offset without wrapping. On failure the offset
// identifies the start of the contribution and is left unchanged.
constexpr auto checked_advance_size(std::size_t& offset,
                                    std::size_t count) noexcept
    -> std::expected<void, error> {
  const auto next = detail::checked_add(offset, count);
  if (!next) {
    return std::unexpected(error{error_code::size_overflow, offset});
  }
  offset = *next;
  return {};
}

// Validate counts without constructing a view over synthetic storage.
constexpr auto validate_sequence_count(std::size_t count,
                                       std::size_t offset) noexcept
    -> std::expected<void, error> {
  if (!std::in_range<sequence_count_t>(count)) {
    return std::unexpected(error{error_code::sequence_count_overflow, offset});
  }
  return {};
}

// A fixed-width, validation-free payload is a single size contribution.
// Both multiplication and accumulated addition report its start offset.
constexpr auto measure_sequence_payload(std::size_t count, std::size_t width,
                                        std::size_t& offset) noexcept
    -> std::expected<void, error> {
  const auto bytes = detail::checked_multiply(count, width);
  if (!bytes) {
    return std::unexpected(error{error_code::size_overflow, offset});
  }
  return detail::checked_advance_size(offset, *bytes);
}

// Measure a sequence's element range without a wire count prefix. The
// caller owns count validation; retain the original sequence type so fixed
// extents and the zero-capacity case remain visible at compile time.
template <bool Checked, class... Ancestors, class T>
constexpr auto measure_elements(const T& value, std::size_t& offset) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  if constexpr (is_dynamic_sequence_v<U>) {
    const auto count = value.size();
    using Element = typename sequence_traits<U>::value_type;
    constexpr auto element = detail::size_info_v<unqualified_t<Element>>;
    if constexpr (element.kind == size_kind::fixed &&
                  !element.needs_validation) {
      if constexpr (element.max_size == 0) {
        return {};
      } else if constexpr (Checked) {
        return detail::measure_sequence_payload(count, element.max_size,
                                                offset);
      } else {
        offset += count * element.max_size;
        return {};
      }
    } else if constexpr (Checked && sequence_max_count_v<U> != 0 &&
                         (element.kind == size_kind::fixed ||
                          element.kind == size_kind::bounded)) {
      // A fitting payload maximum proves every intermediate sum safe.
      // Still validate element states in wire order. If the proof fails,
      // measure the actual payload with checked arithmetic below.
      const auto maximum = detail::checked_multiply(count, element.max_size);
      if (maximum &&
          *maximum <= std::numeric_limits<std::size_t>::max() - offset) {
        for (const auto& item : value) {
          const auto result =
              detail::measure_value<false, Ancestors...>(item, offset);
          if (!result) {
            return result;
          }
        }
        return {};
      }
    }
  }
  // A zero-capacity dynamic sequence has no elements to measure, even
  // when its element schema is unbounded. The caller validates the count.
  if constexpr (!is_dynamic_sequence_v<U> || sequence_max_count_v<U> != 0) {
    for (const auto& element : value) {
      const auto result =
          detail::measure_value<Checked, Ancestors...>(element, offset);
      if (!result) {
        return result;
      }
    }
  }
  return {};
}

// Only called for structurally validated schemas. A bounded root's checked
// static maximum bounds every intermediate offset, so its unchecked path
// needs no arithmetic checks. An unbounded root uses checked mode unless
// a sequence's payload maximum is proven to fit the remaining offset range.
// Traverse in wire order to report the first failure at its planned offset.
template <bool Checked, class... Ancestors, class T>
constexpr auto measure_value(const T& value, std::size_t& offset) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  constexpr auto info = detail::size_info_v<U>;
  static_assert(info.kind != size_kind::invalid);
  static_assert(Checked || info.kind != size_kind::unbounded);

  if constexpr (info.kind == size_kind::fixed && !info.needs_validation) {
    if constexpr (Checked) {
      return detail::checked_advance_size(offset, info.max_size);
    } else {
      offset += info.max_size;
      return {};
    }
  } else if constexpr (variant_traits<U>::value) {
    if (value.valueless_by_exception()) {
      return std::unexpected(error{error_code::valueless_variant, offset});
    }
    if constexpr (Checked) {
      const auto result = detail::checked_advance_size(offset, 1);
      if (!result) {
        return result;
      }
    } else {
      ++offset;
    }
    return std::visit(
        [&](const auto& element) {
          return detail::measure_value<Checked, Ancestors...>(element, offset);
        },
        value);
  } else if constexpr (optional_traits<U>::value) {
    if constexpr (Checked) {
      const auto result = detail::checked_advance_size(offset, 1);
      if (!result) {
        return result;
      }
    } else {
      ++offset;
    }
    if (value) {
      return detail::measure_value<Checked, Ancestors...>(*value, offset);
    }
    return {};
  } else if constexpr (is_dynamic_sequence_v<U> || is_fixed_sequence_v<U>) {
    if constexpr (is_dynamic_sequence_v<U>) {
      const auto count = value.size();
      const auto valid = detail::validate_sequence_count(count, offset);
      if (!valid) {
        return valid;
      }
      if constexpr (Checked) {
        const auto prefix =
            detail::checked_advance_size(offset, sizeof(sequence_count_t));
        if (!prefix) {
          return prefix;
        }
      } else {
        offset += sizeof(sequence_count_t);
      }
    }
    return detail::measure_elements<Checked, Ancestors...>(value, offset);
  } else if constexpr (is_std_tuple_v<U> || is_std_pair_v<U>) {
    std::expected<void, error> result{};
    std::apply(
        [&](const auto&... element) {
          (
              [&] {
                if (result) {
                  result = detail::measure_value<Checked, Ancestors...>(element,
                                                                        offset);
                }
              }(),
              ...);
        },
        value);
    return result;
  } else if constexpr (has_custom_schema<U>) {
    return detail::measure_custom<Ancestors...>(value, offset);
  } else {
    return detail::measure_value<Checked, Ancestors...>(
        detail::get_fields(value), offset);
  }
}

template <supported_integer T>
[[nodiscard]] constexpr auto encode_integer(T value, auto& output) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  using unsigned_type = std::make_unsigned_t<U>;
  using shift_type =
      std::conditional_t<(sizeof(unsigned_type) < sizeof(unsigned int)),
                         unsigned int, unsigned_type>;
  const auto bits = static_cast<shift_type>(static_cast<unsigned_type>(value));

  std::array<std::byte, sizeof(U)> bytes{};
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    const auto shifted = bits >> (i * 8);
    bytes[i] = static_cast<std::byte>(shifted & static_cast<shift_type>(0xffu));
  }
  return output.write(bytes);
}

template <supported_integer T>
[[nodiscard]] constexpr auto decode_integer(T& value, auto& input) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  using unsigned_type = std::make_unsigned_t<U>;

  const auto bytes = input.read(sizeof(U));
  if (!bytes) {
    return std::unexpected(bytes.error());
  }

  unsigned_type bits{};
  for (std::size_t i = 0; i < bytes->size(); ++i) {
    const auto byte =
        static_cast<unsigned_type>(std::to_integer<unsigned int>((*bytes)[i]));
    bits |= static_cast<unsigned_type>(byte << (i * 8));
  }
  if constexpr (std::is_signed_v<U>) {
    value = std::bit_cast<U>(bits);
  } else {
    value = bits;
  }
  return {};
}

template <std::size_t N>
[[nodiscard]] constexpr auto encode_bitset(const std::bitset<N>& value,
                                           auto& output) noexcept
    -> std::expected<void, error> {
  for (std::size_t start = 0; start < N;) {
    const auto count = std::min<std::size_t>(8, N - start);
    unsigned int raw = 0;
    for (std::size_t bit = 0; bit < count; ++bit) {
      if (value[start + bit]) {
        raw |= 1u << bit;
      }
    }
    const std::array byte{static_cast<std::byte>(raw)};
    const auto result = output.write(byte);
    if (!result) {
      return result;
    }
    start += count;
  }
  return {};
}

template <std::size_t N>
[[nodiscard]] constexpr auto decode_bitset(std::bitset<N>& value,
                                           auto& input) noexcept
    -> std::expected<void, error> {
  for (std::size_t start = 0; start < N;) {
    const auto count = std::min<std::size_t>(8, N - start);
    const auto byte = input.read(1);
    if (!byte) {
      return std::unexpected(byte.error());
    }
    const auto raw = std::to_integer<unsigned int>((*byte)[0]);
    if ((raw >> count) != 0u) {
      return std::unexpected(
          error{error_code::invalid_bitset_padding, input.offset() - 1});
    }
    for (std::size_t bit = 0; bit < count; ++bit) {
      value[start + bit] = ((raw >> bit) & 1u) != 0u;
    }
    start += count;
  }
  return {};
}

template <class... Ancestors, class Tuple>
[[nodiscard]] constexpr auto encode_tuple(const Tuple& value,
                                          auto& output) noexcept
    -> std::expected<void, error> {
  std::expected<void, error> result{};
  std::apply(
      [&](const auto&... element) {
        (
            [&] {
              if (result) {
                result = detail::encode_value<Ancestors...>(element, output);
              }
            }(),
            ...);
      },
      value);
  return result;
}

template <class... Ancestors, class Tuple>
[[nodiscard]] constexpr auto decode_tuple(Tuple& value, auto& input) noexcept
    -> std::expected<void, error> {
  std::expected<void, error> result{};
  std::apply(
      [&](auto&... element) {
        (
            [&] {
              if (result) {
                result = detail::decode_value<Ancestors...>(element, input);
              }
            }(),
            ...);
      },
      value);
  return result;
}

// The caller has checked the index. Dispatch by index, not by type, so
// duplicate alternatives are distinct and no copy/move is required.
template <class... Ancestors, class Variant, std::size_t... I>
constexpr auto decode_variant(Variant& value, std::size_t index, auto& input,
                              std::index_sequence<I...>) noexcept
    -> std::expected<void, error> {
  std::expected<void, error> result{};
  const auto decode = [&]<std::size_t J>() {
    if (value.index() != J) {
      value.template emplace<J>();
    }
    result = detail::decode_value<Ancestors...>(std::get<J>(value), input);
    return true;
  };
  static_cast<void>(((index == I && decode.template operator()<I>()) || ...));
  return result;
}

// Process only the elements of an already validated sequence/range.
// No prefix, count validation or lifetime management occurs here.
template <class... Ancestors, class T>
[[nodiscard]] constexpr auto encode_elements(const T& value,
                                             auto& output) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  using Element = typename sequence_traits<U>::value_type;
  if constexpr (bulk_wire_compatible<std::remove_const_t<Element>>()) {
    if (!std::is_constant_evaluated()) {
      const auto count = std::size(value);
      if (count == 0) {
        return {};
      }
      // Check the effective boundary before constructing the byte span.
      // If it does not fit, retain the original per-element writes and
      // the original cursor's error/offset and partial-write semantics.
      if (count <= output.remaining() / sizeof(Element)) {
        const auto bytes = std::as_bytes(std::span{std::data(value), count});
        if constexpr (std::same_as<std::remove_reference_t<decltype(output)>,
                                   writer>) {
          return sequence_writer::write(output, bytes);
        } else {
          return output.write_sequence(bytes);
        }
      }
    }
  }
  for (const auto& element : value) {
    const auto result = detail::encode_value<Ancestors...>(element, output);
    if (!result) {
      return result;
    }
  }
  return {};
}

template <class... Ancestors, class T>
[[nodiscard]] constexpr auto decode_elements(T& value, auto& input) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;
  using Element = typename sequence_traits<U>::value_type;
  if constexpr (bulk_wire_compatible<Element>()) {
    if (!std::is_constant_evaluated()) {
      return detail::decode_primitive_sequence(value, input);
    }
  }
  std::expected<void, error> result{};
  for (auto& element : value) {
    if (!result) {
      break;
    }
    result = detail::decode_value<Ancestors...>(element, input);
  }
  return result;
}

template <class... Ancestors, class T>
[[nodiscard]] constexpr auto encode_value(const T& value, auto& output) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;

  if constexpr (std::same_as<U, std::monostate>) {
    return {};
  } else if constexpr (std::same_as<U, bool>) {
    const std::array<std::byte, 1> byte{value ? std::byte{0x01}
                                              : std::byte{0x00}};
    return output.write(byte);
  } else if constexpr (supported_integer<U>) {
    return detail::encode_integer(value, output);
  } else if constexpr (std::same_as<U, float>) {
    return detail::encode_integer(std::bit_cast<std::uint32_t>(value), output);
  } else if constexpr (std::same_as<U, double>) {
    return detail::encode_integer(std::bit_cast<std::uint64_t>(value), output);
  } else if constexpr (std::is_enum_v<U>) {
    return detail::encode_integer(std::to_underlying(value), output);
  } else if constexpr (bitset_traits<U>::value) {
    return detail::encode_bitset(value, output);
  } else if constexpr (variant_traits<U>::value) {
    if (value.valueless_by_exception()) {
      return std::unexpected(
          error{error_code::valueless_variant, output.offset()});
    }
    const auto result = detail::encode_integer(
        static_cast<std::uint8_t>(value.index()), output);
    if (!result) {
      return result;
    }
    return std::visit(
        [&](const auto& element) {
          return detail::encode_value<Ancestors...>(element, output);
        },
        value);
  } else if constexpr (optional_traits<U>::value) {
    const auto result =
        detail::encode_value<Ancestors...>(value.has_value(), output);
    if (!result || !value) {
      return result;
    }
    return detail::encode_value<Ancestors...>(*value, output);
  } else if constexpr (is_dynamic_sequence_v<U> || is_fixed_sequence_v<U>) {
    if constexpr (is_dynamic_sequence_v<U>) {
      // The preflight validated the count under the stable-source contract.
      const auto prefix = detail::encode_integer(
          static_cast<sequence_count_t>(value.size()), output);
      if (!prefix) {
        return prefix;
      }
    }
    return detail::encode_elements<Ancestors...>(value, output);
  } else if constexpr (is_std_tuple_v<U> || is_std_pair_v<U>) {
    return detail::encode_tuple<Ancestors...>(value, output);
  } else if constexpr (has_custom_schema<U>) {
    return detail::encode_custom<Ancestors...>(value, output);
  } else {
    auto fields = detail::get_fields(value);
    return detail::encode_tuple<Ancestors...>(fields, output);
  }
}

template <class... Ancestors, class T>
[[nodiscard]] constexpr auto decode_value(T& value, auto& input) noexcept
    -> std::expected<void, error> {
  using U = unqualified_t<T>;

  if constexpr (std::same_as<U, std::monostate>) {
    return {};
  } else if constexpr (std::same_as<U, bool>) {
    const auto byte = input.read(1);
    if (!byte) {
      return std::unexpected(byte.error());
    }

    const auto raw = std::to_integer<unsigned int>((*byte)[0]);
    if (raw > 1u) {
      return std::unexpected(
          error{error_code::invalid_bool, input.offset() - 1});
    }
    value = raw != 0u;
    return {};
  } else if constexpr (supported_integer<U>) {
    return detail::decode_integer(value, input);
  } else if constexpr (std::same_as<U, float>) {
    std::uint32_t bits{};
    const auto result = detail::decode_integer(bits, input);
    if (!result) {
      return result;
    }
    value = std::bit_cast<float>(bits);
    return {};
  } else if constexpr (std::same_as<U, double>) {
    std::uint64_t bits{};
    const auto result = detail::decode_integer(bits, input);
    if (!result) {
      return result;
    }
    value = std::bit_cast<double>(bits);
    return {};
  } else if constexpr (std::is_enum_v<U>) {
    std::underlying_type_t<U> underlying{};
    const auto result = detail::decode_integer(underlying, input);
    if (!result) {
      return result;
    }
    value = static_cast<U>(underlying);
    return {};
  } else if constexpr (bitset_traits<U>::value) {
    return detail::decode_bitset(value, input);
  } else if constexpr (variant_traits<U>::value) {
    std::uint8_t index{};
    const auto result = detail::decode_integer(index, input);
    if (!result) {
      return result;
    }
    constexpr auto count = variant_traits<U>::size;
    if (static_cast<std::size_t>(index) >= count) {
      return std::unexpected(
          error{error_code::invalid_variant_index, input.offset() - 1});
    }
    return detail::decode_variant<Ancestors...>(
        value, index, input, std::make_index_sequence<count>{});
  } else if constexpr (optional_traits<U>::value) {
    bool present = false;
    const auto result = detail::decode_value<Ancestors...>(present, input);
    if (!result) {
      return result;
    }
    if (!present) {
      value.reset();
      return {};
    }
    if (!value) {
      value.emplace();
    }
    return detail::decode_value<Ancestors...>(*value, input);
  } else if constexpr (is_dynamic_span_v<U> || is_inplace_vector_v<U> ||
                       is_fixed_sequence_v<U>) {
    if constexpr (is_dynamic_span_v<U> || is_inplace_vector_v<U>) {
      const auto offset = input.offset();
      sequence_count_t count{};
      const auto prefix = detail::decode_integer(count, input);
      if (!prefix) {
        return prefix;
      }
      if constexpr (is_inplace_vector_v<U>) {
        constexpr auto capacity = sequence_traits<U>::capacity;
        if (count > capacity) {
          return std::unexpected(
              error{error_code::sequence_capacity_exceeded, offset});
        }
        detail::resize_sequence(value, count);
      } else {
        if (count != value.size()) {
          return std::unexpected(
              error{error_code::sequence_count_mismatch, offset});
        }
      }
    }
    return detail::decode_elements<Ancestors...>(value, input);
  } else if constexpr (is_std_tuple_v<U> || is_std_pair_v<U>) {
    return detail::decode_tuple<Ancestors...>(value, input);
  } else if constexpr (has_custom_schema<U>) {
    return detail::decode_custom<Ancestors...>(value, input);
  } else {
    auto fields = detail::get_fields(value);
    return detail::decode_tuple<Ancestors...>(fields, input);
  }
}

}  // namespace detail

template <class T>
  requires is_fixed_size_v<T>
inline constexpr std::size_t fixed_encoded_size_v =
    detail::validated_size_info_v<T>.max_size;

template <class T>
  requires is_bounded_size_v<T>
inline constexpr std::size_t max_encoded_size_v =
    detail::validated_size_info_v<T>.max_size;

template <encodable T>
[[nodiscard]] constexpr auto encoded_size(const T& value) noexcept
    -> std::expected<std::size_t, error> {
  std::size_t size = 0;
  const auto result = detail::measure_value<!is_bounded_size_v<T>>(value, size);
  if (!result) {
    return std::unexpected(result.error());
  }
  return size;
}

template <encodable T>
[[nodiscard]] constexpr auto encode(const T& value,
                                    std::span<std::byte> output) noexcept
    -> std::expected<std::size_t, error> {
  std::size_t required_size;
  if constexpr (is_fixed_size_v<T> &&
                !detail::validated_size_info_v<T>.needs_validation) {
    required_size = fixed_encoded_size_v<T>;
  } else {
    const auto size = bite::encoded_size(value);
    if (!size) {
      return std::unexpected(size.error());
    }
    required_size = *size;
  }
  if (output.size() < required_size) {
    return std::unexpected(error{error_code::buffer_too_small, output.size()});
  }

  writer cursor{output};
  const auto result = detail::encode_value(value, cursor);
  if (!result) {
    return std::unexpected(result.error());
  }
  return cursor.offset();
}

template <decodable_into T>
[[nodiscard]] constexpr auto decode_into(std::span<const std::byte> input,
                                         T& value) noexcept
    -> std::expected<void, error> {
  reader cursor{input};
  const auto result = detail::decode_value(value, cursor);
  if (!result) {
    return result;
  }
  if (cursor.remaining() != 0) {
    return std::unexpected(error{error_code::trailing_bytes, cursor.offset()});
  }
  return {};
}

template <decodable T>
[[nodiscard]] constexpr auto decode(std::span<const std::byte> input) noexcept
    -> std::expected<T, error> {
  T value{};
  const auto result = bite::decode_into(input, value);
  if (!result) {
    return std::unexpected(result.error());
  }
  return std::expected<T, error>{std::in_place, std::move(value)};
}

}  // namespace bite

#endif  // BITE_CODEC_HPP
