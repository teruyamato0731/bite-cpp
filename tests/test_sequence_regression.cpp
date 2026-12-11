#include <gtest/gtest.h>

#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <variant>

namespace {

template <class Text, class Samples, class Tail>
struct Packet {
  std::uint8_t id{};
  std::array<Text, 2> labels;
  Samples samples;
  Tail tail;
  std::variant<std::monostate, bool> flag;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.id, self.labels, self.samples, self.tail, self.flag);
  }
};

using Sample = std::optional<std::uint16_t>;
using Source = Packet<std::string_view, std::span<const Sample>,
                      std::span<const std::uint8_t, 2>>;
using Destination =
    Packet<std::span<char>, std::span<Sample>, std::array<std::uint8_t, 2>>;

static_assert(bite::encodable<Source> && !bite::is_bounded_size_v<Source>);
static_assert(bite::encodable<Destination> &&
              !bite::is_bounded_size_v<Destination>);
static_assert(!bite::decodable_into<Source>);
static_assert(bite::decodable_into<Destination>);
static_assert(!bite::decodable<Destination>);

constexpr std::array text_a{'A', '\0'};
constexpr std::array text_b{'B', 'C'};
constexpr std::array<std::uint8_t, 2> tail{0xAA, 0xBB};
constexpr std::array golden{std::byte{7},    std::byte{2},    std::byte{0},
                            std::byte{0x41}, std::byte{0},    std::byte{1},
                            std::byte{0},    std::byte{0x42}, std::byte{2},
                            std::byte{0},    std::byte{0},    std::byte{1},
                            std::byte{0x34}, std::byte{0x12}, std::byte{0xAA},
                            std::byte{0xBB}, std::byte{1},    std::byte{1}};

struct ThrowZero {
  ThrowZero() noexcept = default;
  ThrowZero(ThrowZero&&) { throw 1; }
  ThrowZero& operator=(ThrowZero&&) noexcept = default;
  constexpr auto bite_fields(this auto&) noexcept { return std::tuple{}; }
};

using Flag = std::variant<std::monostate, ThrowZero>;

template <class T>
void expect_preflight_error(const T& source, bite::error expected) {
  const auto size = bite::encoded_size(source);
  ASSERT_FALSE(size);
  EXPECT_EQ(size.error(), expected);
  std::array<std::byte, 32> output{};
  output.fill(std::byte{0xCC});
  const auto before = output;
  for (const auto capacity : {std::size_t{0}, output.size()}) {
    const auto result = bite::encode(source, std::span{output}.first(capacity));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), expected);
    EXPECT_EQ(output, before);
  }
}

}  // namespace

