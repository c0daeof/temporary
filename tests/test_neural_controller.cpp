#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neural_controller_test_access.h"
#include "neural_network_test_access.h"
#include "neuralworld/neural_controller.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/sensors.h"

namespace {

using nw::ActionCommand;
using nw::Controller;
using nw::MoveDir;
using nw::Network;
using nw::NetworkBuildContext;
using nw::NetworkError;
using nw::NetworkFactory;
using nw::NetworkResult;
using nw::NeuralController;
using nw::NeuronId;
using nw::NeuronKind;
using nw::Organism;
using nw::OrganismId;
using nw::Sensors;
using nw::SynapseId;

int controlled_factory_calls = 0;

Organism make_organism(std::uint32_t slot, std::uint32_t generation,
                       bool alive = true) {
    Organism organism{};
    organism.id = OrganismId{slot, generation};
    organism.phys.alive = alive;
    return organism;
}

Sensors sensors_with_oob_north() {
    Sensors sensors{};
    sensors.terrain[0] = -1;
    return sensors;
}

Sensors neutral_sensors() {
    return Sensors{};
}

NetworkFactory factory_for(nw::NetworkFactoryFn build) {
    NetworkFactory factory{};
    factory.build = build;
    return factory;
}

NetworkResult build_echo_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    NeuronId input{};
    NeuronId output{};
    NetworkResult result = out.add_neuron(
        NeuronKind::Input, nw::Activation::Identity, 0, 0, input);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    result = out.add_neuron(NeuronKind::Output, nw::Activation::Identity, 0,
                            0, output);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    SynapseId synapse{};
    result = out.add_synapse(input, output, 256, synapse);
    if (!result.ok()) {
        out.clear();
    }
    return result;
}

NetworkResult build_recurrent_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    NeuronId input{};
    NeuronId output{};
    NetworkResult result = out.add_neuron(
        NeuronKind::Input, nw::Activation::Identity, 0, 0, input);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    result = out.add_neuron(NeuronKind::Output, nw::Activation::Identity, 0,
                            0, output);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    SynapseId synapse{};
    result = out.add_synapse(input, output, 256, synapse);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    result = out.add_synapse(output, output, 128, synapse);
    if (!result.ok()) {
        out.clear();
    }
    return result;
}

NetworkResult build_failing_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    NeuronId input{};
    const NetworkResult add_result = out.add_neuron(
        NeuronKind::Input, nw::Activation::Identity, 0, 0, input);
    if (!add_result.ok()) {
        return add_result;
    }
    NetworkResult failure{};
    failure.error = NetworkError::CapacityExhausted;
    return failure;
}

NetworkResult build_controlled_failure_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    ++controlled_factory_calls;
    if (controlled_factory_calls == 1) {
        return build_failing_network(out, context);
    }
    return build_echo_network(out, context);
}

NetworkResult build_invalid_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    NeuronId input{};
    NeuronId output{};
    NetworkResult result = out.add_neuron(
        NeuronKind::Input, nw::Activation::Identity, 0, 0, input);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    result = out.add_neuron(NeuronKind::Output, nw::Activation::Identity, 0,
                            0, output);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    SynapseId synapse{};
    result = out.add_synapse(input, output, 256, synapse);
    if (!result.ok()) {
        out.clear();
        return result;
    }
    nw::NetworkTestAccess::neuron(out, output.slot).channel = 99;
    return NetworkResult{};
}

bool organism_equal(const Organism& a, const Organism& b) {
    return a.id.slot == b.id.slot &&
           a.id.generation == b.id.generation &&
           a.body.slot == b.body.slot &&
           a.body.generation == b.body.generation &&
           a.phys.energy == b.phys.energy &&
           a.phys.max_energy == b.phys.max_energy &&
           a.phys.health == b.phys.health &&
           a.phys.max_health == b.phys.max_health &&
           a.phys.age_ticks == b.phys.age_ticks &&
           a.phys.alive == b.phys.alive && a.intent == b.intent;
}

bool sensors_equal(const Sensors& a, const Sensors& b) {
    return a.terrain == b.terrain &&
           a.neighbour_body == b.neighbour_body && a.body_x == b.body_x &&
           a.body_y == b.body_y && a.supported == b.supported &&
           a.last_intent == b.last_intent && a.energy == b.energy &&
           a.max_energy == b.max_energy && a.health == b.health &&
           a.max_health == b.max_health && a.age_ticks == b.age_ticks &&
           a.alive == b.alive;
}

} // namespace

