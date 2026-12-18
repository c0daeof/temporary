#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neuralworld/controller.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/neural_io.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/sensors.h"

namespace {

using nw::ActionCommand;
using nw::ActionKind;
using nw::Activation;
using nw::MoveDir;
using nw::Network;
using nw::NetworkBuildContext;
using nw::NetworkError;
using nw::NetworkResult;
using nw::NeuralInputs;
using nw::NeuralOutputs;
using nw::NeuronId;
using nw::NeuronKind;
using nw::Sensors;
using nw::SynapseId;

NetworkBuildContext context(std::uint64_t seed = 0,
                            std::uint32_t slot = 0,
                            std::uint32_t generation = 1) {
    NetworkBuildContext out{};
    out.seed = seed;
    out.organism = nw::OrganismId{slot, generation};
    return out;
}

NeuronId add_hidden(Network& network) {
    NeuronId id{};
    const NetworkResult result = network.add_neuron(
        NeuronKind::Hidden, Activation::Identity, 0, 0, id);
    CHECK(result.ok());
    return id;
}

bool neuron_equal(const nw::Neuron* a, const nw::Neuron* b) {
    if (a == nullptr || b == nullptr) {
        return a == b;
    }
    return a->id.slot == b->id.slot &&
           a->id.generation == b->id.generation &&
           a->bias_q8_8 == b->bias_q8_8 &&
           a->output_q8_8 == b->output_q8_8 && a->kind == b->kind &&
           a->activation == b->activation && a->channel == b->channel &&
           a->flags == b->flags;
}

bool synapse_equal(const nw::Synapse* a, const nw::Synapse* b) {
    if (a == nullptr || b == nullptr) {
        return a == b;
    }
    return a->id.slot == b->id.slot &&
           a->id.generation == b->id.generation &&
           a->from.slot == b->from.slot &&
           a->from.generation == b->from.generation &&
           a->to.slot == b->to.slot &&
           a->to.generation == b->to.generation &&
           a->weight_q8_8 == b->weight_q8_8 && a->flags == b->flags &&
           a->reserved == b->reserved;
}

void check_neuron(const Network& network, std::uint16_t slot,
                  std::uint16_t generation, NeuronKind kind,
                  std::uint8_t channel) {
    const nw::Neuron* neuron = network.neuron(NeuronId{slot, generation});
    CHECK(neuron != nullptr);
    if (neuron == nullptr) {
        return;
    }
    CHECK(neuron->kind == kind);
    CHECK(neuron->activation == Activation::Identity);
    CHECK_EQ(neuron->channel, channel);
    CHECK_EQ(neuron->bias_q8_8, 0);
    CHECK_EQ(neuron->output_q8_8, 0);
    CHECK_EQ(neuron->flags, 0);
}

struct SynapseSpec {
    std::uint16_t from;
    std::uint16_t to;
    std::int16_t weight;
};

constexpr std::array<std::int16_t, 8> kExplorationWeights{{
    6, 4, 8, 5, 3, 2, 7, 1}};

const std::array<SynapseSpec, 80>& expected_synapses() {
    static const std::array<SynapseSpec, 80> specs{{
        {24, 0, 6},
        {24, 1, 4},
        {24, 2, 8},
        {24, 3, 5},
        {24, 4, 3},
        {24, 5, 2},
        {24, 6, 7},
        {24, 7, 1},
        {48, 0, 152},
        {49, 1, 144},
        {50, 2, 160},
        {51, 3, 148},
        {52, 4, 140},
        {53, 5, 136},
        {54, 6, 156},
        {55, 7, 132},
        {72, 0, 1024},
        {73, 1, 1024},
        {74, 2, 1024},
        {75, 3, 1024},
        {76, 4, 1024},
        {77, 5, 1024},
        {78, 6, 1024},
        {79, 7, 1024},
        {0, 0, -6}, {8, 0, -6}, {16, 0, -6}, {40, 0, -6}, {64, 0, -6},
        {1, 1, -4}, {9, 1, -4}, {17, 1, -4}, {41, 1, -4}, {65, 1, -4},
        {2, 2, -8}, {10, 2, -8}, {18, 2, -8}, {42, 2, -8}, {66, 2, -8},
        {3, 3, -5}, {11, 3, -5}, {19, 3, -5}, {43, 3, -5}, {67, 3, -5},
        {4, 4, -3}, {12, 4, -3}, {20, 4, -3}, {44, 4, -3}, {68, 4, -3},
        {5, 5, -2}, {13, 5, -2}, {21, 5, -2}, {45, 5, -2}, {69, 5, -2},
        {6, 6, -7}, {14, 6, -7}, {22, 6, -7}, {46, 6, -7}, {70, 6, -7},
        {7, 7, -1}, {15, 7, -1}, {23, 7, -1}, {47, 7, -1}, {71, 7, -1},
        {48, 10, 128},
        {49, 10, 128},
        {50, 10, 128},
        {51, 10, 128},
        {52, 10, 128},
        {53, 10, 128},
        {54, 10, 128},
        {55, 10, 128},
        {72, 10, 128},
        {73, 10, 128},
        {74, 10, 128},
        {75, 10, 128},
        {76, 10, 128},
        {77, 10, 128},
        {78, 10, 128},
        {79, 10, 128},
    }};
    return specs;
}

void check_default_synapses(const Network& network) {
    CHECK_EQ(network.active_synapse_count(), 80u);
    const auto& specs = expected_synapses();
    for (std::uint16_t slot = 0; slot < specs.size(); ++slot) {
        const nw::Synapse* synapse = network.synapse_at_slot(slot);
        CHECK(synapse != nullptr);
        if (synapse == nullptr) {
            continue;
        }
        const SynapseSpec& spec = specs[slot];
        CHECK_EQ(synapse->id.slot, slot);
        CHECK_EQ(synapse->from.slot, spec.from);
        CHECK_EQ(synapse->to.slot,
                 static_cast<std::uint16_t>(
                     nw::kNeuralInputChannels + spec.to));
        CHECK_EQ(synapse->weight_q8_8, spec.weight);
        CHECK_EQ(synapse->flags, nw::kSynapseFlagEnabled);
        CHECK_EQ(synapse->reserved, 0);
        const nw::Neuron* from = network.neuron(synapse->from);
        const nw::Neuron* to = network.neuron(synapse->to);
        CHECK(from != nullptr);
        CHECK(to != nullptr);
        if (from != nullptr && to != nullptr) {
            CHECK_EQ(from->channel, spec.from);
            CHECK_EQ(to->channel, spec.to);
        }
    }
    for (std::uint16_t slot = 80; slot < nw::kMaxSynapsesPerNetwork; ++slot) {
        CHECK(network.synapse_at_slot(slot) == nullptr);
    }
}

Sensors base_sensors() {
    Sensors sensors{};
    sensors.supported = 1;
    return sensors;
}

void set_item_food(Sensors& sensors, std::size_t direction) {
    sensors.item_present[direction] = 1;
    sensors.item_is_food[direction] = 1;
    sensors.item_freshness[direction] = 255;
}

void set_plant(Sensors& sensors, std::size_t direction,
               std::uint8_t edible = 255) {
    sensors.plant_present[direction] = 1;
    sensors.plant_edible[direction] = edible;
}

struct Outcome {
    NeuralOutputs outputs{};
    ActionCommand command{};
};

Outcome evaluate(Network& network, const Sensors& sensors) {
    NeuralInputs inputs{};
    nw::encode_sensors(sensors, inputs);
    Outcome out{};
    const NetworkResult result = network.evaluate(inputs, out.outputs);
    CHECK(result.ok());
    out.command = nw::decode_action(out.outputs);
    return out;
}

void check_outputs(const NeuralOutputs& outputs,
                   const std::array<nw::NeuralValue, 14>& expected) {
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK_EQ(outputs.values[i], expected[i]);
    }
}

