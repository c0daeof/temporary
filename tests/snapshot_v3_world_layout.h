#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_WORLD_LAYOUT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_WORLD_LAYOUT_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/snapshot.h"
#include "neuralworld/world.h"

// Test-only NWS3 WORLD layout constants and internal helper declarations.
// These declarations are intentionally absent from the production snapshot.h.
namespace nw::test::snapshot_v3_world {

inline constexpr std::size_t kWorldFixedSize = 1364;
inline constexpr std::size_t kBodySlotSize = 21;
inline constexpr std::size_t kBodySlotCount = 64;
inline constexpr std::size_t kCaveOffset = 0;
inline constexpr std::size_t kCellsOffset = 16;
inline constexpr std::size_t kActiveBodiesOffsetFixed = 1360;

inline std::size_t section_size(std::size_t cell_count) {
    return kWorldFixedSize + cell_count;
}

inline std::size_t body_slot_offset(std::size_t cell_count,
                                    std::size_t slot) {
    return kCellsOffset + cell_count + slot * kBodySlotSize;
}

inline std::size_t active_bodies_offset(std::size_t cell_count) {
    return kCellsOffset + cell_count + kBodySlotCount * kBodySlotSize;
}

} // namespace nw::test::snapshot_v3_world

namespace nw::snapshot_v3_internal {

std::uint64_t world_section_size_v3(std::uint32_t cell_count) noexcept;

SnapshotError write_world_section_v3(const World& world,
                                     SnapshotSink& sink) noexcept;

SnapshotError parse_world_section_v3(SnapshotSource& source,
                                     std::uint64_t section_size,
                                     std::uint32_t world_width,
                                     std::uint32_t world_height,
                                     std::uint32_t cell_count,
                                     World& out) noexcept;

} // namespace nw::snapshot_v3_internal

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_WORLD_LAYOUT_H
