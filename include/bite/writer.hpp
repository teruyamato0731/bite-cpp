#ifndef BITE_WRITER_HPP
#define BITE_WRITER_HPP

#include <bite/error.hpp>
#include <cstddef>
#include <cstring>
#include <expected>
#include <span>

namespace bite {

namespace detail {
struct sequence_writer;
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
          error{error_code::buffer_too_small, output_.size()});
    }

    for (const auto byte : bytes) {
      output_[offset_++] = byte;
    }
    return {};
  }

 private:
  friend struct detail::sequence_writer;

  std::span<std::byte> output_;
  std::size_t offset_{};
};

namespace detail {

// The ordinary writer path stays unchanged. Only sequence codecs request
// a runtime byte copy through this internal access point.
struct sequence_writer {
  static auto write(writer& output, std::span<const std::byte> bytes) noexcept
      -> std::expected<void, error> {
    if (bytes.size() > output.remaining()) {
      return std::unexpected(
          error{error_code::buffer_too_small, output.output_.size()});
    }
    if (!bytes.empty()) {
      std::memcpy(output.output_.data() + output.offset_, bytes.data(),
                  bytes.size());
      output.offset_ += bytes.size();
    }
    return {};
  }
};

}  // namespace detail

}  // namespace bite

#endif  // BITE_WRITER_HPP
