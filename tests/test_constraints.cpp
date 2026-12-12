#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "test_types.hpp"

namespace {

template <class T>
concept can_encode = requires(const T& value, std::span<std::byte> output) {
  bite::encode<T>(value, output);
};

template <class T>
concept can_decode =
    requires(std::span<const std::byte> input) { bite::decode<T>(input); };

template <class T>
concept can_decode_into = requires(std::span<const std::byte> input, T& value) {
  bite::decode_into<T>(input, value);
};

template <class T>
concept has_size = requires { bite::fixed_encoded_size_v<T>; };

template <class T>
concept has_max_size = requires { bite::max_encoded_size_v<T>; };

template <class T>
concept can_calculate_size =
    requires(const T& value) { bite::encoded_size<T>(value); };

template <class T>
consteval auto fixed_size_apis() -> bool {
  static_assert(bite::is_fixed_size_v<T>);
  static_assert(bite::is_bounded_size_v<T>);
  static_assert(has_size<T>);
  static_assert(has_max_size<T>);
  static_assert(can_calculate_size<T>);
  static_assert(bite::fixed_encoded_size_v<T> == bite::max_encoded_size_v<T>);
  static_assert(noexcept(bite::encoded_size<T>(std::declval<const T&>())));
  static_assert(
      std::same_as<decltype(bite::encoded_size<T>(std::declval<const T&>())),
                   std::expected<std::size_t, bite::error>>);
  return true;
}

template <class T>
consteval auto rejected() -> bool {
  static_assert(!bite::encodable<T>);
  static_assert(!bite::decodable<T>);
  static_assert(!bite::decodable_into<T>);
  static_assert(!can_decode_into<T>);
  static_assert(!can_encode<T>);
  static_assert(!can_decode<T>);
  static_assert(!has_size<T>);
  static_assert(!bite::is_fixed_size_v<T>);
  static_assert(!bite::is_bounded_size_v<T>);
  static_assert(!has_max_size<T>);
  static_assert(!can_calculate_size<T>);
  return true;
}

template <class T>
consteval auto encode_only() -> bool {
  static_assert(bite::encodable<T>);
  static_assert(!bite::decodable<T>);
  static_assert(can_encode<T>);
  static_assert(!can_decode<T>);
  static_assert(fixed_size_apis<T>());
  return true;
}

template <class T>
consteval auto supported() -> bool {
  static_assert(bite::encodable<T>);
  static_assert(bite::decodable<T>);
  static_assert(bite::decodable_into<T>);
  static_assert(can_decode_into<T>);
  static_assert(can_encode<T>);
  static_assert(can_decode<T>);
  static_assert(fixed_size_apis<T>());
  return true;
}

template <class T>
consteval auto into_only() -> bool {
  static_assert(encode_only<T>());
  static_assert(bite::decodable_into<T>);
  static_assert(can_decode_into<T>);
  return true;
}

template <class T>
consteval auto read_only() -> bool {
  static_assert(encode_only<T>());
  static_assert(!bite::decodable_into<T>);
  static_assert(!can_decode_into<T>);
  return true;
}

struct Empty {
  constexpr auto bite_fields(this auto&) noexcept { return std::tuple{}; }
};

struct ValueTuple {
  int value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::make_tuple(self.value);
  }
};

struct PairFields {
  int first{};
  int second{};
  constexpr auto bite_fields(this auto& self) noexcept {
    using Ref = decltype((self.first));
    return std::pair<Ref, Ref>{self.first, self.second};
  }
};

struct NonTuple {
  auto bite_fields() const noexcept -> int;
};

struct TupleReference {
  auto bite_fields() noexcept -> std::tuple<int&>&;
  auto bite_fields() const noexcept -> const std::tuple<const int&>&;
};

struct ConstTupleValue {
  auto bite_fields() noexcept -> const std::tuple<int&>;
  auto bite_fields() const noexcept -> const std::tuple<const int&>;
};

struct RvalueField {
  auto bite_fields() noexcept -> std::tuple<int&&>;
  auto bite_fields() const noexcept -> std::tuple<const int&&>;
};

struct ConstMutableField {
  auto bite_fields() noexcept -> std::tuple<const int&>;
  auto bite_fields() const noexcept -> std::tuple<const int&>;
};

struct MutableConstField {
  auto bite_fields() noexcept -> std::tuple<int&>;
  auto bite_fields() const noexcept -> std::tuple<int&>;
};

struct VolatileField {
  auto bite_fields() noexcept -> std::tuple<volatile int&>;
  auto bite_fields() const noexcept -> std::tuple<const volatile int&>;
};

struct VolatileConstField {
  auto bite_fields() noexcept -> std::tuple<int&>;
  auto bite_fields() const noexcept -> std::tuple<const volatile int&>;
};

struct DifferentCount {
  auto bite_fields() noexcept -> std::tuple<int&>;
  auto bite_fields() const noexcept -> std::tuple<>;
};

struct DifferentType {
  auto bite_fields() noexcept -> std::tuple<int&>;
  auto bite_fields() const noexcept -> std::tuple<const unsigned int&>;
};

struct DifferentOrder {
  auto bite_fields() noexcept -> std::tuple<int&, bool&>;
  auto bite_fields() const noexcept -> std::tuple<const bool&, const int&>;
};

struct MutableOnly {
  auto bite_fields() noexcept -> std::tuple<int&>;
};

struct ThrowingMutableFields {
  auto bite_fields() -> std::tuple<int&>;
  auto bite_fields() const noexcept -> std::tuple<const int&>;
};

struct ThrowingConstFields {
  auto bite_fields() noexcept -> std::tuple<int&>;
  auto bite_fields() const -> std::tuple<const int&>;
};

