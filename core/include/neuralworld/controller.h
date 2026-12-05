#ifndef NEURALWORLD_CONTROLLER_H
#define NEURALWORLD_CONTROLLER_H

#include "neuralworld/organism.h"

namespace nw {

struct Sensors;

// A decision produced by a Controller. Stage 02.4b contains only movement.
struct ActionCommand {
    MoveDir move = MoveDir::None;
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
