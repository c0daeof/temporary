#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_PLANTS_LAYOUT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_PLANTS_LAYOUT_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/simulation.h"
#include "neuralworld/snapshot.h"

// Test-only NWS3 PLANTS layout constants and internal helper declarations.
// These declarations are intentionally absent from the production snapshot.h.
namespace nw::test::snapshot_v3_plants {

inline constexpr std::size_t kSectionSize = 2692;
inline constexpr std::size_t kPlantSlotSize = 84;
inline constexpr std::size_t kPlantSlotCount = nw::kMaxPlants;
inline constexpr std::size_t kSegmentSize = 8;
inline constexpr std::size_t kSegmentCount = nw::kMaxPlantSegments;
inline constexpr std::size_t kActivePlantsOffset = 0;
inline constexpr std::size_t kSlotsOffset = 4;

inline constexpr std::size_t kStateOffset = 0;
inline constexpr std::size_t kGenerationOffset = 1;
inline constexpr std::size_t kSpeciesOffset = 5;
inline constexpr std::size_t kFlagsOffset = 6;
inline constexpr std::size_t kAgeOffset = 7;
inline constexpr std::size_t kBiomassOffset = 11;
inline constexpr std::size_t kMaxBiomassOffset = 15;
inline constexpr std::size_t kSegmentCountOffset = 19;
inline constexpr std::size_t kSegmentsOffset = 20;

inline constexpr std::size_t kSegmentCellOffset = 0;
inline constexpr std::size_t kSegmentKindOffset = 4;
inline constexpr std::size_t kSegmentFlagsOffset = 5;
inline constexpr std::size_t kSegmentTissueOffset = 6;

inline std::size_t plant_slot_offset(std::size_t slot) {
    return kSlotsOffset + slot * kPlantSlotSize;
}

inline std::size_t segment_offset(std::size_t slot, std::size_t index) {
    return plant_slot_offset(slot) + kSegmentsOffset + index * kSegmentSize;
}

} // namespace nw::test::snapshot_v3_plants

namespace nw::snapshot_v3_internal {

SnapshotError validate_plants_state_v3(const Simulation& simulation) noexcept;

SnapshotError write_plants_section_v3(const Simulation& simulation,
                                      SnapshotSink& sink) noexcept;

SnapshotError parse_plants_section_v3(SnapshotSource& source,
                                      std::uint64_t section_size,
                                      Simulation& out) noexcept;

SnapshotError rebuild_plant_overlay_v3(Simulation& simulation) noexcept;

SnapshotError parse_world_items_plants_sections_v3(
    SnapshotSource& source,
    std::uint64_t world_section_size,
    std::uint64_t items_section_size,
    std::uint64_t plants_section_size,
    std::uint32_t world_width,
    std::uint32_t world_height,
    std::uint32_t cell_count,
    Simulation& out) noexcept;

} // namespace nw::snapshot_v3_internal

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_PLANTS_LAYOUT_H
