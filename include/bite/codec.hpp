#ifndef BITE_CODEC_HPP
#define BITE_CODEC_HPP

#include <array>
#include <bit>
#include <bite/error.hpp>
#include <bite/reader.hpp>
#include <bite/type_traits.hpp>
#include <bite/writer.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace bite {
namespace detail {

template <class T>
consteval std::size_t fixed_encoded_size();

template <class Tuple, std::size_t... I>
consteval std::size_t tuple_fixed_encoded_size(std::index_sequence<I...>) {
  return (detail::fixed_encoded_size<std::tuple_element_t<I, Tuple>>() + ... +
          std::size_t{0});
}

template <class T>
consteval std::size_t fixed_encoded_size() {
  using U = unqualified_t<T>;

  if constexpr (std::same_as<U, bool>) {
    return 1;
  } else if constexpr (supported_integer<U>) {
    return sizeof(U);
  } else if constexpr (std::same_as<U, float>) {
    return 4;
  } else if constexpr (std::same_as<U, double>) {
    return 8;
  } else if constexpr (std::is_enum_v<U>) {
    return detail::fixed_encoded_size<std::underlying_type_t<U>>();
  } else if constexpr (is_std_array_v<U>) {
    using traits = array_traits<U>;
    return traits::size *
           detail::fixed_encoded_size<typename traits::value_type>();
  } else if constexpr (is_std_tuple_v<U>) {
    return detail::tuple_fixed_encoded_size<U>(
        std::make_index_sequence<std::tuple_size_v<U>>{});
  } else {
    return detail::fixed_encoded_size<bite_fields_t<U>>();
  }
}

template <class T>
[[nodiscard]] constexpr std::expected<void, error> encode_value(
    const T& value, writer& output) noexcept;

template <class T>
[[nodiscard]] constexpr std::expected<void, error> decode_value(
    T& value, reader& input) noexcept;

template <supported_integer T>
[[nodiscard]] constexpr std::expected<void, error> encode_integer(
    T value, writer& output) noexcept {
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
[[nodiscard]] constexpr std::expected<void, error> decode_integer(
    T& value, reader& input) noexcept {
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

template <class Tuple>
[[nodiscard]] constexpr std::expected<void, error> encode_tuple(
    const Tuple& value, writer& output) noexcept {
  std::expected<void, error> result{};
  std::apply(
      [&](const auto&... element) {
        (
            [&] {
              if (result) {
                result = detail::encode_value(element, output);
              }
            }(),
            ...);
      },
      value);
  return result;
}

template <class Tuple>
[[nodiscard]] constexpr std::expected<void, error> decode_tuple(
    Tuple& value, reader& input) noexcept {
  std::expected<void, error> result{};
  std::apply(
      [&](auto&... element) {
        (
            [&] {
              if (result) {
                result = detail::decode_value(element, input);
              }
            }(),
            ...);
      },
      value);
  return result;
}

template <class T>
[[nodiscard]] constexpr std::expected<void, error> encode_value(
    const T& value, writer& output) noexcept {
  using U = unqualified_t<T>;

  if constexpr (std::same_as<U, bool>) {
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
  } else if constexpr (is_std_array_v<U>) {
    std::expected<void, error> result{};
    for (const auto& element : value) {
      if (!result) {
        break;
      }
      result = detail::encode_value(element, output);
    }
    return result;
  } else if constexpr (is_std_tuple_v<U>) {
    return detail::encode_tuple(value, output);
  } else {
    auto fields = value.bite_fields();
    return detail::encode_tuple(fields, output);
  }
}

template <class T>
[[nodiscard]] constexpr std::expected<void, error> decode_value(
    T& value, reader& input) noexcept {
  using U = unqualified_t<T>;

  if constexpr (std::same_as<U, bool>) {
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
  } else if constexpr (is_std_array_v<U>) {
    std::expected<void, error> result{};
    for (auto& element : value) {
      if (!result) {
        break;
      }
      result = detail::decode_value(element, input);
    }
    return result;
  } else if constexpr (is_std_tuple_v<U>) {
    return detail::decode_tuple(value, input);
  } else {
    auto fields = value.bite_fields();
    return detail::decode_tuple(fields, input);
  }
}

}  // namespace detail

template <encodable T>
inline constexpr std::size_t fixed_encoded_size_v =
    detail::fixed_encoded_size<T>();

template <encodable T>
[[nodiscard]] constexpr std::expected<std::size_t, error> encode(
    const T& value, std::span<std::byte> output) noexcept {
  constexpr auto required_size = fixed_encoded_size_v<T>;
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

template <decodable T>
[[nodiscard]] constexpr std::expected<T, error> decode(
    std::span<const std::byte> input) noexcept {
  reader cursor{input};
  T value{};

  const auto result = detail::decode_value(value, cursor);
  if (!result) {
    return std::unexpected(result.error());
  }
  if (cursor.remaining() != 0) {
    return std::unexpected(error{error_code::trailing_bytes, cursor.offset()});
  }
  return std::expected<T, error>{std::in_place, std::move(value)};
}

}  // namespace bite

#endif  // BITE_CODEC_HPP
