#include "neuralworld/world.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace nw {
namespace {

constexpr std::uint64_t kWorldSeedSalt = 0x4E575F574F524C44ULL; // "NW_WORLD"

} // namespace

bool World::dimensions_valid(std::uint32_t width, std::uint32_t height) {
    if (width == 0 || height == 0) {
        return false;
    }
    const std::uint64_t total = static_cast<std::uint64_t>(width) * height;
    if (total > kMaxWorldCells) {
        return false;
    }
    return true;
}

Status World::create(std::uint32_t width, std::uint32_t height,
                     std::uint64_t seed, World& out) {
    if (!dimensions_valid(width, height)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid world dimensions");
    }
    Rng rng(seed ^ kWorldSeedSalt);
    return create(width, height, rng, out);
}

Status World::create(std::uint32_t width, std::uint32_t height,
                     Rng& rng, World& out) {
    if (!dimensions_valid(width, height)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid world dimensions");
    }
    World world;
    world.width_ = width;
    world.height_ = height;
    const std::size_t cell_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    world.overlay_.assign(cell_count, 0xFFFFU);
    world.overlay_scratch_.assign(cell_count, 0xFFFFU);
    generate(world, rng);
    // Initial generated world must already be stable under the current rule.
    (void)world.stabilize();
    out = std::move(world);
    return Status::success();
}

bool World::in_bounds(int x, int y) const {
    return x >= 0 && y >= 0 &&
           x < static_cast<int>(width_) &&
           y < static_cast<int>(height_);
}

bool World::try_index(int x, int y, std::size_t& out) const {
    if (!in_bounds(x, y)) {
        return false;
    }
    out = static_cast<std::size_t>(y) * width_ + static_cast<std::size_t>(x);
    return true;
}

std::size_t World::index_of(int x, int y) const {
    return static_cast<std::size_t>(y) * width_ + static_cast<std::size_t>(x);
}

void World::coords_of(std::size_t index, int& x, int& y) const {
    y = static_cast<int>(index / width_);
    x = static_cast<int>(index % width_);
}

CellType World::cell(int x, int y) const {
    if (!in_bounds(x, y)) {
        return CellType::Empty;
    }
    return cells_[index_of(x, y)];
}

bool World::is_empty(int x, int y) const {
    return in_bounds(x, y) && cells_[index_of(x, y)] == CellType::Empty;
}

bool World::is_solid(int x, int y) const {
    if (!in_bounds(x, y)) {
        return true;
    }
    return cells_[index_of(x, y)] == CellType::Soil;
}

std::uint16_t World::flora_ref(int x, int y) const {
    if (!in_bounds(x, y)) {
        return 0xFFFFU;
    }
    return overlay_[index_of(x, y)];
}

FloraType World::flora_type(int x, int y) const {
    const std::uint16_t ref = flora_ref(x, y);
    if (ref <= 0x00FFU) {
        return FloraType::Plant;
    }
    return FloraType::None;
}

bool World::plant_overlay_is_empty() const noexcept {
    for (const std::uint16_t ref : overlay_) {
        if (ref != 0xFFFFU) {
            return false;
        }
    }
    return true;
}

Status World::dig(int x, int y) {
    if (!in_bounds(x, y)) {
        return Status::error(ErrorCode::InvalidArgument, "dig out of bounds");
    }
    const std::size_t idx = index_of(x, y);
    if (cells_[idx] != CellType::Soil) {
        return Status::error(ErrorCode::InvalidArgument, "dig target is not soil");
    }
    cells_[idx] = CellType::Empty;
    return stabilize();
}

