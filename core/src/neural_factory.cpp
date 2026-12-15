#include "neuralworld/neural_factory.h"

#include <array>
#include <cstdint>

namespace nw {
namespace {

NetworkResult build_default_network_for_schema(
    Network& out, const NetworkBuildContext& context, std::uint32_t schema,
    std::uint8_t input_channels, std::uint8_t output_channels) noexcept {
    (void)context;
    out.clear();
    out.set_schema_versions(schema, schema);

    for (std::uint8_t channel = 0; channel < input_channels;
         ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Input, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out.clear();
            return result;
        }
    }

    for (std::uint8_t channel = 0; channel < output_channels; ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Output, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out.clear();
            return result;
        }
    }

    const NetworkResult validation = out.validate();
    if (!validation.ok()) {
        out.clear();
    }
    return validation;
}

NetworkResult add_default_schema3_synapses(Network& out) noexcept {
    auto neuron_id = [&out](std::uint16_t slot) -> NeuronId {
        const Neuron* neuron = out.neuron_at_slot(slot);
        return neuron != nullptr ? neuron->id : NeuronId{};
    };
    auto add = [&out, &neuron_id](std::uint16_t from_slot,
                                  std::uint16_t to_output_channel,
                                  std::int16_t weight) -> NetworkResult {
        const NeuronId from = neuron_id(from_slot);
        const NeuronId to = neuron_id(static_cast<std::uint16_t>(
            kSchema3InputChannels + to_output_channel));
        if (from.generation == 0 || to.generation == 0) {
            NetworkResult error{};
            error.error = NetworkError::InvalidEndpoint;
            return error;
        }
        SynapseId synapse{};
        return out.add_synapse(from, to, weight, synapse);
    };

    struct SynapseSpec {
        std::uint16_t from;
        std::uint16_t to;
        std::int16_t weight;
    };
    const std::array<SynapseSpec, 50> specs{{
        // Default exploration: supported (24) -> W(6), E(2), N(0).
        {24, 6, 2},
        {24, 2, 3},
        {24, 0, 1},
        // Item food (48..55) -> movement direction.
        {48, 0, 152},
        {49, 1, 144},
        {50, 2, 160},
        {51, 3, 148},
        {52, 4, 140},
        {53, 5, 136},
        {54, 6, 156},
        {55, 7, 132},
        // Edible plant (72..79) -> movement direction.
        {72, 0, 1024},
        {73, 1, 1024},
        {74, 2, 1024},
        {75, 3, 1024},
        {76, 4, 1024},
        {77, 5, 1024},
        {78, 6, 1024},
        {79, 7, 1024},
        // Blockers for preferred N(0,b=1), E(2,b=3), W(6,b=2).
        {0, 0, -1},
        {8, 0, -1},
        {16, 0, -1},
        {40, 0, -1},
        {64, 0, -1},
        {2, 2, -3},
        {10, 2, -3},
        {18, 2, -3},
        {42, 2, -3},
        {66, 2, -3},
        {6, 6, -2},
        {14, 6, -2},
        {22, 6, -2},
        {46, 6, -2},
        {70, 6, -2},
        // Item food (48..55) -> Eat action output channel 10.
        {48, 10, 128},
        {49, 10, 128},
        {50, 10, 128},
        {51, 10, 128},
        {52, 10, 128},
        {53, 10, 128},
        {54, 10, 128},
        {55, 10, 128},
        // Edible plant (72..79) -> Eat action output channel 10.
        {72, 10, 128},
        {73, 10, 128},
        {74, 10, 128},
        {75, 10, 128},
        {76, 10, 128},
        {77, 10, 128},
        {78, 10, 128},
        {79, 10, 128},
    }};

    for (const SynapseSpec& spec : specs) {
        const NetworkResult result = add(spec.from, spec.to, spec.weight);
        if (!result.ok()) {
            out.clear();
            return result;
        }
    }
    const NetworkResult validation = out.validate();
    if (!validation.ok()) {
        out.clear();
    }
    return validation;
}

} // namespace

NetworkResult build_default_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    const NetworkResult base = build_default_network_for_schema(
        out, context, 3, kSchema3InputChannels, kSchema3OutputChannels);
    if (!base.ok()) {
        return base;
    }
    return add_default_schema3_synapses(out);
}

NetworkResult build_default_network_schema2(
    Network& out, const NetworkBuildContext& context) noexcept {
    return build_default_network_for_schema(out, context, 2,
                                            kSchema2InputChannels,
                                            kSchema2OutputChannels);
}

} // namespace nw
