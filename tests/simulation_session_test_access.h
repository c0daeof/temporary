#ifndef NEURALWORLD_TESTS_SIMULATION_SESSION_TEST_ACCESS_H
#define NEURALWORLD_TESTS_SIMULATION_SESSION_TEST_ACCESS_H

#include "neuralworld/config.h"
#include "neuralworld/neural_controller.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"

namespace nw {

struct SimulationSessionTestAccess {
    static const NeuralController& controller(const SimulationSession& session) {
        return session.controller_;
    }

    static NeuralController& controller(SimulationSession& session) {
        return session.controller_;
    }

    static Config& config(SimulationSession& session) {
        return session.config_;
    }

    static const Config& config(const SimulationSession& session) {
        return session.config_;
    }

    static PhysiologyTuning& tuning(SimulationSession& session) {
        return session.tuning_;
    }

    static Simulation& simulation(SimulationSession& session) {
        return session.simulation_;
    }
};

} // namespace nw

#endif // NEURALWORLD_TESTS_SIMULATION_SESSION_TEST_ACCESS_H
