#ifndef NEURALWORLD_ITEM_ID_H
#define NEURALWORLD_ITEM_ID_H

#include <cstdint>

namespace nw {

// Stable physical ground-item handle. A slot may be reused after removal, but
// the generation changes so old handles can never address the new item.
struct ItemId {
    static constexpr std::uint32_t kInvalidSlot = 0xFFFFFFFFu;

    std::uint32_t slot = kInvalidSlot;
    std::uint32_t generation = 0;

    bool is_valid() const { return slot != kInvalidSlot; }
};

} // namespace nw

#endif // NEURALWORLD_ITEM_ID_H
