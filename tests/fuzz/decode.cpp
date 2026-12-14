#include <algorithm>
#include <array>
#include <bit>
#include <bite/bite.hpp>
#include <bitset>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <tuple>
#include <variant>

#include "../archive_elements_cases.hpp"
#include "../custom_codec_cases.hpp"

namespace fuzz_schema {

struct Member {
  std::uint16_t word{};
  bool flag{};

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.word, self.flag);
  }
};

struct MemberWrapper {
  Member member;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.member);
  }
};

struct ExternalWrapper {
  Member member;
};

// Both registration forms are nested in a member schema and composites.
template <class Wrapper>
struct Packet {
  std::optional<Wrapper> header;
  std::array<probe::Percent, 2> percentages{};
  std::variant<std::monostate, probe::Duration> payload;
  probe::Zero marker;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.header, self.percentages, self.payload, self.marker);
  }
};

}  // namespace fuzz_schema

template <>
struct bite::schema<fuzz_schema::ExternalWrapper> {
  static constexpr auto fields(auto& v) noexcept { return std::tie(v.member); }
};

namespace {

using Bytes = std::span<const std::byte>;
using Fixed = std::tuple<std::uint32_t, std::int16_t, bool, float, double,
                         std::bitset<10>>;
using Choice = std::variant<std::monostate, std::uint16_t, bool>;
using Element = std::optional<Choice>;
using Variable =
    std::tuple<std::optional<std::uint32_t>,
               std::variant<std::monostate, bool, std::array<std::int16_t, 2>>,
               std::array<std::optional<std::bitset<10>>, 2>>;

struct Borrowed {
  std::uint8_t id{};
  std::span<std::uint16_t, 2> fixed;
  std::span<char> text;
  std::span<Element> samples;
  std::variant<std::monostate, bool> tail;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.id, self.fixed, self.text, self.samples, self.tail);
  }
};

// Unlike assert(), these contract checks remain active in Release builds.
void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void verify_error(bite::error error, Bytes input) {
  switch (error.code) {
    case bite::error_code::unexpected_end:
      require(error.offset == input.size());
      break;
    case bite::error_code::trailing_bytes:
    case bite::error_code::invalid_bool:
    case bite::error_code::invalid_bitset_padding:
    case bite::error_code::invalid_variant_index:
    case bite::error_code::sequence_count_mismatch:
      require(error.offset < input.size());
      break;
    case bite::error_code::invalid_value:
      // Custom validation may fail after consuming the final byte.
      require(error.offset <= input.size());
      break;
    default:
      // Valid schemas here cannot produce size-declaration or capacity errors.
      std::abort();
  }
}

template <class T>
auto matches_wire(const T& value, Bytes input, Bytes output) -> bool {
  if constexpr (std::same_as<T, Fixed>) {
    // The documented floating-point contract permits NaN payload changes.
    // Still compare every other byte, including non-NaN float/double fields.
    static_assert(bite::fixed_encoded_size_v<Fixed> == 21);
    for (std::size_t i = 0; i < input.size(); ++i) {
      if ((i >= 7 && i < 11 && std::isnan(std::get<3>(value))) ||
          (i >= 11 && i < 19 && std::isnan(std::get<4>(value)))) {
        continue;
      }
      if (input[i] != output[i]) {
        return false;
      }
    }
    return true;
  } else {
    return std::ranges::equal(input, output);
  }
}

template <class T>
void verify_encoding(const T& value, Bytes input) {
  constexpr auto sentinel = std::byte{0xA5};
  // All actual values in these schemas fit this application-sized buffer.
  std::array<std::byte, 128> storage{};
  storage.fill(sentinel);
  const auto before = storage;
  const auto measured = bite::encoded_size(value);
  require(measured.has_value());
  require(*measured == input.size());
  if constexpr (bite::is_bounded_size_v<T>) {
    require(*measured <= bite::max_encoded_size_v<T>);
  }
  if constexpr (bite::is_fixed_size_v<T>) {
    require(*measured == bite::fixed_encoded_size_v<T>);
  }
  require(*measured <= storage.size() - 2);
  auto output = std::span{storage}.subspan(1, *measured);

  if (!output.empty()) {
    const auto short_result =
        bite::encode(value, output.first(output.size() - 1));
    require(!short_result);
    require(short_result.error() ==
            bite::error{bite::error_code::buffer_too_small, output.size() - 1});
    require(storage == before);
  }

  const auto written = bite::encode(value, output);
  require(written.has_value());
  require(*written == *measured);
  require(matches_wire(value, input, output));
  require(storage.front() == sentinel);
  require(std::ranges::all_of(std::span{storage}.subspan(1 + *written),
                              [](std::byte byte) { return byte == sentinel; }));

  // Larger output capacity must not change the written prefix or unused tail.
  storage.fill(sentinel);
  auto larger = std::span{storage}.subspan(1, storage.size() - 2);
  const auto large_result = bite::encode(value, larger);
  require(large_result == *measured);
  require(matches_wire(value, input, larger.first(*measured)));
  require(storage.front() == sentinel);
  require(std::ranges::all_of(std::span{storage}.subspan(1 + *measured),
                              [](std::byte byte) { return byte == sentinel; }));
}