struct UnsupportedField {
  int* value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct NestedInvalid {
  ValueTuple value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct Incomplete;

struct IncompleteField {
  auto bite_fields() noexcept -> std::tuple<Incomplete&>;
  auto bite_fields() const noexcept -> std::tuple<const Incomplete&>;
};

struct Recursive {
  auto bite_fields() noexcept -> std::tuple<Recursive&>;
  auto bite_fields() const noexcept -> std::tuple<const Recursive&>;
};

struct RecursiveArray {
  auto bite_fields() noexcept -> std::tuple<RecursiveArray (&)[1]>;
  auto bite_fields() const noexcept -> std::tuple<const RecursiveArray (&)[1]>;
};

struct MutualB;
struct MutualA {
  auto bite_fields() noexcept -> std::tuple<MutualB&>;
  auto bite_fields() const noexcept -> std::tuple<const MutualB&>;
};
struct MutualB {
  auto bite_fields() noexcept -> std::tuple<MutualA&>;
  auto bite_fields() const noexcept -> std::tuple<const MutualA&>;
};

enum class BoolEnum : bool { off, on };
enum LooseEnum { loose_zero, loose_one };
enum FixedEnum : std::uint8_t { fixed_zero, fixed_one };
enum class ScopedEnum { zero, one };

struct LooseEnumField {
  LooseEnum value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

// The object contains only one child; listing it twice doubles the schema's
// wire size without doubling the object size. These synthetic schemas are
// queried at compile time only, never encoded or decoded.
template <std::size_t N>
struct RepeatedField {
  RepeatedField<N - 1> child;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.child, self.child);
  }
};

template <>
struct RepeatedField<0> {
  std::uint8_t value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

constexpr auto size_max = std::numeric_limits<std::size_t>::max();
constexpr auto size_digits = std::numeric_limits<std::size_t>::digits;
using HalfRangeSchema = RepeatedField<size_digits - 1>;
using OverflowSchema = RepeatedField<size_digits>;

static_assert(bite::detail::checked_add(0, 0) == 0);
static_assert(bite::detail::checked_add(size_max, 0) == size_max);
static_assert(!bite::detail::checked_add(size_max, 1));
static_assert(bite::detail::checked_add(size_max - 1, 1) == size_max);
static_assert(bite::detail::checked_multiply(size_max, 1) == size_max);
static_assert(!bite::detail::checked_multiply(size_max, 2));
static_assert(bite::detail::checked_multiply(0, size_max) == 0);
static_assert(bite::detail::checked_multiply(size_max, 0) == 0);
static_assert(bite::detail::checked_multiply(size_max / 2, 2) == size_max - 1);
static_assert(!bite::detail::checked_multiply(size_max / 2 + 1, 2));

static_assert(supported<HalfRangeSchema>());
static_assert(bite::fixed_encoded_size_v<HalfRangeSchema> == size_max / 2 + 1);
static_assert(rejected<OverflowSchema>());
static_assert(rejected<HalfRangeSchema[2]>());
static_assert(rejected<OverflowSchema[1]>());
static_assert(rejected<std::array<HalfRangeSchema[2], 0>>());
static_assert(rejected<std::array<HalfRangeSchema, 2>>());
static_assert(rejected<std::tuple<HalfRangeSchema, HalfRangeSchema>>());
static_assert(rejected<std::array<OverflowSchema, 0>>());
static_assert(rejected<std::tuple<std::uint8_t, OverflowSchema>>());
static_assert(supported<std::array<HalfRangeSchema, 0>>());
static_assert(bite::fixed_encoded_size_v<std::array<HalfRangeSchema, 0>> == 0);
static_assert(bite::fixed_encoded_size_v<std::array<Empty, 2>> == 0);
static_assert(fixed_size_apis<std::array<Empty, 2>>());
static_assert(bite::max_encoded_size_v<HalfRangeSchema> == size_max / 2 + 1);

using bite::detail::add_sizes;
using bite::detail::multiply_size;
using bite::detail::size_info;
using bite::detail::size_kind;
using bite::detail::sum_sizes;

// Exercise classification propagation without adding any variable-size codec.
constexpr size_info fixed{size_kind::fixed, 3};
constexpr size_info bounded{size_kind::bounded, 5};
constexpr size_info unbounded{size_kind::unbounded, 0};
constexpr size_info invalid{};

// A finite subtotal may overflow, but an unbounded aggregate has no
// finite maximum to compute. Invalid immediate children still dominate.
constexpr auto unbounded_sum_order_independent() -> bool {
  constexpr size_info huge{size_kind::bounded, size_max, true};
  constexpr std::array permutations{
      std::array{huge, fixed, unbounded}, std::array{huge, unbounded, fixed},
      std::array{fixed, huge, unbounded}, std::array{fixed, unbounded, huge},
      std::array{unbounded, huge, fixed}, std::array{unbounded, fixed, huge}};
  for (const auto& elements : permutations) {
    const auto info = sum_sizes(elements);
    if (info.kind != size_kind::unbounded || info.max_size != 0 ||
        !info.needs_validation) {
      return false;
    }
  }
  return true;
}

static_assert(unbounded_sum_order_independent());
constexpr auto bounded_sum_order_independent() -> bool {
  constexpr size_info huge{size_kind::fixed, size_max};
  constexpr size_info variable{size_kind::bounded, 1, true};
  constexpr std::array permutations{
      std::array{huge, fixed, variable}, std::array{huge, variable, fixed},
      std::array{fixed, huge, variable}, std::array{fixed, variable, huge},
      std::array{variable, huge, fixed}, std::array{variable, fixed, huge}};
  for (const auto& elements : permutations) {
    const auto info = sum_sizes(elements);
    if (info.kind != size_kind::unbounded || !info.needs_validation) {
      return false;
    }
  }
  return true;
}

static_assert(bounded_sum_order_independent());
static_assert(sum_sizes(std::array{unbounded, invalid}).kind ==
              size_kind::invalid);
static_assert(sum_sizes(std::array{invalid, unbounded}).kind ==
              size_kind::invalid);
static_assert(sum_sizes(std::array{size_info{size_kind::fixed, size_max}, fixed,
                                   invalid, unbounded})
                  .kind == size_kind::invalid);
static_assert(sum_sizes(std::array{size_info{size_kind::bounded, size_max},
                                   fixed})
                  .kind == size_kind::unbounded);
static_assert(sum_sizes(std::array{fixed, bounded}).max_size == 8);
static_assert(sum_sizes(std::array{fixed, bounded}).kind == size_kind::bounded);
static_assert(sum_sizes({}).kind == size_kind::fixed);
static_assert(sum_sizes({}).max_size == 0);
static_assert(add_sizes(unbounded, fixed).kind == size_kind::unbounded);
static_assert(add_sizes(invalid, unbounded).kind == size_kind::invalid);
static_assert(add_sizes({size_kind::fixed, 1}, {size_kind::unbounded, 0, true})
                  .needs_validation);
static_assert(add_sizes(fixed, fixed).kind == size_kind::fixed);
static_assert(add_sizes(fixed, fixed).max_size == 6);
static_assert(add_sizes(fixed, bounded).kind == size_kind::bounded);
static_assert(add_sizes(bounded, fixed).max_size == 8);
static_assert(add_sizes(bounded, bounded).max_size == 10);
static_assert(add_sizes(fixed, unbounded).kind == size_kind::unbounded);
static_assert(add_sizes(unbounded, invalid).kind == size_kind::invalid);
static_assert(add_sizes({size_kind::fixed, size_max}, fixed).kind ==
              size_kind::invalid);
static_assert(add_sizes({size_kind::bounded, size_max}, fixed).kind ==
              size_kind::unbounded);
static_assert(multiply_size(fixed, 2).kind == size_kind::fixed);
static_assert(multiply_size(fixed, 2).max_size == 6);
static_assert(multiply_size(bounded, 2).kind == size_kind::bounded);
static_assert(multiply_size(bounded, 2).max_size == 10);
static_assert(multiply_size(unbounded, 2).kind == size_kind::unbounded);
static_assert(multiply_size(unbounded, 0).kind == size_kind::fixed);
static_assert(multiply_size(unbounded, 0).max_size == 0);
static_assert(multiply_size(bounded, 0).kind == size_kind::fixed);
static_assert(multiply_size(invalid, 0).kind == size_kind::invalid);
static_assert(multiply_size({size_kind::bounded, size_max}, 2).kind ==
              size_kind::unbounded);

static_assert(supported<FixedEnum>());
static_assert(supported<ScopedEnum>());
static_assert(supported<std::byte>());
static_assert(rejected<LooseEnum>());
static_assert(rejected<LooseEnumField>());
static_assert(rejected<std::array<LooseEnum, 0>>());
static_assert(rejected<std::tuple<LooseEnum>>());

struct NoDefault {
  std::uint16_t value;
  constexpr explicit NoDefault(std::uint16_t v) noexcept : value(v) {}
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct ThrowingDefault {
  int value{};
  ThrowingDefault() noexcept(false) {}
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct ThrowingInitializer {
  static auto initialize() noexcept(false) -> int { return 0; }
  int value = initialize();
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct ThrowingMove {
  int value{};
  ThrowingMove() noexcept = default;
  ThrowingMove(ThrowingMove&& other) noexcept(false) : value(other.value) {}
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct ThrowingDestructor {
  int value{};
  ~ThrowingDestructor() noexcept(false) {}
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct Immovable {
  std::uint16_t value;
  constexpr explicit Immovable(std::uint16_t v) noexcept : value(v) {}
  Immovable(const Immovable&) = delete;
  Immovable(Immovable&&) = delete;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

// Its field needs neither independent default construction nor moving:
// the parent creates it directly in its own non-throwing constructors.
struct NestedImmovable {
  Immovable field{0};
  constexpr NestedImmovable() noexcept = default;
  constexpr NestedImmovable(NestedImmovable&& other) noexcept
      : field(other.field.value) {}
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.field);
  }
};

struct DefaultImmovable {
  int value{};
  DefaultImmovable() noexcept = default;
  DefaultImmovable(const DefaultImmovable&) = delete;
  DefaultImmovable(DefaultImmovable&&) = delete;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct DeletedDestructor {
  int value{};
  ~DeletedDestructor() = delete;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct NestedReadOnly {
  std::tuple<const std::uint16_t> field{0x1234};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.field);
  }
};

struct CopyOnly {
  std::uint16_t value{};
  constexpr CopyOnly() noexcept = default;
  constexpr CopyOnly(const CopyOnly&) noexcept = default;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct ExplicitMove {
  std::uint16_t value{};
  constexpr ExplicitMove() noexcept = default;
  constexpr explicit ExplicitMove(ExplicitMove&&) noexcept = default;
  auto operator=(ExplicitMove&&) -> ExplicitMove& = delete;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

static_assert(supported<bool>());
static_assert(supported<std::bitset<0>>());
static_assert(supported<std::bitset<1>>());
static_assert(supported<std::bitset<65>>());
static_assert(supported<std::bitset<128>>());
static_assert(supported<std::array<std::bitset<10>, 2>>());
static_assert(supported<std::tuple<std::bitset<0>, std::bitset<65>>>());
static_assert(read_only<const std::bitset<10>>());
static_assert(read_only<std::bitset<10>&>());
static_assert(read_only<std::array<const std::bitset<10>, 1>>());
static_assert(rejected<volatile std::bitset<10>>());
static_assert(rejected<std::tuple<std::bitset<10>&>>());
static_assert(rejected<std::array<volatile std::bitset<10>, 0>>());
static_assert(rejected<std::bitset<10>::reference>());
static_assert(supported<std::int8_t>());
static_assert(supported<std::uint16_t>());
static_assert(supported<std::int32_t>());
static_assert(supported<std::uint64_t>());
static_assert(supported<float>());
static_assert(supported<double>());
static_assert(supported<bite_test::Mode>());
static_assert(supported<bite_test::RobotState>());
static_assert(supported<bite_test::RawArrayPacket>());
static_assert(supported<std::array<std::uint16_t[2], 2>>());
static_assert(supported<std::array<std::monostate[2], 1>>());
static_assert(into_only<std::uint16_t[3]>());
static_assert(read_only<const std::uint16_t[3]>());
static_assert(read_only<const std::uint16_t (&)[3]>());
static_assert(into_only<std::uint16_t[2][3]>());
static_assert(into_only<std::monostate[2]>());
static_assert(into_only<NoDefault[2]>());
static_assert(read_only<std::array<const std::uint16_t[2], 1>>());
static_assert(fixed_size_apis<std::pair<std::uint16_t[2], bool>>());
static_assert(bite::encodable<std::pair<std::uint16_t[2], bool>>);
static_assert(bite::decodable_into<std::pair<std::uint16_t[2], bool>>);
static_assert(rejected<std::uint16_t[]>());
static_assert(rejected<std::uint16_t[][2]>());
static_assert(rejected<volatile std::uint16_t[2]>());
static_assert(rejected<const volatile std::uint16_t[2][2]>());
static_assert(rejected<int* [2]>());
static_assert(rejected<LooseEnum[2]>());
static_assert(rejected<Incomplete[2]>());
static_assert(rejected<std::array<volatile int[2], 0>>());
static_assert(supported<std::array<bite_test::Position, 2>>());
static_assert(supported<std::tuple<std::uint16_t, bite_test::Padded>>());
static_assert(supported<std::tuple<>>());
static_assert(supported<std::monostate>());
static_assert(supported<std::array<std::monostate, 3>>());
static_assert(supported<std::array<std::byte, 4>>());

// Some standard libraries do not mark pair's default constructor noexcept.
// The public result-construction constraint must remain unchanged.
template <class T>
consteval auto pair_result_constraints() -> bool {
  if constexpr (noexcept(T{})) {
    return supported<T>();
  } else {
    return into_only<T>();
  }
}

static_assert(pair_result_constraints<std::pair<std::uint16_t, bool>>());
static_assert(
    pair_result_constraints<std::pair<std::monostate, std::monostate>>());
static_assert(read_only<std::pair<const std::uint16_t, bool>>());
static_assert(read_only<std::pair<bool, const std::monostate>>());
static_assert(into_only<std::pair<NoDefault, bool>>());
static_assert(into_only<std::pair<ThrowingDefault, bool>>());
static_assert(into_only<std::pair<ThrowingMove, bool>>());
static_assert(rejected<std::pair<int&, bool>>());
static_assert(rejected<std::pair<bool, const int&>>());
static_assert(rejected<std::pair<int&&, bool>>());
static_assert(rejected<std::pair<bool, volatile int>>());
static_assert(rejected<std::pair<volatile int, bool>>());
static_assert(rejected<std::pair<int*, bool>>());
static_assert(rejected<std::pair<LooseEnum, bool>>());
static_assert(rejected<std::pair<HalfRangeSchema, HalfRangeSchema>>());
static_assert(rejected<std::pair<std::monostate, OverflowSchema>>());
static_assert(rejected<std::array<std::pair<int&, bool>, 0>>());
static_assert(rejected<PairFields>());
static_assert(supported<Empty>());
static_assert(supported<NestedImmovable>());
static_assert(supported<CopyOnly>());
static_assert(supported<ExplicitMove>());
static_assert(supported<std::array<Immovable, 0>>());

static_assert(read_only<const std::uint16_t>());
static_assert(read_only<std::uint16_t&>());
static_assert(read_only<const std::uint16_t&>());
static_assert(read_only<std::uint16_t&&>());
static_assert(read_only<const std::uint16_t&&>());
static_assert(read_only<std::array<const std::uint16_t, 1>>());
static_assert(read_only<std::tuple<const std::uint16_t>>());
static_assert(into_only<NoDefault>());
static_assert(into_only<ThrowingDefault>());
static_assert(into_only<ThrowingInitializer>());
static_assert(into_only<ThrowingMove>());
static_assert(into_only<ThrowingDestructor>());
static_assert(into_only<DeletedDestructor>());
static_assert(into_only<Immovable>());
static_assert(into_only<DefaultImmovable>());
static_assert(into_only<std::tuple<DefaultImmovable>>());
static_assert(read_only<NestedReadOnly>());
static_assert(into_only<std::tuple<NoDefault>>());
static_assert(into_only<std::array<ThrowingMove, 1>>());

static_assert(rejected<void>());
static_assert(rejected<std::vector<std::uint16_t>>());
static_assert(rejected<std::string>());
static_assert(rejected<std::wstring_view>());
static_assert(rejected<std::u8string_view>());
static_assert(rejected<std::u16string_view>());
static_assert(rejected<std::u32string_view>());
static_assert(supported<std::array<std::optional<std::uint16_t>, 0>>());
static_assert(
    bite::fixed_encoded_size_v<std::array<std::optional<std::uint16_t>, 0>> ==
    0);
static_assert(rejected<std::tuple<std::uint16_t, std::string>>());
static_assert(rejected<std::optional<int*>>());
static_assert(rejected<std::optional<ValueTuple>>());
static_assert(rejected<std::optional<LooseEnum>>());
static_assert(rejected<std::optional<std::variant<int*, bool>>>());
static_assert(rejected<std::optional<volatile std::uint16_t>>());
static_assert(rejected<std::array<std::optional<int*>, 0>>());
static_assert(rejected<std::optional<OverflowSchema>>());
template <class T>
consteval auto unbounded_size_apis() -> bool {
  static_assert(bite::encodable<T> && can_encode<T> && can_calculate_size<T>);
  static_assert(!bite::is_fixed_size_v<T> && !bite::is_bounded_size_v<T>);
  static_assert(!has_size<T> && !has_max_size<T>);
  static_assert(noexcept(bite::encoded_size(std::declval<const T&>())));
  static_assert(noexcept(bite::encode(std::declval<const T&>(), {})));
  return true;
}

template <class T>
consteval auto unbounded_owned() -> bool {
  static_assert(unbounded_size_apis<T>());
  static_assert(bite::decodable<T> && bite::decodable_into<T>);
  static_assert(can_decode<T> && can_decode_into<T>);
  return true;
}

static_assert(unbounded_owned<std::array<std::optional<HalfRangeSchema>, 2>>());

template <std::size_t N>
struct MaxSizeSchema {
  MaxSizeSchema<N - 1> child;
  std::uint8_t byte{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.child, self.child, self.byte);
  }
};

template <>
struct MaxSizeSchema<0> {
  constexpr auto bite_fields(this auto&) noexcept { return std::tuple{}; }
};

using MaxSchema = MaxSizeSchema<size_digits>;
static_assert(bite::fixed_encoded_size_v<MaxSchema> == size_max);
static_assert(unbounded_owned<std::optional<MaxSchema>>());
static_assert(supported<std::array<std::optional<MaxSchema>, 0>>());
static_assert(
    bite::fixed_encoded_size_v<std::array<std::optional<MaxSchema>, 0>> == 0);
static_assert(unbounded_owned<std::tuple<HalfRangeSchema, HalfRangeSchema,
                                         std::optional<bool>>>());
static_assert(unbounded_owned<std::tuple<std::optional<bool>, HalfRangeSchema,
                                         HalfRangeSchema>>());
using UnboundedPair = std::pair<MaxSchema, std::optional<bool>>;
static_assert(unbounded_size_apis<UnboundedPair>());
static_assert(bite::decodable_into<UnboundedPair>);
static_assert(can_decode_into<UnboundedPair>);
// Preserve the existing standard-library-dependent pair construction rule.
static_assert(bite::decodable<UnboundedPair> == noexcept(UnboundedPair{}));
static_assert(can_decode<UnboundedPair> == noexcept(UnboundedPair{}));
static_assert(rejected<std::tuple<OverflowSchema, std::optional<bool>>>());
static_assert(rejected<std::tuple<std::tuple<HalfRangeSchema, HalfRangeSchema>,
                                  std::optional<bool>>>());

template <class T, std::size_t Max>
consteval auto variable_size_apis() -> bool {
  static_assert(bite::encodable<T>);
  static_assert(can_encode<T>);
  static_assert(!bite::is_fixed_size_v<T>);
  static_assert(bite::is_bounded_size_v<T>);
  static_assert(!has_size<T>);
  static_assert(has_max_size<T>);
  static_assert(bite::max_encoded_size_v<T> == Max);
  static_assert(can_calculate_size<T>);
  static_assert(noexcept(bite::encoded_size<T>(std::declval<const T&>())));
  static_assert(
      std::same_as<decltype(bite::encoded_size<T>(std::declval<const T&>())),
                   std::expected<std::size_t, bite::error>>);
  return true;
}

using OptionalInt = std::optional<std::uint16_t>;
static_assert(variable_size_apis<OptionalInt, 3>());
static_assert(variable_size_apis<const OptionalInt&, 3>());
static_assert(variable_size_apis<OptionalInt&&, 3>());
static_assert(rejected<volatile OptionalInt>());
static_assert(rejected<const volatile OptionalInt&>());
static_assert(bite::decodable<OptionalInt>);
static_assert(bite::decodable_into<OptionalInt>);
static_assert(!bite::decodable_into<const OptionalInt>);
static_assert(!bite::decodable_into<OptionalInt&>);
static_assert(variable_size_apis<std::optional<const std::uint16_t>, 3>());
static_assert(!bite::decodable_into<std::optional<const std::uint16_t>>);
static_assert(!bite::decodable<std::optional<const std::uint16_t>>);
static_assert(variable_size_apis<std::optional<NoDefault>, 3>());
static_assert(variable_size_apis<std::optional<Immovable>, 3>());
static_assert(!bite::decodable_into<std::optional<NoDefault>>);
static_assert(!bite::decodable_into<std::optional<Immovable>>);
static_assert(!bite::decodable_into<std::optional<ThrowingDefault>>);
static_assert(!bite::decodable_into<std::optional<ThrowingInitializer>>);
static_assert(!bite::decodable_into<std::optional<ThrowingDestructor>>);
static_assert(bite::encodable<std::optional<ThrowingDefault>>);
static_assert(bite::encodable<std::optional<ThrowingDestructor>>);
static_assert(bite::decodable_into<std::optional<DefaultImmovable>>);
static_assert(!bite::decodable<std::optional<DefaultImmovable>>);
static_assert(bite::decodable_into<std::optional<ThrowingMove>>);
static_assert(!bite::decodable<std::optional<ThrowingMove>>);
static_assert(!can_decode_into<std::optional<NoDefault>>);
static_assert(can_decode_into<std::optional<DefaultImmovable>>);
static_assert(!can_decode<std::optional<DefaultImmovable>>);
static_assert(supported<std::optional<std::monostate>>());
static_assert(supported<std::optional<Empty>>());
static_assert(supported<std::optional<std::bitset<0>>>());
static_assert(bite::fixed_encoded_size_v<std::optional<Empty>> == 1);
static_assert(variable_size_apis<std::optional<std::optional<Empty>>, 2>());
static_assert(variable_size_apis<OptionalInt[2][2], 12>());
static_assert(bite::decodable_into<OptionalInt[2][2]>);
static_assert(!bite::decodable<OptionalInt[2][2]>);
static_assert(variable_size_apis<std::tuple<OptionalInt, bool>, 4>());
static_assert(variable_size_apis<std::pair<bool, OptionalInt>, 4>());
static_assert(variable_size_apis<std::array<OptionalInt, 2>, 6>());
static_assert(
    variable_size_apis<std::optional<HalfRangeSchema>, size_max / 2 + 2>());
static_assert(noexcept(bite::encode(std::declval<const OptionalInt&>(),
                                    std::span<std::byte>{})));
static_assert(
    noexcept(bite::decode<OptionalInt>(std::span<const std::byte>{})));
static_assert(noexcept(bite::decode_into(std::span<const std::byte>{},
                                         std::declval<OptionalInt&>())));

constexpr auto optional_immovable_encode() -> bool {
  const std::optional<Immovable> value{std::in_place, 0x1234};
  std::array<std::byte, 3> output{};
  const auto size = bite::encoded_size(value);
  const auto result = bite::encode(value, output);
  return size && *size == 3 && result && *result == 3 &&
         output == std::array{std::byte{1}, std::byte{0x34}, std::byte{0x12}};
}

static_assert(optional_immovable_encode());

using FixedVariant = std::variant<std::uint16_t, std::int16_t>;
using VariableVariant = std::variant<std::monostate, std::uint16_t>;
static_assert(supported<FixedVariant>());
static_assert(bite::fixed_encoded_size_v<FixedVariant> == 3);
static_assert(supported<std::variant<std::monostate, Empty>>());
static_assert(bite::fixed_encoded_size_v<std::variant<std::monostate, Empty>> ==
              1);
static_assert(supported<std::variant<std::uint16_t, std::uint16_t>>());
static_assert(variable_size_apis<VariableVariant, 3>());
static_assert(variable_size_apis<const VariableVariant&, 3>());
static_assert(
    variable_size_apis<std::variant<OptionalInt, std::uint16_t>, 4>());
static_assert(variable_size_apis<std::optional<FixedVariant>, 4>());
static_assert(variable_size_apis<std::tuple<bool, VariableVariant>, 4>());
static_assert(variable_size_apis<VariableVariant[2], 6>());
static_assert(supported<std::array<VariableVariant, 0>>());
static_assert(bite::decodable<VariableVariant>);
static_assert(bite::decodable_into<VariableVariant>);
static_assert(!bite::decodable_into<const VariableVariant>);
static_assert(!bite::decodable_into<VariableVariant&>);
static_assert(rejected<volatile VariableVariant>());
static_assert(rejected<std::variant<std::uint16_t, int*>>());
static_assert(rejected<std::variant<std::uint16_t, LooseEnum>>());
static_assert(rejected<std::variant<std::uint16_t, ValueTuple>>());
static_assert(rejected<std::variant<std::uint16_t, OverflowSchema>>());
static_assert(unbounded_owned<std::variant<std::monostate, MaxSchema>>());
static_assert(unbounded_owned<std::variant<MaxSchema, std::monostate>>());
static_assert(rejected<std::variant<MaxSchema, MaxSchema>>());
static_assert(rejected<std::variant<std::monostate, OverflowSchema>>());
static_assert(
    supported<std::array<std::variant<std::monostate, MaxSchema>, 0>>());
static_assert(bite::fixed_encoded_size_v<
                  std::array<std::variant<std::monostate, MaxSchema>, 0>> == 0);
static_assert(bite::encodable<std::variant<NoDefault, std::uint16_t>>);
static_assert(!bite::decodable_into<std::variant<std::uint16_t, NoDefault>>);
static_assert(
    !bite::decodable_into<std::variant<std::uint16_t, ThrowingDefault>>);
static_assert(
    !bite::decodable_into<std::variant<std::uint16_t, ThrowingDestructor>>);
static_assert(bite::encodable<std::variant<std::uint16_t, ThrowingMove>>);
static_assert(bite::decodable_into<std::variant<std::uint16_t, ThrowingMove>>);
static_assert(!bite::decodable<std::variant<std::uint16_t, ThrowingMove>>);
static_assert(
    bite::decodable_into<std::variant<std::uint16_t, DefaultImmovable>>);
static_assert(!bite::decodable<std::variant<std::uint16_t, DefaultImmovable>>);
static_assert(
    !bite::decodable_into<std::variant<std::uint16_t, const std::uint16_t>>);
static_assert(noexcept(bite::encode(std::declval<const VariableVariant&>(),
                                    std::span<std::byte>{})));
static_assert(
    noexcept(bite::decode<VariableVariant>(std::span<const std::byte>{})));
static_assert(noexcept(bite::decode_into(std::span<const std::byte>{},
                                         std::declval<VariableVariant&>())));

template <std::size_t>
using RepeatedMonostate = std::monostate;

template <std::size_t... I>
auto repeated_variant(std::index_sequence<I...>)
    -> std::variant<RepeatedMonostate<I>...>;

using TooManyAlternatives =
    decltype(repeated_variant(std::make_index_sequence<257>{}));
static_assert(!bite::encodable<TooManyAlternatives>);
static_assert(!bite::is_fixed_size_v<TooManyAlternatives>);
static_assert(!bite::is_bounded_size_v<TooManyAlternatives>);

static_assert(bite::detail::size_info_v<FixedVariant>.needs_validation);
static_assert(
    bite::detail::size_info_v<std::tuple<bool, FixedVariant>>.needs_validation);
static_assert(
    !bite::detail::size_info_v<std::array<FixedVariant, 0>>.needs_validation);
static_assert(
    !bite::detail::size_info_v<std::tuple<bool, std::uint16_t>>.needs_validation);

constexpr auto variant_immovable_encode() -> bool {
  const std::variant<Immovable, std::uint16_t> value{std::in_place_index<0>,
                                                     0x1234};
  std::array<std::byte, 3> output{};
  const auto size = bite::encoded_size(value);
  const auto result = bite::encode(value, output);
  return size && *size == 3 && result && *result == 3 &&
         output == std::array{std::byte{0}, std::byte{0x34}, std::byte{0x12}};
}

static_assert(variant_immovable_encode());
static_assert(rejected<int*>());
static_assert(rejected<long double>());
static_assert(rejected<volatile int>());
static_assert(rejected<const volatile int&>());
static_assert(rejected<BoolEnum>());
static_assert(rejected<Incomplete>());
static_assert(rejected<IncompleteField>());
static_assert(rejected<std::array<int*, 0>>());
static_assert(rejected<std::array<volatile int, 2>>());
static_assert(rejected<std::array<Incomplete, 1>>());
static_assert(rejected<std::tuple<Incomplete>>());
static_assert(rejected<std::tuple<int, int*>>());
static_assert(rejected<std::tuple<int&>>());
static_assert(rejected<std::tuple<const int&>>());
static_assert(rejected<std::tuple<int&&>>());
static_assert(rejected<std::tuple<volatile int>>());
static_assert(rejected<ValueTuple>());
static_assert(rejected<NonTuple>());
static_assert(rejected<TupleReference>());
static_assert(rejected<ConstTupleValue>());
static_assert(rejected<RvalueField>());
static_assert(rejected<ConstMutableField>());
static_assert(rejected<MutableConstField>());
static_assert(rejected<VolatileField>());
static_assert(rejected<VolatileConstField>());
static_assert(rejected<DifferentCount>());
static_assert(rejected<DifferentType>());
static_assert(rejected<DifferentOrder>());
static_assert(rejected<MutableOnly>());
static_assert(rejected<ThrowingMutableFields>());
static_assert(rejected<ThrowingConstFields>());
static_assert(rejected<UnsupportedField>());
static_assert(rejected<NestedInvalid>());
static_assert(rejected<std::array<ValueTuple, 2>>());
static_assert(rejected<std::tuple<ValueTuple>>());
static_assert(rejected<Recursive>());
static_assert(rejected<RecursiveArray>());
static_assert(rejected<MutualA>());
static_assert(rejected<MutualB>());

static_assert(bite::fixed_encoded_size_v<const std::uint16_t&> == 2);
static_assert(bite::fixed_encoded_size_v<Empty> == 0);
static_assert(bite::fixed_encoded_size_v<NoDefault> == 2);
static_assert(noexcept(bite::encode(std::declval<const NoDefault&>(),
                                    std::span<std::byte>{})));
static_assert(
    noexcept(bite::decode<NestedImmovable>(std::span<const std::byte>{})));

static_assert(noexcept(bite::decode_into(std::span<const std::byte>{},
                                         std::declval<Immovable&>())));
static_assert(
    std::same_as<decltype(bite::decode_into(std::span<const std::byte>{},
                                            std::declval<Immovable&>())),
                 std::expected<void, bite::error>>);

constexpr auto decode_into_without_construction() -> bool {
  Immovable value{0xFFFF};
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}};
  const auto result = bite::decode_into(input, value);
  return result && value.value == 0x1234;
}

static_assert(decode_into_without_construction());

constexpr auto encode_without_construction() -> bool {
  const Immovable value{0x1234};
  std::array<std::byte, bite::fixed_encoded_size_v<Immovable>> output{};
  const auto size = bite::encoded_size(value);
  const auto result = bite::encode(value, output);
  return size && *size == 2 && result && *result == *size &&
         output[0] == std::byte{0x34} && output[1] == std::byte{0x12};
}

constexpr auto encode_nested_read_only() -> bool {
  const NestedReadOnly value{};
  std::array<std::byte, bite::fixed_encoded_size_v<NestedReadOnly>> output{};
  const auto result = bite::encode(value, output);
  return result && *result == 2 && output[0] == std::byte{0x34} &&
         output[1] == std::byte{0x12};
}

constexpr auto decode_nested_immovable() -> bool {
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}};
  const auto decoded = bite::decode<NestedImmovable>(input);
  return decoded && decoded->field.value == 0x1234;
}

constexpr auto decode_copy_and_explicit_move() -> bool {
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}};
  const auto copy = bite::decode<CopyOnly>(input);
  const auto move = bite::decode<ExplicitMove>(input);
  return copy && copy->value == 0x1234 && move && move->value == 0x1234;
}

constexpr auto empty_schema_round_trip() -> bool {
  std::array<std::byte, 0> output{};
  const auto encoded = bite::encode(Empty{}, output);
  const auto decoded = bite::decode<Empty>(output);
  return encoded && *encoded == 0 && decoded.has_value();
}

static_assert(encode_without_construction());
static_assert(encode_nested_read_only());
static_assert(decode_nested_immovable());
static_assert(decode_copy_and_explicit_move());
static_assert(empty_schema_round_trip());

}  // namespace

