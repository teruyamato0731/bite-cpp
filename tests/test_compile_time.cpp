#include <algorithm>
#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>

#include "test_types.hpp"

using bite_test::Padded;
using bite_test::Position;
using bite_test::RobotState;

static_assert(std::same_as<decltype(std::declval<RobotState&>().bite_fields()),
                           std::tuple<std::uint32_t&, Position&,
                                      std::array<std::int16_t, 4>&>>);
static_assert(
    std::same_as<decltype(std::declval<const RobotState&>().bite_fields()),
                 std::tuple<const std::uint32_t&, const Position&,
                            const std::array<std::int16_t, 4>&>>);

static_assert(bite::fixed_encoded_size_v<std::uint8_t> == 1);
static_assert(bite::fixed_encoded_size_v<std::int64_t> == 8);
static_assert(bite::fixed_encoded_size_v<bool> == 1);
static_assert(bite::fixed_encoded_size_v<float> == 4);
static_assert(bite::fixed_encoded_size_v<double> == 8);
static_assert(bite::fixed_encoded_size_v<bite_test::Mode> == 2);
static_assert(bite::fixed_encoded_size_v<std::array<std::uint16_t, 3>> == 6);
static_assert(
    bite::fixed_encoded_size_v<std::tuple<std::uint8_t, std::uint32_t>> == 5);
static_assert(bite::fixed_encoded_size_v<Padded> == 5);
static_assert(bite::fixed_encoded_size_v<RobotState> == 20);
static_assert(sizeof(Padded) >= bite::fixed_encoded_size_v<Padded>);

constexpr auto constexpr_round_trip() -> bool {
  const std::uint16_t value = 0x1234;
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};

  const auto encoded = bite::encode(value, buffer);
  const auto decoded = bite::decode<std::uint16_t>(buffer);

  return encoded.has_value() && *encoded == 2 && decoded.has_value() &&
         *decoded == value && buffer[0] == std::byte{0x34} &&
         buffer[1] == std::byte{0x12};
}

static_assert(constexpr_round_trip());

template <class T>
constexpr auto size_matches_encoding(const T& value) -> bool {
  static_assert(bite::is_fixed_size_v<T>);
  static_assert(bite::is_bounded_size_v<T>);
  static_assert(bite::fixed_encoded_size_v<T> == bite::max_encoded_size_v<T>);
  std::array<std::byte, bite::max_encoded_size_v<T>> buffer{};
  const auto size = bite::encoded_size(value);
  const auto encoded = bite::encode(value, buffer);
  return size && encoded && *size == buffer.size() && *encoded == *size;
}

static_assert(size_matches_encoding(std::uint8_t{0xAB}));
static_assert(size_matches_encoding(std::int64_t{-42}));
static_assert(size_matches_encoding(true));
static_assert(size_matches_encoding(1.25F));
static_assert(size_matches_encoding(-2.0));
static_assert(size_matches_encoding(bite_test::Mode::active));
static_assert(size_matches_encoding(std::byte{0xFF}));
static_assert(size_matches_encoding(Padded{1, 42}));
static_assert(size_matches_encoding(RobotState{}));
static_assert(size_matches_encoding(bite_test::RawArrayPacket{}));
static_assert(size_matches_encoding(std::array<std::uint16_t, 3>{1, 2, 3}));
static_assert(size_matches_encoding(std::pair{std::uint8_t{1}, true}));
static_assert(size_matches_encoding(std::tuple{std::uint16_t{2}, Padded{}}));
static_assert(size_matches_encoding(std::bitset<65>{1}));
static_assert(size_matches_encoding(std::tuple<>{}));
static_assert(size_matches_encoding(std::monostate{}));
static_assert(size_matches_encoding(std::array<std::uint16_t, 0>{}));
static_assert(size_matches_encoding(std::bitset<0>{}));

constexpr auto size_of_raw_arrays() -> bool {
  const std::uint16_t values[2][2]{{1, 2}, {3, 4}};
  const std::monostate empty[2]{};
  const auto size = bite::encoded_size(values);
  const auto zero = bite::encoded_size(empty);
  return size && *size == 8 && zero && *zero == 0 &&
         size_matches_encoding(values) && size_matches_encoding(empty);
}

