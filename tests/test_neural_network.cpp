#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neuralworld/neural_network.h"
#include "neural_network_test_access.h"

namespace {

using nw::Activation;
using nw::Network;
using nw::NetworkError;
using nw::NeuronId;
using nw::NeuronKind;
using nw::SynapseId;

NeuronId add_hidden(Network& network, std::int16_t bias = 0) {
    NeuronId id{};
    const nw::NetworkResult result =
        network.add_neuron(NeuronKind::Hidden, Activation::Identity, 0, bias,
                           id);
    CHECK(result.ok());
    return id;
}

NeuronId add_input(Network& network, std::uint8_t channel) {
    NeuronId id{};
    const nw::NetworkResult result =
        network.add_neuron(NeuronKind::Input, Activation::Identity, channel, 0,
                           id);
    CHECK(result.ok());
    return id;
}

NeuronId add_output(Network& network, std::uint8_t channel) {
    NeuronId id{};
    const nw::NetworkResult result =
        network.add_neuron(NeuronKind::Output, Activation::Identity, channel, 0,
                           id);
    CHECK(result.ok());
    return id;
}

SynapseId add_synapse(Network& network, NeuronId from, NeuronId to,
                      std::int16_t weight = 256) {
    SynapseId id{};
    const nw::NetworkResult result =
        network.add_synapse(from, to, weight, id);
    CHECK(result.ok());
    return id;
}

TEST(network_empty_is_valid) {
    Network network;
    CHECK(network.active_neuron_count() == 0);
    CHECK(network.active_synapse_count() == 0);
    CHECK(network.validate().ok());
}

TEST(network_add_remove_neuron) {
    Network network;
    const NeuronId id = add_hidden(network, 17);
    CHECK_EQ(id.slot, 0u);
    CHECK_EQ(id.generation, 1u);
    CHECK_EQ(network.active_neuron_count(), 1u);
    const nw::Neuron* neuron = network.neuron(id);
    CHECK(neuron != nullptr);
    if (neuron != nullptr) {
        CHECK_EQ(neuron->bias_q8_8, 17);
        CHECK(neuron->kind == NeuronKind::Hidden);
        CHECK(neuron->activation == Activation::Identity);
    }
    CHECK(network.validate().ok());

    CHECK(network.remove_neuron(id).ok());
    CHECK(network.neuron(id) == nullptr);
    CHECK_EQ(network.active_neuron_count(), 0u);
    CHECK(network.validate().ok());
}

TEST(network_add_remove_synapse) {
    Network network;
    const NeuronId from = add_hidden(network);
    const NeuronId to = add_hidden(network);
    const SynapseId id = add_synapse(network, from, to, -128);
    CHECK_EQ(id.slot, 0u);
    CHECK_EQ(id.generation, 1u);
    CHECK_EQ(network.active_synapse_count(), 1u);
    const nw::Synapse* synapse = network.synapse(id);
    CHECK(synapse != nullptr);
    if (synapse != nullptr) {
        CHECK_EQ(synapse->weight_q8_8, -128);
        CHECK_EQ(synapse->flags & nw::kSynapseFlagEnabled,
                 nw::kSynapseFlagEnabled);
    }
    CHECK(network.validate().ok());
    CHECK(network.remove_synapse(id).ok());
    CHECK(network.synapse(id) == nullptr);
    CHECK_EQ(network.active_synapse_count(), 0u);
    CHECK(network.validate().ok());
}

TEST(network_slot_reuse_changes_generation) {
    Network network;
    const NeuronId old_id = add_hidden(network);
    CHECK(network.remove_neuron(old_id).ok());
    const NeuronId new_id = add_hidden(network);
    CHECK_EQ(new_id.slot, old_id.slot);
    CHECK_EQ(new_id.generation, old_id.generation + 1u);
    CHECK(network.neuron(old_id) == nullptr);
    CHECK(network.neuron(new_id) != nullptr);
    CHECK(network.validate().ok());
}

TEST(network_stale_ids_are_rejected) {
    Network network;
    const NeuronId old_id = add_hidden(network);
    CHECK(network.remove_neuron(old_id).ok());
    const NeuronId new_id = add_hidden(network);

    const nw::NetworkResult stale_remove = network.remove_neuron(old_id);
    CHECK(stale_remove.error == NetworkError::InvalidNeuronId);
    CHECK_EQ(network.active_neuron_count(), 1u);

    SynapseId synapse{};
    const nw::NetworkResult stale_endpoint =
        network.add_synapse(old_id, new_id, 256, synapse);
    CHECK(stale_endpoint.error == NetworkError::InvalidEndpoint);
    CHECK_EQ(network.active_synapse_count(), 0u);
}

TEST(network_generation_retirement) {
    Network network;
    const NeuronId id = add_hidden(network);
    nw::NetworkTestAccess::neuron(network, id.slot).id.generation =
        nw::kMaxGeneration;
    const NeuronId retired{id.slot, nw::kMaxGeneration};
    CHECK(network.remove_neuron(retired).ok());
    CHECK_EQ(network.active_neuron_count(), 0u);

    const NeuronId next = add_hidden(network);
    CHECK(next.slot != id.slot);
    CHECK(network.validate().ok());
}

TEST(network_duplicate_connection_rejected_even_when_disabled) {
    Network network;
    const NeuronId from = add_hidden(network);
    const NeuronId to = add_hidden(network);
    const SynapseId first = add_synapse(network, from, to);
    CHECK(network.set_synapse_enabled(first, false).ok());

    SynapseId duplicate{};
    const nw::NetworkResult result =
        network.add_synapse(from, to, 256, duplicate);
    CHECK(result.error == NetworkError::DuplicateConnection);
    CHECK_EQ(network.active_synapse_count(), 1u);
    CHECK(network.validate().ok());
}

TEST(network_input_cannot_receive_connections) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId hidden = add_hidden(network);