namespace bite_test::adl_regression {

struct Field {
  std::uint16_t value{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.value);
  }
};

struct Packet {
  Field field{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.field);
  }
};

using ValueTuple = std::tuple<Field>;
using MutableFields = std::tuple<Field&>;
using ConstFields = std::tuple<const Field&>;

// These overloads would be candidates for unqualified internal calls via ADL.
// Deleted functions make accidental selection a compile-time failure.
auto encode_value(const Field&, bite::writer&)
    -> std::expected<void, bite::error> = delete;
auto decode_value(Field&, bite::reader&)
    -> std::expected<void, bite::error> = delete;
auto decode_into(std::span<const std::byte>, Packet&)
    -> std::expected<void, bite::error> = delete;
auto encode_tuple(const ValueTuple&, bite::writer&)
    -> std::expected<void, bite::error> = delete;
auto decode_tuple(ValueTuple&, bite::reader&)
    -> std::expected<void, bite::error> = delete;
auto encode_tuple(const ConstFields&, bite::writer&)
    -> std::expected<void, bite::error> = delete;
auto decode_tuple(MutableFields&, bite::reader&)
    -> std::expected<void, bite::error> = delete;

template <bool, class...>
consteval auto supports_tuple(std::type_identity<ValueTuple>) -> bool = delete;

