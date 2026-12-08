#ifndef NEURALWORLD_CONTROLLER_H
#define NEURALWORLD_CONTROLLER_H

#include "neuralworld/organism.h"

namespace nw {

struct Sensors;

enum class ActionKind : std::uint8_t {
    Move = 0,
    Eat = 1,
    Pickup = 2,
    Drop = 3,
    Rest = 4,
};

// A decision produced by a Controller. Stage 04.3 uses Move and Eat; the
// remaining action kinds are reserved for later interaction phases.
struct ActionCommand {
    MoveDir move = MoveDir::None;
    ActionKind action = ActionKind::Move;
};

// Abstract decision interface. Implementations receive read-only snapshots and
// have no access to World, Simulation, or mutable simulation state. The
// Simulation does not own or store a Controller; it is supplied by the caller
// to each tick call. decide() is noexcept: exceptions must not cross the tick
// boundary.
class Controller {
public:
    virtual ~Controller() = default;

    virtual ActionCommand decide(const Sensors& sensors,
                                 const Organism& self) const noexcept = 0;
};

} // namespace nw

#endif // NEURALWORLD_CONTROLLER_H
