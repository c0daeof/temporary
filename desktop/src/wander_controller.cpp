#include "wander_controller.h"

#include <cstdint>

namespace nw::desktop {
namespace {

constexpr std::uint64_t kTicksPerTurn = 8;
constexpr std::uint64_t kOrganismStride = 3;
constexpr std::uint8_t kDirectionCount =
    static_cast<std::uint8_t>(kSensorDirections.size());

} // namespace

ActionCommand WanderController::decide(
    const Sensors& sensors, const Organism& self) const noexcept {
    ActionCommand command{};
    command.action = ActionKind::Move;
    if (!self.phys.alive) {
        return command;
    }

    const std::uint64_t turn = self.phys.age_ticks / kTicksPerTurn;
    const std::uint8_t start = static_cast<std::uint8_t>(
        (turn + static_cast<std::uint64_t>(self.id.slot) * kOrganismStride) %
        static_cast<std::uint64_t>(kDirectionCount));

    // Prefer the first probe direction that is not obviously blocked. This is
    // still a minimal deterministic wander: it does not search for food or
    // evaluate goals, and blocked moves remain blocked moves.
    for (std::uint8_t offset = 0; offset < kDirectionCount; ++offset) {
        const std::uint8_t index = static_cast<std::uint8_t>(
            (start + offset) % kDirectionCount);
        if (sensors.terrain[index] == 0 && sensors.neighbour_body[index] == 0 &&
            sensors.item_present[index] == 0) {
            command.move = kSensorDirections[index];
            return command;
        }
    }
    command.move = kSensorDirections[start];
    return command;
}

} // namespace nw::desktop
