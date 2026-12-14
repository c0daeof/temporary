#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_ITEMS_LAYOUT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_ITEMS_LAYOUT_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/snapshot.h"
#include "neuralworld/world.h"

// Test-only NWS3 ITEMS layout constants and internal helper declarations.
// These declarations are intentionally absent from the production snapshot.h.
namespace nw::test::snapshot_v3_items {

inline constexpr std::size_t kItemSlotSize = 38;
inline constexpr std::size_t kItemSlotCount = 256;
inline constexpr std::size_t kSectionSize = 9732;
inline constexpr std::size_t kActiveItemsOffset = 0;
inline constexpr std::size_t kSlotsOffset = 4;

inline std::size_t item_slot_offset(std::size_t slot) {
    return kSlotsOffset + slot * kItemSlotSize;
}

} // namespace nw::test::snapshot_v3_items

namespace nw::snapshot_v3_internal {

SnapshotError write_items_section_v3(const World& world,
                                     SnapshotSink& sink) noexcept;

SnapshotError parse_items_section_v3(SnapshotSource& source,
                                     std::uint64_t section_size,
                                     World& out) noexcept;

} // namespace nw::snapshot_v3_internal

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_ITEMS_LAYOUT_H
