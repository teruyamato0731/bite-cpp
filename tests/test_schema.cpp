#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <variant>

#include "test_types.hpp"

namespace {

struct ExternalPosition {
  float x{};
  float y{};

  friend constexpr auto operator==(const ExternalPosition&,
                                   const ExternalPosition&) -> bool = default;
};

struct ExternalPacket {
  std::uint8_t omitted{42};
  std::optional<bite_test::Position> position;
  std::uint16_t id{};

  friend constexpr auto operator==(const ExternalPacket&,
                                   const ExternalPacket&) -> bool = default;
};

struct MemberPacket {
  std::array<ExternalPosition, 2> positions{};
  std::variant<std::monostate, ExternalPacket> payload;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.positions, self.payload);
  }

  friend constexpr auto operator==(const MemberPacket&, const MemberPacket&)
      -> bool = default;
};

struct ExternalBorrowed {
  std::span<std::uint16_t> samples;
  bool enabled{};
};

struct ExternalEmpty {
  std::uint8_t omitted{42};
};

}  // namespace

template <>
struct bite::schema<ExternalPosition> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.x, value.y);
  }
};

template <>
struct bite::schema<ExternalPacket> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.id, value.position);
  }
};

template <>
struct bite::schema<ExternalBorrowed> {
  static constexpr auto fields(auto& value) noexcept {
    return std::tie(value.samples, value.enabled);
  }
};

template <>
struct bite::schema<ExternalEmpty> {
  static constexpr auto fields(auto&) noexcept { return std::tuple{}; }
};

namespace {

static_assert(bite::encodable<ExternalPosition>);
static_assert(bite::decodable_into<ExternalPosition>);
static_assert(bite::decodable<ExternalPosition>);
static_assert(bite::fixed_encoded_size_v<ExternalPosition> == 8);
static_assert(bite::encodable<const ExternalPosition&>);
static_assert(!bite::encodable<volatile ExternalPosition>);
static_assert(!bite::decodable_into<const ExternalPosition>);
static_assert(bite::max_encoded_size_v<ExternalPacket> == 11);
static_assert(!bite::is_fixed_size_v<ExternalPacket>);
static_assert(bite::max_encoded_size_v<MemberPacket> == 28);
static_assert(bite::decodable<MemberPacket>);
static_assert(bite::encodable<ExternalBorrowed>);
static_assert(bite::decodable_into<ExternalBorrowed>);
static_assert(!bite::decodable<ExternalBorrowed>);
static_assert(!bite::is_bounded_size_v<ExternalBorrowed>);
static_assert(!bite::decodable_into<std::optional<ExternalBorrowed>>);
static_assert(!bite::decodable_into<std::variant<bool, ExternalBorrowed>>);
static_assert(bite::fixed_encoded_size_v<ExternalEmpty> == 0);

constexpr auto round_trip() -> bool {
  constexpr ExternalPosition value{1.0F, -2.0F};
  std::array<std::byte, 8> external{};
  std::array<std::byte, 8> member{};
  const auto size = bite::encoded_size(value);
  const auto encoded = bite::encode(value, external);
  const auto other = bite::encode(bite_test::Position{1.0F, -2.0F}, member);
  const auto decoded = bite::decode<ExternalPosition>(external);
  return size && *size == 8 && encoded && *encoded == 8 && other &&
         external == member && decoded && *decoded == value;
}

static_assert(round_trip());

TEST(SchemaTest, MatchesMemberWireFormat) {
  EXPECT_TRUE(round_trip());
}

TEST(SchemaTest, MixedNestedRegistrations) {
  const MemberPacket packet{
      .positions = {ExternalPosition{1.0F, 2.0F},
                    ExternalPosition{3.0F, 4.0F}},
      .payload = ExternalPacket{.omitted = 42,
                                .position = bite_test::Position{5.0F, 6.0F},
                                .id = 0x1234}};
  const auto source = std::tuple{packet, ExternalPosition{7.0F, 8.0F}};
  std::array<std::byte, bite::max_encoded_size_v<decltype(source)>> bytes{};
  const auto size = bite::encoded_size(source);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, bytes.size());
  ASSERT_TRUE(bite::encode(source, bytes));
  using Packet = std::tuple<MemberPacket, ExternalPosition>;
  const auto decoded = bite::decode<Packet>(bytes);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(*decoded, source);
  Packet target{};
  ASSERT_TRUE(bite::decode_into(bytes, target));
  EXPECT_EQ(target, source);
}