static_assert(size_of_raw_arrays());

static_assert(bite::fixed_encoded_size_v<std::array<std::uint16_t, 0>> == 0);
static_assert(bite::fixed_encoded_size_v<std::tuple<>> == 0);

constexpr auto constexpr_composite_round_trip() -> bool {
  const RobotState value{
      .id = 0x12345678,
      .position = {.x = 1.0F, .y = -2.0F},
      .sensors = {1, -2, 300, -400},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<RobotState>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  const auto decoded = bite::decode<RobotState>(buffer);
  return encoded.has_value() && *encoded == 20 && decoded.has_value() &&
         *decoded == value;
}

constexpr auto constexpr_errors() -> bool {
  std::array storage{std::byte{0xAA}};
  const auto encoded = bite::encode(std::uint16_t{0x1234}, storage);
  const auto truncated = bite::decode<std::uint16_t>(storage);
  const auto invalid = bite::decode<bool>(storage);
  const auto trailing = bite::decode<std::tuple<>>(storage);

  return !encoded &&
         encoded.error() ==
             bite::error{bite::error_code::buffer_too_small, 1} &&
         storage[0] == std::byte{0xAA} && !truncated &&
         truncated.error() ==
             bite::error{bite::error_code::unexpected_end, 1} &&
         !invalid &&
         invalid.error() == bite::error{bite::error_code::invalid_bool, 0} &&
         !trailing &&
         trailing.error() == bite::error{bite::error_code::trailing_bytes, 0};
}

static_assert(constexpr_composite_round_trip());
static_assert(constexpr_errors());

namespace {

using Pair = std::pair<std::uint16_t, std::byte>;

struct PairPacket {
  Pair pair{std::uint16_t{}, std::byte{}};
  std::monostate empty{};
  bool valid{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.pair, self.empty, self.valid);
  }
};

static_assert(bite::fixed_encoded_size_v<std::byte> == 1);
static_assert(bite::fixed_encoded_size_v<std::array<std::byte, 3>> == 3);
static_assert(bite::fixed_encoded_size_v<Pair> == 3);
static_assert(bite::fixed_encoded_size_v<Pair> ==
              bite::fixed_encoded_size_v<std::tuple<std::uint16_t, std::byte>>);
static_assert(bite::fixed_encoded_size_v<std::monostate> == 0);
static_assert(
    bite::fixed_encoded_size_v<std::pair<std::monostate, std::monostate>> == 0);
static_assert(bite::fixed_encoded_size_v<std::array<std::monostate, 3>> == 0);
static_assert(bite::decodable<PairPacket>);
static_assert(bite::fixed_encoded_size_v<PairPacket> == 4);

constexpr auto constexpr_pair_packet() -> bool {
  const PairPacket value{{0x1234, std::byte{0xAB}}, {}, true};
  constexpr std::array expected{std::byte{0x34}, std::byte{0x12},
                                std::byte{0xAB}, std::byte{0x01}};
  std::array<std::byte, bite::fixed_encoded_size_v<PairPacket>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  const auto decoded = bite::decode<PairPacket>(expected);
  return encoded && *encoded == expected.size() && buffer == expected &&
         decoded && decoded->pair == value.pair && decoded->valid;
}

constexpr auto constexpr_zero_size_and_byte() -> bool {
  std::array<std::byte, 0> empty{};
  const auto encoded = bite::encode(std::monostate{}, empty);
  const auto decoded = bite::decode<std::monostate>(empty);
  std::array buffer{std::byte{0}};
  const auto byte = bite::encode(std::byte{0xFF}, buffer);
  const auto decoded_byte = bite::decode<std::byte>(buffer);
  return encoded && *encoded == 0 && decoded && byte && *byte == 1 &&
         buffer[0] == std::byte{0xFF} && decoded_byte &&
         *decoded_byte == std::byte{0xFF};
}

static_assert(constexpr_pair_packet());
static_assert(constexpr_zero_size_and_byte());

}  // namespace