template <class T>
auto fuzz_owned(Bytes input, T reused) -> bool {
  const auto decoded = bite::decode<T>(input);
  const auto direct = bite::decode_into(input, reused);
  require(decoded.has_value() == direct.has_value());
  if (!decoded) {
    verify_error(decoded.error(), input);
    require(decoded.error() == direct.error());
    return false;
  }
  verify_encoding(*decoded, input);
  verify_encoding(reused, input);
  return true;
}

void fuzz_borrowed(Bytes input, std::size_t text_count,
                   std::size_t sample_count) {
  std::array<std::uint16_t, 4> fixed{99, 99, 99, 99};
  std::array<char, 6> text{};
  text.fill('?');
  std::array<Element, 6> samples{};
  samples.fill(Choice{true});
  const auto initial_samples = samples;
  const auto fixed_view = std::span{fixed}.subspan<1, 2>();
  const auto text_view = std::span{text}.subspan(1, text_count);
  const auto sample_view = std::span{samples}.subspan(1, sample_count);
  Borrowed value{7, fixed_view, text_view, sample_view, true};

  const auto result = bite::decode_into(input, value);
  require(value.fixed.data() == fixed_view.data());
  require(value.text.data() == text_view.data());
  require(value.text.size() == text_count);
  require(value.samples.data() == sample_view.data());
  require(value.samples.size() == sample_count);
  require(fixed.front() == 99 && fixed.back() == 99);
  require(text.front() == '?');
  require(samples.front() == initial_samples.front());
  for (std::size_t i = 1 + text_count; i < text.size(); ++i) {
    require(text[i] == '?');
  }
  for (std::size_t i = 1 + sample_count; i < samples.size(); ++i) {
    require(samples[i] == initial_samples[i]);
  }

  if (result) {
    verify_encoding(value, input);
  } else {
    verify_error(result.error(), input);
  }
}

using enum bite::error_code;
using MemberPacket = fuzz_schema::Packet<fuzz_schema::MemberWrapper>;
using ExternalPacket = fuzz_schema::Packet<fuzz_schema::ExternalWrapper>;

static_assert(bite::max_encoded_size_v<MemberPacket> ==
              bite::max_encoded_size_v<ExternalPacket>);

// Zero-padding the input for generation is independent of wire decoding.
auto byte_at(Bytes input, std::size_t index) -> std::uint8_t {
  return index < input.size() ? std::to_integer<std::uint8_t>(input[index]) : 0;
}

template <class T>
void expect_decode_error(Bytes input, T& reused, bite::error expected) {
  const auto owned = bite::decode<T>(input);
  const auto direct = bite::decode_into(input, reused);
  require(!owned && owned.error() == expected);
  require(!direct && direct.error() == expected);
}

// Compare field-registration forms on identical bytes, including their
// nested custom fields. Re-encode both default and reused destinations.
void fuzz_registration(Bytes input) {
  const auto member = bite::decode<MemberPacket>(input);
  const auto external = bite::decode<ExternalPacket>(input);
  require(member.has_value() == external.has_value());
  if (!member) {
    require(member.error() == external.error());
  }
  const auto make_reused = []<class T>() {
    T packet{};
    packet.header.emplace();
    packet.header->member = {0x1234, true};
    packet.percentages = {probe::Percent{42}, probe::Percent{99}};
    packet.payload = probe::Duration{std::chrono::milliseconds{-9}};
    packet.marker = {true};
    return packet;
  };
  fuzz_owned(input, make_reused.template operator()<MemberPacket>());
  fuzz_owned(input, make_reused.template operator()<ExternalPacket>());
}

