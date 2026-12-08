#include "test_framework.h"

#include <cstddef>
#include <cstdint>

#include "neuralworld/inventory.h"
#include "neuralworld/item_id.h"

namespace {

using nw::Inventory;
using nw::ItemId;

ItemId id(std::uint32_t slot, std::uint32_t generation) {
    return ItemId{slot, generation};
}

} // namespace

TEST(inventory_empty_and_capacity) {
    Inventory inventory;
    CHECK(inventory.empty());
    CHECK_EQ(inventory.size(), 0U);
    CHECK_EQ(inventory.capacity(), 4U);
    CHECK(!inventory.full());
}

TEST(inventory_add_remove_and_duplicate_rules) {
    Inventory inventory;
    const ItemId a = id(0, 1);
    const ItemId b = id(1, 1);
    CHECK(inventory.add(a));
    CHECK(inventory.contains(a));
    CHECK_EQ(inventory.size(), 1U);
    CHECK_EQ(inventory.at(0).slot, a.slot);
    CHECK(!inventory.add(a)); // duplicate
    CHECK(inventory.add(b));
    CHECK_EQ(inventory.size(), 2U);

    CHECK(inventory.remove(a));
    CHECK(!inventory.contains(a));
    CHECK_EQ(inventory.size(), 1U);
    CHECK(!inventory.remove(a));
    CHECK(inventory.contains(b));
    CHECK_EQ(inventory.at(1).slot, b.slot);
}

TEST(inventory_full_and_invalid_ids) {
    Inventory inventory;
    CHECK(!inventory.add(ItemId{}));
    CHECK(!inventory.add(ItemId{ItemId::kInvalidSlot, 0}));
    CHECK(!inventory.contains(ItemId{}));
    CHECK(!inventory.remove(ItemId{}));

    for (std::uint32_t i = 0; i < nw::kInventoryCapacity; ++i) {
        CHECK(inventory.add(id(i, 1)));
    }
    CHECK(inventory.full());
    CHECK_EQ(inventory.size(), nw::kInventoryCapacity);
    CHECK(!inventory.add(id(nw::kInventoryCapacity, 1)));

    CHECK(inventory.remove(id(1, 1)));
    CHECK(!inventory.full());
    CHECK(inventory.add(id(nw::kInventoryCapacity, 2)));
    CHECK_EQ(inventory.size(), nw::kInventoryCapacity);
}

TEST(inventory_clear_and_determinism) {
    Inventory a;
    Inventory b;
    CHECK(a.add(id(2, 3)));
    CHECK(a.add(id(7, 1)));
    CHECK(b.add(id(2, 3)));
    CHECK(b.add(id(7, 1)));
    CHECK_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.capacity(); ++i) {
        CHECK_EQ(a.at(i).slot, b.at(i).slot);
        CHECK_EQ(a.at(i).generation, b.at(i).generation);
    }
    a.clear();
    CHECK(a.empty());
    CHECK(!a.contains(id(2, 3)));
}
