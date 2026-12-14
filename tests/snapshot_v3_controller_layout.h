#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_CONTROLLER_LAYOUT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_CONTROLLER_LAYOUT_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/neural_controller.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/snapshot.h"

// Test-only NWS3 CONTROLLER layout constants and internal helper declarations.
namespace nw::test::snapshot_v3_controller {

inline constexpr std::size_t kSectionSize = 148384;
inline constexpr std::size_t kSlotSize = 4637;
inline constexpr std::size_t kSlotCount = nw::kMaxOrganisms;
inline constexpr std::size_t kNeuronSize = 12;
inline constexpr std::size_t kNeuronCount = kMaxNeuronsPerNetwork;
inline constexpr std::size_t kSynapseSize = 16;
inline constexpr std::size_t kSynapseCount = kMaxSynapsesPerNetwork;

inline constexpr std::size_t kStateOffset = 0;
inline constexpr std::size_t kOrganismSlotOffset = 1;
inline constexpr std::size_t kOrganismGenerationOffset = 5;
inline constexpr std::size_t kActiveNeuronsOffset = 9;
inline constexpr std::size_t kActiveSynapsesOffset = 11;
inline constexpr std::size_t kTopologyRevisionOffset = 13;
inline constexpr std::size_t kInputSchemaOffset = 21;
inline constexpr std::size_t kOutputSchemaOffset = 25;
inline constexpr std::size_t kNeuronsOffset = 29;
inline constexpr std::size_t kSynapsesOffset = 1565;

inline constexpr std::size_t kNeuronIdSlotOffset = 0;
inline constexpr std::size_t kNeuronIdGenerationOffset = 2;
inline constexpr std::size_t kNeuronBiasOffset = 4;
inline constexpr std::size_t kNeuronOutputOffset = 6;
inline constexpr std::size_t kNeuronKindOffset = 8;
inline constexpr std::size_t kNeuronActivationOffset = 9;
inline constexpr std::size_t kNeuronChannelOffset = 10;
inline constexpr std::size_t kNeuronFlagsOffset = 11;

inline constexpr std::size_t kSynapseIdSlotOffset = 0;
inline constexpr std::size_t kSynapseIdGenerationOffset = 2;
inline constexpr std::size_t kSynapseFromSlotOffset = 4;
inline constexpr std::size_t kSynapseFromGenerationOffset = 6;
inline constexpr std::size_t kSynapseToSlotOffset = 8;
inline constexpr std::size_t kSynapseToGenerationOffset = 10;
inline constexpr std::size_t kSynapseWeightOffset = 12;
inline constexpr std::size_t kSynapseFlagsOffset = 14;
inline constexpr std::size_t kSynapseReservedOffset = 15;

inline std::size_t slot_offset(std::size_t slot) {
    return slot * kSlotSize;
}

inline std::size_t neuron_offset(std::size_t slot, std::size_t index) {
    return slot_offset(slot) + kNeuronsOffset + index * kNeuronSize;
}

inline std::size_t synapse_offset(std::size_t slot, std::size_t index) {
    return slot_offset(slot) + kSynapsesOffset + index * kSynapseSize;
}

} // namespace nw::test::snapshot_v3_controller

namespace nw::snapshot_v3_internal {

SnapshotError validate_controller_state_v3(
    const NeuralController& controller) noexcept;

SnapshotError write_controller_section_v3(const NeuralController& controller,
                                          SnapshotSink& sink) noexcept;

SnapshotError parse_controller_section_v3(SnapshotSource& source,
                                          std::uint64_t section_size,
                                          std::uint16_t factory_kind,
                                          std::uint64_t factory_seed,
                                          NeuralController& out) noexcept;

SnapshotError write_full_v3_container(const SimulationSession& session,
                                      SnapshotSink& sink) noexcept;

SnapshotError restore_full_v3(SnapshotSource& source,
                              SimulationSession& out) noexcept;

std::uint64_t simulation_state_hash_v3(
    const Simulation& simulation) noexcept;

std::uint64_t controller_state_hash_v3(
    const NeuralController& controller) noexcept;

std::uint64_t session_state_hash_v3(
    const SimulationSession& session) noexcept;

} // namespace nw::snapshot_v3_internal

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_CONTROLLER_LAYOUT_H
