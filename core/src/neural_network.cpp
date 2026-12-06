#include "neuralworld/neural_network.h"

#include <array>
#include <cstdint>

namespace nw {
namespace {

NetworkResult make_error(NetworkError error, NeuronId neuron = {},
                         SynapseId synapse = {},
                         std::uint16_t slot = kInvalidNetworkSlot) {
    NetworkResult result;
    result.error = error;
    result.neuron = neuron;
    result.synapse = synapse;
    result.slot = slot;
    return result;
}

bool same_neuron(NeuronId a, NeuronId b) {
    return a.slot == b.slot && a.generation == b.generation;
}

bool weight_valid(NeuralWeight value) {
    return value >= -kMaxWeightQ8_8 && value <= kMaxWeightQ8_8;
}

bool bias_valid(NeuralWeight value) {
    return value >= -kMaxBiasQ8_8 && value <= kMaxBiasQ8_8;
}

} // namespace

std::uint16_t Network::find_neuron_slot(NeuronId id) const noexcept {
    if (id.slot >= kMaxNeuronsPerNetwork) {
        return kInvalidNetworkSlot;
    }
    const Neuron& neuron = neurons_[id.slot];
    if (neuron.id.slot != id.slot || neuron.id.generation != id.generation) {
        return kInvalidNetworkSlot;
    }
    return id.slot;
}

std::uint16_t Network::find_synapse_slot(SynapseId id) const noexcept {
    if (id.slot >= kMaxSynapsesPerNetwork) {
        return kInvalidNetworkSlot;
    }
    const Synapse& synapse = synapses_[id.slot];
    if (synapse.id.slot != id.slot ||
        synapse.id.generation != id.generation) {
        return kInvalidNetworkSlot;
    }
    return id.slot;
}

std::uint16_t Network::find_free_neuron_slot() const noexcept {
    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        const Neuron& neuron = neurons_[slot];
        if (neuron.id.slot == kInvalidNetworkSlot &&
            neuron.id.generation != kMaxGeneration) {
            return slot;
        }
    }
    return kInvalidNetworkSlot;
}

std::uint16_t Network::find_free_synapse_slot() const noexcept {
    for (std::uint16_t slot = 0; slot < kMaxSynapsesPerNetwork; ++slot) {
        const Synapse& synapse = synapses_[slot];
        if (synapse.id.slot == kInvalidNetworkSlot &&
            synapse.id.generation != kMaxGeneration) {
            return slot;
        }
    }
    return kInvalidNetworkSlot;
}

bool Network::valid_kind(NeuronKind kind) noexcept {
    return kind == NeuronKind::Input || kind == NeuronKind::Hidden ||
           kind == NeuronKind::Output;
}

bool Network::valid_activation(Activation activation) noexcept {
    return activation == Activation::Identity || activation == Activation::Relu;
}

bool Network::valid_channel(NeuronKind kind, std::uint8_t channel) noexcept {
    switch (kind) {
    case NeuronKind::Input:
        return channel < kNeuralInputChannels;
    case NeuronKind::Output:
        return channel < kNeuralOutputChannels;
    case NeuronKind::Hidden:
        return channel == 0;
    }
    return false;
}

void Network::bump_revision() noexcept {
    if (topology_revision_ != UINT64_MAX) {
        ++topology_revision_;
    }
}

NetworkResult Network::add_neuron(NeuronKind kind, Activation activation,
                                  std::uint8_t channel, NeuralWeight bias_q8_8,
                                  NeuronId& out) noexcept {
    out = NeuronId{};
    if (!valid_kind(kind)) {
        return make_error(NetworkError::InvalidNeuronKind);
    }
    if (!valid_activation(activation)) {
        return make_error(NetworkError::InvalidActivation);
    }
    if (!valid_channel(kind, channel)) {
        return make_error(NetworkError::InvalidChannel);
    }
    if (!bias_valid(bias_q8_8)) {
        return make_error(NetworkError::InvalidWeight);
    }

    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        const Neuron& neuron = neurons_[slot];
        if (neuron.id.slot == kInvalidNetworkSlot) {
            continue;
        }
        if (neuron.kind != kind || neuron.channel != channel) {
            continue;
        }
        if (kind == NeuronKind::Input) {
            return make_error(NetworkError::DuplicateInputChannel,
                              NeuronId{}, {}, slot);
        }
        if (kind == NeuronKind::Output) {
            return make_error(NetworkError::DuplicateOutputChannel,
                              NeuronId{}, {}, slot);
        }
    }

    const std::uint16_t slot = find_free_neuron_slot();
    if (slot == kInvalidNetworkSlot) {
        return make_error(NetworkError::CapacityExhausted);
    }
    const std::uint16_t generation =
        static_cast<std::uint16_t>(neurons_[slot].id.generation + 1u);
    Neuron neuron{};
    neuron.id = NeuronId{slot, generation};
    neuron.bias_q8_8 = bias_q8_8;
    neuron.kind = kind;
    neuron.activation = activation;
    neuron.channel = channel;
    neuron.flags = 0;
    neurons_[slot] = neuron;
    ++active_neurons_;
    bump_revision();
    out = neuron.id;
    return NetworkResult{};
}