void check_decision(Network& network, const Sensors& sensors,
                    const std::array<nw::NeuralValue, 14>& expected_outputs,
                    MoveDir expected_move, ActionKind expected_action) {
    const Outcome outcome = evaluate(network, sensors);
    check_outputs(outcome.outputs, expected_outputs);
    CHECK(outcome.command.move == expected_move);
    CHECK(outcome.command.action == expected_action);
}

} // namespace

TEST(neural_factory_default_topology) {
    Network network;
    const NetworkResult result =
        nw::build_default_network(network, context(1, 3, 7));
    CHECK(result.ok());
    CHECK(network.validate().ok());
    CHECK_EQ(network.active_neuron_count(), 94u);
    check_default_synapses(network);

    for (std::uint8_t channel = 0; channel < nw::kNeuralInputChannels;
         ++channel) {
        check_neuron(network, channel, 1, NeuronKind::Input, channel);
    }
    for (std::uint8_t channel = 0; channel < nw::kNeuralOutputChannels;
         ++channel) {
        check_neuron(network, static_cast<std::uint16_t>(nw::kNeuralInputChannels + channel), 1,
                     NeuronKind::Output, channel);
    }
}

TEST(neural_factory_schema_v3_capacity_and_hidden_slots) {
    Network network;
    CHECK(nw::build_default_network(network, context(1, 0, 1)).ok());
    CHECK_EQ(network.input_schema_version(), 3U);
    CHECK_EQ(network.output_schema_version(), 3U);
    CHECK(network.validate().ok());

    for (std::uint16_t i = 0; i < 34; ++i) {
        NeuronId id{};
        CHECK(network.add_neuron(NeuronKind::Hidden, Activation::Identity, 0,
                                 0, id)
                  .ok());
    }
    CHECK_EQ(network.active_neuron_count(), nw::kMaxNeuronsPerNetwork);
    NeuronId rejected{};
    CHECK(network.add_neuron(NeuronKind::Hidden, Activation::Identity, 0, 0,
                             rejected)
              .error == NetworkError::CapacityExhausted);
}