TEST(SchemaTest, SelectsAndReordersFields) {
  const ExternalPacket value{.omitted = 99, .position = {}, .id = 0x1234};
  constexpr std::array expected{std::byte{0x34}, std::byte{0x12},
                                std::byte{0}};
  std::array<std::byte, 3> bytes{};
  EXPECT_EQ(bite::encoded_size(value), bytes.size());
  ASSERT_TRUE(bite::encode(value, bytes));
  EXPECT_EQ(bytes, expected);
  const auto decoded = bite::decode<ExternalPacket>(bytes);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(decoded->omitted, 42);
  EXPECT_EQ(decoded->id, value.id);
  EXPECT_FALSE(decoded->position);

  ExternalPacket reused{.omitted = 77,
                        .position = bite_test::Position{1.0F, 2.0F},
                        .id = 0};
  ASSERT_TRUE(bite::decode_into(bytes, reused));
  EXPECT_EQ(reused.omitted, 77);
  EXPECT_EQ(reused.id, value.id);
  EXPECT_FALSE(reused.position);
}

TEST(SchemaTest, DecodesIntoExistingBorrowedStorage) {
  std::array<std::uint16_t, 2> values{0x1234, 0x5678};
  const ExternalBorrowed source{values, true};
  constexpr std::array expected{
      std::byte{2}, std::byte{0}, std::byte{0x34}, std::byte{0x12},
      std::byte{0x78}, std::byte{0x56}, std::byte{1}};
  std::array<std::byte, expected.size()> bytes{};
  EXPECT_EQ(bite::encoded_size(source), bytes.size());
  ASSERT_TRUE(bite::encode(source, bytes));
  EXPECT_EQ(bytes, expected);

  std::array<std::uint16_t, 2> storage{};
  ExternalBorrowed target{storage, false};
  ASSERT_TRUE(bite::decode_into(bytes, target));
  EXPECT_EQ(storage, values);
  EXPECT_EQ(target.samples.data(), storage.data());
  EXPECT_TRUE(target.enabled);

  std::array<std::uint16_t, 1> short_storage{99};
  ExternalBorrowed short_target{short_storage, false};
  const auto result = bite::decode_into(bytes, short_target);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error().code, bite::error_code::sequence_count_mismatch);
  EXPECT_EQ(result.error().offset, 0);
  EXPECT_EQ(short_storage[0], 99);
  EXPECT_FALSE(short_target.enabled);

  bytes.fill(std::byte{0xA5});
  const auto before = bytes;
  const auto short_result = bite::encode(source, std::span{bytes}.first<6>());
  ASSERT_FALSE(short_result);
  EXPECT_EQ(short_result.error().code, bite::error_code::buffer_too_small);
  EXPECT_EQ(bytes, before);
}

TEST(SchemaTest, EmptyFields) {
  EXPECT_EQ(bite::encoded_size(ExternalEmpty{99}), 0);
  ASSERT_TRUE(bite::encode(ExternalEmpty{99}, {}));
  const auto value = bite::decode<ExternalEmpty>({});
  ASSERT_TRUE(value);
  EXPECT_EQ(value->omitted, 42);
  ExternalEmpty target{77};
  ASSERT_TRUE(bite::decode_into({}, target));
  EXPECT_EQ(target.omitted, 77);
}

}  // namespace