NetworkResult Network::remove_neuron(NeuronId id) noexcept {
    const std::uint16_t slot = find_neuron_slot(id);
    if (slot == kInvalidNetworkSlot) {
        return make_error(NetworkError::InvalidNeuronId, id, {}, id.slot);
    }

    for (std::uint16_t synapse_slot = 0;
         synapse_slot < kMaxSynapsesPerNetwork; ++synapse_slot) {
        Synapse& synapse = synapses_[synapse_slot];
        if (synapse.id.slot == kInvalidNetworkSlot) {
            continue;
        }
        if (!same_neuron(synapse.from, id) && !same_neuron(synapse.to, id)) {
            continue;
        }
        const std::uint16_t generation = synapse.id.generation;
        synapse = Synapse{};
        synapse.id.generation = generation;
        --active_synapses_;
    }

    const std::uint16_t generation = neurons_[slot].id.generation;
    neurons_[slot] = Neuron{};
    neurons_[slot].id.generation = generation;
    --active_neurons_;
    bump_revision();
    return NetworkResult{};
}

const Neuron* Network::neuron(NeuronId id) const noexcept {
    const std::uint16_t slot = find_neuron_slot(id);
    return slot == kInvalidNetworkSlot ? nullptr : &neurons_[slot];
}

NetworkResult Network::add_synapse(NeuronId from, NeuronId to,
                                   NeuralWeight weight_q8_8,
                                   SynapseId& out) noexcept {
    out = SynapseId{};
    const std::uint16_t from_slot = find_neuron_slot(from);
    if (from_slot == kInvalidNetworkSlot) {
        return make_error(NetworkError::InvalidEndpoint, from, {}, from.slot);
    }
    const std::uint16_t to_slot = find_neuron_slot(to);
    if (to_slot == kInvalidNetworkSlot) {
        return make_error(NetworkError::InvalidEndpoint, to, {}, to.slot);
    }
    if (neurons_[to_slot].kind == NeuronKind::Input) {
        return make_error(NetworkError::InputHasIncoming, to, {}, to.slot);
    }
    if (!weight_valid(weight_q8_8)) {
        return make_error(NetworkError::InvalidWeight, to, {}, to.slot);
    }

    for (std::uint16_t slot = 0; slot < kMaxSynapsesPerNetwork; ++slot) {
        const Synapse& synapse = synapses_[slot];
        if (synapse.id.slot == kInvalidNetworkSlot) {
            continue;
        }
        if (same_neuron(synapse.from, from) &&
            same_neuron(synapse.to, to)) {
            return make_error(NetworkError::DuplicateConnection, to, synapse.id,
                              slot);
        }
    }

    const std::uint16_t slot = find_free_synapse_slot();
    if (slot == kInvalidNetworkSlot) {
        return make_error(NetworkError::CapacityExhausted);
    }
    const std::uint16_t generation =
        static_cast<std::uint16_t>(synapses_[slot].id.generation + 1u);
    Synapse synapse{};
    synapse.id = SynapseId{slot, generation};
    synapse.from = from;
    synapse.to = to;
    synapse.weight_q8_8 = weight_q8_8;
    synapse.flags = kSynapseFlagEnabled;
    synapses_[slot] = synapse;
    ++active_synapses_;
    bump_revision();
    out = synapse.id;
    return NetworkResult{};
}

NetworkResult Network::remove_synapse(SynapseId id) noexcept {
    const std::uint16_t slot = find_synapse_slot(id);
    if (slot == kInvalidNetworkSlot) {
        return make_error(NetworkError::InvalidSynapseId, {}, id, id.slot);
    }
    const std::uint16_t generation = synapses_[slot].id.generation;
    synapses_[slot] = Synapse{};
    synapses_[slot].id.generation = generation;
    --active_synapses_;
    bump_revision();
    return NetworkResult{};
}

NetworkResult Network::set_synapse_enabled(SynapseId id,
                                           bool enabled) noexcept {
    const std::uint16_t slot = find_synapse_slot(id);
    if (slot == kInvalidNetworkSlot) {
        return make_error(NetworkError::InvalidSynapseId, {}, id, id.slot);
    }
    if (enabled) {
        synapses_[slot].flags |= kSynapseFlagEnabled;
    } else {
        synapses_[slot].flags &= static_cast<std::uint8_t>(
            ~static_cast<std::uint8_t>(kSynapseFlagEnabled));
    }
    bump_revision();
    return NetworkResult{};
}

const Synapse* Network::synapse(SynapseId id) const noexcept {
    const std::uint16_t slot = find_synapse_slot(id);
    return slot == kInvalidNetworkSlot ? nullptr : &synapses_[slot];
}

