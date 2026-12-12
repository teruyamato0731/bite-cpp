#include <array>
#include <bite/bite.hpp>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <variant>

namespace probe {

struct Angle {
  float radians{};
};
struct Percent {
  std::uint8_t value{};
};
struct Duration {
  std::chrono::milliseconds value{};
};
struct Triple {
  std::uint8_t x{};
  std::uint16_t y{};
  bool z{};
};
struct Matrix {
  std::array<std::uint16_t, 64> values{};
};
struct Variable {
  std::optional<std::uint16_t> value{};
};
struct Unbounded {
  std::uint8_t count{};
  std::array<std::uint8_t, 4> values{};
};
struct Immovable {
  Immovable() = delete;
  constexpr explicit Immovable(std::uint8_t x) noexcept : value(x) {}
  Immovable(const Immovable&) = delete;
  Immovable(Immovable&&) = delete;
  auto operator=(const Immovable&) -> Immovable& = delete;
  auto operator=(Immovable&&) -> Immovable& = delete;
  std::uint8_t value{};
};
struct EncodeOnly {
  std::uint16_t value{};
};
struct TooLarge {};
struct TooSmall {};
struct Zero {
  bool valid{};
};
struct BoundedZero {
  bool valid{};
};
struct Competing {
  bool invalid{};
};
template <std::size_t N>
struct LimitChild {
  std::uint32_t value{0x98765432};
  bite::error_code observed{bite::error_code::invalid_value};
};
template <std::size_t P, std::size_t C>
struct LimitParent {
  std::tuple<std::uint8_t, LimitChild<C>> fields{};
  bite::error_code observed{bite::error_code::invalid_value};
};
struct Huge {};
struct Stop {
  bool flag{};
  std::uint8_t following{99};
};
struct ShortDecode {
  std::uint8_t value{};
};
struct LongDecode {
  std::uint16_t value{0x9876};
  bite::error_code observed{bite::error_code::invalid_value};
};
struct NestedLimit {
  std::optional<LongDecode> value;
};
struct Divergent {
  mutable unsigned calls{};
  mutable bite::error_code observed{bite::error_code::invalid_value};
};
struct DivergentParent {
  Divergent child;
};
struct Member {
  Angle angle;
  Percent percent;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.angle, self.percent);
  }
};
struct External {
  Member member;
};
struct SizeReferenceParent {
  std::uint16_t value{};
};
struct SizeReferenceChild {
  std::uint16_t value{};
};
struct MissingSize {};
struct InvalidSize {};
struct WrongReturn {};
struct ThrowingEncode {};
struct ThrowingDecode {};
struct SizeSelf {};
struct SizeA {};
struct SizeB {};
struct SizeThroughFields {};
struct SizeField {
  SizeThroughFields value;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};
struct ConflictingFields {};
struct ConflictingMember {
  constexpr auto bite_fields(this auto&) noexcept { return std::tuple{}; }
};

}  // namespace probe

template <>
struct bite::schema<probe::Angle> {
  using size = bite::size_of<float>;
  static constexpr void encode(const probe::Angle& v, auto& a) noexcept {
    a.bite(v.radians);
  }
  static constexpr void decode(probe::Angle& v, auto& a) noexcept {
    float radians{};
    if (a.bite(radians)) {
      v = probe::Angle{radians};
    }
  }
};

template <>
struct bite::schema<probe::Percent> {
  using size = bite::fixed_size<1>;
  static constexpr void encode(const probe::Percent& v, auto& a) noexcept {
    if (v.value > 100) {
      a.fail();
    }
    a.bite(v.value);
  }
  static constexpr void decode(probe::Percent& v, auto& a) noexcept {
    std::uint8_t x{};
    if (a.bite(x)) {
      if (x > 100) {
        a.fail();
      } else {
        v.value = x;
      }
    }
  }
};

template <>
struct bite::schema<probe::Duration> {
  using size = bite::size_of<std::int32_t>;
  static constexpr void encode(const probe::Duration& v, auto& a) noexcept {
    if (!std::in_range<std::int32_t>(v.value.count())) {
      a.fail();
    } else {
      a.bite(static_cast<std::int32_t>(v.value.count()));
    }
  }
  static constexpr void decode(probe::Duration& v, auto& a) noexcept {
    std::int32_t x{};
    if (a.bite(x)) {
      v.value = std::chrono::milliseconds{x};
    }
  }
};

