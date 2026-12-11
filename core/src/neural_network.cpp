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

std::uint8_t Network::input_channel_count(std::uint32_t schema) noexcept {
    switch (schema) {
    case 1: return kSchema1InputChannels;
    case 2: return kSchema2InputChannels;
    case 3: return kSchema3InputChannels;
    default: return 0;
    }
}

std::uint8_t Network::output_channel_count(std::uint32_t schema) noexcept {
    switch (schema) {
    case 1: return kSchema1OutputChannels;
    case 2: return kSchema2OutputChannels;
    case 3: return kSchema3OutputChannels;
    default: return 0;
    }
}

bool Network::valid_channel(NeuronKind kind, std::uint8_t channel,
                            std::uint32_t input_schema,
                            std::uint32_t output_schema) noexcept {
    switch (kind) {
    case NeuronKind::Input:
        return channel < input_channel_count(input_schema);
    case NeuronKind::Output:
        return channel < output_channel_count(output_schema);
    case NeuronKind::Hidden:
        return channel == 0;
    }
    return false;
}


std::int32_t Network::q8_mul(std::int16_t a, std::int16_t b) noexcept {
    const std::int32_t product =
        static_cast<std::int32_t>(a) * static_cast<std::int32_t>(b);
    return product >= 0 ? (product + 128) / 256
                        : (product - 128) / 256;
}

std::int32_t Network::q8_add_sat(std::int32_t accum,
                                 std::int32_t addend) noexcept {
    const std::int64_t sum =
        static_cast<std::int64_t>(accum) + static_cast<std::int64_t>(addend);
    if (sum > 1048576) {
        return 1048576;
    }
    if (sum < -1048576) {
        return -1048576;
    }
    return static_cast<std::int32_t>(sum);
}

std::int32_t Network::clamp_accum(std::int32_t value) noexcept {
    if (value > 1048576) {
        return 1048576;
    }
    if (value < -1048576) {
        return -1048576;
    }
    return value;
}

