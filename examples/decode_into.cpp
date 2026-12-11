#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <tuple>

struct ControllerState {
  std::uint16_t target;
  bool enabled;
  std::uint32_t local_id;  // Local metadata, not part of the wire schema.

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.target, self.enabled);
  }
};

auto main() -> int {
  const ControllerState command{.target = 250, .enabled = true, .local_id = 0};
  std::array<std::byte, bite::fixed_encoded_size_v<ControllerState>> buffer{};
  if (!bite::encode(command, buffer)) {
    return 1;
  }

  ControllerState controller{.target = 0, .enabled = false, .local_id = 42};
  const auto result = bite::decode_into(buffer, controller);
  if (!result) {
    // Decoding is not transactional; do not use a failed update.
    return 1;
  }

  // Wire fields changed, but receiver-local metadata was preserved.
  if (controller.target != command.target ||
      controller.enabled != command.enabled || controller.local_id != 42) {
    return 1;
  }
  return 0;
}