template <bool, class...>
consteval auto supports_fields(std::type_identity<MutableFields>,
                               std::type_identity<ConstFields>)
    -> bool = delete;

static_assert(bite::encodable<Packet>);
static_assert(bite::decodable<Packet>);
static_assert(bite::encodable<ValueTuple>);
static_assert(bite::decodable<ValueTuple>);
static_assert(bite::fixed_encoded_size_v<Packet> == 2);
static_assert(bite::fixed_encoded_size_v<ValueTuple> == 2);

template <class T>
constexpr auto encodes_expected_bytes(const T& value) -> bool {
  constexpr std::array expected{std::byte{0x34}, std::byte{0x12}};
  std::array<std::byte, bite::fixed_encoded_size_v<T>> output{};
  const auto encoded = bite::encode(value, output);
  return encoded && *encoded == expected.size() && output == expected;
}

constexpr auto ignores_adl_overloads() -> bool {
  const Field field{0x1234};
  using Array = std::array<Field, 1>;
  constexpr std::array input{std::byte{0x34}, std::byte{0x12}};

  const auto array = bite::decode<Array>(input);
  const auto tuple = bite::decode<ValueTuple>(input);
  const auto packet = bite::decode<Packet>(input);
  Packet destination{};
  const auto into = bite::decode_into(input, destination);

  return into && destination.field.value == field.value &&
         encodes_expected_bytes(Array{field}) &&
         encodes_expected_bytes(ValueTuple{field}) &&
         encodes_expected_bytes(Packet{field}) && array &&
         (*array)[0].value == field.value && tuple &&
         std::get<0>(*tuple).value == field.value && packet &&
         packet->field.value == field.value;
}

