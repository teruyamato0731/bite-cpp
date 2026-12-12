#ifndef BITE_ERROR_HPP
#define BITE_ERROR_HPP

#include <cstddef>

namespace bite {

enum class error_code {
  buffer_too_small = 0,
  unexpected_end = 1,
  trailing_bytes = 2,
  invalid_bool = 3,
  invalid_bitset_padding = 4,
  invalid_variant_index = 5,
  valueless_variant = 6,
  size_overflow = 7,
  sequence_count_overflow = 8,
  sequence_count_mismatch = 9,
  sequence_capacity_exceeded = 10,
  invalid_value = 11,
  custom_size_mismatch = 12,
};

struct error {
  error_code code;
  std::size_t offset;

  friend constexpr auto operator==(const error&, const error&)
      -> bool = default;
};

}  // namespace bite

#endif  // BITE_ERROR_HPP
