#ifndef BITE_ERROR_HPP
#define BITE_ERROR_HPP

#include <cstddef>

namespace bite {

enum class error_code {
  buffer_too_small,
  unexpected_end,
  trailing_bytes,
  invalid_bool,
  invalid_bitset_padding,
  invalid_variant_index,
  valueless_variant,
  size_overflow,
  sequence_count_overflow,
  sequence_count_mismatch,
  sequence_capacity_exceeded,
};

struct error {
  error_code code;
  std::size_t offset;

  friend constexpr bool operator==(const error&, const error&) = default;
};

}  // namespace bite

#endif  // BITE_ERROR_HPP
