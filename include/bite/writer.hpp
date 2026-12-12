#ifndef BITE_WRITER_HPP
#define BITE_WRITER_HPP

#include <bite/error.hpp>
#include <cstddef>
#include <expected>
#include <span>

namespace bite {
namespace detail {
struct archive_access;
}

class writer {
 public:
  constexpr explicit writer(std::span<std::byte> output) noexcept
      : output_(output) {}

  [[nodiscard]] constexpr auto offset() const noexcept -> std::size_t {
    return offset_;
  }
  [[nodiscard]] constexpr auto remaining() const noexcept -> std::size_t {
    return output_.size() - offset_;
  }

  [[nodiscard]] constexpr auto write(std::span<const std::byte> bytes) noexcept
      -> std::expected<void, error> {
    if (bytes.size() > remaining()) {
      return std::unexpected(
          error{boundary_error_, output_.size()});
    }

    for (const auto byte : bytes) {
      output_[offset_++] = byte;
    }
    return {};
  }

 private:
  friend struct detail::archive_access;
  std::span<std::byte> output_;
  std::size_t offset_{};
  error_code boundary_error_ = error_code::buffer_too_small;
};

}  // namespace bite

#endif  // BITE_WRITER_HPP
