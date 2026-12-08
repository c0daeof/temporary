#ifndef NEURALWORLD_TESTS_INVENTORY_TEST_ACCESS_H
#define NEURALWORLD_TESTS_INVENTORY_TEST_ACCESS_H

#include <cstddef>

#include "neuralworld/inventory.h"

namespace nw {

struct InventoryTestAccess {
    static void set_slot(Inventory& inventory, std::size_t index,
                         ItemId id) {
        if (index < inventory.slots_.size()) {
            inventory.slots_[index] = id;
        }
    }
};

} // namespace nw

#endif // NEURALWORLD_TESTS_INVENTORY_TEST_ACCESS_H
