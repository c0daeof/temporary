#ifndef NEURALWORLD_INVENTORY_H
#define NEURALWORLD_INVENTORY_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "neuralworld/item_id.h"

namespace nw {

struct InventoryTestAccess;
struct SnapshotAccess;

inline constexpr std::uint8_t kInventoryCapacity = 4;

// Fixed-size inventory of item references. Empty slots contain an invalid
// ItemId. Inventory does not copy ItemValue; the World/Simulation remains the
// owner of item data. Duplicate IDs and invalid IDs are rejected by add().
class Inventory {
public:
    static constexpr std::size_t capacity() {
        return static_cast<std::size_t>(kInventoryCapacity);
    }

    const std::array<ItemId, kInventoryCapacity>& slots() const {
        return slots_;
    }
    ItemId at(std::size_t index) const {
        return index < slots_.size() ? slots_[index] : ItemId{};
    }

    std::size_t size() const {
        std::size_t count = 0;
        for (const ItemId& id : slots_) {
            if (id.is_valid()) {
                ++count;
            }
        }
        return count;
    }
    bool empty() const { return size() == 0; }
    bool full() const { return size() == capacity(); }

    bool contains(ItemId id) const {
        if (!id.is_valid()) {
            return false;
        }
        for (const ItemId& slot : slots_) {
            if (slot.slot == id.slot && slot.generation == id.generation) {
                return true;
            }
        }
        return false;
    }

    bool add(ItemId id) {
        if (!id.is_valid() || contains(id)) {
            return false;
        }
        for (ItemId& slot : slots_) {
            if (!slot.is_valid()) {
                slot = id;
                return true;
            }
        }
        return false;
    }

    bool remove(ItemId id) {
        if (!id.is_valid()) {
            return false;
        }
        for (ItemId& slot : slots_) {
            if (slot.slot == id.slot && slot.generation == id.generation) {
                slot = ItemId{};
                return true;
            }
        }
        return false;
    }

    void clear() { slots_ = {}; }

private:
    friend struct InventoryTestAccess;
    friend struct SnapshotAccess;

    std::array<ItemId, kInventoryCapacity> slots_{};
};

} // namespace nw

#endif // NEURALWORLD_INVENTORY_H