// Test exact boundaries with an oracle independent of the codec. The
// child needs four bytes at absolute offset 2 and cannot fit either limit.
template <std::size_t P, std::size_t C>
void fuzz_nested_limit(Bytes input) {
  using Parent = probe::LimitParent<P, C>;
  std::tuple<std::uint8_t, Parent, std::uint8_t> reused{99, {}, 99};
  constexpr auto limit = std::min(1 + P, 2 + C);
  const auto expected = input.size() < limit
                            ? bite::error{unexpected_end, input.size()}
                            : bite::error{custom_size_mismatch, limit};
  expect_decode_error(input, reused, expected);
  const auto& parent = std::get<1>(reused);
  const auto& child = std::get<1>(parent.fields);
  require(std::get<2>(reused) == 99);
  require(child.value == 0x98765432);
  if (input.size() >= 2) {
    require(child.observed == expected.code);
    require(parent.observed == expected.code);
  }
}

void fuzz_custom_decode(Bytes input) {
  // Integer conversions preserve every valid wire byte, unlike NaN payloads.
  require(fuzz_owned(input, probe::Duration{std::chrono::milliseconds{-9}}) ==
          (input.size() == 4));
  fuzz_owned(input, probe::Variable{0x1234});
  fuzz_owned(input, probe::Unbounded{4, {9, 9, 9, 9}});
  require(fuzz_owned(input, probe::Zero{false}) == input.empty());
  require(fuzz_owned(input, probe::BoundedZero{false}) == input.empty());

  probe::Percent percent{42};
  if (input.empty()) {
    expect_decode_error(input, percent, {unexpected_end, 0});
  } else if (byte_at(input, 0) > 100) {
    expect_decode_error(input, percent, {invalid_value, 1});
    require(percent.value == 42);
  } else {
    require(fuzz_owned(input, percent) == (input.size() == 1));
  }

  probe::Unbounded sequence{4, {9, 9, 9, 9}};
  if (!input.empty() && byte_at(input, 0) > sequence.values.size()) {
    expect_decode_error(input, sequence, {invalid_value, 1});
    require(sequence.count == 4);
  }

  // A failed first operand stops the rest of the variadic call and later
  // calls, even when the callback attempts to replace the original error.
  probe::Stop stop{};
  if (input.empty()) {
    expect_decode_error(input, stop, {unexpected_end, 0});
    require(stop.following == 99);
  } else if (byte_at(input, 0) > 1) {
    expect_decode_error(input, stop, {invalid_bool, 0});
    require(stop.following == 99);
  } else {
    require(fuzz_owned(input, stop) == (input.size() == 2));
  }

  probe::ShortDecode short_value{};
  expect_decode_error(input, short_value,
                      input.empty() ? bite::error{unexpected_end, 0}
                                    : bite::error{custom_size_mismatch, 1});
  probe::LongDecode long_value{};
  const auto expected = input.empty() ? bite::error{unexpected_end, 0}
                                      : bite::error{custom_size_mismatch, 1};
  expect_decode_error(input, long_value, expected);
  require(long_value.value == 0x9876 && long_value.observed == expected.code);

  fuzz_nested_limit<2, 3>(input);  // Parent first.
  fuzz_nested_limit<4, 1>(input);  // Child first.
  fuzz_nested_limit<2, 1>(input);  // Equal local limits.
  fuzz_nested_limit<4, 3>(input);  // Physical first, tie, or local first.
}

template <class T>
void verify_rejected_source(const T& value, bite::error expected,
                            std::size_t capacity) {
  constexpr auto sentinel = std::byte{0xA5};
  std::array<std::byte, 32> bytes{};
  bytes.fill(sentinel);
  const auto before = bytes;
  const auto measured = bite::encoded_size(value);
  require(!measured && measured.error() == expected);
  // Source validation precedes even zero output capacity.
  const auto rejected = bite::encode(
      value, std::span{bytes}.subspan(1, capacity % (bytes.size() - 1)));
  require(!rejected && rejected.error() == expected && bytes == before);
  const auto full = bite::encode(value, std::span{bytes}.subspan(1, 30));
  require(!full && full.error() == expected && bytes == before);
}