TEST(neural_controller_default_factory_lazy_binding) {
    NeuralController controller;
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));

    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(sensors_with_oob_north(), organism).move ==
          MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(nw::NeuralControllerTestAccess::organism(controller, 0).slot, 0u);
    CHECK_EQ(nw::NeuralControllerTestAccess::organism(controller, 0).generation,
             1u);

    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    CHECK_EQ(network.active_neuron_count(), 49u);
    CHECK_EQ(network.active_synapse_count(), 0u);
    CHECK(network.validate().ok());
}

TEST(neural_controller_repeated_id_reuses_recurrent_state) {
    NeuralController controller(factory_for(&build_recurrent_network));
    const Organism organism = make_organism(0, 1);

    CHECK(controller.decide(sensors_with_oob_north(), organism).move ==
          MoveDir::N);
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::N);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(nw::NeuralControllerTestAccess::network(controller, 0)
                 .active_neuron_count(),
             2u);
}

TEST(neural_controller_independent_slots) {
    NeuralController controller(factory_for(&build_recurrent_network));
    const Organism first = make_organism(0, 1);
    const Organism second = make_organism(1, 1);

    CHECK(controller.decide(sensors_with_oob_north(), first).move ==
          MoveDir::N);
    CHECK(controller.decide(neutral_sensors(), second).move == MoveDir::None);
    CHECK(controller.decide(neutral_sensors(), first).move == MoveDir::N);
    CHECK(controller.decide(sensors_with_oob_north(), second).move ==
          MoveDir::N);
}

TEST(neural_controller_generation_change_resets_recurrent_state) {
    NeuralController controller(factory_for(&build_recurrent_network));
    const Organism first = make_organism(0, 1);
    const Organism second = make_organism(0, 2);

    CHECK(controller.decide(sensors_with_oob_north(), first).move ==
          MoveDir::N);
    CHECK(controller.decide(neutral_sensors(), first).move == MoveDir::N);
    CHECK(controller.decide(neutral_sensors(), second).move == MoveDir::None);
    CHECK_EQ(nw::NeuralControllerTestAccess::organism(controller, 0).generation,
             2u);
}

TEST(neural_controller_reset_clears_state_and_preserves_generations) {
    NeuralController controller(factory_for(&build_echo_network));
    const Organism organism = make_organism(0, 1);

    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    const NeuronId old_input{0, 1};
    const NeuronId old_output{1, 1};
    const SynapseId old_synapse{0, 1};
    CHECK(network.neuron(old_input) != nullptr);
    CHECK(network.neuron(old_output) != nullptr);
    CHECK(network.synapse(old_synapse) != nullptr);

    controller.reset();
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));
    CHECK_EQ(network.active_neuron_count(), 0u);
    CHECK_EQ(network.active_synapse_count(), 0u);

    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK(network.neuron(old_input) == nullptr);
    CHECK(network.neuron(old_output) == nullptr);
    CHECK(network.synapse(old_synapse) == nullptr);
    CHECK(network.neuron(NeuronId{0, 2}) != nullptr);
    CHECK(network.synapse(SynapseId{0, 2}) != nullptr);
}

TEST(neural_controller_invalid_slot_and_generation_zero_are_ignored) {
    controlled_factory_calls = 0;
    NeuralController controller(factory_for(&build_controlled_failure_network));

    const Organism invalid_slot = make_organism(32, 1);
    CHECK(controller.decide(neutral_sensors(), invalid_slot).move ==
          MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));
    CHECK_EQ(controlled_factory_calls, 0);

    const Organism generation_zero = make_organism(0, 0);
    CHECK(controller.decide(neutral_sensors(), generation_zero).move ==
          MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));
    CHECK_EQ(controlled_factory_calls, 0);

    const Organism valid = make_organism(0, 1);
    CHECK(controller.decide(neutral_sensors(), valid).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_failed(controller, 0));
    CHECK_EQ(controlled_factory_calls, 1);
}