    SynapseId incoming{};
    const nw::NetworkResult result =
        network.add_synapse(hidden, input, 256, incoming);
    CHECK(result.error == NetworkError::InputHasIncoming);
    CHECK_EQ(network.active_synapse_count(), 0u);

    const SynapseId outgoing = add_synapse(network, input, hidden);
    CHECK(network.synapse(outgoing) != nullptr);
    CHECK(network.validate().ok());
}

TEST(network_output_can_receive_and_send) {
    Network network;
    const NeuronId output = add_output(network, 0);
    const NeuronId hidden = add_hidden(network);
    add_synapse(network, hidden, output);
    add_synapse(network, output, hidden);
    CHECK_EQ(network.active_synapse_count(), 2u);
    CHECK(network.validate().ok());
}

TEST(network_remove_neuron_removes_incident_synapses) {
    Network network;
    const NeuronId a = add_hidden(network);
    const NeuronId b = add_hidden(network);
    const NeuronId c = add_hidden(network);
    const SynapseId ab = add_synapse(network, a, b);
    const SynapseId bc = add_synapse(network, b, c);
    const SynapseId ca = add_synapse(network, c, a);
    CHECK_EQ(network.active_synapse_count(), 3u);

    CHECK(network.remove_neuron(b).ok());
    CHECK_EQ(network.active_synapse_count(), 1u);
    CHECK_EQ(network.active_neuron_count(), 2u);
    CHECK(network.synapse(ab) == nullptr);
    CHECK(network.synapse(bc) == nullptr);
    CHECK(network.synapse(ca) != nullptr);
    CHECK(network.validate().ok());
}

TEST(network_disabled_synapses_are_validated) {
    Network network;
    const NeuronId from = add_hidden(network);
    const NeuronId to = add_hidden(network);
    const SynapseId id = add_synapse(network, from, to);
    CHECK(network.set_synapse_enabled(id, false).ok());

    nw::NetworkTestAccess::synapse(network, id.slot).from =
        NeuronId{0, 9999};
    const nw::NetworkResult result = network.validate();
    CHECK(result.error == NetworkError::InvalidEndpoint);
}

TEST(network_invalid_structure_validation) {
    Network network;
    const NeuronId id = add_hidden(network);
    nw::NetworkTestAccess::neuron(network, id.slot).kind =
        static_cast<NeuronKind>(99);
    CHECK(network.validate().error == NetworkError::InvalidNeuronKind);

    Network another;
    const NeuronId another_id = add_hidden(another);
    nw::NetworkTestAccess::neuron(another, another_id.slot).activation =
        static_cast<Activation>(99);
    CHECK(another.validate().error == NetworkError::InvalidActivation);

    Network biased;
    const NeuronId biased_id = add_hidden(biased);
    nw::NetworkTestAccess::neuron(biased, biased_id.slot).bias_q8_8 =
        static_cast<std::int16_t>(nw::kMaxBiasQ8_8 + 1);
    CHECK(biased.validate().error == NetworkError::InvalidWeight);

    Network reserved;
    const NeuronId reserved_from = add_hidden(reserved);
    const NeuronId reserved_to = add_hidden(reserved);
    const SynapseId reserved_synapse =
        add_synapse(reserved, reserved_from, reserved_to);
    nw::NetworkTestAccess::synapse(reserved, reserved_synapse.slot).reserved = 1;
    CHECK(reserved.validate().error == NetworkError::InvalidSynapseFlags);
}

