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
    constexpr std::array<std::int16_t, 8> kExplorationWeights{{
        6, 4, 8, 5, 3, 2, 7, 1}};
    constexpr std::array<std::int16_t, 8> kFoodMovementWeights{{
        152, 144, 160, 148, 140, 136, 156, 132}};
    constexpr std::array<std::uint16_t, 5> kBlockerInputBases{{
        0, 8, 16, 40, 64}};

    std::array<SynapseSpec, 80> specs{};
    std::size_t next = 0;
    for (std::uint16_t direction = 0; direction < 8; ++direction) {
        specs[next++] = SynapseSpec{
            24, direction, kExplorationWeights[direction]};
    }
    for (std::uint16_t direction = 0; direction < 8; ++direction) {
        specs[next++] = SynapseSpec{
            static_cast<std::uint16_t>(48 + direction), direction,
            kFoodMovementWeights[direction]};
    }
    for (std::uint16_t direction = 0; direction < 8; ++direction) {
        specs[next++] = SynapseSpec{
            static_cast<std::uint16_t>(72 + direction), direction, 1024};
    }
    for (std::uint16_t direction = 0; direction < 8; ++direction) {
        for (const std::uint16_t base : kBlockerInputBases) {
            specs[next++] = SynapseSpec{
                static_cast<std::uint16_t>(base + direction), direction,
                static_cast<std::int16_t>(-kExplorationWeights[direction])};
        }
    }
    for (std::uint16_t direction = 0; direction < 8; ++direction) {
        specs[next++] = SynapseSpec{
            static_cast<std::uint16_t>(48 + direction), 10, 128};
    }
    for (std::uint16_t direction = 0; direction < 8; ++direction) {
        specs[next++] = SynapseSpec{
            static_cast<std::uint16_t>(72 + direction), 10, 128};
    }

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
