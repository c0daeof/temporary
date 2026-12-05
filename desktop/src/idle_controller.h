#ifndef NEURALWORLD_DESKTOP_IDLE_CONTROLLER_H
#define NEURALWORLD_DESKTOP_IDLE_CONTROLLER_H

#include "neuralworld/controller.h"

namespace nw::desktop {

// Presentation-only controller used until the neural controller exists.
class IdleController final : public Controller {
public:
    ActionCommand decide(const Sensors&, const Organism&) const noexcept override {
        return ActionCommand{};
    }
};

} // namespace nw::desktop

#endif // NEURALWORLD_DESKTOP_IDLE_CONTROLLER_H