template <class T>
void verify_source(const T& source, Bytes expected_wire) {
  verify_encoding(source, expected_wire);
  // Valid generated sources must decode successfully, not merely agree on
  // failure across the two public decode APIs.
  require(fuzz_owned(expected_wire, T{}));
}

void fuzz_custom_encode(Bytes input) {
  const auto control = byte_at(input, 0);
  const auto capacity = byte_at(input, 1);
  const auto percent = byte_at(input, 2);

  // Generate a full-width signed wire value without unchecked narrowing.
  std::array<std::byte, 4> duration_bytes{};
  std::uint32_t bits = 0;
  for (std::size_t i = 0; i < duration_bytes.size(); ++i) {
    const auto byte = byte_at(input, i + 3);
    duration_bytes[i] = std::byte{byte};
    bits |= static_cast<std::uint32_t>(byte) << (8 * i);
  }
  const auto duration = std::bit_cast<std::int32_t>(bits);
  verify_source(probe::Duration{std::chrono::milliseconds{duration}},
                duration_bytes);
  const auto outside =
      (control & 1) != 0 ? std::int64_t{2147483648} : std::int64_t{-2147483649};
  const probe::Duration invalid_duration{std::chrono::milliseconds{outside}};
  verify_rejected_source(invalid_duration, {invalid_value, 0}, capacity);

  if (percent <= 100) {
    const std::array wire{std::byte{percent}};
    verify_source(probe::Percent{percent}, wire);
  } else {
    verify_rejected_source(probe::Percent{percent}, {invalid_value, 0},
                           capacity);
    verify_rejected_source(
        std::optional<probe::Percent>{probe::Percent{percent}},
        {invalid_value, 1}, capacity);
  }

  const bool present = (control & 2) != 0;
  const auto lo = byte_at(input, 7);
  const auto hi = byte_at(input, 8);
  const auto sample = static_cast<std::uint16_t>(
      static_cast<std::uint16_t>(lo) | (static_cast<std::uint16_t>(hi) << 8));
  const std::array variable_wire{std::byte{static_cast<std::uint8_t>(present)},
                                 std::byte{lo}, std::byte{hi}};
  verify_source(probe::Variable{present ? std::optional{sample} : std::nullopt},
                std::span{variable_wire}.first(present ? 3 : 1));

  // Build both nested registration forms from the same typed values and an
  // independently assembled wire prefix. Test every selected valid source.
  const bool has_payload = (control & 16) != 0;
  const auto first = static_cast<std::uint8_t>(percent % 101);
  const auto second = static_cast<std::uint8_t>(capacity % 101);
  const bool flag = (control & 32) != 0;
  const auto make_packet = [&]<class T>() {
    T packet{};
    if (present) {
      packet.header.emplace();
      packet.header->member = {sample, flag};
    }
    packet.percentages = {probe::Percent{first}, probe::Percent{second}};
    if (has_payload) {
      packet.payload = probe::Duration{std::chrono::milliseconds{duration}};
    }
    packet.marker = {true};
    return packet;
  };
  std::array<std::byte, 11> packet_wire{};
  std::size_t length = 0;
  packet_wire[length++] = std::byte{static_cast<std::uint8_t>(present)};
  if (present) {
    packet_wire[length++] = std::byte{lo};
    packet_wire[length++] = std::byte{hi};
    packet_wire[length++] = std::byte{static_cast<std::uint8_t>(flag)};
  }
  packet_wire[length++] = std::byte{first};
  packet_wire[length++] = std::byte{second};
  packet_wire[length++] = std::byte{static_cast<std::uint8_t>(has_payload)};
  if (has_payload) {
    for (const auto byte : duration_bytes) {
      packet_wire[length++] = byte;
    }
  }
  const auto wire = std::span{packet_wire}.first(length);
  verify_source(make_packet.template operator()<MemberPacket>(), wire);
  verify_source(make_packet.template operator()<ExternalPacket>(), wire);

  probe::Unbounded sequence{};
  sequence.count = static_cast<std::uint8_t>(control % 6);
  std::array<std::byte, 5> sequence_wire{};
  sequence_wire[0] = std::byte{sequence.count};
  for (std::size_t i = 0; i < sequence.values.size(); ++i) {
    sequence.values[i] = byte_at(input, i + 9);
    sequence_wire[i + 1] = std::byte{sequence.values[i]};
  }
  if (sequence.count <= sequence.values.size()) {
    const auto wire = std::span{sequence_wire}.first(1 + sequence.count);
    verify_source(sequence, wire);
  } else {
    verify_rejected_source(sequence, {invalid_value, 0}, capacity);
  }

  if ((control & 4) != 0) {
    verify_source(probe::Zero{true}, {});
    verify_source(probe::BoundedZero{true}, {});
  } else {
    verify_rejected_source(probe::Zero{false}, {invalid_value, 0}, capacity);
    verify_rejected_source(probe::BoundedZero{false}, {invalid_value, 0},
                           capacity);
  }
  verify_rejected_source(std::tuple{std::uint8_t{control}, probe::TooLarge{}},
                         {custom_size_mismatch, 2}, capacity);
  verify_rejected_source(probe::TooSmall{}, {custom_size_mismatch, 1},
                         capacity);
  const bool invalid = (control & 8) != 0;
  const auto expected = invalid ? bite::error{invalid_value, 2}
                                : bite::error{custom_size_mismatch, 1};
  verify_rejected_source(probe::Competing{invalid}, expected, capacity);
}