TEST(network_invalid_channel_and_bias) {
    Network network;
    NeuronId id{};
    CHECK(network.add_neuron(NeuronKind::Input, Activation::Identity, 40, 0,
                             id).error == NetworkError::InvalidChannel);
    CHECK(network.add_neuron(NeuronKind::Output, Activation::Identity, 9, 0,
                             id).error == NetworkError::InvalidChannel);
    CHECK(network.add_neuron(NeuronKind::Hidden, Activation::Identity, 1, 0,
                             id).error == NetworkError::InvalidChannel);
    CHECK(network.add_neuron(NeuronKind::Hidden, Activation::Identity, 0,
                             nw::kMaxBiasQ8_8 + 1, id)
              .error == NetworkError::InvalidWeight);
    CHECK_EQ(network.active_neuron_count(), 0u);
}

TEST(network_counter_consistency) {
    Network network;
    add_hidden(network);
    nw::NetworkTestAccess::active_neurons(network) = 0;
    CHECK(network.validate().error == NetworkError::CounterMismatch);

    Network another;
    nw::NetworkTestAccess::active_synapses(another) = 1;
    CHECK(another.validate().error == NetworkError::CounterMismatch);
}

TEST(network_schema_version_validation) {
    Network network;
    add_hidden(network);
    nw::NetworkTestAccess::input_schema(network) = 3;
    CHECK(network.validate().error == NetworkError::InvalidSchemaVersion);

    Network mixed;
    add_hidden(mixed);
    nw::NetworkTestAccess::input_schema(mixed) = 2;
    nw::NetworkTestAccess::output_schema(mixed) = 1;
    CHECK(mixed.validate().error == NetworkError::InvalidSchemaVersion);
}

TEST(network_schema1_and_schema2_channel_boundaries) {
    Network schema1;
    NeuronId id{};
    for (std::uint8_t channel = 0; channel < 40; ++channel) {
        CHECK(schema1.add_neuron(NeuronKind::Input, Activation::Identity,
                                 channel, 0, id)
                  .ok());
    }
    CHECK(schema1.add_neuron(NeuronKind::Input, Activation::Identity, 40, 0,
                             id).error == NetworkError::InvalidChannel);
    for (std::uint8_t channel = 0; channel < 9; ++channel) {
        CHECK(schema1.add_neuron(NeuronKind::Output, Activation::Identity,
                                 channel, 0, id)
                  .ok());
    }
    CHECK(schema1.add_neuron(NeuronKind::Output, Activation::Identity, 9, 0,
                             id).error == NetworkError::InvalidChannel);
    CHECK(schema1.validate().ok());

    Network schema2;
    schema2.set_schema_versions(2, 2);
    for (std::uint8_t channel = 0; channel < nw::kSchema2InputChannels;
         ++channel) {
        CHECK(schema2.add_neuron(NeuronKind::Input, Activation::Identity,
                                 channel, 0, id)
                  .ok());
    }
    CHECK(schema2.add_neuron(NeuronKind::Input, Activation::Identity,
                             nw::kSchema2InputChannels, 0, id)
              .error == NetworkError::InvalidChannel);
    for (std::uint8_t channel = 0; channel < nw::kNeuralOutputChannels;
         ++channel) {
        CHECK(schema2.add_neuron(NeuronKind::Output, Activation::Identity,
                                 channel, 0, id)
                  .ok());
    }
    CHECK(schema2.add_neuron(NeuronKind::Output, Activation::Identity,
                             nw::kNeuralOutputChannels, 0, id)
              .error == NetworkError::InvalidChannel);
    CHECK(schema2.validate().ok());
}

TEST(network_clear_preserves_neuron_generations) {
    Network network;
    const NeuronId first = add_hidden(network);
    network.clear();
    CHECK_EQ(network.active_neuron_count(), 0u);
    CHECK_EQ(network.active_synapse_count(), 0u);
    CHECK(network.neuron(first) == nullptr);
    CHECK(network.validate().ok());

    const NeuronId next = add_hidden(network);
    CHECK_EQ(next.slot, first.slot);
    CHECK_EQ(next.generation, first.generation + 1u);
    CHECK(network.neuron(first) == nullptr);
    CHECK(network.neuron(next) != nullptr);
    CHECK(network.validate().ok());
}