namespace {

static_assert(bite::fixed_encoded_size_v<std::uint16_t[3]> == 6);
static_assert(bite::fixed_encoded_size_v<const std::uint16_t[2][3]> == 12);
static_assert(
    bite::fixed_encoded_size_v<std::uint16_t[2][3]> ==
    bite::fixed_encoded_size_v<std::array<std::array<std::uint16_t, 3>, 2>>);
static_assert(bite::fixed_encoded_size_v<bite_test::RawArrayPacket> == 11);
static_assert(bite::fixed_encoded_size_v<std::monostate[3]> == 0);
static_assert(noexcept(bite::encode(std::declval<const std::uint16_t (&)[3]>(),
                                    std::span<std::byte>{})));
static_assert(noexcept(
    bite::decode<bite_test::RawArrayPacket>(std::span<const std::byte>{})));

constexpr auto constexpr_raw_arrays() -> bool {
  const std::uint16_t value[2][2]{{0x1234, 0x5678}, {0x9ABC, 0xDEF0}};
  constexpr std::array expected{
      std::byte{0x34}, std::byte{0x12}, std::byte{0x78}, std::byte{0x56},
      std::byte{0xBC}, std::byte{0x9A}, std::byte{0xF0}, std::byte{0xDE},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  const auto decoded = bite::decode<std::array<std::uint16_t[2], 2>>(expected);
  return encoded && *encoded == expected.size() && buffer == expected &&
         decoded && (*decoded)[0][0] == 0x1234 && (*decoded)[0][1] == 0x5678 &&
         (*decoded)[1][0] == 0x9ABC && (*decoded)[1][1] == 0xDEF0;
}

constexpr auto constexpr_raw_array_packet() -> bool {
  constexpr bite_test::RawArrayPacket value{
      .prefix = 0xAB,
      .samples = {{0x1234, 0x5678}, {0x9ABC, 0xDEF0}},
      .flags = {true, false},
  };
  constexpr std::array expected{
      std::byte{0xAB}, std::byte{0x34}, std::byte{0x12}, std::byte{0x78},
      std::byte{0x56}, std::byte{0xBC}, std::byte{0x9A}, std::byte{0xF0},
      std::byte{0xDE}, std::byte{0x01}, std::byte{0x00},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<bite_test::RawArrayPacket>>
      buffer{};
  const auto encoded = bite::encode(value, buffer);
  const auto decoded = bite::decode<bite_test::RawArrayPacket>(expected);
  return encoded && *encoded == expected.size() && buffer == expected &&
         decoded && *decoded == value;
}

static_assert(constexpr_raw_arrays());
static_assert(constexpr_raw_array_packet());

}  // namespace

namespace {

static_assert(bite::fixed_encoded_size_v<std::bitset<0>> == 0);
static_assert(bite::fixed_encoded_size_v<std::bitset<1>> == 1);
static_assert(bite::fixed_encoded_size_v<std::bitset<7>> == 1);
static_assert(bite::fixed_encoded_size_v<std::bitset<8>> == 1);
static_assert(bite::fixed_encoded_size_v<std::bitset<9>> == 2);
static_assert(bite::fixed_encoded_size_v<std::bitset<10>> == 2);
static_assert(bite::fixed_encoded_size_v<std::bitset<63>> == 8);
static_assert(bite::fixed_encoded_size_v<std::bitset<64>> == 8);
static_assert(bite::fixed_encoded_size_v<std::bitset<65>> == 9);
static_assert(bite::fixed_encoded_size_v<std::bitset<128>> == 16);
static_assert(bite::fixed_encoded_size_v<std::array<std::bitset<9>, 2>> == 4);
static_assert(noexcept(bite::encode(std::bitset<65>{},
                                    std::span<std::byte>{})));
static_assert(
    noexcept(bite::decode<std::bitset<65>>(std::span<const std::byte>{})));

constexpr auto constexpr_bitsets() -> bool {
  std::bitset<65> value{};
  value[0] = true;
  value[7] = true;
  value[63] = true;
  value[64] = true;
  constexpr std::array expected{
      std::byte{0x81}, std::byte{0},    std::byte{0},
      std::byte{0},    std::byte{0},    std::byte{0},
      std::byte{0},    std::byte{0x80}, std::byte{0x01},
  };
  std::array<std::byte, bite::fixed_encoded_size_v<decltype(value)>> buffer{};
  const auto encoded = bite::encode(value, buffer);
  const auto decoded = bite::decode<std::bitset<65>>(expected);
  return encoded && *encoded == expected.size() && buffer == expected &&
         decoded && *decoded == value;
}

constexpr auto constexpr_bitset_padding_and_empty() -> bool {
  std::array<std::byte, 0> empty{};
  const auto encoded = bite::encode(std::bitset<0>{}, empty);
  const auto decoded = bite::decode<std::bitset<0>>(empty);
  constexpr std::array invalid{std::byte{0x05}, std::byte{0x06}};
  const auto bad = bite::decode<std::bitset<10>>(invalid);
  return encoded && *encoded == 0 && decoded && !bad &&
         bad.error() ==
             bite::error{bite::error_code::invalid_bitset_padding, 1};
}

static_assert(constexpr_bitsets());
static_assert(constexpr_bitset_padding_and_empty());

}  // namespace

namespace {

struct RuntimeFields {
  std::uint16_t value{};

  // Valid schema, deliberately not constexpr. A capacity failure must
  // happen before any call to this function.
  auto bite_fields(this auto& self) noexcept { return std::tie(self.value); }
};

constexpr auto capacity_checked_before_field_enumeration() -> bool {
  const RuntimeFields value{0x1234};
  std::array storage{std::byte{0xAA}, std::byte{0xAA}, std::byte{0xAA}};
  const auto original = storage;
  const auto result = bite::encode(value, std::span{storage}.subspan(1, 1));
  return !result &&
         result.error() == bite::error{bite::error_code::buffer_too_small, 1} &&
         storage == original;
}

struct ReorderedFields {
  std::uint8_t first{};
  std::uint8_t omitted{0x42};
  std::uint16_t second{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.second, self.first);
  }
};

constexpr auto field_order_and_omitted_members() -> bool {
  const ReorderedFields value{.first = 0xAB, .omitted = 0xFF, .second = 0x1234};
  constexpr std::array expected{std::byte{0x34}, std::byte{0x12},
                                std::byte{0xAB}};
  static_assert(bite::fixed_encoded_size_v<ReorderedFields> == expected.size());
  std::array<std::byte, expected.size()> buffer{};
  const auto encoded = bite::encode(value, buffer);
  const auto decoded = bite::decode<ReorderedFields>(expected);
  return encoded && *encoded == expected.size() && buffer == expected &&
         decoded && decoded->first == value.first &&
         decoded->second == value.second && decoded->omitted == 0x42;
}

constexpr auto size_does_not_enumerate_fields() -> bool {
  const RuntimeFields value{0x1234};
  const auto size = bite::encoded_size(value);
  return size && *size == 2;
}

static_assert(size_does_not_enumerate_fields());
static_assert(capacity_checked_before_field_enumeration());
static_assert(field_order_and_omitted_members());

}  // namespace

namespace {

constexpr auto direct_array_decode() -> bool {
  constexpr std::array input{
      std::byte{0x34}, std::byte{0x12}, std::byte{0x78}, std::byte{0x56},
      std::byte{0xBC}, std::byte{0x9A}, std::byte{0xF0}, std::byte{0xDE},
  };
  std::uint16_t values[2][2]{};
  const auto result = bite::decode_into(input, values);
  return result && values[0][0] == 0x1234 && values[0][1] == 0x5678 &&
         values[1][0] == 0x9ABC && values[1][1] == 0xDEF0;
}

constexpr auto direct_partial_decode() -> bool {
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}, std::byte{0x02}};
  std::tuple<std::uint16_t, bool> value{0xFFFF, true};
  const auto result = bite::decode_into(input, value);
  const auto returned = bite::decode<decltype(value)>(input);
  return !result && !returned && result.error() == returned.error() &&
         result.error() == bite::error{bite::error_code::invalid_bool, 2} &&
         std::get<0>(value) == 0x1234 && std::get<1>(value);
}