TEST(neural_controller_dead_organism_is_ignored) {
    controlled_factory_calls = 0;
    NeuralController controller(factory_for(&build_controlled_failure_network));
    const Organism dead = make_organism(0, 1, false);

    CHECK(controller.decide(neutral_sensors(), dead).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));
    CHECK_EQ(controlled_factory_calls, 0);
}

TEST(neural_controller_slot_capacity) {
    NeuralController controller;
    CHECK(controller.decide(neutral_sensors(), make_organism(31, 1)).move ==
          MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 31));
    CHECK(controller.decide(neutral_sensors(), make_organism(32, 1)).move ==
          MoveDir::None);
}

TEST(neural_controller_factory_failure_clears_and_latches) {
    controlled_factory_calls = 0;
    NeuralController controller(factory_for(&build_controlled_failure_network));
    const Organism first = make_organism(0, 1);
    const Organism second = make_organism(0, 2);

    CHECK(controller.decide(neutral_sensors(), first).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_failed(controller, 0));
    CHECK_EQ(controlled_factory_calls, 1);
    CHECK_EQ(nw::NeuralControllerTestAccess::network(controller, 0)
                 .active_neuron_count(),
             0u);
    CHECK_EQ(nw::NeuralControllerTestAccess::network(controller, 0)
                 .active_synapse_count(),
             0u);

    CHECK(controller.decide(neutral_sensors(), first).move == MoveDir::None);
    CHECK_EQ(controlled_factory_calls, 1);

    CHECK(controller.decide(neutral_sensors(), second).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(controlled_factory_calls, 2);
}

TEST(neural_controller_validation_failure_clears_and_latches) {
    NeuralController controller(factory_for(&build_invalid_network));
    const Organism organism = make_organism(0, 1);

    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_failed(controller, 0));
    CHECK_EQ(nw::NeuralControllerTestAccess::network(controller, 0)
                 .active_neuron_count(),
             0u);
    CHECK_EQ(nw::NeuralControllerTestAccess::network(controller, 0)
                 .active_synapse_count(),
             0u);

    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_failed(controller, 0));
}

TEST(neural_controller_null_factory_normalizes_to_default) {
    NetworkFactory factory{};
    factory.build = nullptr;
    NeuralController controller(factory);

    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(nw::NeuralControllerTestAccess::network(controller, 0)
                 .active_neuron_count(),
             49u);
}

TEST(neural_controller_evaluation_error_keeps_binding) {
    NeuralController controller(factory_for(&build_echo_network));
    const Organism organism = make_organism(0, 1);

    CHECK(controller.decide(sensors_with_oob_north(), organism).move ==
          MoveDir::N);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    const NeuronId output{1, 1};
    CHECK(network.neuron(output) != nullptr);
    nw::NetworkTestAccess::neuron(network, output.slot).channel = 99;

    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(network.active_neuron_count(), 2u);
    CHECK_EQ(network.active_synapse_count(), 1u);
}

TEST(neural_controller_does_not_mutate_inputs) {
    NeuralController controller(factory_for(&build_echo_network));
    const Organism organism = make_organism(0, 1, true);
    const Sensors sensors = sensors_with_oob_north();
    const Organism organism_before = organism;
    const Sensors sensors_before = sensors;

    (void)controller.decide(sensors, organism);
    CHECK(sensors_equal(sensors, sensors_before));
    CHECK(organism_equal(organism, organism_before));
}

TEST(neural_controller_generation_zero_does_not_change_existing_slot) {
    NeuralController controller(factory_for(&build_echo_network));
    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    const std::uint16_t neurons = network.active_neuron_count();
    const std::uint16_t synapses = network.active_synapse_count();

    const Organism generation_zero = make_organism(0, 0);
    CHECK(controller.decide(neutral_sensors(), generation_zero).move ==
          MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(nw::NeuralControllerTestAccess::organism(controller, 0).generation,
             1u);
    CHECK_EQ(network.active_neuron_count(), neurons);
    CHECK_EQ(network.active_synapse_count(), synapses);
}

TEST(neural_controller_dead_organism_does_not_change_existing_slot) {
    NeuralController controller(factory_for(&build_recurrent_network));
    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(sensors_with_oob_north(), organism).move ==
          MoveDir::N);

    const Organism dead = make_organism(0, 1, false);
    CHECK(controller.decide(neutral_sensors(), dead).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::N);
}