// Independent scalar oracle for sequence errors and partial updates. The
// count is derived from the wire separately from the destination length.
template <class T>
void fuzz_primitive_sequence(Bytes input, std::size_t count) {
  std::array<T, 8> values{};
  values.fill(static_cast<T>(0x42));
  auto expected = values;
  auto view = std::span{values}.first(count);
  std::optional<bite::error> error;
  std::size_t offset = 0;
  if (input.size() < 2) {
    error = bite::error{unexpected_end, input.size()};
  } else {
    const auto wire_count = static_cast<unsigned>(byte_at(input, 0)) |
                            (static_cast<unsigned>(byte_at(input, 1)) << 8);
    offset = 2;
    if (wire_count != count) {
      error = bite::error{bite::error_code::sequence_count_mismatch, 0};
    } else {
      for (std::size_t i = 0; i < count; ++i) {
        if (input.size() - offset < sizeof(T)) {
          error = bite::error{unexpected_end, input.size()};
          break;
        }
        const auto scalar = bite::decode<T>(input.subspan(offset, sizeof(T)));
        require(bool(scalar));
        expected[i] = *scalar;
        offset += sizeof(T);
      }
      if (!error && offset != input.size()) {
        error = bite::error{bite::error_code::trailing_bytes, offset};
      }
    }
  }
  const auto result = bite::decode_into(input, view);
  require(bool(result) == !error);
  if (error) {
    require(result.error() == *error);
  }
  require(values == expected);
}

void fuzz_primitive_sequences(Bytes input) {
  const auto count = static_cast<std::size_t>(byte_at(input, 0) % 9u);
  // Exercise arbitrary count errors and generate matching prefixes so
  // successful and truncated payload paths both receive substantial traffic.
  const auto payload = input.empty() ? input : input.subspan(1);
  fuzz_primitive_sequence<std::uint32_t>(payload, count);
  std::array<std::byte, 67> wire{};
  wire[0] = static_cast<std::byte>(count);
  const auto length = std::min(payload.size(), wire.size() - 2);
  std::copy_n(payload.begin(), length, wire.begin() + 2);
  const auto matching = std::span{wire}.first(length + 2);
  switch (byte_at(input, 0) % 4u) {
    case 0:
      fuzz_primitive_sequence<std::uint8_t>(matching, count);
      break;
    case 1:
      fuzz_primitive_sequence<std::int16_t>(matching, count);
      break;
    case 2:
      fuzz_primitive_sequence<std::uint32_t>(matching, count);
      break;
    default:
      fuzz_primitive_sequence<std::int64_t>(matching, count);
      break;
  }
}