void Network::clear() noexcept {
    // Reset payloads and counters, but preserve generation history. Resetting
    // generations would allow an old ID to become valid again after clear().
    for (Neuron& neuron : neurons_) {
        const std::uint16_t generation = neuron.id.generation;
        neuron = Neuron{};
        neuron.id.generation = generation;
    }
    for (Synapse& synapse : synapses_) {
        const std::uint16_t generation = synapse.id.generation;
        synapse = Synapse{};
        synapse.id.generation = generation;
    }
    active_neurons_ = 0;
    active_synapses_ = 0;
    topology_revision_ = 0;
    input_schema_version_ = 1;
    output_schema_version_ = 1;
}

NetworkResult Network::validate() const noexcept {
    if (active_neurons_ > kMaxNeuronsPerNetwork ||
        active_synapses_ > kMaxSynapsesPerNetwork) {
        return make_error(NetworkError::CapacityExhausted);
    }

    std::array<std::uint8_t, kNeuralInputChannels> input_channels{};
    std::array<std::uint8_t, kNeuralOutputChannels> output_channels{};
    std::uint16_t computed_neurons = 0;

    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        const Neuron& neuron = neurons_[slot];
        if (neuron.id.slot == kInvalidNetworkSlot) {
            continue;
        }
        if (neuron.id.slot != slot || neuron.id.generation == 0) {
            return make_error(NetworkError::InvalidNeuronId, neuron.id, {},
                              slot);
        }
        if (neuron.flags != 0) {
            return make_error(NetworkError::InvalidNeuronFlags, neuron.id, {},
                              slot);
        }
        if (!bias_valid(neuron.bias_q8_8)) {
            return make_error(NetworkError::InvalidWeight, neuron.id, {},
                              slot);
        }
        if (!valid_kind(neuron.kind)) {
            return make_error(NetworkError::InvalidNeuronKind, neuron.id, {},
                              slot);
        }
        if (!valid_activation(neuron.activation)) {
            return make_error(NetworkError::InvalidActivation, neuron.id, {},
                              slot);
        }
        if (!valid_channel(neuron.kind, neuron.channel)) {
            return make_error(NetworkError::InvalidChannel, neuron.id, {},
                              slot);
        }
        if (neuron.kind == NeuronKind::Input) {
            if (input_channels[neuron.channel] != 0) {
                return make_error(NetworkError::DuplicateInputChannel,
                                  neuron.id, {}, slot);
            }
            input_channels[neuron.channel] = 1;
        } else if (neuron.kind == NeuronKind::Output) {
            if (output_channels[neuron.channel] != 0) {
                return make_error(NetworkError::DuplicateOutputChannel,
                                  neuron.id, {}, slot);
            }
            output_channels[neuron.channel] = 1;
        }
        ++computed_neurons;
    }

    if (computed_neurons != active_neurons_) {
        return make_error(NetworkError::CounterMismatch);
    }

    std::uint16_t computed_synapses = 0;
    for (std::uint16_t slot = 0; slot < kMaxSynapsesPerNetwork; ++slot) {
        const Synapse& synapse = synapses_[slot];
        if (synapse.id.slot == kInvalidNetworkSlot) {
            continue;
        }
        if (synapse.id.slot != slot || synapse.id.generation == 0) {
            return make_error(NetworkError::InvalidSynapseId, {}, synapse.id,
                              slot);
        }
        if (synapse.reserved != 0 ||
            (synapse.flags & static_cast<std::uint8_t>(
                 ~static_cast<std::uint8_t>(kSynapseFlagEnabled))) != 0) {
            return make_error(NetworkError::InvalidSynapseFlags, {},
                              synapse.id, slot);
        }
        if (!weight_valid(synapse.weight_q8_8)) {
            return make_error(NetworkError::InvalidWeight, synapse.to,
                              synapse.id, slot);
        }
        if (find_neuron_slot(synapse.from) == kInvalidNetworkSlot) {
            return make_error(NetworkError::InvalidEndpoint, synapse.from,
                              synapse.id, slot);
        }
        if (find_neuron_slot(synapse.to) == kInvalidNetworkSlot) {
            return make_error(NetworkError::InvalidEndpoint, synapse.to,
                              synapse.id, slot);
        }
        if (neurons_[synapse.to.slot].kind == NeuronKind::Input) {
            return make_error(NetworkError::InputHasIncoming, synapse.to,
                              synapse.id, slot);
        }

        for (std::uint16_t previous = 0; previous < slot; ++previous) {
            const Synapse& other = synapses_[previous];
            if (other.id.slot == kInvalidNetworkSlot) {
                continue;
            }
            if (same_neuron(other.from, synapse.from) &&
                same_neuron(other.to, synapse.to)) {
                return make_error(NetworkError::DuplicateConnection,
                                  synapse.to, synapse.id, slot);
            }
        }
        ++computed_synapses;
    }

    if (computed_synapses != active_synapses_) {
        return make_error(NetworkError::CounterMismatch);
    }
    if (input_schema_version_ != 1 || output_schema_version_ != 1) {
        return make_error(NetworkError::InvalidSchemaVersion);
    }
    return NetworkResult{};
}

} // namespace nw