template <>
struct bite::schema<probe::Triple> {
  using size = bite::fixed_size<4>;
  static constexpr void encode(const probe::Triple& v, auto& a) noexcept {
    a.bite().bite(v.x, v.y).bite(v.z);
  }
  static constexpr void decode(probe::Triple& v, auto& a) noexcept {
    a.bite(v.x).bite(v.y, v.z).bite();
  }
};

template <>
struct bite::schema<probe::Matrix> {
  using size = bite::size_of<std::array<std::uint16_t, 64>>;
  static constexpr void encode(const probe::Matrix& v, auto& a) noexcept {
    for (auto x : v.values) {
      a.bite(x);
    }
  }
  static constexpr void decode(probe::Matrix& v, auto& a) noexcept {
    for (auto& x : v.values) {
      a.bite(x);
    }
  }
};

template <>
struct bite::schema<probe::Variable> {
  using size = bite::size_of<std::optional<std::uint16_t>>;
  static constexpr void encode(const probe::Variable& v, auto& a) noexcept {
    a.bite(v.value);
  }
  static constexpr void decode(probe::Variable& v, auto& a) noexcept {
    a.bite(v.value);
  }
};

template <>
struct bite::schema<probe::Unbounded> {
  using size = bite::unbounded_size;
  static constexpr void encode(const probe::Unbounded& v, auto& a) noexcept {
    if (v.count > v.values.size()) {
      a.fail();
      return;
    }
    a.bite(v.count);
    for (std::size_t i = 0; i < v.count; ++i) {
      a.bite(v.values[i]);
    }
  }
  static constexpr void decode(probe::Unbounded& v, auto& a) noexcept {
    std::uint8_t n{};
    if (!a.bite(n)) {
      return;
    }
    if (n > v.values.size()) {
      a.fail();
      return;
    }
    v.count = n;
    for (std::size_t i = 0; i < n; ++i) {
      a.bite(v.values[i]);
    }
  }
};

template <>
struct bite::schema<probe::Immovable> {
  using size = bite::fixed_size<1>;
  static constexpr void encode(const probe::Immovable& v, auto& a) noexcept {
    a.bite(v.value);
  }
  static constexpr void decode(probe::Immovable& v, auto& a) noexcept {
    a.bite(v.value);
  }
};

template <>
struct bite::schema<probe::EncodeOnly> {
  using size = bite::size_of<std::uint16_t>;
  static constexpr void encode(const probe::EncodeOnly& v, auto& a) noexcept {
    a.bite(v.value);
  }
};

template <>
struct bite::schema<probe::TooLarge> {
  using size = bite::bounded_size<1>;
  static constexpr void encode(const probe::TooLarge&, auto& a) noexcept {
    a.bite(std::uint16_t{0x1234}).bite(std::uint8_t{1});
    a.fail();
  }
};
template <>
struct bite::schema<probe::TooSmall> {
  using size = bite::fixed_size<2>;
  static constexpr void encode(const probe::TooSmall&, auto& a) noexcept {
    a.bite(std::uint8_t{1});
  }
};
template <>
struct bite::schema<probe::Zero> {
  using size = bite::fixed_size<0>;
  static constexpr void encode(const probe::Zero& v, auto& a) noexcept {
    if (!v.valid) {
      a.fail();
    }
    a.bite();
  }
  static constexpr void decode(probe::Zero& v, auto& a) noexcept {
    if (a) {
      v.valid = true;
    }
  }
};
template <>
struct bite::schema<probe::BoundedZero> {
  using size = bite::bounded_size<0>;
  static constexpr void encode(const probe::BoundedZero& v, auto& a) noexcept {
    if (!v.valid) {
      a.fail();
    }
    a.bite();
  }
  static constexpr void decode(probe::BoundedZero& v, auto&) noexcept {
    v.valid = true;
  }
};

template <>
struct bite::schema<probe::Competing> {
  using size = bite::bounded_size<1>;
  static constexpr void encode(const probe::Competing& v, auto& a) noexcept {
    a.bite(std::tuple{
        std::uint16_t{7},
        probe::Percent{static_cast<std::uint8_t>(v.invalid ? 101 : 1)}});
    a.fail();
  }
};