TEST(network_clear_preserves_synapse_generations) {
    Network network;
    const NeuronId a = add_hidden(network);
    const NeuronId b = add_hidden(network);
    const SynapseId first = add_synapse(network, a, b);
    network.clear();
    CHECK(network.synapse(first) == nullptr);

    const NeuronId a2 = add_hidden(network);
    const NeuronId b2 = add_hidden(network);
    CHECK_EQ(a2.slot, a.slot);
    CHECK_EQ(b2.slot, b.slot);
    const SynapseId next = add_synapse(network, a2, b2);
    CHECK_EQ(next.slot, first.slot);
    CHECK_EQ(next.generation, first.generation + 1u);
    CHECK(network.synapse(first) == nullptr);
    CHECK(network.synapse(next) != nullptr);
    CHECK(network.validate().ok());
}

TEST(network_clear_at_final_generation_retires) {
    Network network;
    const NeuronId id = add_hidden(network);
    nw::NetworkTestAccess::neuron(network, id.slot).id.generation =
        nw::kMaxGeneration;
    network.clear();
    CHECK(network.neuron(NeuronId{id.slot, nw::kMaxGeneration}) == nullptr);

    const NeuronId next = add_hidden(network);
    CHECK(next.slot != id.slot);
    CHECK(network.validate().ok());
}

TEST(network_repeated_clear_reuse) {
    Network network;
    NeuronId previous{};
    for (std::uint16_t expected = 1; expected <= 3; ++expected) {
        const NeuronId id = add_hidden(network);
        CHECK_EQ(id.slot, 0u);
        CHECK_EQ(id.generation, expected);
        if (previous.slot != nw::kInvalidNetworkSlot) {
            CHECK(network.neuron(previous) == nullptr);
        }
        previous = id;
        network.clear();
        CHECK(network.neuron(previous) == nullptr);
    }
}

TEST(network_clear_resets_counters_and_revision) {
    Network network;
    const NeuronId a = add_hidden(network);
    const NeuronId b = add_hidden(network);
    add_synapse(network, a, b);
    nw::NetworkTestAccess::topology_revision(network) = 123;
    network.clear();
    CHECK_EQ(network.active_neuron_count(), 0u);
    CHECK_EQ(network.active_synapse_count(), 0u);
    CHECK_EQ(nw::NetworkTestAccess::topology_revision(network), 0u);
    CHECK(network.validate().ok());
}

TEST(network_neuron_capacity) {
    Network network;
    std::array<NeuronId, nw::kMaxNeuronsPerNetwork> ids{};
    for (std::uint16_t i = 0; i < nw::kMaxNeuronsPerNetwork; ++i) {
        ids[i] = add_hidden(network);
    }
    CHECK_EQ(network.active_neuron_count(), nw::kMaxNeuronsPerNetwork);
    CHECK(network.validate().ok());

    NeuronId rejected{};
    const nw::NetworkResult result =
        network.add_neuron(NeuronKind::Hidden, Activation::Identity, 0, 0,
                           rejected);
    CHECK(result.error == NetworkError::CapacityExhausted);
    CHECK_EQ(network.active_neuron_count(), nw::kMaxNeuronsPerNetwork);
}

TEST(network_synapse_capacity) {
    Network network;
    std::array<NeuronId, nw::kMaxNeuronsPerNetwork> ids{};
    for (std::uint16_t i = 0; i < nw::kMaxNeuronsPerNetwork; ++i) {
        ids[i] = add_hidden(network);
    }

    std::uint16_t created = 0;
    for (std::uint16_t from = 0; from < 4 && created < nw::kMaxSynapsesPerNetwork;
         ++from) {
        for (std::uint16_t to = 0;
             to < 48 && created < nw::kMaxSynapsesPerNetwork; ++to) {
            const SynapseId id = add_synapse(network, ids[from], ids[to]);
            CHECK(id.slot != nw::kInvalidNetworkSlot);
            ++created;
        }
    }
    CHECK_EQ(network.active_synapse_count(), nw::kMaxSynapsesPerNetwork);
    CHECK(network.validate().ok());

    SynapseId rejected{};
    const nw::NetworkResult result =
        network.add_synapse(ids[4], ids[4], 256, rejected);
    CHECK(result.error == NetworkError::CapacityExhausted);
}

TEST(network_invalid_ids_do_not_mutate) {
    Network network;
    const NeuronId valid = add_hidden(network);
    const nw::NeuronId invalid{nw::kInvalidNetworkSlot, 0};
    CHECK(network.remove_neuron(invalid).error ==
          NetworkError::InvalidNeuronId);
    CHECK(network.remove_synapse(nw::SynapseId{}).error ==
          NetworkError::InvalidSynapseId);
    CHECK_EQ(network.active_neuron_count(), 1u);
    CHECK(network.neuron(valid) != nullptr);
}