constexpr auto direct_zero_size_decode() -> bool {
  std::monostate values[2]{};
  constexpr std::array extra{std::byte{0xAA}};
  const auto empty = bite::decode_into({}, values);
  const auto trailing = bite::decode_into(extra, values);
  return empty && !trailing &&
         trailing.error() == bite::error{bite::error_code::trailing_bytes, 0};
}

static_assert(direct_array_decode());
static_assert(direct_partial_decode());
static_assert(direct_zero_size_decode());
static_assert(noexcept(bite::decode_into(
    std::span<const std::byte>{}, std::declval<std::uint16_t (&)[2]>())));

}  // namespace

namespace {

using Optional = std::optional<std::uint16_t>;

struct OptionalPacket {
  std::uint8_t prefix{};
  std::array<Optional, 2> samples{};
  std::pair<bool, std::optional<std::monostate>> tail{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.prefix, self.samples, self.tail);
  }
};

static_assert(bite::max_encoded_size_v<OptionalPacket> == 9);
static_assert(!bite::is_fixed_size_v<OptionalPacket>);
static_assert(bite::is_bounded_size_v<OptionalPacket>);

constexpr auto optional_round_trip() -> bool {
  constexpr OptionalPacket value{
      .prefix = 0xAB,
      .samples = {Optional{0x1234}, std::nullopt},
      .tail = {true, std::monostate{}},
  };
  constexpr std::array expected{std::byte{0xAB}, std::byte{1}, std::byte{0x34},
                                std::byte{0x12}, std::byte{0}, std::byte{1},
                                std::byte{1}};
  std::array<std::byte, bite::max_encoded_size_v<OptionalPacket>> output{};
  const auto size = bite::encoded_size(value);
  const auto encoded = bite::encode(value, output);
  if (!size || !encoded || *size != expected.size() || *encoded != *size ||
      !std::equal(expected.begin(), expected.end(), output.begin())) {
    return false;
  }
  OptionalPacket dest{.samples = {std::nullopt, Optional{0xFFFF}}};
  const auto result =
      bite::decode_into(std::span{output}.first(*encoded), dest);
  return result && dest.prefix == value.prefix &&
         dest.samples == value.samples && dest.tail == value.tail;
}