template <std::size_t N>
struct bite::schema<probe::LimitChild<N>> {
  using size = bite::bounded_size<N>;
  static constexpr void encode(const probe::LimitChild<N>& v,
                               auto& a) noexcept {
    a.bite(v.value);
  }
  static constexpr void decode(probe::LimitChild<N>& v, auto& a) noexcept {
    if (!a.bite(v.value)) {
      v.observed = a.result().error().code;
      a.fail();
    }
  }
};

template <std::size_t P, std::size_t C>
struct bite::schema<probe::LimitParent<P, C>> {
  using size = bite::bounded_size<P>;
  static constexpr void encode(const probe::LimitParent<P, C>& v,
                               auto& a) noexcept {
    a.bite(v.fields);
  }
  static constexpr void decode(probe::LimitParent<P, C>& v, auto& a) noexcept {
    if (!a.bite(v.fields)) {
      v.observed = a.result().error().code;
      a.fail();
    }
  }
};

template <>
struct bite::schema<probe::Huge> {
  using size = bite::fixed_size<std::numeric_limits<std::size_t>::max()>;
  static constexpr void encode(const probe::Huge&, auto&) noexcept {}
  static constexpr void decode(probe::Huge&, auto&) noexcept {}
};

template <>
struct bite::schema<probe::Stop> {
  using size = bite::fixed_size<2>;
  static constexpr void encode(const probe::Stop& v, auto& a) noexcept {
    a.bite(v.flag, v.following);
  }
  static constexpr void decode(probe::Stop& v, auto& a) noexcept {
    a.bite(v.flag, v.following);
    if (!a.result()) {
      a.fail();
      a.bite(v.following);
    }
  }
};
template <>
struct bite::schema<probe::ShortDecode> {
  using size = bite::fixed_size<2>;
  static constexpr void encode(const probe::ShortDecode& v, auto& a) noexcept {
    a.bite(v.value, std::uint8_t{0});
  }
  static constexpr void decode(probe::ShortDecode& v, auto& a) noexcept {
    a.bite(v.value);
  }
};
template <>
struct bite::schema<probe::LongDecode> {
  using size = bite::bounded_size<1>;
  static constexpr void encode(const probe::LongDecode&, auto& a) noexcept {
    a.bite(std::uint8_t{1});
  }
  static constexpr void decode(probe::LongDecode& v, auto& a) noexcept {
    if (!a.bite(v.value)) {
      v.observed = a.result().error().code;
      a.fail();
    }
  }
};
template <>
struct bite::schema<probe::NestedLimit> {
  using size = bite::bounded_size<1>;
  static constexpr void encode(const probe::NestedLimit&, auto& a) noexcept {
    a.bite(std::uint8_t{0});
  }
  static constexpr void decode(probe::NestedLimit& v, auto& a) noexcept {
    a.bite(v.value);
  }
};
template <>
struct bite::schema<probe::Divergent> {
  using size = bite::unbounded_size;
  static void encode(const probe::Divergent& v, auto& a) noexcept {
    // Deliberately violates the stability contract.
    if (++v.calls == 1) {
      a.bite(std::uint8_t{1});
    } else {
      if (!a.bite(std::uint16_t{0x1234})) {
        v.observed = a.result().error().code;
        a.fail();
      }
    }
  }
};
template <>
struct bite::schema<probe::DivergentParent> {
  using size = bite::bounded_size<1>;
  static void encode(const probe::DivergentParent& v, auto& a) noexcept {
    a.bite(v.child);
  }
};
template <>
struct bite::schema<probe::External> {
  static constexpr auto fields(auto& v) noexcept { return std::tie(v.member); }
};
template <>
struct bite::schema<probe::SizeReferenceChild> {
  using size = bite::size_of<probe::SizeReferenceParent>;
  static constexpr void encode(const probe::SizeReferenceChild& v,
                               auto& a) noexcept {
    a.bite(v.value);
  }
  static constexpr void decode(probe::SizeReferenceChild& v, auto& a) noexcept {
    a.bite(v.value);
  }
};
template <>
struct bite::schema<probe::SizeReferenceParent> {
  using size = bite::fixed_size<2>;
  static constexpr void encode(const probe::SizeReferenceParent& v,
                               auto& a) noexcept {
    a.bite(probe::SizeReferenceChild{v.value});
  }
  static constexpr void decode(probe::SizeReferenceParent& v,
                               auto& a) noexcept {
    probe::SizeReferenceChild child{};
    if (a.bite(child)) {
      v.value = child.value;
    }
  }
};
template <>
struct bite::schema<probe::MissingSize> {
  static void encode(const probe::MissingSize&, auto&) noexcept {}
};
template <>
struct bite::schema<probe::InvalidSize> {
  using size = int;
  static void encode(const probe::InvalidSize&, auto&) noexcept {}
};
template <>
struct bite::schema<probe::WrongReturn> {
  using size = bite::fixed_size<0>;
  static auto encode(const probe::WrongReturn&, auto&) noexcept -> int {
    return 0;
  }
};
template <>
struct bite::schema<probe::ThrowingEncode> {
  using size = bite::fixed_size<0>;
  static void encode(const probe::ThrowingEncode&, auto&) {}
};
template <>
struct bite::schema<probe::ThrowingDecode> {
  using size = bite::fixed_size<0>;
  static void encode(const probe::ThrowingDecode&, auto&) noexcept {}
  static void decode(probe::ThrowingDecode&, auto&) {}
};
template <>
struct bite::schema<probe::SizeSelf> {
  using size = bite::size_of<probe::SizeSelf>;
  static void encode(const probe::SizeSelf&, auto&) noexcept {}
};
template <>
struct bite::schema<probe::SizeA> {
  using size = bite::size_of<std::tuple<probe::SizeB>>;
  static void encode(const probe::SizeA&, auto&) noexcept {}
};
template <>
struct bite::schema<probe::SizeB> {
  using size = bite::size_of<std::optional<probe::SizeA>>;
  static void encode(const probe::SizeB&, auto&) noexcept {}
};
template <>
struct bite::schema<probe::SizeThroughFields> {
  using size = bite::size_of<probe::SizeField>;
  static void encode(const probe::SizeThroughFields&, auto&) noexcept {}
};
template <>
struct bite::schema<probe::ConflictingFields> {
  using size = bite::fixed_size<0>;
  static auto fields(auto&) noexcept { return std::tuple{}; }
  static void encode(const probe::ConflictingFields&, auto&) noexcept {}
};
template <>
struct bite::schema<probe::ConflictingMember> {
  using size = bite::fixed_size<0>;
  static void encode(const probe::ConflictingMember&, auto&) noexcept {}
};

