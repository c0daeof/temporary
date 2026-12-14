#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_WORLD_ITEMS_LAYOUT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_WORLD_ITEMS_LAYOUT_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/snapshot.h"
#include "neuralworld/world.h"

// Test-only joint NWS3 WORLD + ITEMS section seam. The section payloads are
// concatenated in test streams; the helper is intentionally absent from the
// production snapshot.h header.
namespace nw::test::snapshot_v3_world_items {

inline constexpr std::size_t kWorldFixedSize = 1364;
inline constexpr std::size_t kItemsSectionSize = 9732;

inline std::size_t world_section_size(std::size_t cell_count) {
    return kWorldFixedSize + cell_count;
}

inline std::size_t items_section_offset(std::size_t cell_count) {
    return world_section_size(cell_count);
}

inline std::size_t joint_item_slot_offset(std::size_t cell_count,
                                          std::size_t slot) {
    return items_section_offset(cell_count) + 4 + slot * 38;
}

} // namespace nw::test::snapshot_v3_world_items

namespace nw::snapshot_v3_internal {

SnapshotError parse_world_items_sections_v3(
    SnapshotSource& source,
    std::uint64_t world_section_size,
    std::uint64_t items_section_size,
    std::uint32_t world_width,
    std::uint32_t world_height,
    std::uint32_t cell_count,
    World& out) noexcept;

} // namespace nw::snapshot_v3_internal

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_WORLD_ITEMS_LAYOUT_H