constexpr auto optional_error_and_lifetime() -> bool {
  Optional value{0xFFFF};
  constexpr std::array invalid{std::byte{2}};
  constexpr std::array absent{std::byte{0}};
  constexpr std::array truncated{std::byte{1}, std::byte{0x34}};
  const auto bad = bite::decode_into(invalid, value);
  if (bad || bad.error() != bite::error{bite::error_code::invalid_bool, 0} ||
      value != 0xFFFF) {
    return false;
  }
  const auto reset = bite::decode_into(absent, value);
  if (!reset || value) {
    return false;
  }
  const auto short_input = bite::decode_into(truncated, value);
  return !short_input && value && *value == 0 &&
         short_input.error() ==
             bite::error{bite::error_code::unexpected_end, 2};
}

static_assert(optional_round_trip());
static_assert(optional_error_and_lifetime());
static_assert(bite::encoded_size(Optional{}).value() == 1);
static_assert(bite::encoded_size(Optional{42}).value() == 3);
static_assert(size_matches_encoding(std::optional<std::monostate>{}));
static_assert(size_matches_encoding(std::optional{std::monostate{}}));
static_assert(bite::decode<Optional>(std::array{std::byte{0}}).value() ==
              std::nullopt);

}  // namespace

namespace {

using Variant = std::variant<std::uint16_t, std::uint16_t>;
using MixedVariant = std::variant<std::monostate, std::optional<Variant>>;

constexpr auto variant_round_trip() -> bool {
  constexpr Variant value{std::in_place_index<1>, 0x1234};
  std::array<std::byte, bite::fixed_encoded_size_v<Variant>> output{};
  const auto size = bite::encoded_size(value);
  const auto written = bite::encode(value, output);
  if (!size || !written || *size != 3 || *written != 3 ||
      output != std::array{std::byte{1}, std::byte{0x34}, std::byte{0x12}}) {
    return false;
  }
  Variant dest{std::in_place_index<0>, 0xFFFF};
  const auto into = bite::decode_into(output, dest);
  const auto decoded = bite::decode<Variant>(output);
  return into && decoded && dest == value && *decoded == value;
}

constexpr auto variant_nested_round_trip() -> bool {
  const MixedVariant value{std::in_place_index<1>,
                           Variant{std::in_place_index<1>, 0x1234}};
  std::array<std::byte, bite::max_encoded_size_v<MixedVariant>> output{};
  const auto written = bite::encode(value, output);
  if (!written || *written != 5 ||
      output != std::array{std::byte{1}, std::byte{1}, std::byte{1},
                           std::byte{0x34}, std::byte{0x12}}) {
    return false;
  }
  MixedVariant dest{};
  const auto into = bite::decode_into(output, dest);
  return into && dest == value;
}

constexpr auto variant_invalid_index() -> bool {
  Variant value{std::in_place_index<1>, 0x1234};
  constexpr std::array input{std::byte{2}, std::byte{0xFF}};
  const auto into = bite::decode_into(input, value);
  return !into && value.index() == 1 && std::get<1>(value) == 0x1234 &&
         into.error() ==
             bite::error{bite::error_code::invalid_variant_index, 0};
}

static_assert(variant_round_trip());
static_assert(variant_nested_round_trip());
static_assert(variant_invalid_index());
static_assert(bite::encoded_size(MixedVariant{}).value() == 1);
static_assert(bite::max_encoded_size_v<MixedVariant> == 5);
static_assert(!bite::is_fixed_size_v<MixedVariant>);
static_assert(bite::is_bounded_size_v<MixedVariant>);

}  // namespace