TEST(SequenceRegressionTest, MixedPacketStateMatrix) {
  // Independent oracle: 3*3 text lengths, 7 sample engagement/count
  // combinations, and both variant alternatives (126 states).
  for (std::size_t a = 0; a <= 2; ++a) {
    for (std::size_t b = 0; b <= 2; ++b) {
      for (std::size_t count = 0; count <= 2; ++count) {
        for (unsigned mask = 0; mask < (1u << count); ++mask) {
          for (bool flag : {false, true}) {
            SCOPED_TRACE(::testing::Message() << a << "," << b << "," << count
                                              << "," << mask << "," << flag);
            std::array<Sample, 2> samples{};
            for (std::size_t i = 0; i < count; ++i) {
              if ((mask & (1u << i)) != 0) {
                samples[i] = static_cast<std::uint16_t>(0x1234u + i);
              }
            }
            Source source{7,
                          {std::string_view{text_a.data(), a},
                           std::string_view{text_b.data(), b}},
                          std::span<const Sample>{samples}.first(count),
                          std::span{tail},
                          {}};
            if (flag) {
              source.flag = true;
            }
            std::array<std::byte, 32> expected{};
            std::size_t n = 0;
            const auto put = [&](unsigned byte) {
              expected[n++] = static_cast<std::byte>(byte);
            };
            put(7);
            put(static_cast<unsigned>(a));
            put(0);
            for (std::size_t i = 0; i < a; ++i) {
              put(static_cast<unsigned char>(text_a[i]));
            }
            put(static_cast<unsigned>(b));
            put(0);
            for (std::size_t i = 0; i < b; ++i) {
              put(static_cast<unsigned char>(text_b[i]));
            }
            put(static_cast<unsigned>(count));
            put(0);
            for (std::size_t i = 0; i < count; ++i) {
              put(samples[i].has_value() ? 1u : 0u);
              if (samples[i]) {
                put(0x34u + static_cast<unsigned>(i));
                put(0x12);
              }
            }
            put(0xAA);
            put(0xBB);
            put(flag ? 1u : 0u);
            if (flag) {
              put(1);
            }

            const auto measured = bite::encoded_size(source);
            ASSERT_TRUE(measured);
            EXPECT_EQ(*measured, n);
            EXPECT_LE(*measured,
                      21u);  // Application's maximum for this matrix.
            std::size_t checked = 0;
            ASSERT_TRUE(bite::detail::measure_value<true>(source, checked));
            EXPECT_EQ(checked, n);
            std::array<std::byte, 32> output{};
            output.fill(std::byte{0xCC});
            const auto before = output;
            for (std::size_t capacity = 0; capacity < n; ++capacity) {
              const auto failed =
                  bite::encode(source, std::span{output}.first(capacity));
              ASSERT_FALSE(failed);
              EXPECT_EQ(
                  failed.error(),
                  (bite::error{bite::error_code::buffer_too_small, capacity}));
              EXPECT_EQ(output, before);
            }
            const auto written = bite::encode(source, output);
            ASSERT_TRUE(written);
            ASSERT_EQ(*written, n);
            for (std::size_t i = 0; i < output.size(); ++i) {
              EXPECT_EQ(output[i], i < n ? expected[i] : before[i]);
            }

            std::array<char, 3> first{'?', '?', '?'};
            std::array<char, 3> second{'?', '?', '?'};
            std::array<Sample, 3> received{99, 99, 99};
            Destination dest{
                0,
                {std::span{first}.first(a), std::span{second}.first(b)},
                std::span{received}.first(count),
                {},
                true};
            ASSERT_TRUE(bite::decode_into(std::span{output}.first(n), dest));
            EXPECT_EQ(dest.id, 7);
            EXPECT_EQ(dest.tail, tail);
            EXPECT_EQ(dest.flag, source.flag);
            for (std::size_t i = 0; i < first.size(); ++i) {
              EXPECT_EQ(first[i], i < a ? text_a[i] : '?');
              EXPECT_EQ(second[i], i < b ? text_b[i] : '?');
              EXPECT_EQ(received[i], i < count ? samples[i] : Sample{99});
            }
            std::array<std::byte, 32> reencoded{};
            const auto again = bite::encode(dest, reencoded);
            ASSERT_TRUE(again);
            EXPECT_EQ(*again, n);
            EXPECT_EQ(reencoded, expected);
          }
        }
      }
    }
  }
}

TEST(SequenceRegressionTest, MixedPacketFailuresInWireOrder) {
  const auto verify = [](std::span<const std::byte> input, bite::error expected,
                         std::uint8_t id, std::array<char, 2> first_expected,
                         char second_expected,
                         std::array<Sample, 2> sample_expected,
                         std::array<std::uint8_t, 2> tail_expected,
                         std::variant<std::monostate, bool> flag_expected) {
    std::array<char, 2> first{'?', '?'};
    std::array<char, 1> second{'?'};
    std::array<Sample, 2> samples{99, 99};
    Destination dest{0,
                     {std::span{first}, std::span{second}},
                     std::span{samples},
                     {0, 0},
                     {}};
    const auto failed = bite::decode_into(input, dest);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error(), expected);
    EXPECT_EQ(dest.id, id);
    EXPECT_EQ(first, first_expected);
    EXPECT_EQ(second[0], second_expected);
    EXPECT_EQ(samples, sample_expected);
    EXPECT_EQ(dest.tail, tail_expected);
    EXPECT_EQ(dest.flag, flag_expected);
  };

  for (std::size_t n = 0; n < golden.size(); ++n) {
    SCOPED_TRACE(n);
    // Count validation precedes updates. The engaged optional is reused;
    // a variant may emplace its new alternative before reading its payload.
    verify(std::span{golden}.first(n), {bite::error_code::unexpected_end, n},
           n >= 1 ? 7 : 0, {n >= 4 ? 'A' : '?', n >= 5 ? '\0' : '?'},
           n >= 8 ? 'B' : '?',
           {n >= 11 ? Sample{} : Sample{99},
            n >= 14 ? Sample{0x1234} : Sample{99}},
           {static_cast<std::uint8_t>(n >= 15 ? 0xAA : 0),
            static_cast<std::uint8_t>(n >= 16 ? 0xBB : 0)},
           n >= 17 ? std::variant<std::monostate, bool>{false}
                   : std::variant<std::monostate, bool>{});
  }
  auto malformed = golden;
  malformed[5] = std::byte{2};
  verify(malformed, {bite::error_code::sequence_count_mismatch, 5}, 7,
         {'A', '\0'}, '?', {99, 99}, {0, 0}, {});
  malformed = golden;
  malformed[11] = std::byte{2};
  verify(malformed, {bite::error_code::invalid_bool, 11}, 7, {'A', '\0'}, 'B',
         {std::nullopt, 99}, {0, 0}, {});
  malformed = golden;
  malformed[17] = std::byte{2};
  verify(malformed, {bite::error_code::invalid_bool, 17}, 7, {'A', '\0'}, 'B',
         {std::nullopt, 0x1234}, tail, false);

  std::array<std::byte, golden.size() + 1> trailing{};
  for (std::size_t i = 0; i < golden.size(); ++i) {
    trailing[i] = golden[i];
  }
  verify(trailing, {bite::error_code::trailing_bytes, golden.size()}, 7,
         {'A', '\0'}, 'B', {std::nullopt, 0x1234}, tail, true);
}