// Typed source and independent little-endian bytes exercise both full
// payloads and the public preflight's no-write guarantee.
void fuzz_primitive_encode(Bytes input) {
  std::array<std::uint32_t, 8> source{};
  std::array<std::byte, 34> wire{};
  const auto count = static_cast<std::size_t>(byte_at(input, 0) % 9u);
  wire[0] = static_cast<std::byte>(count);
  for (std::size_t i = 0; i < count; ++i) {
    for (std::size_t j = 0; j < sizeof(std::uint32_t); ++j) {
      const auto byte = byte_at(input, 1 + 4 * i + j);
      source[i] |= static_cast<std::uint32_t>(byte) << (8 * j);
      wire[2 + 4 * i + j] = static_cast<std::byte>(byte);
    }
  }
  const auto length = 2 + 4 * count;
  const auto view = std::span<const std::uint32_t>{source}.first(count);
  const auto expected = std::span{wire}.first(length);
  std::array<std::byte, 36> output{};
  output.fill(std::byte{0xa5});
  const auto capacity = static_cast<std::size_t>(byte_at(input, 2)) % length;
  const auto before = output;
  const auto short_result =
      bite::encode(view, std::span{output}.subspan(1, capacity));
  require(!short_result &&
          short_result.error() ==
              bite::error{bite::error_code::buffer_too_small, capacity} &&
          output == before);
  const auto result = bite::encode(view, std::span{output}.subspan(1));
  require(result && *result == length);
  require(std::ranges::equal(expected, std::span{output}.subspan(1, length)));
  require(output.front() == std::byte{0xa5} &&
          output[length + 1] == std::byte{0xa5});
}

// Count-free custom payload with a one-byte caller-owned count. Independent
// oracle checks the capacity error, little-endian words and partial updates.
void fuzz_archive_elements(Bytes input) {
  using Packet = elements_probe::Packet<std::array<std::uint16_t, 8>>;
  Packet target{};
  target.values.fill(0x4242);
  auto expected = target.values;
  std::optional<bite::error> error;
  if (input.empty()) {
    error = bite::error{unexpected_end, 0};
  } else {
    const auto count = static_cast<std::size_t>(byte_at(input, 0));
    if (count > expected.size()) {
      error = bite::error{sequence_capacity_exceeded, 1};
    } else {
      std::size_t offset = 1;
      for (std::size_t i = 0; i < count; ++i) {
        if (input.size() - offset < 2) {
          error = bite::error{unexpected_end, input.size()};
          break;
        }
        expected[i] = static_cast<std::uint16_t>(
            static_cast<unsigned>(byte_at(input, offset)) |
            (static_cast<unsigned>(byte_at(input, offset + 1)) << 8));
        offset += 2;
      }
      if (!error && offset != input.size()) {
        error = bite::error{trailing_bytes, offset};
      }
    }
  }
  const auto result = bite::decode_into(input, target);
  require(bool(result) == !error);
  if (error) {
    require(result.error() == *error);
  } else {
    verify_encoding(target, input);
  }
  require(target.values == expected);

  Packet source{};
  source.count = static_cast<std::uint8_t>(byte_at(input, 0) % 9u);
  std::array<std::byte, 17> wire{};
  wire[0] = std::byte{source.count};
  for (std::size_t i = 0; i < source.count; ++i) {
    const auto lo = byte_at(input, 1 + 2 * i);
    const auto hi = byte_at(input, 2 + 2 * i);
    source.values[i] = static_cast<std::uint16_t>(
        static_cast<unsigned>(lo) | (static_cast<unsigned>(hi) << 8));
    wire[1 + 2 * i] = std::byte{lo};
    wire[2 + 2 * i] = std::byte{hi};
  }
  verify_source(source, std::span{wire}.first(1 + 2 * source.count));
  source.count = 9;
  verify_rejected_source(source, {sequence_capacity_exceeded, 1},
                         byte_at(input, 1));
}

}  // namespace

extern "C" auto LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                       std::size_t size) -> int {
  const auto input = std::as_bytes(std::span{data, size});
  fuzz_owned(input, Fixed{1, -1, true, 1.0F, 2.0, std::bitset<10>{3}});
  fuzz_owned(input, Variable{1, true, {std::bitset<10>{3}, std::nullopt}});
  if (size >= 2) {
    // Independently choose actual backing-view lengths rather than trusting
    // the untrusted wire count or constructing an out-of-bounds view.
    fuzz_borrowed(input.subspan(2), data[0] % 5u, data[1] % 5u);
  }
  fuzz_primitive_sequences(input);
  fuzz_primitive_encode(input);
  fuzz_archive_elements(input);
  fuzz_registration(input);
  fuzz_custom_decode(input);
  fuzz_custom_encode(input);
  return 0;
}