Status World::move_soil(int from_x, int from_y, int to_x, int to_y) {
    if (!in_bounds(from_x, from_y) || !in_bounds(to_x, to_y)) {
        return Status::error(ErrorCode::InvalidArgument, "move_soil out of bounds");
    }
    const int dx = to_x - from_x;
    const int dy = to_y - from_y;
    if (dx < -1 || dx > 1 || dy < -1 || dy > 1 || (dx == 0 && dy == 0)) {
        return Status::error(ErrorCode::InvalidArgument, "move_soil target not adjacent");
    }
    const std::size_t from_idx = index_of(from_x, from_y);
    const std::size_t to_idx = index_of(to_x, to_y);
    if (cells_[from_idx] != CellType::Soil) {
        return Status::error(ErrorCode::InvalidArgument, "move_soil source is not soil");
    }
    if (cells_[to_idx] != CellType::Empty) {
        return Status::error(ErrorCode::InvalidArgument, "move_soil target is not empty");
    }
    if (body_at(to_x, to_y)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "move_soil target is occupied by a body");
    }
    if (item_at(to_x, to_y, nullptr)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "move_soil target is occupied by an item");
    }
    if (overlay_[to_idx] != 0xFFFFU) {
        return Status::error(ErrorCode::InvalidArgument,
                             "move_soil target is occupied by flora");
    }
    cells_[from_idx] = CellType::Empty;
    cells_[to_idx] = CellType::Soil;
    return stabilize();
}

bool World::unstable(int x, int y) const {
    if (!in_bounds(x, y)) {
        return false;
    }
    if (cells_[index_of(x, y)] != CellType::Soil) {
        return false;
    }
    if (y == static_cast<int>(height_) - 1) {
        return false; // bottom row: supported by ground
    }
    if (blocks_soil(x, y + 1)) {
        return false; // supported from below (soil, world edge or a body)
    }
    // below is empty: a soil cell falls when it is exposed from above
    // (no soil directly above) OR when it is a narrow overhang with empty
    // on both sides. This keeps cave ceilings (soil above) stable while
    // still allowing unsupported overhangs to collapse.
    const bool above_soil = (y > 0) && (cells_[index_of(x, y - 1)] == CellType::Soil);
    const bool left_empty =
        (x > 0) ? (cells_[index_of(x - 1, y)] == CellType::Empty &&
                   overlay_[index_of(x - 1, y)] == 0xFFFFU)
                : true;
    const bool right_empty =
        (x + 1 < static_cast<int>(width_))
            ? (cells_[index_of(x + 1, y)] == CellType::Empty &&
               overlay_[index_of(x + 1, y)] == 0xFFFFU)
            : true;
    if (above_soil && !(left_empty && right_empty)) {
        return false;
    }
    return true;
}

Status World::stabilize() {
    const int max_passes = static_cast<int>(height_) + 2;
    for (int pass = 0; pass < max_passes; ++pass) {
        bool changed = false;
        // bottom-up, left-to-right
        for (int y = static_cast<int>(height_) - 2; y >= 0; --y) {
            for (int x = 0; x < static_cast<int>(width_); ++x) {
                if (!unstable(x, y)) {
                    continue;
                }
                const std::size_t from = index_of(x, y);
                const std::size_t to = index_of(x, y + 1);
                cells_[from] = CellType::Empty;
                cells_[to] = CellType::Soil;
                changed = true;
            }
        }
        if (!changed) {
            break;
        }
    }
    return Status::success();
}