static_assert(ignores_adl_overloads());

}  // namespace bite_test::adl_regression

namespace {

using Span = std::span<std::uint16_t, 2>;
using EmptySpan = std::span<std::uint16_t, 0>;

struct SpanFields {
  Span samples;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.samples);
  }
};

struct EmptySpanFields {
  EmptySpan samples{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.samples);
  }
};

struct RecursiveSpan {
  auto bite_fields() noexcept -> std::tuple<std::span<RecursiveSpan, 1>&>;
  auto bite_fields() const noexcept
      -> std::tuple<const std::span<RecursiveSpan, 1>&>;
};

static_assert(into_only<Span>());
static_assert(into_only<EmptySpan>());
static_assert(into_only<SpanFields>());
static_assert(into_only<EmptySpanFields>());
static_assert(into_only<std::tuple<bool, Span>>());
static_assert(into_only<std::pair<EmptySpan, bool>>());
static_assert(into_only<std::array<Span, 2>>());
static_assert(into_only<std::array<Span, 0>>());
static_assert(into_only<Span[2]>());
static_assert(into_only<std::span<Span, 2>>());
static_assert(into_only<std::span<std::uint16_t[2], 2>>());
static_assert(read_only<std::span<const std::uint16_t, 2>>());
static_assert(read_only<std::span<const std::uint16_t, 0>>());
static_assert(read_only<std::tuple<std::span<const std::uint16_t, 2>>>());
static_assert(bite::encodable<const Span&>);
static_assert(!bite::decodable_into<const Span>);
static_assert(rejected<std::span<volatile std::uint16_t, 2>>());
static_assert(rejected<std::span<const volatile std::uint16_t, 0>>());
static_assert(rejected<std::span<int*, 0>>());
static_assert(rejected<std::span<LooseEnum, 1>>());
static_assert(rejected<RecursiveSpan>());
static_assert(rejected<std::span<HalfRangeSchema, 2>>());
static_assert(rejected<std::span<OverflowSchema, 0>>());
static_assert(bite::fixed_encoded_size_v<std::span<HalfRangeSchema, 0>> == 0);
static_assert(bite::fixed_encoded_size_v<Span> == 4);
static_assert(bite::fixed_encoded_size_v<EmptySpan> == 0);
static_assert(bite::fixed_encoded_size_v<std::span<std::monostate, 3>> == 0);
static_assert(
    bite::fixed_encoded_size_v<std::span<std::optional<std::uint16_t>, 0>> ==
    0);

