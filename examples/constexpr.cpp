#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <tuple>

struct Request {
  std::uint8_t address;
  std::uint16_t register_id;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.address, self.register_id);
  }
};

using Buffer = std::array<std::byte, bite::fixed_encoded_size_v<Request>>;

// Prepare a constant request packet without runtime serialization.
constexpr auto make_request() noexcept -> std::expected<Buffer, bite::error> {
  Buffer buffer{};
  const auto written = bite::encode(Request{1, 0x1234}, buffer);
  if (!written) {
    return std::unexpected(written.error());
  }
  return buffer;
}

constexpr auto request = make_request();
static_assert(request.has_value());
static_assert((*request)[0] == std::byte{1});
static_assert((*request)[1] == std::byte{0x34});
static_assert((*request)[2] == std::byte{0x12});

constexpr auto decoded = bite::decode<Request>(*request);
static_assert(decoded && decoded->address == 1 &&
              decoded->register_id == 0x1234);

auto main() -> int {
  // A compile-time packet is ready to pass to a transport at runtime.
  return request->size() == 3 ? 0 : 1;
}