namespace {

using MixedEnvelope = std::optional<MixedVariant>;
using MixedArray = std::array<MixedEnvelope, 2>;

static_assert(bite::encodable<MixedArray>);
static_assert(bite::decodable_into<MixedArray>);
static_assert(bite::decodable<MixedArray>);
static_assert(!bite::is_fixed_size_v<MixedArray>);
static_assert(bite::is_bounded_size_v<MixedArray>);
static_assert(bite::max_encoded_size_v<MixedEnvelope> == 6);
static_assert(bite::max_encoded_size_v<MixedArray> == 12);
static_assert(noexcept(bite::encoded_size(MixedArray{})));
static_assert(noexcept(bite::encode(MixedArray{}, {})));
static_assert(noexcept(bite::decode<MixedArray>({})));
static_assert(noexcept(bite::decode_into({}, std::declval<MixedArray&>())));

static_assert(static_cast<int>(bite::error_code::buffer_too_small) == 0);
static_assert(static_cast<int>(bite::error_code::unexpected_end) == 1);
static_assert(static_cast<int>(bite::error_code::trailing_bytes) == 2);
static_assert(static_cast<int>(bite::error_code::invalid_bool) == 3);
static_assert(static_cast<int>(bite::error_code::invalid_bitset_padding) == 4);
static_assert(static_cast<int>(bite::error_code::invalid_variant_index) == 5);
static_assert(static_cast<int>(bite::error_code::valueless_variant) == 6);
static_assert(static_cast<int>(bite::error_code::size_overflow) == 7);

constexpr auto mixed_array_round_trip() -> bool {
  const MixedArray value{MixedVariant{std::in_place_index<1>,
                                      Variant{std::in_place_index<1>, 0x1234}},
                         std::nullopt};
  constexpr std::array expected{std::byte{1}, std::byte{1},    std::byte{1},
                                std::byte{1}, std::byte{0x34}, std::byte{0x12},
                                std::byte{0}};
  std::array<std::byte, bite::max_encoded_size_v<MixedArray>> output{};
  const auto size = bite::encoded_size(value);
  const auto encoded = bite::encode(value, output);
  if (!size || !encoded || *size != expected.size() || *encoded != *size ||
      !std::equal(expected.begin(), expected.end(), output.begin())) {
    return false;
  }
  MixedArray dest{};
  const auto input = std::span{output}.first(*encoded);
  const auto into = bite::decode_into(input, dest);
  const auto decoded = bite::decode<MixedArray>(input);
  return into && decoded && dest == value && *decoded == value;
}

static_assert(mixed_array_round_trip());

}  // namespace