TEST(network_clear_at_final_synapse_generation_retires) {
    Network network;
    const NeuronId from = add_hidden(network);
    const NeuronId to = add_hidden(network);
    const SynapseId old_id = add_synapse(network, from, to);

    nw::NetworkTestAccess::synapse(network, old_id.slot).id.generation =
        nw::kMaxGeneration;
    const SynapseId retired_id{old_id.slot, nw::kMaxGeneration};
    network.clear();
    CHECK(network.synapse(old_id) == nullptr);
    CHECK(network.synapse(retired_id) == nullptr);

    const NeuronId new_from = add_hidden(network);
    const NeuronId new_to = add_hidden(network);
    const SynapseId new_id = add_synapse(network, new_from, new_to);
    CHECK(new_id.slot != old_id.slot);
    CHECK(network.synapse(old_id) == nullptr);
    CHECK(network.validate().ok());
}

TEST(network_clear_preserves_inactive_slot_generations) {
    Network network;
    const NeuronId old_id = add_hidden(network);
    CHECK(network.remove_neuron(old_id).ok());
    CHECK(network.neuron(old_id) == nullptr);

    network.clear();
    const NeuronId new_id = add_hidden(network);
    CHECK_EQ(new_id.slot, old_id.slot);
    CHECK(new_id.generation > old_id.generation);
    CHECK(network.neuron(old_id) == nullptr);
    CHECK(network.neuron(new_id) != nullptr);
    CHECK(network.validate().ok());
}

TEST(network_validation_is_deterministic) {
    Network a;
    Network b;
    const NeuronId aid = add_hidden(a);
    const NeuronId bid = add_hidden(b);
    nw::NetworkTestAccess::neuron(a, aid.slot).kind =
        static_cast<NeuronKind>(99);
    nw::NetworkTestAccess::neuron(b, bid.slot).kind =
        static_cast<NeuronKind>(99);

    const nw::NetworkResult ra = a.validate();
    const nw::NetworkResult rb = b.validate();
    CHECK(ra.error == rb.error);
    CHECK_EQ(ra.slot, rb.slot);
}

TEST(network_evaluation_one_source_multiple_targets) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output0 = add_output(network, 0);
    const NeuronId output1 = add_output(network, 1);
    add_synapse(network, input, output0, 256);
    add_synapse(network, input, output1, 128);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    CHECK_EQ(outputs.values[1], 64);
}

TEST(network_evaluation_invalid_output_channel_is_atomic) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, input, output, 256);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(network.neuron(output)->output_q8_8, 128);
    outputs.values.fill(7);
    nw::NetworkTestAccess::neuron(network, output.slot).channel = 99;
    const std::uint64_t revision = nw::NetworkTestAccess::topology_revision(network);
    const std::uint16_t neuron_count = network.active_neuron_count();
    const std::uint16_t synapse_count = network.active_synapse_count();

    inputs.values[0] = 0;
    const nw::NetworkResult result = network.evaluate(inputs, outputs);
    CHECK(result.error == NetworkError::InvalidChannel);
    CHECK_EQ(network.neuron(output)->output_q8_8, 128);
    for (const nw::NeuralValue value : outputs.values) {
        CHECK_EQ(value, 7);
    }
    CHECK_EQ(nw::NetworkTestAccess::topology_revision(network), revision);
    CHECK_EQ(network.active_neuron_count(), neuron_count);
    CHECK_EQ(network.active_synapse_count(), synapse_count);
}

TEST(network_evaluation_missing_channels) {
    Network output_bias;
    NeuronId output{};
    CHECK(output_bias.add_neuron(NeuronKind::Output, Activation::Identity, 0,
                                 32, output).ok());
    nw::NeuralInputs inputs;
    inputs.values[5] = 128;
    nw::NeuralOutputs outputs;
    CHECK(output_bias.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 32);

    Network no_output;
    add_input(no_output, 0);
    CHECK(no_output.evaluate(inputs, outputs).ok());
    for (const nw::NeuralValue value : outputs.values) {
        CHECK_EQ(value, 0);
    }
}

TEST(network_evaluation_output_hidden_cycle) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    const NeuronId hidden = add_hidden(network);
    add_synapse(network, input, output, 256);
    add_synapse(network, output, hidden, 256);
    add_synapse(network, hidden, output, 128);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    CHECK_EQ(network.neuron(hidden)->output_q8_8, 0);
    inputs.values[0] = 0;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 0);
    CHECK_EQ(network.neuron(hidden)->output_q8_8, 128);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 64);
    CHECK_EQ(network.neuron(hidden)->output_q8_8, 0);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 0);
    CHECK_EQ(network.neuron(hidden)->output_q8_8, 64);
}

