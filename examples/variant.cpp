#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>
#include <variant>

struct Stop {
  std::uint8_t reason;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.reason);
  }
};

struct SetVelocity {
  float linear;
  float angular;

  constexpr auto bite_fields(this auto& self) noexcept {
    return std::tie(self.linear, self.angular);
  }
};

// Both ends of the connection must agree on the alternative order.
using Command = std::variant<Stop, SetVelocity>;

int main() {
  std::array<std::byte, bite::max_encoded_size_v<Command>> buffer{};
  const std::array commands{Command{SetVelocity{1.0F, 0.5F}},
                            Command{Stop{0}}};

  float linear = 0.0F;
  float angular = 0.0F;
  for (const auto& command : commands) {
    const auto written = bite::encode(command, buffer);
    if (!written) {
      return 1;
    }

    const auto received =
        bite::decode<Command>(std::span{buffer}.first(*written));
    if (!received || received->index() != command.index()) {
      return 1;
    }

    // Dispatch the decoded message by its active alternative.
    if (const auto* velocity = std::get_if<SetVelocity>(&*received)) {
      linear = velocity->linear;
      angular = velocity->angular;
      if (linear != 1.0F || angular != 0.5F) {
        return 1;
      }
    } else if (std::holds_alternative<Stop>(*received)) {
      linear = 0.0F;
      angular = 0.0F;
    }
  }

  return linear == 0.0F && angular == 0.0F ? 0 : 1;
}