namespace {

constexpr auto span_round_trip() -> bool {
  using Element = std::optional<std::uint16_t>;
  std::array<Element, 2> source{Element{0x1234}, std::nullopt};
  const std::span<const Element, 2> view{source};
  std::array<std::byte, bite::max_encoded_size_v<decltype(view)>> output{};
  const auto size = bite::encoded_size(view);
  const auto written = bite::encode(view, output);
  constexpr std::array expected{std::byte{1}, std::byte{0x34}, std::byte{0x12},
                                std::byte{0}};
  if (!size || !written || *size != expected.size() || *written != *size ||
      !std::equal(expected.begin(), expected.end(), output.begin())) {
    return false;
  }
  std::array<Element, 2> storage{std::nullopt, Element{42}};
  std::span dest{storage};
  const auto result =
      bite::decode_into(std::span{output}.first(*written), dest);
  return result && dest.data() == storage.data() && storage == source;
}

constexpr auto empty_span_round_trip() -> bool {
  std::span<std::uint16_t, 0> empty;
  const auto size = bite::encoded_size(empty);
  const auto written = bite::encode(empty, {});
  const auto decoded = bite::decode_into({}, empty);
  return size && *size == 0 && written && *written == 0 && decoded;
}

static_assert(span_round_trip());
static_assert(empty_span_round_trip());

}  // namespace

namespace {

constexpr auto checked_size_boundaries() -> bool {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  std::size_t offset = maximum - 2;
  const auto exact =
      bite::detail::measure_value<true>(std::uint16_t{42}, offset);
  if (!exact || offset != maximum) {
    return false;
  }
  const auto empty =
      bite::detail::measure_value<true>(std::monostate{}, offset);
  const auto overflow = bite::detail::measure_value<true>(true, offset);
  return empty && !overflow && offset == maximum &&
         overflow.error() ==
             bite::error{bite::error_code::size_overflow, maximum};
}

constexpr auto checked_nested_measurement() -> bool {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  using Value = std::tuple<std::uint8_t, std::optional<std::uint16_t>>;
  const Value value{42, std::uint16_t{0x1234}};
  std::size_t offset = maximum - 3;
  const auto result = bite::detail::measure_value<true>(value, offset);
  // The scalar and presence byte fit; the two-byte payload does not.
  if (result || offset != maximum - 1 ||
      result.error() !=
          bite::error{bite::error_code::size_overflow, maximum - 1}) {
    return false;
  }
  offset = 0;
  const auto checked = bite::detail::measure_value<true>(value, offset);
  const auto ordinary = bite::encoded_size(value);
  return checked && ordinary && offset == *ordinary && offset == 4;
}

static_assert(checked_size_boundaries());
static_assert(checked_nested_measurement());
static_assert(noexcept(bite::detail::checked_advance_size(
    std::declval<std::size_t&>(), std::size_t{})));
static_assert(noexcept(bite::detail::measure_value<true>(
    std::uint16_t{}, std::declval<std::size_t&>())));
static_assert(noexcept(bite::detail::checked_multiply(0, 0)));

}  // namespace