TEST(neural_controller_reset_allows_factory_retry) {
    controlled_factory_calls = 0;
    NeuralController controller(factory_for(&build_controlled_failure_network));
    const Organism organism = make_organism(0, 1);

    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_failed(controller, 0));
    CHECK_EQ(controlled_factory_calls, 1);

    controller.reset();
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(controlled_factory_calls, 2);
}

TEST(neural_controller_can_be_called_through_base) {
    NeuralController controller(factory_for(&build_echo_network));
    Controller& base = controller;
    const Organism organism = make_organism(0, 1);
    CHECK(base.decide(sensors_with_oob_north(), organism).move == MoveDir::N);
}

TEST(neural_controller_is_deterministic_for_same_recurrent_sequence) {
    NetworkFactory factory = factory_for(&build_recurrent_network);
    factory.seed = 0x123456789ULL;
    NeuralController first_controller(factory);
    NeuralController second_controller(factory);

    const Organism first_organism = make_organism(0, 1);
    const Organism second_organism = make_organism(0, 1);
    const std::array<Sensors, 6> sequence{{
        sensors_with_oob_north(),
        neutral_sensors(),
        neutral_sensors(),
        sensors_with_oob_north(),
        neutral_sensors(),
        neutral_sensors(),
    }};

    for (const Sensors& sensors : sequence) {
        const ActionCommand first_action =
            first_controller.decide(sensors, first_organism);
        const ActionCommand second_action =
            second_controller.decide(sensors, second_organism);
        CHECK_EQ(first_action.move, second_action.move);

        Network& first_network =
            nw::NeuralControllerTestAccess::network(first_controller, 0);
        Network& second_network =
            nw::NeuralControllerTestAccess::network(second_controller, 0);
        CHECK_EQ(first_network.active_neuron_count(),
                 second_network.active_neuron_count());
        CHECK_EQ(first_network.active_synapse_count(),
                 second_network.active_synapse_count());

        for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork;
             ++slot) {
            const nw::Neuron& first_neuron =
                nw::NetworkTestAccess::neuron(first_network, slot);
            const nw::Neuron& second_neuron =
                nw::NetworkTestAccess::neuron(second_network, slot);
            CHECK_EQ(first_neuron.output_q8_8, second_neuron.output_q8_8);
        }
    }
}

TEST(neural_controller_configure_empty_and_repeatable) {
    NeuralController controller;
    CHECK(controller.configure(factory_for(&build_echo_network)));
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));
    CHECK(controller.configure(factory_for(&build_recurrent_network)));
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));

    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(sensors_with_oob_north(), organism).move ==
          MoveDir::N);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
}

TEST(neural_controller_configure_rejected_after_bound) {
    NeuralController controller(factory_for(&build_echo_network));
    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    const Network& network =
        nw::NeuralControllerTestAccess::network(controller, 0);
    const std::uint16_t neurons = network.active_neuron_count();
    const std::uint16_t synapses = network.active_synapse_count();

    CHECK(!controller.configure(factory_for(&build_recurrent_network)));
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
    CHECK_EQ(network.active_neuron_count(), neurons);
    CHECK_EQ(network.active_synapse_count(), synapses);
}

TEST(neural_controller_configure_rejected_after_failed) {
    NeuralController controller(factory_for(&build_failing_network));
    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_failed(controller, 0));

    CHECK(!controller.configure(factory_for(&build_echo_network)));
    CHECK(nw::NeuralControllerTestAccess::is_failed(controller, 0));
}

TEST(neural_controller_configure_allowed_after_reset) {
    NeuralController controller(factory_for(&build_echo_network));
    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(neutral_sensors(), organism).move == MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));

    controller.reset();
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 0));
    CHECK(controller.configure(factory_for(&build_recurrent_network)));
    CHECK(controller.decide(sensors_with_oob_north(), organism).move ==
          MoveDir::N);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
}

TEST(neural_controller_configure_normalizes_null_factory) {
    NeuralController controller(factory_for(&build_echo_network));
    NetworkFactory null_factory{};
    null_factory.build = nullptr;
    CHECK(controller.configure(null_factory));
    const Organism organism = make_organism(0, 1);
    CHECK(controller.decide(sensors_with_oob_north(), organism).move ==
          MoveDir::None);
    CHECK(nw::NeuralControllerTestAccess::is_bound(controller, 0));
}