TEST(SequenceRegressionTest, FixedSchemaPreservesStateErrorOrder) {
  std::array<std::monostate, 65536> zeros{};
  using Value =
      std::tuple<std::span<std::monostate>, Flag, std::span<std::monostate>>;
  static_assert(bite::fixed_encoded_size_v<Value> == 5);
  static_assert(bite::detail::validated_size_info_v<Value>.needs_validation);
  Value value{std::span{zeros}.first(65535), Flag{}, std::span{zeros}};
  auto& flag = std::get<1>(value);
  Flag throwing{std::in_place_index<1>};
  EXPECT_THROW(flag = std::move(throwing), int);
  ASSERT_TRUE(flag.valueless_by_exception());

  std::get<0>(value) = zeros;
  expect_preflight_error(value, {bite::error_code::sequence_count_overflow, 0});
  std::get<0>(value) = std::span{zeros}.first(65535);
  expect_preflight_error(value, {bite::error_code::valueless_variant, 2});
  flag.emplace<0>();
  expect_preflight_error(value, {bite::error_code::sequence_count_overflow, 3});
  std::get<2>(value) = {};
  std::array<std::byte, 5> output{};
  const auto size = bite::encoded_size(value);
  ASSERT_TRUE(size);
  EXPECT_EQ(*size, output.size());
  const auto written = bite::encode(value, output);
  ASSERT_TRUE(written);
  EXPECT_EQ(*written, output.size());
  EXPECT_EQ(output, (std::array{std::byte{0xFF}, std::byte{0xFF}, std::byte{0},
                                std::byte{0}, std::byte{0}}));
}

TEST(SequenceRegressionTest, GuardPreservesStateErrorOrder) {
  constexpr auto maximum = std::numeric_limits<std::size_t>::max();
  std::array<Flag, 2> flags{};
  Flag throwing{std::in_place_index<1>};
  EXPECT_THROW(flags[1] = std::move(throwing), int);
  ASSERT_TRUE(flags[1].valueless_by_exception());
  const std::span<Flag> view{flags};
  expect_preflight_error(view, {bite::error_code::valueless_variant, 3});

  // Guard success, then fallback with the first flag fitting exactly.
  for (const auto start : {maximum - 4, maximum - 3}) {
    auto offset = start;
    const auto result = bite::detail::measure_value<true>(view, offset);
    ASSERT_FALSE(result);
    EXPECT_EQ(offset, start + 3);
    EXPECT_EQ(result.error(),
              (bite::error{bite::error_code::valueless_variant, offset}));
  }

  // The first flag overflows before reaching the valueless second flag.
  std::size_t offset = maximum - 2;
  const auto overflow = bite::detail::measure_value<true>(view, offset);
  ASSERT_FALSE(overflow);
  EXPECT_EQ(offset, maximum);
  EXPECT_EQ(overflow.error(),
            (bite::error{bite::error_code::size_overflow, maximum}));

  // Count validation precedes even an overflowing prefix.
  std::array<std::monostate, 65536> zeros{};
  offset = maximum;
  const auto count =
      bite::detail::measure_value<true>(std::span<std::monostate>{zeros},
                                        offset);
  ASSERT_FALSE(count);
  EXPECT_EQ(offset, maximum);
  EXPECT_EQ(count.error(),
            (bite::error{bite::error_code::sequence_count_overflow, maximum}));
}

#if defined(__cpp_lib_inplace_vector) && __cpp_lib_inplace_vector >= 202406L