TEST(neural_factory_default_explores_east_without_food) {
    Network network;
    CHECK(nw::build_default_network(network, context(99, 0, 1)).ok());
    const std::array<nw::NeuralValue, 14> expected{{
        6, 4, 8, 5, 3, 2, 7, 1, 0, 0, 0, 0, 0, 0}};
    check_decision(network, base_sensors(), expected, MoveDir::E,
                   ActionKind::Move);
}

TEST(neural_factory_default_supported_gates_exploration) {
    Network network;
    CHECK(nw::build_default_network(network, context()).ok());

    Sensors unsupported{};
    const std::array<nw::NeuralValue, 14> expected{{
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
    check_decision(network, unsupported, expected, MoveDir::None,
                   ActionKind::Move);

    Sensors all_blocked = base_sensors();
    for (std::size_t direction = 0; direction < 8; ++direction) {
        all_blocked.terrain[direction] = 1;
    }
    check_decision(network, all_blocked, expected, MoveDir::None,
                   ActionKind::Move);
}

TEST(neural_factory_default_eight_direction_priority) {
    Network network;
    CHECK(nw::build_default_network(network, context()).ok());
    constexpr std::array<std::size_t, 8> priority{{
        2, 6, 0, 3, 1, 4, 5, 7}};
    constexpr std::array<MoveDir, 8> directions{{
        MoveDir::N, MoveDir::NE, MoveDir::E, MoveDir::SE,
        MoveDir::S, MoveDir::SW, MoveDir::W, MoveDir::NW}};

    for (std::size_t rank = 0; rank < priority.size(); ++rank) {
        Sensors sensors = base_sensors();
        for (std::size_t higher = 0; higher < rank; ++higher) {
            sensors.terrain[priority[higher]] = 1;
        }
        const std::size_t target = priority[rank];
        const Outcome outcome = evaluate(network, sensors);
        for (std::size_t direction = 0; direction < 8; ++direction) {
            bool blocked = false;
            for (std::size_t higher = 0; higher < rank; ++higher) {
                if (priority[higher] == direction) {
                    blocked = true;
                }
            }
            CHECK_EQ(outcome.outputs.values[direction],
                     blocked ? nw::NeuralValue{0}
                             : kExplorationWeights[direction]);
        }
        for (std::size_t channel = 8; channel < 14; ++channel) {
            CHECK_EQ(outcome.outputs.values[channel],
                     nw::NeuralValue{0});
        }
        CHECK(outcome.command.move == directions[target]);
        CHECK(outcome.command.action == ActionKind::Move);
    }
}

TEST(neural_factory_default_food_scenarios) {
    Network network;
    CHECK(nw::build_default_network(network, context()).ok());

    {
        Sensors sensors = base_sensors();
        set_item_food(sensors, 0);
        const std::array<nw::NeuralValue, 14> expected{{
            152, 4, 8, 5, 3, 2, 7, 1, 0, 0, 128, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::N,
                       ActionKind::Eat);
    }
    {
        Sensors sensors = base_sensors();
        set_item_food(sensors, 6);
        const std::array<nw::NeuralValue, 14> expected{{
            6, 4, 8, 5, 3, 2, 156, 1, 0, 0, 128, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::W,
                       ActionKind::Eat);
    }
    {
        Sensors sensors = base_sensors();
        set_item_food(sensors, 2);
        const std::array<nw::NeuralValue, 14> expected{{
            6, 4, 160, 5, 3, 2, 7, 1, 0, 0, 128, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::E,
                       ActionKind::Eat);
    }
    {
        Sensors sensors = base_sensors();
        set_plant(sensors, 0);
        const std::array<nw::NeuralValue, 14> expected{{
            256, 4, 8, 5, 3, 2, 7, 1, 0, 0, 128, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::N,
                       ActionKind::Eat);
    }
    {
        Sensors sensors = base_sensors();
        set_plant(sensors, 6);
        const std::array<nw::NeuralValue, 14> expected{{
            6, 4, 8, 5, 3, 2, 256, 1, 0, 0, 128, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::W,
                       ActionKind::Eat);
    }
    {
        Sensors sensors = base_sensors();
        set_plant(sensors, 0, 1);
        const std::array<nw::NeuralValue, 14> expected{{
            4, 4, 8, 5, 3, 2, 7, 1, 0, 0, 1, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::E,
                       ActionKind::Eat);
    }
}

TEST(neural_factory_default_obstacle_and_eat_scenarios) {
    Network network;
    CHECK(nw::build_default_network(network, context()).ok());

    {
        Sensors sensors = base_sensors();
        sensors.terrain[2] = 1;
        const std::array<nw::NeuralValue, 14> expected{{
            6, 4, 0, 5, 3, 2, 7, 1, 0, 0, 0, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::W,
                       ActionKind::Move);
    }
    {
        Sensors sensors = base_sensors();
        sensors.terrain[2] = 1;
        sensors.neighbour_body[6] = 1;
        const std::array<nw::NeuralValue, 14> expected{{
            6, 4, 0, 5, 3, 2, 0, 1, 0, 0, 0, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::N,
                       ActionKind::Move);
    }
    {
        Sensors sensors = base_sensors();
        sensors.terrain[2] = 1;
        sensors.neighbour_body[6] = 1;
        sensors.terrain[0] = -1;
        const std::array<nw::NeuralValue, 14> expected{{
            0, 4, 0, 5, 3, 2, 0, 1, 0, 0, 0, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::SE,
                       ActionKind::Move);
    }
    {
        Sensors sensors = base_sensors();
        set_item_food(sensors, 2);
        sensors.terrain[0] = 1;
        sensors.terrain[1] = 1;
        sensors.neighbour_body[3] = 1;
        sensors.terrain[4] = 1;
        sensors.terrain[5] = 1;
        sensors.terrain[6] = 1;
        sensors.terrain[7] = -1;
        const std::array<nw::NeuralValue, 14> expected{{
            0, 0, 160, 0, 0, 0, 0, 0, 0, 0, 128, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::E,
                       ActionKind::Eat);
    }
}

TEST(neural_factory_default_equal_signals_and_repeatability) {
    Network network;
    CHECK(nw::build_default_network(network, context()).ok());

    {
        Sensors sensors = base_sensors();
        set_item_food(sensors, 0);
        set_item_food(sensors, 6);
        const std::array<nw::NeuralValue, 14> expected{{
            152, 4, 8, 5, 3, 2, 156, 1, 0, 0, 256, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::W,
                       ActionKind::Eat);
    }
    {
        Sensors sensors = base_sensors();
        set_plant(sensors, 0);
        set_plant(sensors, 6);
        const std::array<nw::NeuralValue, 14> expected{{
            256, 4, 8, 5, 3, 2, 256, 1, 0, 0, 256, 0, 0, 0}};
        check_decision(network, sensors, expected, MoveDir::None,
                       ActionKind::Eat);
    }
    {
        Sensors sensors = base_sensors();
        set_item_food(sensors, 0);
        NeuralInputs inputs{};
        nw::encode_sensors(sensors, inputs);
        NeuralOutputs first{};
        CHECK(network.evaluate(inputs, first).ok());
        for (int i = 1; i < 3; ++i) {
            NeuralOutputs outputs{};
            CHECK(network.evaluate(inputs, outputs).ok());
            for (std::size_t channel = 0; channel < outputs.values.size();
                 ++channel) {
                CHECK_EQ(outputs.values[channel],
                         first.values[channel]);
            }
            const ActionCommand command = nw::decode_action(outputs);
            CHECK(command.move == MoveDir::N);
            CHECK(command.action == ActionKind::Eat);
        }
    }
    {
        Sensors sensors = base_sensors();
        set_item_food(sensors, 0);
        NeuralInputs inputs{};
        nw::encode_sensors(sensors, inputs);
        NeuralOutputs first{};
        NeuralOutputs second{};
        CHECK(network.evaluate(inputs, first).ok());
        CHECK(network.evaluate(inputs, second).ok());
        for (std::size_t channel = 0; channel < first.values.size();
             ++channel) {
            CHECK_EQ(first.values[channel], second.values[channel]);
        }
    }
}

TEST(neural_factory_default_sensor_change_is_immediate) {
    Network network;
    CHECK(nw::build_default_network(network, context()).ok());
    const Outcome before = evaluate(network, base_sensors());
    CHECK(before.command.move == MoveDir::E);
    CHECK(before.command.action == ActionKind::Move);

    Sensors sensors = base_sensors();
    set_item_food(sensors, 0);
    const Outcome after = evaluate(network, sensors);
    CHECK(after.command.move == MoveDir::N);
    CHECK(after.command.action == ActionKind::Eat);
    CHECK_EQ(after.outputs.values[9], 0);
    CHECK_EQ(after.outputs.values[10], 128);
}

TEST(neural_factory_schema2_factory_is_unchanged) {
    Network network;
    const NetworkResult result =
        nw::build_default_network_schema2(network, context(5, 2, 3));
    CHECK(result.ok());
    CHECK(network.validate().ok());
    CHECK_EQ(network.input_schema_version(), 2U);
    CHECK_EQ(network.output_schema_version(), 2U);
    CHECK_EQ(network.input_channel_count(), nw::kSchema2InputChannels);
    CHECK_EQ(network.output_channel_count(), nw::kSchema2OutputChannels);
    CHECK_EQ(network.active_neuron_count(), 78u);
    CHECK_EQ(network.active_synapse_count(), 0u);
    for (std::uint16_t slot = 0; slot < 78; ++slot) {
        const nw::Neuron* neuron = network.neuron_at_slot(slot);
        CHECK(neuron != nullptr);
        if (neuron != nullptr) {
            CHECK_EQ(neuron->bias_q8_8, 0);
            CHECK(neuron->activation == Activation::Identity);
        }
    }
}

TEST(neural_factory_clears_existing_network_and_preserves_generations) {
    Network network;
    const NeuronId hidden_a = add_hidden(network);
    const NeuronId hidden_b = add_hidden(network);
    SynapseId old_synapse{};
    CHECK(network.add_synapse(hidden_a, hidden_b, 128, old_synapse).ok());
    CHECK_EQ(network.active_neuron_count(), 2u);
    CHECK_EQ(network.active_synapse_count(), 1u);

    CHECK(nw::build_default_network(network, context(0, 0, 1)).ok());
    CHECK_EQ(network.active_neuron_count(), 94u);
    check_default_synapses(network);
    CHECK(network.neuron(hidden_a) == nullptr);
    CHECK(network.neuron(hidden_b) == nullptr);
    CHECK(network.synapse(old_synapse) == nullptr);

    check_neuron(network, 0, 2, NeuronKind::Input, 0);
    check_neuron(network, 1, 2, NeuronKind::Input, 1);
    for (std::uint8_t channel = 2; channel < nw::kNeuralInputChannels;
         ++channel) {
        check_neuron(network, channel, 1, NeuronKind::Input, channel);
    }
    for (std::uint8_t channel = 0; channel < nw::kNeuralOutputChannels;
         ++channel) {
        check_neuron(network, static_cast<std::uint16_t>(nw::kNeuralInputChannels + channel), 1,
                     NeuronKind::Output, channel);
    }
}

TEST(neural_factory_is_deterministic_and_ignores_context) {
    Network first;
    Network second;
    CHECK(nw::build_default_network(first, context(1, 0, 1)).ok());
    CHECK(nw::build_default_network(second, context(999, 31, 7)).ok());

    CHECK_EQ(first.active_neuron_count(), second.active_neuron_count());
    CHECK_EQ(first.active_synapse_count(), second.active_synapse_count());
    for (std::uint16_t slot = 0; slot < 94; ++slot) {
        const nw::Neuron* a = first.neuron_at_slot(slot);
        const nw::Neuron* b = second.neuron_at_slot(slot);
        CHECK(neuron_equal(a, b));
    }
    for (std::uint16_t slot = 0; slot < 50; ++slot) {
        const nw::Synapse* a = first.synapse_at_slot(slot);
        const nw::Synapse* b = second.synapse_at_slot(slot);
        CHECK(synapse_equal(a, b));
    }
}

TEST(neural_factory_returns_validation_result) {
    Network network;
    const NetworkResult result = nw::build_default_network(network, context());
    CHECK(result.ok());
    CHECK_EQ(result.error, nw::NetworkError::None);
    CHECK(network.validate().ok());
}