TEST(network_evaluation_repeated_without_feedback) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, input, output, 256);
    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
}

TEST(network_evaluation_hidden_relu_bias) {
    Network network;
    NeuronId hidden{};
    CHECK(network.add_neuron(NeuronKind::Hidden, Activation::Relu, 0, 512,
                             hidden).ok());
    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(network.neuron(hidden)->output_q8_8, 256);
}

TEST(network_evaluation_input_bounds) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, input, output, 256);
    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    inputs.values[0] = 256;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 256);
    inputs.values[0] = -256;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], -256);
}

TEST(network_evaluation_max_fan_in) {
    Network network;
    std::array<NeuronId, 64> hidden{};
    for (std::uint16_t i = 0; i < 63; ++i) {
        hidden[i] = add_hidden(network, 1024);
    }
    NeuronId output{};
    CHECK(network.add_neuron(NeuronKind::Output, Activation::Identity, 0, 1024,
                             output).ok());
    for (std::uint16_t i = 0; i < 63; ++i) {
        add_synapse(network, hidden[i], output, 1024);
    }
    add_synapse(network, output, output, 1024);
    CHECK(network.validate().ok());

    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 256);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 256);
}

TEST(network_evaluation_all_input_channels_invalid) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, input, output, 256);
    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    const nw::NeuralValue before = network.neuron(output)->output_q8_8;
    outputs.values.fill(7);
    for (std::uint8_t channel = 0; channel < nw::kNeuralInputChannels;
         ++channel) {
        inputs.values = {};
        inputs.values[channel] = 257;
        const nw::NetworkResult result = network.evaluate(inputs, outputs);
        CHECK(result.error == NetworkError::InvalidInputValue);
        CHECK_EQ(result.input_channel, channel);
        for (const nw::NeuralValue value : outputs.values) {
            CHECK_EQ(value, 7);
        }
        CHECK_EQ(network.neuron(output)->output_q8_8, before);
    }
}

TEST(network_evaluation_reset_preserves_structure) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    const NeuronId hidden = add_hidden(network, 64);
    const SynapseId input_synapse = add_synapse(network, input, hidden, 256);
    const SynapseId output_synapse = add_synapse(network, hidden, output, 128);

    std::array<nw::Neuron, nw::kMaxNeuronsPerNetwork> neurons_before{};
    std::array<nw::Synapse, nw::kMaxSynapsesPerNetwork> synapses_before{};
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        neurons_before[slot] = nw::NetworkTestAccess::neuron(network, slot);
    }
    for (std::uint16_t slot = 0; slot < nw::kMaxSynapsesPerNetwork; ++slot) {
        synapses_before[slot] = nw::NetworkTestAccess::synapse(network, slot);
    }
    const std::uint64_t revision = nw::NetworkTestAccess::topology_revision(network);
    const std::uint32_t input_schema = nw::NetworkTestAccess::input_schema(network);
    const std::uint32_t output_schema = nw::NetworkTestAccess::output_schema(network);
    const std::uint16_t neuron_count = network.active_neuron_count();
    const std::uint16_t synapse_count = network.active_synapse_count();

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    network.reset_state();
    network.reset_state();

    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        const nw::Neuron& before = neurons_before[slot];
        const nw::Neuron& after = nw::NetworkTestAccess::neuron(network, slot);
        CHECK_EQ(after.id.slot, before.id.slot);
        CHECK_EQ(after.id.generation, before.id.generation);
        CHECK_EQ(after.bias_q8_8, before.bias_q8_8);
        CHECK_EQ(after.kind, before.kind);
        CHECK_EQ(after.activation, before.activation);
        CHECK_EQ(after.channel, before.channel);
        CHECK_EQ(after.flags, before.flags);
        if (after.id.slot == slot &&
            (after.kind == NeuronKind::Hidden ||
             after.kind == NeuronKind::Output)) {
            CHECK_EQ(after.output_q8_8, 0);
        } else if (after.id.slot == slot) {
            CHECK_EQ(after.output_q8_8, 0);
        }
    }
    for (std::uint16_t slot = 0; slot < nw::kMaxSynapsesPerNetwork; ++slot) {
        const nw::Synapse& before = synapses_before[slot];
        const nw::Synapse& after = nw::NetworkTestAccess::synapse(network, slot);
        CHECK_EQ(after.id.slot, before.id.slot);
        CHECK_EQ(after.id.generation, before.id.generation);
        CHECK_EQ(after.from.slot, before.from.slot);
        CHECK_EQ(after.from.generation, before.from.generation);
        CHECK_EQ(after.to.slot, before.to.slot);
        CHECK_EQ(after.to.generation, before.to.generation);
        CHECK_EQ(after.weight_q8_8, before.weight_q8_8);
        CHECK_EQ(after.flags, before.flags);
        CHECK_EQ(after.reserved, before.reserved);
    }
    CHECK_EQ(nw::NetworkTestAccess::topology_revision(network), revision);
    CHECK_EQ(nw::NetworkTestAccess::input_schema(network), input_schema);
    CHECK_EQ(nw::NetworkTestAccess::output_schema(network), output_schema);
    CHECK_EQ(network.active_neuron_count(), neuron_count);
    CHECK_EQ(network.active_synapse_count(), synapse_count);
    CHECK(network.neuron(input) != nullptr);
    CHECK(network.neuron(output) != nullptr);
    CHECK(network.neuron(hidden) != nullptr);
    CHECK(network.synapse(input_synapse) != nullptr);
    CHECK(network.synapse(output_synapse) != nullptr);
    CHECK(network.validate().ok());
}

