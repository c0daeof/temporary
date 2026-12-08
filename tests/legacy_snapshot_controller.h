#ifndef NEURALWORLD_TESTS_LEGACY_SNAPSHOT_CONTROLLER_H
#define NEURALWORLD_TESTS_LEGACY_SNAPSHOT_CONTROLLER_H

#include "neural_controller_test_access.h"
#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "neuralworld/simulation_session.h"

namespace nw::test {

// Test-only legacy schema-1 controller topology. Stage 04.3 schema v2 cannot
// be represented by Snapshot v1; legacy snapshot tests intentionally use this
// 40-input/9-output controller to exercise the v1 format.
inline bool prepare_legacy_snapshot_controller(SimulationSession& session) {
    NeuralController& controller =
        SimulationSessionTestAccess::controller(session);
    Simulation& simulation = SimulationSessionTestAccess::simulation(session);
    for (std::uint32_t slot = 0; slot < nw::kMaxOrganisms; ++slot) {
        Organism* organism =
            SimulationTestAccess::organism_slot(simulation, slot);
        if (organism == nullptr) {
            continue;
        }
        if (NeuralControllerTestAccess::is_bound(controller, slot) ||
            NeuralControllerTestAccess::is_failed(controller, slot)) {
            continue;
        }
        Network& network = NeuralControllerTestAccess::network(controller, slot);
        network.clear();
        for (std::uint8_t channel = 0; channel < 40; ++channel) {
            NeuronId id{};
            if (!network.add_neuron(NeuronKind::Input, Activation::Identity,
                                    channel, 0, id)
                     .ok()) {
                return false;
            }
        }
        for (std::uint8_t channel = 0; channel < 9; ++channel) {
            NeuronId id{};
            if (!network.add_neuron(NeuronKind::Output, Activation::Identity,
                                    channel, 0, id)
                     .ok()) {
                return false;
            }
        }
        network.set_schema_versions(1, 1);
        NeuralControllerTestAccess::set_organism(controller, slot,
                                                 organism->id);
        NeuralControllerTestAccess::set_state(controller, slot, 1);
    }
    return true;
}

class LegacyIdleController final : public Controller {
public:
    ActionCommand decide(const Sensors&, const Organism&) const
        noexcept override {
        return ActionCommand{};
    }
};

// Legacy schema-1 networks are intentionally not executed through the v2
// NeuralController runtime. Tick the Simulation directly with a deterministic
// idle controller while preserving the legacy controller snapshot state.
inline Status legacy_snapshot_tick(SimulationSession& session) {
    if (!prepare_legacy_snapshot_controller(session)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "legacy snapshot fixture failed");
    }
    LegacyIdleController idle;
    return SimulationSessionTestAccess::simulation(session).tick(idle);
}

} // namespace nw::test

#endif // NEURALWORLD_TESTS_LEGACY_SNAPSHOT_CONTROLLER_H