NeuralValue Network::activate(Activation activation,
                               std::int32_t value) noexcept {
    switch (activation) {
    case Activation::Identity:
        if (value < -256) {
            return -256;
        }
        if (value > 256) {
            return 256;
        }
        return static_cast<NeuralValue>(value);
    case Activation::Relu:
        if (value < 0) {
            return 0;
        }
        if (value > 256) {
            return 256;
        }
        return static_cast<NeuralValue>(value);
    case Activation::TanhApprox:
    case Activation::SigmoidApprox:
        return 0;
    }
    return 0;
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
    if (!valid_channel(kind, channel, input_schema_version_,
                       output_schema_version_)) {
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

const Neuron* Network::neuron_at_slot(std::uint16_t slot) const noexcept {
    if (slot >= kMaxNeuronsPerNetwork) {
        return nullptr;
    }
    const Neuron& neuron = neurons_[slot];
    return neuron.id.slot == slot ? &neuron : nullptr;
}

const Synapse* Network::synapse_at_slot(std::uint16_t slot) const noexcept {
    if (slot >= kMaxSynapsesPerNetwork) {
        return nullptr;
    }
    const Synapse& synapse = synapses_[slot];
    return synapse.id.slot == slot ? &synapse : nullptr;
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


void Network::reset_state() noexcept {
    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        Neuron& neuron = neurons_[slot];
        if (neuron.id.slot != slot) {
            continue;
        }
        if (neuron.kind == NeuronKind::Hidden ||
            neuron.kind == NeuronKind::Output) {
            neuron.output_q8_8 = 0;
        }
    }
}

NetworkResult Network::evaluate(const NeuralInputs& inputs,
                                NeuralOutputs& outputs) noexcept {
    for (std::uint8_t channel = 0; channel < kNeuralInputChannels;
         ++channel) {
        const NeuralValue value = inputs.values[channel];
        if (value < -256 || value > 256) {
            NetworkResult result;
            result.error = NetworkError::InvalidInputValue;
            result.input_channel = channel;
            return result;
        }
    }

    std::array<std::int32_t, kMaxNeuronsPerNetwork> accum{};
    std::array<NeuralValue, kMaxNeuronsPerNetwork> next_output{};

    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        const Neuron& neuron = neurons_[slot];
        if (neuron.id.slot != slot || neuron.kind == NeuronKind::Input) {
            continue;
        }
        accum[slot] = neuron.bias_q8_8;
    }

    for (std::uint16_t slot = 0; slot < kMaxSynapsesPerNetwork; ++slot) {
        const Synapse& synapse = synapses_[slot];
        if (synapse.id.slot != slot ||
            (synapse.flags & kSynapseFlagEnabled) == 0) {
            continue;
        }
        if (synapse.from.slot >= kMaxNeuronsPerNetwork ||
            synapse.to.slot >= kMaxNeuronsPerNetwork) {
            return make_error(NetworkError::InvalidEndpoint, synapse.from,
                              synapse.id, slot);
        }
        const Neuron& source = neurons_[synapse.from.slot];
        const Neuron& target = neurons_[synapse.to.slot];
        if (source.id.slot != synapse.from.slot ||
            source.id.generation != synapse.from.generation ||
            target.id.slot != synapse.to.slot ||
            target.id.generation != synapse.to.generation) {
            return make_error(NetworkError::InvalidEndpoint, synapse.from,
                              synapse.id, slot);
        }
        if (target.kind == NeuronKind::Input) {
            return make_error(NetworkError::InputHasIncoming, synapse.to,
                              synapse.id, slot);
        }
        NeuralValue source_value = 0;
        if (source.kind == NeuronKind::Input) {
            if (source.channel >= kNeuralInputChannels) {
                return make_error(NetworkError::InvalidChannel, synapse.from,
                                  synapse.id, slot);
            }
            source_value = inputs.values[source.channel];
        } else {
            source_value = source.output_q8_8;
        }
        accum[synapse.to.slot] =
            q8_add_sat(accum[synapse.to.slot],
                       q8_mul(synapse.weight_q8_8, source_value));
    }

    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        const Neuron& neuron = neurons_[slot];
        if (neuron.id.slot != slot || neuron.kind == NeuronKind::Input) {
            continue;
        }
        next_output[slot] =
            activate(neuron.activation, clamp_accum(accum[slot]));
    }

    // Validate all output channels before committing persistent state.
    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        const Neuron& neuron = neurons_[slot];
        if (neuron.id.slot != slot || neuron.kind != NeuronKind::Output) {
            continue;
        }
        if (neuron.channel >= kNeuralOutputChannels) {
            return make_error(NetworkError::InvalidChannel, neuron.id, {},
                              slot);
        }
    }

    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        Neuron& neuron = neurons_[slot];
        if (neuron.id.slot != slot || neuron.kind == NeuronKind::Input) {
            continue;
        }
        neuron.output_q8_8 = next_output[slot];
    }

    outputs.values = {};
    for (std::uint16_t slot = 0; slot < kMaxNeuronsPerNetwork; ++slot) {
        const Neuron& neuron = neurons_[slot];
        if (neuron.id.slot != slot || neuron.kind != NeuronKind::Output) {
            continue;
        }
        outputs.values[neuron.channel] = neuron.output_q8_8;
    }
    return NetworkResult{};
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
    if (!((input_schema_version_ == 1 && output_schema_version_ == 1) ||
          (input_schema_version_ == 2 && output_schema_version_ == 2) ||
          (input_schema_version_ == 3 && output_schema_version_ == 3))) {
        return make_error(NetworkError::InvalidSchemaVersion);
    }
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
        if (!valid_channel(neuron.kind, neuron.channel,
                           input_schema_version_, output_schema_version_)) {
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
    return NetworkResult{};
}

} // namespace nw
