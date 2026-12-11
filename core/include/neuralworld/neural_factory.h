#ifndef NEURALWORLD_NEURAL_FACTORY_H
#define NEURALWORLD_NEURAL_FACTORY_H

#include <cstdint>

#include "neuralworld/neural_network.h"
#include "neuralworld/organism.h"

namespace nw {

struct NetworkBuildContext {
    std::uint64_t seed = 0;
    OrganismId organism{};
};

using NetworkFactoryFn =
    NetworkResult (*)(Network& out,
                      const NetworkBuildContext& context) noexcept;

NetworkResult build_default_network(
    Network& out, const NetworkBuildContext& context) noexcept;

// Historical Snapshot v2 default topology. This keeps schema 2 (64/14) for
// v2 compatibility tests and is not the active Stage 05 default.
NetworkResult build_default_network_schema2(
    Network& out, const NetworkBuildContext& context) noexcept;

struct NetworkFactory {
    NetworkFactoryFn build = &build_default_network;
    std::uint64_t seed = 0;
};

} // namespace nw

#endif // NEURALWORLD_NEURAL_FACTORY_H
