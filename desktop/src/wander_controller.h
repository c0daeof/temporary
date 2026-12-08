#ifndef NEURALWORLD_DESKTOP_WANDER_CONTROLLER_H
#define NEURALWORLD_DESKTOP_WANDER_CONTROLLER_H

#include "neuralworld/controller.h"
#include "neuralworld/organism.h"
#include "neuralworld/sensors.h"

namespace nw::desktop {

// Temporary Desktop-only command source used only to make the already
// implemented Core movement observable. It is deliberately not a biological
// ability and not a replacement for NeuralController:
//   - it emits only ActionKind::Move commands;
//   - it is stateless and deterministic (derived from organism id, age_ticks
//     and read-only sensors; no RNG, no floating point);
//   - it never touches World or Organism directly;
//   - every command still goes through Simulation's Move validation pipeline.
// The Desktop can disable it at any time, after which the normal
// NeuralController path is used again.
class WanderController final : public Controller {
public:
    ActionCommand decide(const Sensors& sensors,
                         const Organism& self) const noexcept override;
};

} // namespace nw::desktop

#endif // NEURALWORLD_DESKTOP_WANDER_CONTROLLER_H