TEST(network_evaluation_empty_network) {
    Network network;
    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    outputs.values.fill(7);

    const nw::NetworkResult result = network.evaluate(inputs, outputs);
    CHECK(result.ok());
    for (const nw::NeuralValue value : outputs.values) {
        CHECK_EQ(value, 0);
    }
    CHECK(network.validate().ok());
    CHECK_EQ(network.active_neuron_count(), 0u);
    CHECK_EQ(network.active_synapse_count(), 0u);
}

} // namespace

TEST(network_evaluation_hidden_output_latency) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId hidden = add_hidden(network);
    NeuronId output{};
    CHECK(network.add_neuron(NeuronKind::Output, Activation::Identity, 0, 32,
                             output).ok());
    add_synapse(network, input, hidden, 256);
    add_synapse(network, hidden, output, 128);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;

    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(network.neuron(hidden)->output_q8_8, 128);
    CHECK_EQ(outputs.values[0], 32);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(network.neuron(hidden)->output_q8_8, 128);
    CHECK_EQ(outputs.values[0], 96);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 96);
}

TEST(network_evaluation_multiple_inputs) {
    Network network;
    const NeuronId a = add_input(network, 0);
    const NeuronId b = add_input(network, 1);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, a, output, 256);
    add_synapse(network, b, output, 256);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    inputs.values[1] = -64;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 64);
}

TEST(network_evaluation_per_edge_rounding) {
    Network network;
    const NeuronId a = add_input(network, 0);
    const NeuronId b = add_input(network, 1);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, a, output, 1);
    add_synapse(network, b, output, 1);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    inputs.values[1] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 2);
}

TEST(network_evaluation_activations_and_bounds) {
    Network identity;
    NeuronId identity_id{};
    CHECK(identity.add_neuron(NeuronKind::Output, Activation::Identity, 0, 512,
                              identity_id).ok());
    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    CHECK(identity.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 256);

    Network relu;
    NeuronId relu_id{};
    CHECK(relu.add_neuron(NeuronKind::Output, Activation::Relu, 0, -128,
                          relu_id).ok());
    CHECK(relu.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 0);
}

TEST(network_evaluation_negative_weight_and_max_weight) {
    Network negative;
    const NeuronId in_neg = add_input(negative, 0);
    const NeuronId out_neg = add_output(negative, 0);
    add_synapse(negative, in_neg, out_neg, -128);
    nw::NeuralInputs inputs;
    inputs.values[0] = 256;
    nw::NeuralOutputs outputs;
    CHECK(negative.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], -128);

    Network saturated;
    const NeuronId in_max = add_input(saturated, 0);
    const NeuronId out_max = add_output(saturated, 0);
    add_synapse(saturated, in_max, out_max, 1024);
    CHECK(saturated.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 256);
}

TEST(network_evaluation_q8_helpers) {
    CHECK_EQ(nw::NetworkTestAccess::q8_mul(256, 256), 256);
    CHECK_EQ(nw::NetworkTestAccess::q8_mul(1, 128), 1);
    CHECK_EQ(nw::NetworkTestAccess::q8_mul(-1, 128), -1);
    CHECK_EQ(nw::NetworkTestAccess::q8_mul(-129, 128), -65);
    CHECK_EQ(nw::NetworkTestAccess::q8_add_sat(197632, 1024), 198656);
    CHECK_EQ(nw::NetworkTestAccess::q8_add_sat(1048000, 1024), 1048576);
    CHECK_EQ(nw::NetworkTestAccess::q8_add_sat(-1048000, -1024), -1048576);
}