const World::BodySlot* World::find_slot(BodyId id) const {
    if (!id.is_valid() || id.slot >= nw::kMaxBodies) {
        return nullptr;
    }
    const BodySlot& slot = body_slots_[id.slot];
    if (slot.state != SlotState::Active || slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

World::BodySlot* World::find_slot(BodyId id) {
    if (!id.is_valid() || id.slot >= nw::kMaxBodies) {
        return nullptr;
    }
    BodySlot& slot = body_slots_[id.slot];
    if (slot.state != SlotState::Active || slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

const Body* World::body(BodyId id) const {
    const BodySlot* slot = find_slot(id);
    return slot == nullptr ? nullptr : &slot->body;
}

bool World::body_at_internal(int x, int y, BodyId ignore, BodyId* out) const {
    if (out != nullptr) {
        *out = BodyId{};
    }
    const std::int64_t px = x;
    const std::int64_t py = y;
    for (std::uint32_t i = 0; i < nw::kMaxBodies; ++i) {
        const BodySlot& slot = body_slots_[i];
        if (slot.state != SlotState::Active) {
            continue;
        }
        if (ignore.is_valid() && i == ignore.slot &&
            slot.generation == ignore.generation) {
            continue;
        }
        const Body& b = slot.body;
        const std::int64_t x0 = b.x;
        const std::int64_t y0 = b.y;
        const std::int64_t x1 = x0 + static_cast<std::int64_t>(b.width);
        const std::int64_t y1 = y0 + static_cast<std::int64_t>(b.height);
        if (px >= x0 && px < x1 && py >= y0 && py < y1) {
            if (out != nullptr) {
                *out = BodyId{i, slot.generation};
            }
            return true;
        }
    }
    return false;
}

bool World::body_at(int x, int y, BodyId* out) const {
    return body_at_internal(x, y, BodyId{}, out);
}

const World::ItemSlot* World::find_item_slot(ItemId id) const {
    if (!id.is_valid() || id.slot >= nw::kMaxItems) {
        return nullptr;
    }
    const ItemSlot& slot = item_slots_[id.slot];
    if (slot.state != SlotState::Active || slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

World::ItemSlot* World::find_item_slot(ItemId id) {
    if (!id.is_valid() || id.slot >= nw::kMaxItems) {
        return nullptr;
    }
    ItemSlot& slot = item_slots_[id.slot];
    if (slot.state != SlotState::Active || slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

bool World::item_registry_is_pristine() const {
    for (const ItemSlot& slot : item_slots_) {
        if (slot.state != SlotState::Free || slot.generation != 0) {
            return false;
        }
    }
    return true;
}

const Item* World::item(ItemId id) const {
    const ItemSlot* slot = find_item_slot(id);
    return slot == nullptr ? nullptr : &slot->item;
}

bool World::item_id_at_slot(std::size_t slot, ItemId& out) const {
    out = ItemId{};
    if (slot >= nw::kMaxItems) {
        return false;
    }
    const ItemSlot& entry = item_slots_[slot];
    if (entry.state != SlotState::Active) {
        return false;
    }
    out = entry.item.id;
    return true;
}

bool World::item_is_carried(ItemId id) const {
    const ItemSlot* slot = find_item_slot(id);
    return slot != nullptr && slot->carried;
}

bool World::can_place_item(int x, int y) const {
    if (!in_bounds(x, y)) {
        return false;
    }
    if (cells_[index_of(x, y)] != CellType::Empty) {
        return false;
    }
    if (body_at(x, y, nullptr)) {
        return false;
    }
    if (item_at(x, y, nullptr)) {
        return false;
    }
    if (overlay_[index_of(x, y)] != 0xFFFFU) {
        return false;
    }
    return true;
}

Status World::set_item_carried(ItemId id) {
    ItemSlot* slot = find_item_slot(id);
    if (slot == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or stale item id");
    }
    if (slot->carried) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item is already carried");
    }
    slot->carried = true;
    return Status::success();
}

Status World::place_item(ItemId id, int x, int y) {
    ItemSlot* slot = find_item_slot(id);
    if (slot == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or stale item id");
    }
    if (!slot->carried) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item is not carried");
    }
    if (!can_place_item(x, y)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item cannot be placed at target cell");
    }
    slot->item.x = x;
    slot->item.y = y;
    slot->carried = false;
    return Status::success();
}

bool World::item_at(int x, int y, ItemId* out) const {
    if (out != nullptr) {
        *out = ItemId{};
    }
    for (const ItemSlot& slot : item_slots_) {
        if (slot.state != SlotState::Active || slot.carried) {
            continue;
        }
        if (slot.item.x == x && slot.item.y == y) {
            if (out != nullptr) {
                *out = slot.item.id;
            }
            return true;
        }
    }
    return false;
}

Status World::add_item(const ItemValue& value, int x, int y, ItemId& out) {
    out = ItemId{};
    if (!item_value_is_valid(value)) {
        return Status::error(ErrorCode::InvalidArgument, "invalid item value");
    }
    if (!in_bounds(x, y)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item position out of bounds");
    }
    if (cells_[index_of(x, y)] != CellType::Empty) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item position is not empty");
    }
    if (body_at(x, y, nullptr)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item position is occupied by a body");
    }
    if (item_at(x, y, nullptr)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item position is occupied by another item");
    }
    if (overlay_[index_of(x, y)] != 0xFFFFU) {
        return Status::error(ErrorCode::InvalidArgument,
                             "item position is occupied by flora");
    }

    for (std::uint32_t i = 0; i < nw::kMaxItems; ++i) {
        ItemSlot& slot = item_slots_[i];
        if (slot.state != SlotState::Free) {
            continue;
        }
        if (slot.generation == std::numeric_limits<std::uint32_t>::max()) {
            slot.state = SlotState::Retired;
            slot.item = Item{};
            continue;
        }
        slot.generation += 1;
        slot.state = SlotState::Active;
        slot.item.id = ItemId{i, slot.generation};
        slot.item.value = value;
        slot.item.x = x;
        slot.item.y = y;
        slot.carried = false;
        ++active_items_;
        out = slot.item.id;
        return Status::success();
    }
    return Status::error(ErrorCode::CapacityExhausted,
                         "item capacity exhausted");
}

Status World::remove_item_impl(ItemId id, bool stabilize_after) {
    ItemSlot* slot = find_item_slot(id);
    if (slot == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or stale item id");
    }
    slot->state = SlotState::Free;
    slot->item = Item{};
    slot->carried = false;
    --active_items_;
    if (stabilize_after) {
        return stabilize();
    }
    return Status::success();
}

Status World::remove_item(ItemId id) {
    return remove_item_impl(id, true);
}

Status World::remove_item_deferred(ItemId id) {
    return remove_item_impl(id, false);
}

Status World::update_item(ItemId id, const ItemValue& value) {
    ItemSlot* slot = find_item_slot(id);
    if (slot == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or stale item id");
    }
    if (!item_value_is_valid(value)) {
        return Status::error(ErrorCode::InvalidArgument, "invalid item value");
    }
    slot->item.value = value;
    return Status::success();
}

bool World::bodies_overlap(const Body& candidate, BodyId ignore) const {
    const std::int64_t cx0 = candidate.x;
    const std::int64_t cy0 = candidate.y;
    const std::int64_t cx1 = cx0 + static_cast<std::int64_t>(candidate.width);
    const std::int64_t cy1 = cy0 + static_cast<std::int64_t>(candidate.height);
    for (std::uint32_t i = 0; i < nw::kMaxBodies; ++i) {
        const BodySlot& slot = body_slots_[i];
        if (slot.state != SlotState::Active) {
            continue;
        }
        if (ignore.is_valid() && i == ignore.slot &&
            slot.generation == ignore.generation) {
            continue;
        }
        const Body& other = slot.body;
        const std::int64_t ox0 = other.x;
        const std::int64_t oy0 = other.y;
        const std::int64_t ox1 = ox0 + static_cast<std::int64_t>(other.width);
        const std::int64_t oy1 = oy0 + static_cast<std::int64_t>(other.height);
        if (cx0 < ox1 && ox0 < cx1 && cy0 < oy1 && oy0 < cy1) {
            return true;
        }
    }
    return false;
}

bool World::blocks_soil(int x, int y) const {
    if (!in_bounds(x, y)) {
        return true;
    }
    if (cells_[index_of(x, y)] != CellType::Empty) {
        return true;
    }
    if (item_at(x, y, nullptr)) {
        return true;
    }
    if (overlay_[index_of(x, y)] != 0xFFFFU) {
        return true;
    }
    return body_at_internal(x, y, BodyId{}, nullptr);
}

bool World::can_place_body(const Body& b, BodyId ignore) const {
    if (b.width <= 0 || b.height <= 0) {
        return false;
    }
    if (ignore.is_valid() && find_slot(ignore) == nullptr) {
        return false;
    }
    // Compute the far edges in int64 to avoid signed overflow, then require
    // the whole rectangle to be inside the world before touching cells.
    const std::int64_t x0 = b.x;
    const std::int64_t y0 = b.y;
    const std::int64_t x1 = x0 + static_cast<std::int64_t>(b.width);
    const std::int64_t y1 = y0 + static_cast<std::int64_t>(b.height);
    if (x0 < 0 || y0 < 0 ||
        x1 > static_cast<std::int64_t>(width_) ||
        y1 > static_cast<std::int64_t>(height_)) {
        return false;
    }
    for (std::int64_t y = y0; y < y1; ++y) {
        for (std::int64_t x = x0; x < x1; ++x) {
            const int ix = static_cast<int>(x);
            const int iy = static_cast<int>(y);
            if (cells_[index_of(ix, iy)] != CellType::Empty) {
                return false;
            }
            if (item_at(ix, iy, nullptr)) {
                return false;
            }
            if (overlay_[index_of(ix, iy)] != 0xFFFFU) {
                return false;
            }
        }
    }
    return !bodies_overlap(b, ignore);
}

Status World::add_body(const Body& b, BodyId& out) {
    out = BodyId{};
    if (!can_place_body(b)) {
        return Status::error(ErrorCode::InvalidArgument, "cannot place body");
    }
    for (std::uint32_t i = 0; i < nw::kMaxBodies; ++i) {
        BodySlot& slot = body_slots_[i];
        if (slot.state != SlotState::Free) {
            continue;
        }
        if (slot.generation == std::numeric_limits<std::uint32_t>::max()) {
            slot.state = SlotState::Retired;
            slot.body = Body{};
            continue;
        }
        slot.generation += 1;
        slot.body = b;
        slot.state = SlotState::Active;
        ++active_bodies_;
        out = BodyId{i, slot.generation};
        return Status::success();
    }
    return Status::error(ErrorCode::CapacityExhausted, "body capacity exhausted");
}

Status World::remove_body_impl(BodyId id, bool stabilize_after) {
    BodySlot* slot = find_slot(id);
    if (slot == nullptr) {
        return Status::error(ErrorCode::InvalidArgument, "invalid or stale body id");
    }
    slot->state = SlotState::Free;
    slot->body = Body{};
    --active_bodies_;
    if (stabilize_after) {
        // Freed cells may remove support from soil above; settle via the
        // full-map stability pass.
        return stabilize();
    }
    return Status::success();
}

Status World::remove_body(BodyId id) {
    return remove_body_impl(id, true);
}

Status World::remove_body_deferred(BodyId id) {
    return remove_body_impl(id, false);
}

Status World::move_body(BodyId id, int new_x, int new_y) {
    BodySlot* slot = find_slot(id);
    if (slot == nullptr) {
        return Status::error(ErrorCode::InvalidArgument, "invalid or stale body id");
    }
    const Body& current = slot->body;
    const std::int64_t dx = static_cast<std::int64_t>(new_x) -
                            static_cast<std::int64_t>(current.x);
    const std::int64_t dy = static_cast<std::int64_t>(new_y) -
                            static_cast<std::int64_t>(current.y);
    if (dx < -1 || dx > 1 || dy < -1 || dy > 1 || (dx == 0 && dy == 0)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "move_body must move to an adjacent cell");
    }
    Body candidate = current;
    candidate.x = new_x;
    candidate.y = new_y;
    if (!can_place_body(candidate, id)) {
        return Status::error(ErrorCode::InvalidArgument, "cannot move body");
    }
    slot->body = candidate;
    // The vacated area may lose support; the newly occupied area blocks soil.
    return stabilize();
}

std::uint64_t World::state_hash() const noexcept {
    // True byte-wise FNV-1a 64 over a fixed little-endian encoding of the
    // world state. Diagnostic/test aid only.
    std::uint64_t hash = 14695981039346656037ULL;
    auto mix_byte = [&hash](std::uint8_t byte) {
        hash ^= static_cast<std::uint64_t>(byte);
        hash *= 1099511628211ULL;
    };
    auto mix_u32 = [&mix_byte](std::uint32_t value) {
        for (int i = 0; i < 4; ++i) {
            mix_byte(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFU));
        }
    };
    mix_u32(width_);
    mix_u32(height_);
    mix_u32(static_cast<std::uint32_t>(start_cave_.x));
    mix_u32(static_cast<std::uint32_t>(start_cave_.y));
    mix_u32(static_cast<std::uint32_t>(start_cave_.width));
    mix_u32(static_cast<std::uint32_t>(start_cave_.height));
    for (CellType c : cells_) {
        mix_byte(static_cast<std::uint8_t>(c));
    }
    for (const BodySlot& slot : body_slots_) {
        mix_byte(static_cast<std::uint8_t>(slot.state));
        mix_u32(slot.generation);
        if (slot.state == SlotState::Active) {
            mix_u32(static_cast<std::uint32_t>(slot.body.x));
            mix_u32(static_cast<std::uint32_t>(slot.body.y));
            mix_u32(static_cast<std::uint32_t>(slot.body.width));
            mix_u32(static_cast<std::uint32_t>(slot.body.height));
        }
    }

    // Preserve the old pristine-registry hash byte-for-byte. Once any item
    // history exists, append an explicit domain marker and the item registry.
    if (!item_registry_is_pristine()) {
        constexpr std::uint8_t kItemHashDomain[] = {'I', 'T', 'E', 'M'};
        for (std::uint8_t byte : kItemHashDomain) {
            mix_byte(byte);
        }
        for (const ItemSlot& slot : item_slots_) {
            mix_byte(static_cast<std::uint8_t>(slot.state));
            mix_u32(slot.generation);
            if (slot.state == SlotState::Active) {
                mix_u32(static_cast<std::uint32_t>(slot.item.x));
                mix_u32(static_cast<std::uint32_t>(slot.item.y));
                mix_byte(slot.carried ? 1U : 0U);
                mix_byte(static_cast<std::uint8_t>(slot.item.value.category));
                mix_byte(static_cast<std::uint8_t>(slot.item.value.kind));
                mix_u32(static_cast<std::uint32_t>(slot.item.value.quantity));
                mix_u32(static_cast<std::uint32_t>(slot.item.value.unit_mass));
                mix_u32(
                    static_cast<std::uint32_t>(slot.item.value.unit_nutrition));
                mix_u32(static_cast<std::uint32_t>(slot.item.value.freshness));
                mix_u32(
                    static_cast<std::uint32_t>(slot.item.value.decay_per_tick));
            }
        }
    }
    return hash;
}

void World::generate(World& world, Rng& rng) {
    // Start fully solid.
    world.cells_.assign(static_cast<std::size_t>(world.width_) * world.height_,
                        CellType::Soil);

    // Starting cave: simple centered rectangle.
    const int cave_w = std::max(4, static_cast<int>(world.width_) / 16);
    const int cave_h = std::max(3, static_cast<int>(world.height_) / 16);
    int cave_x = (static_cast<int>(world.width_) - cave_w) / 2;
    int cave_y = (static_cast<int>(world.height_) - cave_h) / 2;
    if (cave_x < 1) {
        cave_x = 1;
    }
    if (cave_y < 1) {
        cave_y = 1;
    }
    const int cave_x0 = std::min(cave_x, static_cast<int>(world.width_));
    const int cave_y0 = std::min(cave_y, static_cast<int>(world.height_));
    const int cave_x1 =
        std::min(cave_x + cave_w, static_cast<int>(world.width_));
    const int cave_y1 =
        std::min(cave_y + cave_h, static_cast<int>(world.height_));
    world.start_cave_ = World::CellRect{
        cave_x0, cave_y0,
        cave_x1 > cave_x0 ? cave_x1 - cave_x0 : 0,
        cave_y1 > cave_y0 ? cave_y1 - cave_y0 : 0};
    for (int y = cave_y; y < cave_y + cave_h && y < static_cast<int>(world.height_); ++y) {
        for (int x = cave_x; x < cave_x + cave_w && x < static_cast<int>(world.width_); ++x) {
            world.cells_[world.index_of(x, y)] = CellType::Empty;
        }
    }

    // Natural pockets: a small number of small empty rectangles.
    const int pockets = 8;
    for (int i = 0; i < pockets; ++i) {
        const int pw = 3 + static_cast<int>(rng.uniform_below(4)); // 3..6
        const int ph = 2 + static_cast<int>(rng.uniform_below(3)); // 2..4
        if (pw + 2 >= static_cast<int>(world.width_) ||
            ph + 2 >= static_cast<int>(world.height_)) {
            continue;
        }
        const int px = 2 + static_cast<int>(rng.uniform_below(
                               static_cast<std::uint64_t>(world.width_) -
                               static_cast<std::uint64_t>(pw) - 4 + 1));
        const int py = 2 + static_cast<int>(rng.uniform_below(
                               static_cast<std::uint64_t>(world.height_) -
                               static_cast<std::uint64_t>(ph) - 4 + 1));
        for (int y = py; y < py + ph && y < static_cast<int>(world.height_); ++y) {
            for (int x = px; x < px + pw && x < static_cast<int>(world.width_); ++x) {
                world.cells_[world.index_of(x, y)] = CellType::Empty;
            }
        }
    }
}

} // namespace nw
