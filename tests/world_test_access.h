#ifndef NEURALWORLD_TESTS_WORLD_TEST_ACCESS_H
#define NEURALWORLD_TESTS_WORLD_TEST_ACCESS_H

#include <cstdint>

#include "neuralworld/world.h"

namespace nw {

// Test-only access seam declared as a friend in World. It is intentionally
// defined in this shared header so multiple test translation units can use it
// without ODR conflicts. It is not part of the public API.
struct WorldTestAccess {
    static void set_generation(World& world, std::uint32_t slot,
                               std::uint32_t generation) {
        if (slot < nw::kMaxBodies) {
            world.body_slots_[slot].generation = generation;
        }
    }

    static void set_item_generation(World& world, std::uint32_t slot,
                                    std::uint32_t generation) {
        if (slot < nw::kMaxItems) {
            world.item_slots_[slot].generation = generation;
        }
    }

    static void set_state(World& world, std::uint32_t slot,
                          std::uint8_t state) {
        if (slot < nw::kMaxBodies) {
            world.body_slots_[slot].state =
                static_cast<World::SlotState>(state);
        }
    }

    static void set_body(World& world, std::uint32_t slot,
                         const Body& body) {
        if (slot < nw::kMaxBodies) {
            world.body_slots_[slot].body = body;
        }
    }

    static std::uint8_t body_state(const World& world,
                                   std::uint32_t slot) {
        return slot < nw::kMaxBodies
                   ? static_cast<std::uint8_t>(
                         world.body_slots_[slot].state)
                   : 0U;
    }

    static std::uint32_t body_generation(const World& world,
                                         std::uint32_t slot) {
        return slot < nw::kMaxBodies
                   ? world.body_slots_[slot].generation
                   : 0U;
    }

    static Body body(const World& world, std::uint32_t slot) {
        return slot < nw::kMaxBodies ? world.body_slots_[slot].body
                                    : Body{};
    }

    static std::uint32_t active_bodies(const World& world) {
        return world.active_bodies_;
    }

    static void set_active_bodies(World& world, std::uint32_t count) {
        world.active_bodies_ = count;
    }

    static void set_start_cave(World& world, const World::CellRect& cave) {
        world.start_cave_ = cave;
    }

    static void set_item_state(World& world, std::uint32_t slot,
                               std::uint8_t state) {
        if (slot < nw::kMaxItems) {
            world.item_slots_[slot].state =
                static_cast<World::SlotState>(state);
        }
    }

    static void set_item_carried(World& world, nw::ItemId id, bool carried) {
        if (id.is_valid() && id.slot < nw::kMaxItems) {
            World::ItemSlot& slot = world.item_slots_[id.slot];
            if (slot.state == World::SlotState::Active &&
                slot.generation == id.generation) {
                slot.carried = carried;
            }
        }
    }

    static void set_item(World& world, std::uint32_t slot,
                         const Item& item) {
        if (slot < nw::kMaxItems) {
            world.item_slots_[slot].item = item;
        }
    }

    static void set_item_slot(World& world, std::uint32_t slot,
                              std::uint8_t state, std::uint32_t generation,
                              const Item& item, bool carried) {
        if (slot < nw::kMaxItems) {
            World::ItemSlot& target = world.item_slots_[slot];
            target.state = static_cast<World::SlotState>(state);
            target.generation = generation;
            target.item = item;
            target.carried = carried;
        }
    }

    static Item item(const World& world, std::uint32_t slot) {
        return slot < nw::kMaxItems ? world.item_slots_[slot].item
                                    : Item{};
    }

    static std::uint8_t item_state(const World& world,
                                   std::uint32_t slot) {
        return slot < nw::kMaxItems
                   ? static_cast<std::uint8_t>(
                         world.item_slots_[slot].state)
                   : 0U;
    }

    static std::uint32_t item_generation(const World& world,
                                         std::uint32_t slot) {
        return slot < nw::kMaxItems
                   ? world.item_slots_[slot].generation
                   : 0U;
    }

    static bool item_carried(const World& world, std::uint32_t slot) {
        return slot < nw::kMaxItems &&
               world.item_slots_[slot].carried;
    }

    static std::uint32_t active_items(const World& world) {
        return world.active_items_;
    }

    static void set_active_items(World& world, std::uint32_t count) {
        world.active_items_ = count;
    }

    static bool set_cell(World& world, int x, int y, CellType type) {
        if (!world.in_bounds(x, y)) {
            return false;
        }
        world.cells_[world.index_of(x, y)] = type;
        return true;
    }

    static void set_overlay_ref(World& world, std::size_t cell_index,
                                std::uint16_t ref) {
        if (cell_index < world.overlay_.size()) {
            world.overlay_[cell_index] = ref;
        }
    }

    static std::uint16_t overlay_ref(const World& world,
                                     std::size_t cell_index) {
        return cell_index < world.overlay_.size()
                   ? world.overlay_[cell_index]
                   : 0xFFFFU;
    }
};

} // namespace nw

#endif // NEURALWORLD_TESTS_WORLD_TEST_ACCESS_H
