#ifndef NEURALWORLD_TESTS_NEURAL_NETWORK_TEST_ACCESS_H
#define NEURALWORLD_TESTS_NEURAL_NETWORK_TEST_ACCESS_H

#include <cstdint>

#include "neuralworld/neural_network.h"

namespace nw {

struct NetworkTestAccess {
    static Neuron& neuron(Network& network, std::uint16_t slot) {
        return network.neurons_[slot];
    }
    static const Neuron& neuron(const Network& network, std::uint16_t slot) {
        return network.neurons_[slot];
    }
    static Synapse& synapse(Network& network, std::uint16_t slot) {
        return network.synapses_[slot];
    }
    static const Synapse& synapse(const Network& network,
                                  std::uint16_t slot) {
        return network.synapses_[slot];
    }
    static std::uint16_t& active_neurons(Network& network) {
        return network.active_neurons_;
    }
    static std::uint16_t& active_synapses(Network& network) {
        return network.active_synapses_;
    }
    static std::uint32_t& input_schema(Network& network) {
        return network.input_schema_version_;
    }
    static std::uint32_t& output_schema(Network& network) {
        return network.output_schema_version_;
    }
    static std::uint64_t& topology_revision(Network& network) {
        return network.topology_revision_;
    }
    static std::uint64_t topology_revision(const Network& network) {
        return network.topology_revision_;
    }
    static std::int32_t q8_mul(std::int16_t a, std::int16_t b) {
        return Network::q8_mul(a, b);
    }
    static std::int32_t q8_add_sat(std::int32_t accum, std::int32_t addend) {
        return Network::q8_add_sat(accum, addend);
    }
};

} // namespace nw

#endif // NEURALWORLD_TESTS_NEURAL_NETWORK_TEST_ACCESS_H
