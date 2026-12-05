#ifndef NEURALWORLD_TESTS_SCRIPTED_CONTROLLER_H
#define NEURALWORLD_TESTS_SCRIPTED_CONTROLLER_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "neuralworld/controller.h"

namespace nw {
namespace test {

// Test-only controller. It deterministically replays a fixed sequence indexed
// by the organism's age_ticks, with no mutable cursor and no dynamic memory.
// It is not part of nw_core and must not be used as production behavior.
template <std::size_t N>
class ScriptedController final : public Controller {
    static_assert(N > 0, "ScriptedController sequence must be non-empty");

public:
    explicit constexpr ScriptedController(
        const std::array<MoveDir, N>& sequence)
        : sequence_(sequence) {}

    ActionCommand decide(const Sensors&, const Organism& self) const
        noexcept override {
        const std::size_t index = static_cast<std::size_t>(
            self.phys.age_ticks % static_cast<std::uint64_t>(N));
        return ActionCommand{sequence_[index]};
    }

private:
    std::array<MoveDir, N> sequence_{};
};

} // namespace test
} // namespace nw

#endif // NEURALWORLD_TESTS_SCRIPTED_CONTROLLER_H
