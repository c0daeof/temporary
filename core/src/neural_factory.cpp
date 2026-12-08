#include "neuralworld/neural_factory.h"

#include <cstdint>

namespace nw {

NetworkResult build_default_network(
    Network& out, const NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();

    for (std::uint8_t channel = 0; channel < kNeuralInputChannels;
         ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Input, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out.clear();
            return result;
        }
    }

    for (std::uint8_t channel = 0; channel < kNeuralOutputChannels;
         ++channel) {
        NeuronId id{};
        const NetworkResult result = out.add_neuron(
            NeuronKind::Output, Activation::Identity, channel, 0, id);
        if (!result.ok()) {
            out.clear();
            return result;
        }
    }

    out.set_schema_versions(2, 2);
    const NetworkResult validation = out.validate();
    if (!validation.ok()) {
        out.clear();
    }
    return validation;
}

} // namespace nw