namespace probe {

static_assert(bite::encodable<Angle> && bite::decodable<Angle>);
static_assert(bite::fixed_encoded_size_v<Angle> == 4);
static_assert(bite::max_encoded_size_v<Variable> == 3);
static_assert(!bite::is_fixed_size_v<Variable>);
static_assert(bite::encodable<Unbounded> && bite::decodable<Unbounded>);
static_assert(!bite::is_bounded_size_v<Unbounded>);
static_assert(bite::decodable_into<Immovable> && !bite::decodable<Immovable>);
static_assert(bite::encodable<EncodeOnly> && !bite::decodable_into<EncodeOnly>);
static_assert(bite::decodable<External>);
static_assert(!bite::encodable<MissingSize>);
static_assert(!bite::encodable<InvalidSize>);
static_assert(!bite::encodable<WrongReturn>);
static_assert(!bite::encodable<ThrowingEncode>);
static_assert(bite::encodable<ThrowingDecode> &&
              !bite::decodable_into<ThrowingDecode>);
static_assert(!bite::encodable<SizeSelf>);
static_assert(!bite::encodable<SizeA> && !bite::encodable<SizeB>);
static_assert(!bite::encodable<SizeThroughFields>);
static_assert(!bite::encodable<ConflictingFields>);
static_assert(!bite::encodable<ConflictingMember>);

template <class A, class T>
concept accepts = requires(A& a, T&& value) { a.bite(std::forward<T>(value)); };
using D = bite::detail::decode_archive<Angle>;
using E = bite::detail::encode_archive<Angle>;
using InvalidSizeOperand = std::tuple<Huge, std::uint8_t>;
static_assert(!bite::encodable<InvalidSizeOperand>);
static_assert(!accepts<E, InvalidSizeOperand&>);
static_assert(!accepts<D, InvalidSizeOperand&>);
static_assert(bite::fixed_encoded_size_v<BoundedZero> == 0);
static_assert(
    bite::detail::validated_size_info_v<BoundedZero>.needs_validation);
static_assert(accepts<D, std::uint16_t&>);
static_assert(!accepts<D, const std::uint16_t&>);
static_assert(!accepts<D, volatile std::uint16_t&>);
static_assert(!accepts<D, std::uint16_t>);
static_assert(!accepts<D, std::span<std::uint16_t>&>);
static_assert(!accepts<D, std::tuple<std::span<std::uint16_t>>&>);
static_assert(!accepts<D, Angle&>);
static_assert(accepts<E, std::uint16_t>);
static_assert(!accepts<E, volatile std::uint16_t&>);
static_assert(!accepts<E, Angle>);
static_assert(!std::is_copy_constructible_v<E> &&
              !std::is_move_constructible_v<E>);
static_assert(!std::is_copy_constructible_v<D> &&
              !std::is_move_constructible_v<D>);

template <class T>
constexpr auto round_trip(const T& value) -> bool {
  std::array<std::byte, 256> bytes{};
  const auto measured = bite::encoded_size(value);
  const auto encoded = bite::encode(value, bytes);
  if (!encoded || measured != encoded) {
    return false;
  }
  const auto decoded = bite::decode<T>(std::span{bytes}.first(*encoded));
  if (!decoded) {
    return false;
  }
  std::array<std::byte, 256> other{};
  return bite::encode(*decoded, other) == encoded && bytes == other;
}

constexpr auto normal() -> bool {
  Matrix matrix{};
  matrix.values[63] = 0x1234;
  std::array<std::byte, 4> bytes{};
  const auto encoded = bite::encode(Angle{1.0F}, bytes);
  const auto reference = bite::decode<float>(bytes);
  Immovable immovable{0};
  const std::array one{std::byte{42}};
  return encoded == 4 && reference && *reference == 1.0F &&
         round_trip(Angle{-2.0F}) && round_trip(Percent{100}) &&
         round_trip(Duration{std::chrono::milliseconds{-12345}}) &&
         round_trip(Triple{1, 0x1234, true}) && round_trip(matrix) &&
         round_trip(Variable{}) && round_trip(Variable{42}) &&
         round_trip(Zero{true}) && round_trip(SizeReferenceParent{0x1234}) &&
         round_trip(Unbounded{3, {1, 2, 3, 4}}) &&
         round_trip(std::tuple{External{{Angle{2.0F}, Percent{4}}},
                               std::optional<Angle>{Angle{3.0F}},
                               std::variant<bool, Angle>{Angle{4.0F}}}) &&
         bite::decode_into(one, immovable) && immovable.value == 42;
}

template <class T>
constexpr auto rejects_before_write(const T& value, bite::error expected)
    -> bool {
  std::array<std::byte, 32> bytes{};
  bytes.fill(std::byte{0xA5});
  const auto before = bytes;
  const auto measured = bite::encoded_size(value);
  const auto encoded = bite::encode(value, bytes);
  return !measured && measured.error() == expected && !encoded &&
         encoded.error() == expected && bytes == before;
}

constexpr auto invalid() -> bool {
  using enum bite::error_code;
  const std::array percentages{Percent{1}, Percent{101}, Percent{2}};
  const std::array bad{TooLarge{}, TooLarge{}};
  const std::array zeroes{Zero{true}, Zero{false}};
  return rejects_before_write(Percent{101}, {invalid_value, 0}) &&
         rejects_before_write(std::tuple{std::uint8_t{7}, TooLarge{}},
                              {custom_size_mismatch, 2}) &&
         rejects_before_write(TooSmall{}, {custom_size_mismatch, 1}) &&
         rejects_before_write(std::span{percentages}.subspan(0),
                              {invalid_value, 3}) &&
         rejects_before_write(std::span{bad}.subspan(0),
                              {custom_size_mismatch, 3}) &&
         rejects_before_write(Zero{false}, {invalid_value, 0}) &&
         rejects_before_write(std::span{zeroes}.subspan(0),
                              {invalid_value, 2}) &&
         rejects_before_write(std::optional<Percent>{Percent{101}},
                              {invalid_value, 1}) &&
         rejects_before_write(std::variant<bool, Percent>{Percent{101}},
                              {invalid_value, 1});
}

constexpr auto decode_errors() -> bool {
  using enum bite::error_code;
  std::array bytes{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
  std::tuple<std::uint8_t, LongDecode, std::uint8_t> long_value{0, {}, 99};
  const auto too_long = bite::decode_into(bytes, long_value);
  if (too_long || too_long.error() != bite::error{custom_size_mismatch, 2} ||
      std::get<0>(long_value) != 1 || std::get<1>(long_value).value != 0x9876 ||
      std::get<1>(long_value).observed != custom_size_mismatch ||
      std::get<2>(long_value) != 99) {
    return false;
  }
  ShortDecode short_value{};
  const auto too_short = bite::decode_into(bytes, short_value);
  if (too_short || too_short.error() != bite::error{custom_size_mismatch, 1} ||
      short_value.value != 1) {
    return false;
  }
  Stop stop{};
  const auto stopped = bite::decode_into(std::span{bytes}.subspan(1, 2), stop);
  if (stopped || stopped.error() != bite::error{invalid_bool, 0} ||
      stop.following != 99) {
    return false;
  }
  Percent percent{42};
  const std::array bad{std::byte{101}};
  const auto bad_value = bite::decode_into(bad, percent);
  if (bad_value || bad_value.error() != bite::error{invalid_value, 1} ||
      percent.value != 42) {
    return false;
  }
  NestedLimit nested{};
  const auto limited = bite::decode_into(bytes, nested);
  if (limited || limited.error() != bite::error{custom_size_mismatch, 1} ||
      !nested.value || nested.value->observed != custom_size_mismatch) {
    return false;
  }
  Angle angle{};
  const auto truncated = bite::decode_into(std::span{bytes}.first<2>(), angle);
  return !truncated && truncated.error() == bite::error{unexpected_end, 2};
}

constexpr auto sequence_errors() -> bool {
  using enum bite::error_code;
  const std::array bytes{std::byte{3}, std::byte{0}, std::byte{1},
                         std::byte{101}, std::byte{2}};
  std::array values{Percent{42}, Percent{42}, Percent{42}};
  auto view = std::span{values}.subspan(0);
  const auto failed = bite::decode_into(bytes, view);
  if (failed || failed.error() != bite::error{invalid_value, 4} ||
      values[0].value != 1 || values[1].value != 42 || values[2].value != 42) {
    return false;
  }
  std::variant<bool, LongDecode> target{};
  const std::array variant_bytes{std::byte{1}, std::byte{2}, std::byte{3}};
  const auto limited = bite::decode_into(variant_bytes, target);
  return !limited && limited.error() == bite::error{custom_size_mismatch, 2} &&
         target.index() == 1 && std::get<1>(target).value == 0x9876 &&
         std::get<1>(target).observed == custom_size_mismatch;
}

auto vector_errors() -> bool {
#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
  std::inplace_vector<Percent, 3> values;
  static_cast<void>(values.try_emplace_back(Percent{1}));
  static_cast<void>(values.try_emplace_back(Percent{101}));
  static_cast<void>(values.try_emplace_back(Percent{2}));
  if (!rejects_before_write(values, {bite::error_code::invalid_value, 3})) {
    return false;
  }
  const std::array bytes{std::byte{3}, std::byte{0}, std::byte{1},
                         std::byte{101}, std::byte{2}};
  std::inplace_vector<Percent, 3> target;
  const auto failed = bite::decode_into(bytes, target);
  return !failed &&
         failed.error() == bite::error{bite::error_code::invalid_value, 4} &&
         target.size() == 3 && target[0].value == 1 && target[1].value == 0 &&
         target[2].value == 0;
#else
  return true;
#endif
}

// Parent starts after the leading byte; child starts after another byte.
// The physical buffer, parent and child limits compete at absolute offsets.
template <std::size_t P, std::size_t C>
constexpr auto boundary_case(std::size_t length, bite::error expected) -> bool {
  using Parent = LimitParent<P, C>;
  std::tuple<std::uint8_t, Parent, std::uint8_t> target{0, {}, 99};
  const std::array bytes{std::byte{1}, std::byte{2}, std::byte{3},
                         std::byte{4}, std::byte{5}, std::byte{6}};
  const auto result = bite::decode_into(std::span{bytes}.first(length), target);
  const auto& parent = std::get<1>(target);
  const auto& child = std::get<1>(parent.fields);
  return !result && result.error() == expected && std::get<0>(target) == 1 &&
         std::get<0>(parent.fields) == 2 && child.value == 0x98765432 &&
         child.observed == expected.code && parent.observed == expected.code &&
         std::get<2>(target) == 99;
}

constexpr auto additional_contracts() -> bool {
  using enum bite::error_code;
  const std::array zeroes{BoundedZero{true}, BoundedZero{false}};
  return round_trip(BoundedZero{true}) &&
         rejects_before_write(BoundedZero{false}, {invalid_value, 0}) &&
         rejects_before_write(std::span{zeroes}.subspan(0),
                              {invalid_value, 2}) &&
         rejects_before_write(Competing{true}, {invalid_value, 2}) &&
         rejects_before_write(Competing{false}, {custom_size_mismatch, 1}) &&
         boundary_case<2, 3>(6, {custom_size_mismatch, 3}) &&
         boundary_case<4, 1>(6, {custom_size_mismatch, 3}) &&
         boundary_case<2, 1>(6, {custom_size_mismatch, 3}) &&
         boundary_case<2, 1>(3, {custom_size_mismatch, 3}) &&
         boundary_case<4, 3>(3, {unexpected_end, 3}) &&
         boundary_case<4, 3>(5, {custom_size_mismatch, 5}) &&
         boundary_case<4, 3>(4, {unexpected_end, 4});
}

// Public cursor API is still an ordinary physical cursor. Its copy must
// retain independent offsets, and failure must not advance either cursor.
constexpr auto cursor_contract() -> bool {
  std::array<std::byte, 2> bytes{};
  constexpr std::array one{std::byte{42}};
  bite::writer w{bytes};
  auto copy = w;
  if (!w.write(one) || copy.offset() != 0 || w.remaining() != 1) {
    return false;
  }
  const auto bad = w.write(bytes);
  bite::reader r{bytes};
  auto other = r;
  const auto read = r.read(1);
  const auto short_read = r.read(2);
  return !bad &&
         bad.error() == bite::error{bite::error_code::buffer_too_small, 2} &&
         w.offset() == 1 && read && (*read)[0] == one[0] && !short_read &&
         short_read.error() ==
             bite::error{bite::error_code::unexpected_end, 2} &&
         r.offset() == 1 && other.offset() == 0;
}

constexpr auto overflow() -> bool {
  auto offset = std::numeric_limits<std::size_t>::max();
  const auto result = bite::detail::measure_value<false>(Percent{1}, offset);
  return !result &&
         result.error() ==
             bite::error{bite::error_code::size_overflow, offset} &&
         offset == std::numeric_limits<std::size_t>::max();
}

static_assert(normal());
static_assert(invalid());
static_assert(decode_errors());
static_assert(sequence_errors());
static_assert(overflow());
static_assert(additional_contracts());
static_assert(cursor_contract());

// Exercise physical-first and equal-end failure during real encoding,
// after Counting has succeeded. No write may cross the effective limit.
auto divergent_boundaries() -> bool {
  using enum bite::error_code;
  std::array<std::byte, 2> bytes{};
  bytes.fill(std::byte{0xA5});
  const Divergent physical{};
  const auto short_result = bite::encode(physical, std::span{bytes}.first(1));
  if (short_result ||
      short_result.error() != bite::error{buffer_too_small, 1} ||
      physical.observed != buffer_too_small ||
      bytes != std::array{std::byte{0xA5}, std::byte{0xA5}}) {
    return false;
  }
  const DivergentParent equal{};
  const auto tied_result = bite::encode(equal, std::span{bytes}.first(1));
  return !tied_result &&
         tied_result.error() == bite::error{custom_size_mismatch, 1} &&
         equal.child.observed == custom_size_mismatch &&
         bytes == std::array{std::byte{0xA5}, std::byte{0xA5}};
}

auto divergence() -> bool {
  std::array<std::byte, 8> bytes{};
  bytes.fill(std::byte{0xA5});
  const std::tuple source{std::uint8_t{7}, DivergentParent{}, std::uint8_t{8}};
  const auto result = bite::encode(source, bytes);
  if (result ||
      result.error() !=
          bite::error{bite::error_code::custom_size_mismatch, 2} ||
      bytes[0] != std::byte{7} ||
      std::get<1>(source).child.observed !=
          bite::error_code::custom_size_mismatch) {
    return false;
  }
  for (std::size_t i = 1; i < bytes.size(); ++i) {
    if (bytes[i] != std::byte{0xA5}) {
      return false;
    }
  }
  return true;
}

}  // namespace probe

auto main() -> int {
  return probe::normal() && probe::invalid() && probe::decode_errors() &&
                 probe::sequence_errors() && probe::vector_errors() &&
                 probe::overflow() && probe::additional_contracts() &&
                 probe::cursor_contract() && probe::divergent_boundaries() &&
                 probe::divergence()
             ? 0
             : 1;
}