namespace {

constexpr auto dynamic_span_round_trip() -> bool {
  const std::array<std::uint16_t, 2> data{0x1234, 0x5678};
  const std::span<const std::uint16_t> source{data};
  std::array<std::byte, 6> output{};
  const auto size = bite::encoded_size(source);
  const auto written = bite::encode(source, output);
  constexpr std::array expected{std::byte{2},    std::byte{0},
                                std::byte{0x34}, std::byte{0x12},
                                std::byte{0x78}, std::byte{0x56}};
  if (!size || !written || *size != 6 || *written != 6 || output != expected) {
    return false;
  }
  std::array<std::uint16_t, 2> storage{};
  std::span<std::uint16_t> dest{storage};
  const auto decoded = bite::decode_into(output, dest);
  return decoded && storage == data && dest.data() == storage.data();
}

constexpr auto dynamic_zero_span_round_trip() -> bool {
  std::array<std::monostate, 2> data{};
  std::span<std::monostate> view{data};
  std::array<std::byte, 2> output{};
  const auto written = bite::encode(view, output);
  const auto decoded = bite::decode_into(output, view);
  return written && *written == 2 && decoded && output[0] == std::byte{2};
}

constexpr auto guarded_span_measurement() -> bool {
  using Sample = std::optional<std::uint16_t>;
  const std::array<Sample, 2> values{std::nullopt, 42};
  const std::span<const Sample> view{values};
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();

  // Maximum payload is six bytes; actual payload is four.
  std::size_t offset = maximum - 8;
  if (!bite::detail::measure_value<true>(view, offset) ||
      offset != maximum - 2) {
    return false;
  }
  offset = maximum - 6;
  if (!bite::detail::measure_value<true>(view, offset) || offset != maximum) {
    return false;
  }
  offset = maximum - 5;
  const auto overflow = bite::detail::measure_value<true>(view, offset);
  if (overflow || offset != maximum - 1 ||
      overflow.error() !=
          bite::error{bite::error_code::size_overflow, maximum - 1}) {
    return false;
  }

  // An empty payload fits exactly after the prefix.
  offset = maximum - 2;
  if (!bite::detail::measure_value<true>(view.first(0), offset) ||
      offset != maximum) {
    return false;
  }
  // An unbounded outer element must retain checked traversal; the inner
  // spans can independently prove their payload bounds.
  const std::array nested{view, view.first(0)};
  const std::span<const std::span<const Sample>> outer{nested};
  offset = maximum - 10;
  return bite::detail::measure_value<true>(outer, offset) &&
         offset == maximum && bite::encoded_size(outer) == 10;
}

static_assert(guarded_span_measurement());
static_assert(dynamic_span_round_trip());
static_assert(dynamic_zero_span_round_trip());
static_assert(static_cast<int>(bite::error_code::sequence_count_overflow) == 8);
static_assert(static_cast<int>(bite::error_code::sequence_count_mismatch) == 9);
static_assert(bite::detail::validate_sequence_count(0, 0).has_value());
static_assert(bite::detail::validate_sequence_count(
                  std::numeric_limits<std::uint16_t>::max(), 0)
                  .has_value());
static_assert(noexcept(bite::detail::validate_sequence_count(0, 0)));
static_assert(noexcept(bite::detail::measure_sequence_payload(
    0, 0, std::declval<std::size_t&>())));

}  // namespace

namespace {

constexpr auto string_view_encoding() -> bool {
  constexpr std::string_view text{"A\0B", 3};
  std::array<std::byte, 5> output{};
  const auto size = bite::encoded_size(text);
  const auto written = bite::encode(text, output);
  constexpr std::array expected{std::byte{3}, std::byte{0}, std::byte{0x41},
                                std::byte{0}, std::byte{0x42}};
  if (!size || !written || *size != 5 || *written != 5 || output != expected) {
    return false;
  }
  std::array<std::byte, 2> empty{};
  const auto count = bite::encode(std::string_view{}, empty);
  return count && *count == 2 && empty == std::array<std::byte, 2>{};
}

static_assert(string_view_encoding());

constexpr auto empty_string_view_sequences() -> bool {
  const std::array<std::string_view, 0> array{};
  const std::span<const std::string_view, 0> view{array};
  static_assert(bite::fixed_encoded_size_v<decltype(array)> == 0);
  static_assert(bite::fixed_encoded_size_v<decltype(view)> == 0);
  const auto array_size = bite::encoded_size(array);
  const auto view_size = bite::encoded_size(view);
  const auto array_written = bite::encode(array, {});
  const auto view_written = bite::encode(view, {});
  return array_size && *array_size == 0 && view_size && *view_size == 0 &&
         array_written && *array_written == 0 && view_written &&
         *view_written == 0;
}

static_assert(empty_string_view_sequences());

}  // namespace

static_assert(static_cast<int>(bite::error_code::sequence_capacity_exceeded) ==
              10);