namespace {

using Owned =
    Packet<std::inplace_vector<char, 3>, std::inplace_vector<Sample, 3>,
           std::array<std::uint8_t, 2>>;
static_assert(bite::max_encoded_size_v<Owned> == 26);
static_assert(bite::decodable<Owned>);

}  // namespace

TEST(SequenceRegressionTest, OwnedBorrowedMixedPacketCompatibility) {
  std::array<Sample, 2> samples{std::nullopt, 0x1234};
  const Source source{7,
                      {std::string_view{text_a.data(), 2}, "B"},
                      samples,
                      std::span{tail},
                      true};
  std::array<std::byte, golden.size()> output{};
  ASSERT_TRUE(bite::encode(source, output));
  EXPECT_EQ(output, golden);

  const auto decoded = bite::decode<Owned>(output);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(decoded->id, 7);
  EXPECT_EQ(decoded->labels[0], (std::inplace_vector<char, 3>{'A', '\0'}));
  EXPECT_EQ(decoded->labels[1], (std::inplace_vector<char, 3>{'B'}));
  EXPECT_EQ(decoded->samples,
            (std::inplace_vector<Sample, 3>{std::nullopt, 0x1234}));
  EXPECT_EQ(decoded->tail, tail);
  EXPECT_EQ(decoded->flag, source.flag);

  // All three dynamic sequence types in a single encoding.
  const Packet<std::string_view, std::inplace_vector<Sample, 3>,
               std::span<const std::uint8_t, 2>>
      hybrid{decoded->id,
             {std::string_view{decoded->labels[0].data(),
                               decoded->labels[0].size()},
              std::string_view{decoded->labels[1].data(),
                               decoded->labels[1].size()}},
             decoded->samples,
             std::span{decoded->tail},
             decoded->flag};
  const auto measured = bite::encoded_size(hybrid);
  ASSERT_TRUE(measured);
  EXPECT_EQ(*measured, golden.size());
  ASSERT_TRUE(bite::encode(hybrid, output));
  EXPECT_EQ(output, golden);
  ASSERT_TRUE(bite::encode(*decoded, output));
  EXPECT_EQ(output, golden);

  std::array<char, 2> first{};
  std::array<char, 1> second{};
  std::array<Sample, 2> dest_samples{};
  Destination dest{0,
                   {std::span{first}, std::span{second}},
                   std::span{dest_samples},
                   {},
                   {}};
  ASSERT_TRUE(bite::decode_into(output, dest));
  EXPECT_EQ(first, text_a);
  EXPECT_EQ(second[0], 'B');
  EXPECT_EQ(dest_samples, samples);
}

TEST(SequenceRegressionTest, LaterOwnedCapacityAndBorrowedMismatch) {
  using Mixed = std::tuple<std::inplace_vector<char, 3>, std::span<char>,
                           std::inplace_vector<Sample, 1>>;
  constexpr std::array input{std::byte{2},    std::byte{0}, std::byte{0x41},
                             std::byte{0},    std::byte{1}, std::byte{0},
                             std::byte{0x42}, std::byte{2}, std::byte{0},
                             std::byte{0},    std::byte{1}, std::byte{0x34},
                             std::byte{0x12}};
  std::array<char, 2> storage{'?', '?'};
  Mixed dest{std::inplace_vector<char, 3>{'X'}, std::span{storage},
             std::inplace_vector<Sample, 1>{99}};
  const auto mismatch = bite::decode_into(input, dest);
  ASSERT_FALSE(mismatch);
  EXPECT_EQ(mismatch.error(),
            (bite::error{bite::error_code::sequence_count_mismatch, 4}));
  EXPECT_EQ(std::get<0>(dest), (std::inplace_vector<char, 3>{'A', '\0'}));
  EXPECT_EQ(storage, (std::array{'?', '?'}));
  EXPECT_EQ(std::get<2>(dest), (std::inplace_vector<Sample, 1>{99}));

  std::get<1>(dest) = std::span{storage}.first(1);
  const auto exceeded = bite::decode_into(input, dest);
  ASSERT_FALSE(exceeded);
  EXPECT_EQ(exceeded.error(),
            (bite::error{bite::error_code::sequence_capacity_exceeded, 7}));
  EXPECT_EQ(std::get<0>(dest), (std::inplace_vector<char, 3>{'A', '\0'}));
  EXPECT_EQ(storage, (std::array{'B', '?'}));
  EXPECT_EQ(std::get<2>(dest), (std::inplace_vector<Sample, 1>{99}));
}

#endif