template <class T>
consteval auto borrowed_encode_only() -> bool {
  static_assert(bite::encodable<T>);
  static_assert(bite::is_bounded_size_v<T>);
  static_assert(can_encode<T>);
  static_assert(can_calculate_size<T>);
  static_assert(!bite::decodable_into<T>);
  static_assert(!bite::decodable<T>);
  static_assert(!can_decode_into<T>);
  static_assert(!can_decode<T>);
  return true;
}

static_assert(borrowed_encode_only<std::optional<Span>>());
static_assert(borrowed_encode_only<std::optional<EmptySpanFields>>());
static_assert(borrowed_encode_only<std::variant<bool, SpanFields>>());
static_assert(borrowed_encode_only<std::variant<bool, EmptySpan>>());
static_assert(borrowed_encode_only<
              std::optional<std::array<std::tuple<EmptySpan>, 0>>>());
static_assert(borrowed_encode_only<std::span<std::optional<EmptySpan>, 2>>());

using VariableSpan = std::span<std::optional<std::uint16_t>, 2>;
static_assert(bite::encodable<VariableSpan>);
static_assert(bite::decodable_into<VariableSpan>);
static_assert(!bite::decodable<VariableSpan>);
static_assert(!can_decode<VariableSpan>);
static_assert(!bite::is_fixed_size_v<VariableSpan>);
static_assert(bite::is_bounded_size_v<VariableSpan>);
static_assert(!has_size<VariableSpan>);
static_assert(bite::max_encoded_size_v<VariableSpan> == 6);
static_assert(
    noexcept(bite::encoded_size(std::declval<const VariableSpan&>())));
static_assert(noexcept(bite::encode(std::declval<const VariableSpan&>(), {})));
static_assert(noexcept(bite::decode_into({}, std::declval<VariableSpan&>())));

}  // namespace

namespace {

using Dynamic = std::span<std::uint16_t>;
using DynamicZero = std::span<std::monostate>;

template <class T, bool Writable>
consteval auto borrowed_access() -> bool {
  static_assert(!bite::decodable<T> && !can_decode<T>);
  static_assert(bite::decodable_into<T> == Writable);
  static_assert(can_decode_into<T> == Writable);
  return true;
}

template <class T, bool Writable = true>
consteval auto unbounded_schema() -> bool {
  return unbounded_size_apis<T>() && borrowed_access<T, Writable>();
}

struct DynamicFields {
  Dynamic samples{};
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.samples);
  }
};

struct RecursiveDynamic {
  auto bite_fields() noexcept -> std::tuple<std::span<RecursiveDynamic>&>;
  auto bite_fields() const noexcept
      -> std::tuple<const std::span<RecursiveDynamic>&>;
};

struct TextFields {
  std::uint8_t id{};
  std::string_view text;
  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.id, self.text);
  }
};

struct OtherCharTraits : std::char_traits<char> {};

static_assert(unbounded_schema<std::string_view, false>());
static_assert(
    unbounded_schema<std::tuple<std::uint16_t, std::string_view>, false>());
static_assert(unbounded_schema<TextFields, false>());
static_assert(unbounded_schema<std::optional<TextFields>, false>());
static_assert(unbounded_schema<std::variant<bool, std::string_view>, false>());
static_assert(unbounded_schema<std::array<std::string_view, 2>, false>());
static_assert(unbounded_schema<std::span<std::string_view>, false>());
static_assert(unbounded_schema<std::pair<bool, std::string_view>, false>());
static_assert(read_only<std::array<std::string_view, 0>>());
static_assert(read_only<std::span<std::string_view, 0>>());
static_assert(bite::fixed_encoded_size_v<std::array<std::string_view, 0>> == 0);
static_assert(bite::fixed_encoded_size_v<std::span<std::string_view, 0>> == 0);
static_assert(rejected<std::array<int*, 0>>());
static_assert(rejected<std::array<OverflowSchema, 0>>());
static_assert(bite::encodable<const std::string_view&>);
static_assert(rejected<volatile std::string_view>());
static_assert(rejected<std::basic_string_view<char, OtherCharTraits>>());
static_assert(noexcept(bite::encoded_size(std::declval<std::string_view>())));
static_assert(noexcept(bite::encode(std::declval<std::string_view>(), {})));

