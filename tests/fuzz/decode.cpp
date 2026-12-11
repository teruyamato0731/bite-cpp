#include <algorithm>
#include <array>
#include <bite/bite.hpp>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <tuple>
#include <variant>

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
    default:
      // These schemas cannot produce encode-only or capacity errors.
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
}

template <class T>
void fuzz_owned(Bytes input, T reused) {
  const auto decoded = bite::decode<T>(input);
  const auto direct = bite::decode_into(input, reused);
  require(decoded.has_value() == direct.has_value());
  if (!decoded) {
    verify_error(decoded.error(), input);
    require(decoded.error() == direct.error());
    return;
  }
  verify_encoding(*decoded, input);
  verify_encoding(reused, input);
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
  return 0;
}
