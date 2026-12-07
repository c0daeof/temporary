#ifndef NEURALWORLD_TESTS_SIMULATION_SESSION_TEST_ACCESS_H
#define NEURALWORLD_TESTS_SIMULATION_SESSION_TEST_ACCESS_H

#include "neuralworld/neural_controller.h"
#include "neuralworld/simulation_session.h"

namespace nw {

struct SimulationSessionTestAccess {
    static const NeuralController& controller(const SimulationSession& session) {
        return session.controller_;
    }
};

} // namespace nw

#endif // NEURALWORLD_TESTS_SIMULATION_SESSION_TEST_ACCESS_H