static_assert(unbounded_schema<Dynamic>());
static_assert(unbounded_schema<std::span<std::uint8_t>>());
static_assert(unbounded_schema<std::span<std::uint32_t>>());
static_assert(unbounded_schema<std::span<std::span<std::uint8_t>>>());
static_assert(unbounded_schema<std::span<DynamicZero>>());
static_assert(unbounded_schema<std::span<Dynamic, 2>>());
static_assert(unbounded_schema<std::span<HalfRangeSchema>>());
static_assert(unbounded_schema<std::span<MaxSchema>>());
static_assert(unbounded_schema<std::span<std::optional<MaxSchema>>>());
static_assert(unbounded_schema<std::span<std::optional<HalfRangeSchema>, 2>>());
static_assert(rejected<std::span<OverflowSchema, 0>>());
static_assert(into_only<std::span<std::optional<MaxSchema>, 0>>());
static_assert(unbounded_schema<std::span<const std::byte>, false>());
static_assert(unbounded_schema<std::span<const std::uint16_t>, false>());
static_assert(unbounded_schema<std::span<std::optional<std::uint16_t>>>());
static_assert(unbounded_schema<std::span<Span>>());
static_assert(unbounded_schema<std::span<Dynamic>>());
static_assert(unbounded_schema<std::array<Dynamic, 2>>());
static_assert(unbounded_schema<std::pair<bool, Dynamic>>());
static_assert(unbounded_schema<DynamicFields>());
static_assert(unbounded_schema<std::optional<Dynamic>, false>());
static_assert(unbounded_schema<std::variant<bool, DynamicFields>, false>());
static_assert(unbounded_schema<std::span<std::optional<Dynamic>>, false>());
static_assert(rejected<std::span<volatile std::uint16_t>>());
static_assert(rejected<std::span<const volatile std::monostate>>());
static_assert(rejected<std::span<int*>>());
static_assert(rejected<std::span<OverflowSchema>>());
static_assert(rejected<RecursiveDynamic>());
static_assert(!bite::decodable_into<const Dynamic>);
static_assert(bite::encodable<const Dynamic&>);
static_assert(into_only<DynamicZero>());
static_assert(read_only<std::span<const std::monostate>>());
static_assert(bite::fixed_encoded_size_v<DynamicZero> == 2);
static_assert(
    bite::detail::validated_size_info_v<DynamicZero>.needs_validation);
static_assert(bite::fixed_encoded_size_v<std::span<Empty>> == 2);
static_assert(into_only<std::array<Dynamic, 0>>());
static_assert(bite::fixed_encoded_size_v<std::array<Dynamic, 0>> == 0);
static_assert(borrowed_encode_only<std::optional<DynamicZero>>());
static_assert(borrowed_encode_only<std::variant<bool, DynamicZero>>());
static_assert(
    unbounded_schema<std::tuple<HalfRangeSchema, HalfRangeSchema, Dynamic>>());
static_assert(
    unbounded_schema<std::tuple<Dynamic, HalfRangeSchema, HalfRangeSchema>>());
static_assert(rejected<std::tuple<OverflowSchema, Dynamic>>());
static_assert(
    unbounded_schema<std::tuple<HalfRangeSchema, Dynamic, HalfRangeSchema>>());
static_assert(unbounded_schema<std::variant<MaxSchema, Dynamic>, false>());
static_assert(unbounded_schema<std::variant<Dynamic, MaxSchema>, false>());
static_assert(bite::detail::validated_size_info_v<
                  std::tuple<HalfRangeSchema, HalfRangeSchema, Dynamic>>
                  .needs_validation);

constexpr auto small_unbounded_round_trip() -> bool {
  using Value = std::tuple<std::optional<MaxSchema>,
                           std::variant<std::monostate, MaxSchema>,
                           std::array<std::optional<HalfRangeSchema>, 2>>;
  const Value value{};
  std::array<std::byte, 4> output{};
  const auto size = bite::encoded_size(value);
  const auto written = bite::encode(value, output);
  const auto decoded = bite::decode<Value>(output);
  return size && *size == 4 && written && *written == 4 &&
         output == std::array<std::byte, 4>{} && decoded &&
         !std::get<0>(*decoded) && std::get<1>(*decoded).index() == 0 &&
         !std::get<2>(*decoded)[0] && !std::get<2>(*decoded)[1];
}

static_assert(small_unbounded_round_trip());

constexpr auto overflowing_sequence_maximum() -> bool {
  using Element = std::optional<HalfRangeSchema>;
  const std::array<Element, 2> values{};
  const std::span<const Element> view{values};
  static_assert(bite::is_bounded_size_v<Element>);
  static_assert(
      !bite::detail::checked_multiply(2, bite::max_encoded_size_v<Element>));
  // The maximum product overflows, but neither optional is engaged.
  std::array<std::byte, 4> output{};
  const auto size = bite::encoded_size(view);
  const auto written = bite::encode(view, output);
  return size && *size == 4 && written && *written == 4 &&
         output ==
             std::array{std::byte{2}, std::byte{0}, std::byte{0}, std::byte{0}};
}

static_assert(overflowing_sequence_maximum());
static_assert(noexcept(bite::encoded_size(std::declval<const Dynamic&>())));
static_assert(noexcept(bite::encode(std::declval<const Dynamic&>(), {})));
static_assert(noexcept(bite::decode_into({}, std::declval<Dynamic&>())));

}  // namespace

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L
namespace {

template <class T, std::size_t N>
using Vector = std::inplace_vector<T, N>;

using Values = Vector<std::uint16_t, 3>;
static_assert(variable_size_apis<Values, 8>());
static_assert(bite::decodable<Values> && can_decode<Values>);
static_assert(bite::decodable_into<Values> && can_decode_into<Values>);
static_assert(supported<Vector<std::uint16_t, 0>>());
static_assert(bite::fixed_encoded_size_v<Vector<std::uint16_t, 0>> == 2);
static_assert(supported<Vector<std::monostate, 3>>());
static_assert(bite::fixed_encoded_size_v<Vector<std::monostate, 3>> == 2);
static_assert(bite::fixed_encoded_size_v<Vector<std::monostate, 65536>> == 2);
static_assert(
    bite::detail::validated_size_info_v<Vector<std::monostate, 65536>>.needs_validation);
static_assert(variable_size_apis<Vector<std::uint8_t, 65535>, 65537>());
static_assert(variable_size_apis<Vector<std::uint8_t, 65536>, 65537>());
static_assert(variable_size_apis<Vector<std::uint32_t, 65536>, 262142>());
static_assert(
    variable_size_apis<Vector<std::optional<std::uint16_t>, 3>, 11>());
static_assert(variable_size_apis<Vector<Values, 2>, 18>());
static_assert(variable_size_apis<std::optional<Values>, 9>());
static_assert(variable_size_apis<std::variant<bool, Values>, 9>());
static_assert(variable_size_apis<std::array<Values, 2>, 16>());
static_assert(variable_size_apis<std::tuple<bool, Values>, 9>());
static_assert(unbounded_schema<Vector<std::string_view, 2>, false>());
static_assert(unbounded_schema<Vector<Dynamic, 2>, false>());
static_assert(unbounded_schema<Vector<DynamicFields, 1>, false>());
static_assert(read_only<Vector<std::string_view, 0>>());
static_assert(bite::fixed_encoded_size_v<Vector<std::string_view, 0>> == 2);
static_assert(!bite::decodable_into<Vector<std::optional<Span>, 1>>);
static_assert(!bite::decodable_into<Vector<std::variant<bool, Span>, 1>>);
static_assert(rejected<Vector<int*, 0>>());
static_assert(rejected<Vector<OverflowSchema, 0>>());
static_assert(rejected<Vector<OverflowSchema, 2>>());
static_assert(rejected<volatile Values>());
static_assert(!bite::decodable_into<const Values>);
static_assert(unbounded_owned<Vector<HalfRangeSchema, 2>>());
static_assert(unbounded_owned<Vector<MaxSchema, 1>>());
static_assert(supported<Vector<MaxSchema, 0>>());
static_assert(bite::fixed_encoded_size_v<Vector<MaxSchema, 0>> == 2);
static_assert(supported<Vector<std::optional<MaxSchema>, 0>>());
static_assert(variable_size_apis<Vector<NoDefault, 2>, 6>());
static_assert(!bite::decodable_into<Vector<NoDefault, 2>>);
static_assert(bite::encodable<Vector<ThrowingDefault, 1>>);
static_assert(!bite::decodable_into<Vector<ThrowingDefault, 1>>);
static_assert(bite::encodable<Vector<ThrowingDestructor, 1>>);
static_assert(!bite::decodable_into<Vector<ThrowingDestructor, 1>>);
static_assert(bite::encodable<Vector<ThrowingMove, 1>>);
static_assert(bite::decodable_into<Vector<ThrowingMove, 1>>);
static_assert(!bite::decodable<Vector<ThrowingMove, 1>>);
static_assert(bite::encodable<Vector<DefaultImmovable, 1>>);
static_assert(bite::decodable_into<Vector<DefaultImmovable, 1>>);
static_assert(!bite::decodable<Vector<DefaultImmovable, 1>>);
static_assert(noexcept(bite::encoded_size(std::declval<const Values&>())));
static_assert(noexcept(bite::encode(std::declval<const Values&>(), {})));
static_assert(noexcept(bite::decode_into({}, std::declval<Values&>())));
static_assert(noexcept(bite::decode<Values>({})));

}  // namespace
#endif

