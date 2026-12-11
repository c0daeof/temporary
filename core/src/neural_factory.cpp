#include "neuralworld/neural_factory.h"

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

} // namespace

NetworkResult build_default_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    return build_default_network_for_schema(out, context, 3,
                                            kSchema3InputChannels,
                                            kSchema3OutputChannels);
}

NetworkResult build_default_network_schema2(
    Network& out, const NetworkBuildContext& context) noexcept {
    return build_default_network_for_schema(out, context, 2,
                                            kSchema2InputChannels,
                                            kSchema2OutputChannels);
}

} // namespace nw
