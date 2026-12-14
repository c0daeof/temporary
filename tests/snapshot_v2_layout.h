#ifndef NEURALWORLD_TESTS_SNAPSHOT_V2_LAYOUT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V2_LAYOUT_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/snapshot.h"

// Snapshot v2 binary layout constants shared by the Snapshot tests. Must match
// docs/stages/STAGE_04_6_DESIGN.md and core/src/snapshot.cpp.
namespace nw::test::snapshot_v2 {

inline constexpr std::size_t kHeaderSize = 128;
inline constexpr std::size_t kWorldFixedSize = 1364;
inline constexpr std::size_t kItemSlotSize = 38;
inline constexpr std::size_t kItemSectionSize = 4868;
inline constexpr std::size_t kOrganismSlotSize = 87;
inline constexpr std::size_t kSimulationSectionSize = 2880;
inline constexpr std::size_t kNeuronSize = 12;
inline constexpr std::size_t kSynapseSize = 16;
inline constexpr std::size_t kControllerSlotSize = 4253;
inline constexpr std::size_t kControllerSectionSize = 136096;
inline constexpr std::size_t kFooterSize = 4;
inline constexpr std::size_t kFixedSize = 145340;
inline constexpr std::uint32_t kMagic = 0x3253574EU;
inline constexpr std::uint16_t kFormatVersion = 2;

// Header field offsets.
inline constexpr std::size_t kMagicOffset = 0;
inline constexpr std::size_t kVersionOffset = 4;
inline constexpr std::size_t kHeaderSizeOffset = 6;
inline constexpr std::size_t kFlagsOffset = 8;
inline constexpr std::size_t kTotalSizeOffset = 12;
inline constexpr std::size_t kWorldSectionSizeOffset = 20;
inline constexpr std::size_t kItemSectionSizeOffset = 24;
inline constexpr std::size_t kSimulationSectionSizeOffset = 28;
inline constexpr std::size_t kControllerSectionSizeOffset = 32;
inline constexpr std::size_t kWidthOffset = 36;
inline constexpr std::size_t kHeightOffset = 40;
inline constexpr std::size_t kCellCountOffset = 44;
inline constexpr std::size_t kInputSchemaOffset = 48;
inline constexpr std::size_t kOutputSchemaOffset = 52;
inline constexpr std::size_t kFactoryKindOffset = 56;
inline constexpr std::size_t kLogLevelOffset = 58;
inline constexpr std::size_t kFactorySeedOffset = 60;
inline constexpr std::size_t kConfigSeedOffset = 68;
inline constexpr std::size_t kTickOffset = 76;
inline constexpr std::size_t kSimulationHashOffset = 84;
inline constexpr std::size_t kControllerHashOffset = 92;
inline constexpr std::size_t kStateHashOffset = 100;
inline constexpr std::size_t kHeaderCrcOffset = 124;

inline std::size_t world_offset() { return kHeaderSize; }
inline std::size_t items_offset(std::size_t cell_count) {
    return kHeaderSize + kWorldFixedSize + cell_count;
}
inline std::size_t simulation_offset(std::size_t cell_count) {
    return items_offset(cell_count) + kItemSectionSize;
}
inline std::size_t controller_offset(std::size_t cell_count) {
    return simulation_offset(cell_count) + kSimulationSectionSize;
}
inline std::size_t footer_offset(std::size_t cell_count) {
    return controller_offset(cell_count) + kControllerSectionSize;
}
inline std::size_t total_size(std::size_t cell_count) {
    return kFixedSize + cell_count;
}

inline std::size_t body_slot_offset(std::size_t cell_count,
                                    std::size_t slot) {
    return world_offset() + 16 + cell_count + slot * 21;
}
inline std::size_t active_bodies_offset(std::size_t cell_count) {
    return world_offset() + 16 + cell_count + 64 * 21;
}
inline std::size_t item_slot_offset(std::size_t cell_count,
                                    std::size_t slot) {
    return items_offset(cell_count) + slot * kItemSlotSize;
}
inline std::size_t active_items_offset(std::size_t cell_count) {
    return items_offset(cell_count) + 128 * kItemSlotSize;
}
inline std::size_t organism_slot_offset(std::size_t cell_count,
                                        std::size_t slot) {
    return simulation_offset(cell_count) + 8 +
           21 * 4 + 4 + slot * kOrganismSlotSize;
}
inline std::size_t controller_slot_offset(std::size_t cell_count,
                                          std::size_t slot) {
    return controller_offset(cell_count) + slot * kControllerSlotSize;
}
inline std::size_t neuron_offset(std::size_t cell_count,
                                 std::size_t controller_slot,
                                 std::size_t neuron_slot) {
    return controller_slot_offset(cell_count, controller_slot) + 29 +
           neuron_slot * kNeuronSize;
}
inline std::size_t synapse_offset(std::size_t cell_count,
                                  std::size_t controller_slot,
                                  std::size_t synapse_slot) {
    return controller_slot_offset(cell_count, controller_slot) + 29 +
           96 * kNeuronSize + synapse_slot * kSynapseSize;
}

} // namespace nw::test::snapshot_v2

// Test-only historical NWS2 APIs. These declarations are intentionally absent
// from the production snapshot.h header.
namespace nw {
SnapshotError snapshot_measure_v2(const SimulationSession& session,
                                  std::uint64_t& out_size) noexcept;
SnapshotError snapshot_validate_v2(SnapshotSource& source,
                                   SnapshotInfo& out_info) noexcept;
SnapshotError snapshot_restore_v2(SnapshotSource& source,
                                 SimulationSession& out_session) noexcept;
} // namespace nw



#endif // NEURALWORLD_TESTS_SNAPSHOT_V2_LAYOUT_H
