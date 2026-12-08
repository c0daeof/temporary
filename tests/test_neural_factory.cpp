#include "test_framework.h"

#include <cstdint>

#include "neuralworld/neural_io.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/sensors.h"

namespace {

using nw::Activation;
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

} // namespace

TEST(neural_factory_default_topology) {
    Network network;
    const NetworkResult result =
        nw::build_default_network(network, context(1, 3, 7));
    CHECK(result.ok());
    CHECK(network.validate().ok());
    CHECK_EQ(network.active_neuron_count(), 78u);
    CHECK_EQ(network.active_synapse_count(), 0u);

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

TEST(neural_factory_schema_v2_capacity_and_hidden_slots) {
    Network network;
    CHECK(nw::build_default_network(network, context(1, 0, 1)).ok());
    CHECK_EQ(network.input_schema_version(), 2U);
    CHECK_EQ(network.output_schema_version(), 2U);
    CHECK(network.validate().ok());

    for (std::uint16_t i = 0; i < 18; ++i) {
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

TEST(neural_factory_default_is_neutral) {
    Network network;
    CHECK(nw::build_default_network(network, context(99, 0, 1)).ok());

    Sensors sensors{};
    sensors.terrain[0] = -1;
    sensors.terrain[3] = 1;
    sensors.neighbour_body[5] = 1;
    sensors.supported = 1;
    sensors.last_intent = nw::MoveDir::SE;
    sensors.energy = 500;
    sensors.max_energy = 1000;
    sensors.health = 250;
    sensors.max_health = 1000;

    NeuralInputs inputs{};
    NeuralOutputs outputs{};
    nw::encode_sensors(sensors, inputs);
    CHECK(network.evaluate(inputs, outputs).ok());
    for (const nw::NeuralValue value : outputs.values) {
        CHECK_EQ(value, 0);
    }
    CHECK(nw::decode_action(outputs).move == nw::MoveDir::None);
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
    CHECK_EQ(network.active_neuron_count(), 78u);
    CHECK_EQ(network.active_synapse_count(), 0u);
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
    for (std::uint16_t slot = 0; slot < 78; ++slot) {
        const nw::Neuron* a = first.neuron(NeuronId{slot, 1});
        const nw::Neuron* b = second.neuron(NeuronId{slot, 1});
        CHECK(neuron_equal(a, b));
    }
}

TEST(neural_factory_returns_validation_result) {
    Network network;
    const NetworkResult result = nw::build_default_network(network, context());
    CHECK(result.ok());
    CHECK_EQ(result.error, nw::NetworkError::None);
    CHECK(network.validate().ok());
}
