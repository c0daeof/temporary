#ifndef NEURALWORLD_WORLD_H
#define NEURALWORLD_WORLD_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "neuralworld/body_id.h"
#include "neuralworld/item.h"
#include "neuralworld/item_id.h"
#include "neuralworld/limits.h"
#include "neuralworld/rng.h"
#include "neuralworld/status.h"

namespace nw {

// Base cell states for Stage 01. Only two states are defined; future cell
// kinds may be added as new enum values without changing the storage model.
enum class CellType : std::uint8_t {
    Empty = 0,
    Soil = 1,
};

// Derived flora occupancy type. Stage 05-B implements only Plant; reserved
// fungus values are rejected by validation.
enum class FloraType : std::uint8_t {
    None = 0,
    Plant = 1,
};

struct Body {
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
};

class World {
public:
    using BodyId = nw::BodyId;

    World() = default;

    // Factories. Dimensions are validated (non-zero, no overflow, sane upper
    // bound). Generation is deterministic for a given seed/RNG.
    static Status create(std::uint32_t width, std::uint32_t height,
                         std::uint64_t seed, World& out);
    static Status create(std::uint32_t width, std::uint32_t height,
                         Rng& rng, World& out);

    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    std::size_t cell_count() const { return cells_.size(); }

    bool in_bounds(int x, int y) const;

    // Linear index for an in-bounds coordinate. Returns false if out of bounds.
    bool try_index(int x, int y, std::size_t& out) const;
    std::size_t index_of(int x, int y) const; // precondition: in_bounds
    void coords_of(std::size_t index, int& x, int& y) const;

    CellType cell(int x, int y) const; // Empty if out of bounds
    bool is_empty(int x, int y) const;
    bool is_solid(int x, int y) const; // Soil or out of bounds (wall)

    // Read-only derived Plant overlay access. Overlay mutation is owned by the
    // Plant registry/lifecycle layer inside Simulation.
    // Raw overlay reference. Invalid/reserved refs are returned verbatim;
    // use Simulation::plant_at_cell for validated Plant identity.
    std::uint16_t flora_ref(int x, int y) const;
    // Raw range classifier for the overlay value (None/Plant). This does not
    // resolve Registry identity; callers requiring an actual Plant must use
    // Simulation::plant_at_cell. Reserved/invalid values classify as None.
    FloraType flora_type(int x, int y) const;
    bool plant_overlay_is_empty() const noexcept;

    // Remove soil at (x, y). Triggers a full-map stability pass.
    Status dig(int x, int y);

    // Move soil from an adjacent source cell into an empty target cell.
    // The target must be one of the 8 neighbours. Triggers a full-map
    // stability pass.
    Status move_soil(int from_x, int from_y, int to_x, int to_y);

    // Run a full-map stability pass to fixpoint.
    Status stabilize();

    // Rectangle in cell coordinates (x, y, width, height).
    struct CellRect {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    // Bounds of the cave carved during generation, clamped to the world.
    CellRect start_cave() const { return start_cave_; }

    // Fixed-capacity physical bodies addressed by stable BodyId.
    std::uint32_t body_capacity() const { return nw::kMaxBodies; }
    std::size_t body_count() const { return active_bodies_; }

    Status add_body(const Body& body, BodyId& out);
    bool can_place_body(const Body& body, BodyId ignore = BodyId{}) const;
    Status move_body(BodyId id, int new_x, int new_y);
    Status remove_body(BodyId id);
    // Removes without running World::stabilize(); caller must run one pass
    // after a batch of removals. Used by death processing so that the body is
    // freed before carried items are returned to the ground.
    Status remove_body_deferred(BodyId id);

    const Body* body(BodyId id) const; // nullptr for invalid or stale id
    bool body_at(int x, int y, BodyId* out = nullptr) const;

    // Fixed-capacity ground items. Ground items occupy one cell, block bodies
    // and falling soil, but are not support for organisms.
    std::uint32_t item_capacity() const { return nw::kMaxItems; }
    std::size_t item_count() const { return active_items_; }
    Status add_item(const ItemValue& value, int x, int y, ItemId& out);
    Status remove_item(ItemId id);
    // Removes without running World::stabilize(); caller must run one pass
    // after a batch of removals.
    Status remove_item_deferred(ItemId id);
    Status update_item(ItemId id, const ItemValue& value);
    const Item* item(ItemId id) const; // nullptr for invalid or stale id
    bool item_id_at_slot(std::size_t slot, ItemId& out) const;
    bool item_at(int x, int y, ItemId* out = nullptr) const;
    // True iff id is an active item with carried location. A carried item is
    // not visible to item_at() or ground placement.
    bool item_is_carried(ItemId id) const;
    // True iff (x, y) is inside the world, Empty, and free of bodies and ground
    // items. Read-only placement query used by Drop validation.
    bool can_place_item(int x, int y) const;
    // Atomic location transitions used by Pickup/Drop. They preserve the same
    // ItemId and ItemValue; no item is removed or recreated.
    Status set_item_carried(ItemId id);       // ground -> carried
    Status place_item(ItemId id, int x, int y); // carried -> ground at (x, y)
    // True iff every item slot is Free with generation 0.
    bool item_registry_is_pristine() const;

    // Deterministic 64-bit byte-wise FNV-1a hash of the whole world state
    // (dimensions, start cave, cells, body registry) in fixed little-endian
    // byte order.
    // No pointers or addresses are used. Diagnostic/test aid only, not a save
    // format.
    std::uint64_t state_hash() const noexcept;

private:
    enum class SlotState : std::uint8_t {
        Free = 0,
        Active = 1,
        Retired = 2,
    };

    struct BodySlot {
        Body body{};
        std::uint32_t generation = 0;
        SlotState state = SlotState::Free;
    };

    struct ItemSlot {
        Item item{};
        std::uint32_t generation = 0;
        SlotState state = SlotState::Free;
        bool carried = false;
    };

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::vector<CellType> cells_;
    std::vector<std::uint16_t> overlay_;
    std::vector<std::uint16_t> overlay_scratch_;
    std::array<BodySlot, nw::kMaxBodies> body_slots_{};
    std::array<ItemSlot, nw::kMaxItems> item_slots_{};
    std::uint32_t active_bodies_ = 0;
    std::uint32_t active_items_ = 0;
    CellRect start_cave_{};

    static bool dimensions_valid(std::uint32_t width, std::uint32_t height);
    static void generate(World& world, Rng& rng);

    const BodySlot* find_slot(BodyId id) const;
    BodySlot* find_slot(BodyId id);
    const ItemSlot* find_item_slot(ItemId id) const;
    ItemSlot* find_item_slot(ItemId id);
    Status remove_item_impl(ItemId id, bool stabilize_after);
    Status remove_body_impl(BodyId id, bool stabilize_after);

    // True if (x, y) is covered by an active body, optionally ignoring one id.
    bool body_at_internal(int x, int y, BodyId ignore, BodyId* out) const;

    bool bodies_overlap(const Body& candidate, BodyId ignore) const;

    // True if falling soil cannot enter (x, y): out of bounds, Soil, or an
    // active body. Used by the stability pass.
    bool blocks_soil(int x, int y) const;

    bool unstable(int x, int y) const;

    // Registry/overlay mutation authority. Not a public API.
    friend class Simulation;
    friend struct WorldTestAccess;
    friend struct SnapshotAccess;
};

} // namespace nw

#endif // NEURALWORLD_WORLD_H