TEST(network_evaluation_disabled_and_removed_synapse) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    const SynapseId synapse = add_synapse(network, input, output, 256);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);

    CHECK(network.set_synapse_enabled(synapse, false).ok());
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 0);
    CHECK(network.set_synapse_enabled(synapse, true).ok());
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    CHECK(network.remove_synapse(synapse).ok());
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 0);
}

TEST(network_evaluation_self_loop) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, input, output, 256);
    add_synapse(network, output, output, 128);

    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    inputs.values[0] = 128;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    inputs.values[0] = 0;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 64);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 32);
}

TEST(network_evaluation_two_neuron_cycle) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId a = add_output(network, 0);
    const NeuronId b = add_output(network, 1);
    add_synapse(network, input, a, 256);
    add_synapse(network, a, b, 256);
    add_synapse(network, b, a, 128);

    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    inputs.values[0] = 128;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    CHECK_EQ(outputs.values[1], 0);
    inputs.values[0] = 0;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 0);
    CHECK_EQ(outputs.values[1], 128);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 64);
    CHECK_EQ(outputs.values[1], 0);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 0);
    CHECK_EQ(outputs.values[1], 64);
}

TEST(network_evaluation_reset_state) {
    Network network;
    const NeuronId input = add_input(network, 0);
    const NeuronId output = add_output(network, 0);
    add_synapse(network, input, output, 256);
    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);

    const std::uint16_t neurons_before = network.active_neuron_count();
    const std::uint16_t synapses_before = network.active_synapse_count();
    const std::uint64_t revision_before =
        nw::NetworkTestAccess::topology_revision(network);
    network.reset_state();
    CHECK_EQ(network.neuron(output)->output_q8_8, 0);
    CHECK_EQ(network.active_neuron_count(), neurons_before);
    CHECK_EQ(network.active_synapse_count(), synapses_before);
    CHECK_EQ(nw::NetworkTestAccess::topology_revision(network),
             revision_before);
    CHECK(network.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    network.reset_state();
    network.reset_state();
    CHECK(network.validate().ok());
}

TEST(network_evaluation_independent_networks) {
    Network a;
    Network b;
    const NeuronId a_in = add_input(a, 0);
    const NeuronId a_out = add_output(a, 0);
    const NeuronId b_in = add_input(b, 0);
    const NeuronId b_out = add_output(b, 0);
    add_synapse(a, a_in, a_out, 256);
    add_synapse(b, b_in, b_out, 256);

    nw::NeuralInputs inputs;
    inputs.values[0] = 128;
    nw::NeuralOutputs outputs;
    CHECK(a.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    outputs.values.fill(0);
    CHECK(b.evaluate(inputs, outputs).ok());
    CHECK_EQ(outputs.values[0], 128);
    CHECK_EQ(a.neuron(a_out)->output_q8_8, 128);
    CHECK_EQ(b.neuron(b_out)->output_q8_8, 128);
}

TEST(network_evaluation_invalid_input_is_atomic) {
    Network network;
    const NeuronId output = add_output(network, 0);
    nw::NeuralInputs inputs;
    nw::NeuralOutputs outputs;
    CHECK(network.evaluate(inputs, outputs).ok());
    const nw::NeuralValue before = network.neuron(output)->output_q8_8;
    outputs.values.fill(7);
    const std::uint64_t revision = nw::NetworkTestAccess::topology_revision(network);
    const std::uint16_t neuron_count = network.active_neuron_count();
    const std::uint16_t synapse_count = network.active_synapse_count();

    inputs.values[0] = 257;
    const nw::NetworkResult first = network.evaluate(inputs, outputs);
    CHECK(first.error == NetworkError::InvalidInputValue);
    CHECK_EQ(first.input_channel, 0);
    for (const nw::NeuralValue value : outputs.values) {
        CHECK_EQ(value, 7);
    }
    CHECK_EQ(network.neuron(output)->output_q8_8, before);
    CHECK_EQ(nw::NetworkTestAccess::topology_revision(network), revision);
    CHECK_EQ(network.active_neuron_count(), neuron_count);
    CHECK_EQ(network.active_synapse_count(), synapse_count);

    inputs.values[0] = 0;
    inputs.values[nw::kNeuralInputChannels - 1] = -257;
    const nw::NetworkResult last = network.evaluate(inputs, outputs);
    CHECK(last.error == NetworkError::InvalidInputValue);
    CHECK_EQ(last.input_channel, nw::kNeuralInputChannels - 1);
    for (const nw::NeuralValue value : outputs.values) {
        CHECK_EQ(value, 7);
    }
    CHECK_EQ(network.neuron(output)->output_q8_8, before);
}
