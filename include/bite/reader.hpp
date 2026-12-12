#ifndef BITE_READER_HPP
#define BITE_READER_HPP

#include <bite/error.hpp>
#include <cstddef>
#include <expected>
#include <span>

namespace bite {
namespace detail {
struct archive_access;
}

class reader {
 public:
  constexpr explicit reader(std::span<const std::byte> input) noexcept
      : input_(input) {}

  [[nodiscard]] constexpr auto offset() const noexcept -> std::size_t {
    return offset_;
  }
  [[nodiscard]] constexpr auto remaining() const noexcept -> std::size_t {
    return input_.size() - offset_;
  }

  [[nodiscard]] constexpr auto read(std::size_t count) noexcept
      -> std::expected<std::span<const std::byte>, error> {
    if (count > remaining()) {
      return std::unexpected(error{boundary_error_, input_.size()});
    }

    const auto bytes = input_.subspan(offset_, count);
    offset_ += count;
    return bytes;
  }

 private:
  friend struct detail::archive_access;
  std::span<const std::byte> input_;
  std::size_t offset_{};
  error_code boundary_error_ = error_code::unexpected_end;
};

}  // namespace bite

#endif  // BITE_READER_HPP