namespace {

template <class M, class C, bool MutableNoexcept = true,
          bool ConstNoexcept = true>
struct ExternalFields {};

struct ExternalMutableOnly {};
struct ExternalConstOnly {};
struct ExternalEmptyRegistration {};
struct ExternalIncompleteRegistration {};
struct ExternalNonstatic {};
struct ExternalConflict {
  constexpr auto bite_fields(this auto&) noexcept { return std::tuple{}; }
};
struct ExternalInvalidConflict {
  auto bite_fields() noexcept -> int;
};
struct ExternalEmptyConflict {
  constexpr auto bite_fields(this auto&) noexcept { return std::tuple{}; }
};
struct ExternalIncompleteConflict {
  constexpr auto bite_fields(this auto&) noexcept { return std::tuple{}; }
};
struct ExternalNamedConflict {
  int bite_fields;
};

struct ExternalRecursive {};
struct ExternalMutualB;
struct ExternalMutualA {};
struct ExternalMutualB {
  auto bite_fields() noexcept -> std::tuple<ExternalMutualA&>;
  auto bite_fields() const noexcept -> std::tuple<const ExternalMutualA&>;
};
struct ExternalUnsupported {};
struct ExternalNondefault {
  ExternalNondefault() = delete;
  std::uint16_t value;
};
struct ExternalRuntime {
  std::uint16_t value;
};

}  // namespace

template <class M, class C, bool MN, bool CN>
struct bite::schema<ExternalFields<M, C, MN, CN>> {
  using T = ExternalFields<M, C, MN, CN>;
  static auto fields(T&) noexcept(MN) -> M;
  static auto fields(const T&) noexcept(CN) -> C;
};

template <>
struct bite::schema<ExternalMutableOnly> {
  static auto fields(ExternalMutableOnly&) noexcept -> std::tuple<int&>;
};
template <>
struct bite::schema<ExternalConstOnly> {
  static auto fields(const ExternalConstOnly&) noexcept
      -> std::tuple<const int&>;
};
template <>
struct bite::schema<ExternalEmptyRegistration> {};
template <>
struct bite::schema<ExternalIncompleteRegistration>;
template <>
struct bite::schema<ExternalNonstatic> {
  auto fields(auto&) noexcept { return std::tuple{}; }
};
template <>
struct bite::schema<ExternalConflict> {
  static constexpr auto fields(auto&) noexcept { return std::tuple{}; }
};
template <>
struct bite::schema<ExternalInvalidConflict> {
  static constexpr auto fields(auto&) noexcept { return std::tuple{}; }
};
template <>
struct bite::schema<ExternalEmptyConflict> {};
template <>
struct bite::schema<ExternalIncompleteConflict>;
template <>
struct bite::schema<ExternalNamedConflict> {
  static constexpr auto fields(auto&) noexcept { return std::tuple{}; }
};
template <>
struct bite::schema<ExternalRecursive> {
  static auto fields(ExternalRecursive&) noexcept
      -> std::tuple<ExternalRecursive&>;
  static auto fields(const ExternalRecursive&) noexcept
      -> std::tuple<const ExternalRecursive&>;
};
template <>
struct bite::schema<ExternalMutualA> {
  static auto fields(ExternalMutualA&) noexcept
      -> std::tuple<ExternalMutualB&>;
  static auto fields(const ExternalMutualA&) noexcept
      -> std::tuple<const ExternalMutualB&>;
};
template <>
struct bite::schema<ExternalUnsupported> {
  static auto fields(ExternalUnsupported&) noexcept -> std::tuple<int*&>;
  static auto fields(const ExternalUnsupported&) noexcept
      -> std::tuple<int* const&>;
};
template <>
struct bite::schema<ExternalNondefault> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.value);
  }
};
template <>
struct bite::schema<ExternalRuntime> {
  static auto fields(auto& value) noexcept { return std::tie(value.value); }
};

// Built-in dispatch must not consult external registrations.
template <>
struct bite::schema<std::uint16_t> {
  static constexpr auto fields(auto&) noexcept { return std::tuple{}; }
};
template <>
struct bite::schema<std::array<std::uint16_t, 2>> {};

namespace {

using MutableField = std::tuple<int&>;
using ConstField = std::tuple<const int&>;
static_assert(rejected<ExternalFields<MutableField, ConstField, false>>());
static_assert(rejected<ExternalFields<MutableField, ConstField, true, false>>());
static_assert(rejected<ExternalFields<int, int>>());
static_assert(rejected<ExternalFields<std::pair<int&, int&>,
                                      std::pair<const int&, const int&>>>());
static_assert(rejected<ExternalFields<MutableField&, const ConstField&>>());
static_assert(rejected<ExternalFields<const MutableField, const ConstField>>());
static_assert(rejected<ExternalFields<std::tuple<int>, std::tuple<int>>>());
static_assert(rejected<ExternalFields<std::tuple<int&&>,
                                      std::tuple<const int&&>>>());
static_assert(rejected<ExternalFields<ConstField, ConstField>>());
static_assert(rejected<ExternalFields<MutableField, MutableField>>());
static_assert(rejected<ExternalFields<MutableField, std::tuple<>>>());
static_assert(rejected<ExternalFields<MutableField,
                                      std::tuple<const unsigned int&>>>());
static_assert(rejected<ExternalFields<std::tuple<volatile int&>,
                                      std::tuple<const volatile int&>>>());
static_assert(rejected<ExternalFields<MutableField,
                                      std::tuple<const volatile int&>>>());
static_assert(rejected<ExternalMutableOnly>());
static_assert(rejected<ExternalConstOnly>());
static_assert(rejected<ExternalEmptyRegistration>());
static_assert(rejected<ExternalIncompleteRegistration>());
static_assert(rejected<ExternalNonstatic>());
static_assert(rejected<ExternalConflict>());
static_assert(rejected<ExternalInvalidConflict>());
static_assert(rejected<ExternalEmptyConflict>());
static_assert(rejected<ExternalIncompleteConflict>());
static_assert(rejected<ExternalNamedConflict>());
static_assert(rejected<ExternalRecursive>());
static_assert(rejected<ExternalMutualA>());
static_assert(rejected<ExternalMutualB>());
static_assert(rejected<ExternalUnsupported>());
static_assert(rejected<std::array<ExternalConflict, 0>>());
static_assert(into_only<ExternalNondefault>());
static_assert(supported<ExternalRuntime>());
static_assert(bite::fixed_encoded_size_v<ExternalRuntime> == 2);
static_assert(bite::encoded_size(ExternalRuntime{42}) == 2);
static_assert(supported<std::uint16_t>());
static_assert(bite::fixed_encoded_size_v<std::uint16_t> == 2);
static_assert(supported<std::array<std::uint16_t, 2>>());
static_assert(bite::fixed_encoded_size_v<std::array<std::uint16_t, 2>> == 4);
static_assert([] {
  std::array<std::byte, 4> bytes{};
  const std::array<std::uint16_t, 2> source{0x1234, 0x5678};
  const auto encoded = bite::encode(source, bytes);
  const auto decoded = bite::decode<decltype(source)::value_type>(
      std::span{bytes}.first<2>());
  return encoded && *encoded == 4 && decoded && *decoded == 0x1234 &&
         bytes == std::array{std::byte{0x34}, std::byte{0x12},
                             std::byte{0x78}, std::byte{0x56}};
}());

}  // namespace
