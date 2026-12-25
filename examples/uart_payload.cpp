#include <algorithm>
#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string_view>
#include <tuple>

// The same wire schema can be used by the MCU and the host.
struct MotorCommand {
  float velocity;
  float torque;
  std::uint8_t mode;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.velocity, self.torque, self.mode);
  }
};

using Payload = std::array<std::byte, bite::fixed_encoded_size_v<MotorCommand>>;
static_assert(Payload{}.size() == 9);
constexpr MotorCommand command{.velocity = 1.0F, .torque = 0.5F, .mode = 2};
constexpr Payload wire{std::byte{0x00}, std::byte{0x00}, std::byte{0x80},
                       std::byte{0x3F}, std::byte{0x00}, std::byte{0x00},
                       std::byte{0x00}, std::byte{0x3F}, std::byte{0x02}};

auto self_test() -> bool {
  Payload payload{};
  const auto encoded = bite::encode(command, payload);
  if (!encoded || *encoded != payload.size() || payload != wire) {
    return false;
  }

  const auto decoded = bite::decode<MotorCommand>(payload);
  if (!decoded || decoded->velocity != command.velocity ||
      decoded->torque != command.torque || decoded->mode != command.mode) {
    return false;
  }

  // A caller must provide a complete, framed payload.
  for (std::size_t size = 0; size < payload.size(); ++size) {
    if (bite::decode<MotorCommand>(std::span{payload}.first(size))) {
      return false;
    }
  }
  std::array<std::byte, payload.size() + 1> trailing{};
  std::ranges::copy(payload, trailing.begin());
  return !bite::decode<MotorCommand>(trailing);
}

// Host-only file/pipe adapter; on an MCU, use an already complete RX frame.
auto main(int argc, char** argv) -> int {
  if (argc == 1) {
    return self_test() ? 0 : 1;
  }
  if (argc != 2) {
    return 1;
  }

  const std::string_view mode{argv[1]};
  Payload payload{};
  if (mode == "--encode") {
    const auto encoded = bite::encode(command, payload);
    if (!encoded || *encoded != payload.size()) {
      return 1;
    }
    const auto written = std::fwrite(payload.data(), 1, payload.size(), stdout);
    return written == payload.size() && std::fflush(stdout) == 0 ? 0 : 1;
  }
  if (mode == "--decode") {
    const auto received = std::fread(payload.data(), 1, payload.size(), stdin);
    // EOF is the boundary of this host demo, not a UART framing mechanism.
    if (received != payload.size() || std::fgetc(stdin) != EOF ||
        std::ferror(stdin)) {
      return 1;
    }
    const auto decoded = bite::decode<MotorCommand>(payload);
    if (!decoded) {
      return 1;
    }
    std::printf("velocity=%.3f torque=%.3f mode=%u\n",
                static_cast<double>(decoded->velocity),
                static_cast<double>(decoded->torque),
                static_cast<unsigned>(decoded->mode));
    return 0;
  }
  return 1;
}
