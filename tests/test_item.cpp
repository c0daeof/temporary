#include "test_framework.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

#include "neuralworld/item.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "world_test_access.h"

namespace {

using nw::BodyId;
using nw::CellType;
using nw::Config;
using nw::Item;
using nw::ItemCategory;
using nw::ItemId;
using nw::ItemKind;
using nw::ItemValue;
using nw::Organism;
using nw::Simulation;
using nw::Sensors;
using nw::Status;
using nw::World;

ItemValue make_food(std::uint16_t quantity = 1) {
    ItemValue value{};
    value.category = ItemCategory::Food;
    value.kind = ItemKind::TestFood;
    value.quantity = quantity;
    value.unit_mass = 100;
    value.unit_nutrition = 50;
    value.freshness = 1000;
    value.decay_per_tick = 1;
    return value;
}

ItemValue make_material() {
    ItemValue value{};
    value.category = ItemCategory::Material;
    value.kind = ItemKind::TestMaterial;
    value.quantity = 1;
    value.unit_mass = 200;
    value.unit_nutrition = 0;
    value.freshness = 1000;
    value.decay_per_tick = 0;
    return value;
}

bool find_cell(const World& world, CellType type, int& x, int& y) {
    for (int yy = 0; yy < static_cast<int>(world.height()); ++yy) {
        for (int xx = 0; xx < static_cast<int>(world.width()); ++xx) {
            if (world.cell(xx, yy) == type) {
                x = xx;
                y = yy;
                return true;
            }
        }
    }
    return false;
}

bool find_empty(const World& world, int& x, int& y) {
    for (int yy = 0; yy < static_cast<int>(world.height()); ++yy) {
        for (int xx = 0; xx < static_cast<int>(world.width()); ++xx) {
            if (world.cell(xx, yy) == CellType::Empty &&
                !world.item_at(xx, yy, nullptr)) {
                x = xx;
                y = yy;
                return true;
            }
        }
    }
    return false;
}

bool create_world(std::uint32_t width, std::uint32_t height, World& world) {
    return World::create(width, height, 7, world).ok();
}

std::uint64_t legacy_world_hash(const World& world) {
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
    mix_u32(world.width());
    mix_u32(world.height());
    const World::CellRect cave = world.start_cave();
    mix_u32(static_cast<std::uint32_t>(cave.x));
    mix_u32(static_cast<std::uint32_t>(cave.y));
    mix_u32(static_cast<std::uint32_t>(cave.width));
    mix_u32(static_cast<std::uint32_t>(cave.height));
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            mix_byte(static_cast<std::uint8_t>(world.cell(
                static_cast<int>(x), static_cast<int>(y))));
        }
    }
    // Newly created worlds have no bodies: every legacy body slot is Free
    // (state 0) with generation 0.
    for (std::uint32_t i = 0; i < nw::kMaxBodies; ++i) {
        mix_byte(0);
        mix_u32(0);
    }
    return hash;
}

} // namespace

TEST(item_value_validation_accepts_food_and_material) {
    CHECK(nw::item_value_is_valid(make_food()));
    CHECK(nw::item_value_is_valid(make_material()));

    ItemValue food = make_food(3);
    food.unit_mass = nw::kMaxPhysiologyMilli;
    food.unit_nutrition = nw::kMaxPhysiologyMilli;
    food.freshness = 0;
    food.decay_per_tick = 1000;
    CHECK(nw::item_value_is_valid(food));
}

TEST(item_value_validation_rejects_invalid_fields) {
    ItemValue value = make_food();
    value.category = static_cast<ItemCategory>(7);
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.kind = static_cast<ItemKind>(7);
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.kind = ItemKind::TestMaterial;
    CHECK(!nw::item_value_is_valid(value));

    value = make_material();
    value.kind = ItemKind::TestFood;
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.quantity = 0;
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.unit_mass = 0;
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.unit_mass = nw::kMaxPhysiologyMilli + 1;
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.unit_nutrition = 0;
    CHECK(!nw::item_value_is_valid(value));

    value = make_material();
    value.unit_nutrition = 1;
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.unit_nutrition = -1;
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.freshness = 1001;
    CHECK(!nw::item_value_is_valid(value));

    value = make_food();
    value.decay_per_tick = 1001;
    CHECK(!nw::item_value_is_valid(value));

    value = make_material();
    value.freshness = 999;
    CHECK(!nw::item_value_is_valid(value));

    value = make_material();
    value.decay_per_tick = 1;
    CHECK(!nw::item_value_is_valid(value));
}

TEST(world_item_registry_first_fit_and_read_access) {
    World world;
    CHECK(create_world(32, 32, world));
    CHECK(world.item_registry_is_pristine());
    CHECK_EQ(world.item_count(), 0U);
    CHECK_EQ(world.item_capacity(), nw::kMaxItems);

    int x = 0;
    int y = 0;
    CHECK(find_empty(world, x, y));
    ItemId id{};
    CHECK(world.add_item(make_food(), x, y, id).ok());
    CHECK(id.is_valid());
    CHECK_EQ(id.slot, 0U);
    CHECK_EQ(id.generation, 1U);
    CHECK(!world.item_registry_is_pristine());
    CHECK_EQ(world.item_count(), 1U);

    const Item* item = world.item(id);
    CHECK(item != nullptr);
    CHECK_EQ(item->id.slot, id.slot);
    CHECK_EQ(item->id.generation, id.generation);
    CHECK_EQ(item->x, x);
    CHECK_EQ(item->y, y);
    CHECK_EQ(item->value.category, ItemCategory::Food);

    ItemId at{};
    CHECK(world.item_at(x, y, &at));
    CHECK_EQ(at.slot, id.slot);
    CHECK_EQ(at.generation, id.generation);
    CHECK(!world.item_at(x + 1, y, &at));
    CHECK(!at.is_valid());
}

TEST(world_item_placement_errors_and_out_semantics) {
    World world;
    CHECK(create_world(32, 32, world));
    int empty_x = 0;
    int empty_y = 0;
    CHECK(find_empty(world, empty_x, empty_y));
    int soil_x = 0;
    int soil_y = 0;
    CHECK(find_cell(world, CellType::Soil, soil_x, soil_y));

    ItemId out{ItemId{3, 4}};
    CHECK(!world.add_item(make_food(), -1, empty_y, out).ok());
    CHECK(!out.is_valid());
    out = ItemId{3, 4};
    CHECK(!world.add_item(make_food(), empty_x, -1, out).ok());
    CHECK(!out.is_valid());
    out = ItemId{3, 4};
    CHECK(!world.add_item(make_food(), soil_x, soil_y, out).ok());
    CHECK(!out.is_valid());

    CHECK(world.add_item(make_food(), empty_x, empty_y, out).ok());
    const ItemId first = out;
    CHECK(!world.add_item(make_material(), empty_x, empty_y, out).ok());
    CHECK(!out.is_valid());
    CHECK_EQ(world.item_count(), 1U);

    BodyId body{};
    int body_x = 0;
    int body_y = 0;
    CHECK(find_empty(world, body_x, body_y));
    CHECK(world.add_body(nw::Body{body_x, body_y, 1, 1}, body).ok());
    CHECK(!world.add_item(make_food(), body_x, body_y, out).ok());
    CHECK(!out.is_valid());
    CHECK(world.remove_body(body).ok());

    CHECK(world.remove_item(first).ok());
    CHECK(world.item(first) == nullptr);
    CHECK(!world.remove_item(first).ok());
}

TEST(world_item_update_preserves_id_and_position) {
    World world;
    CHECK(create_world(32, 32, world));
    int x = 0;
    int y = 0;
    CHECK(find_empty(world, x, y));
    ItemId id{};
    CHECK(world.add_item(make_food(2), x, y, id).ok());
    ItemValue changed = make_food(3);
    changed.unit_mass = 300;
    CHECK(world.update_item(id, changed).ok());
    const Item* item = world.item(id);
    CHECK(item != nullptr);
    CHECK_EQ(item->id.slot, id.slot);
    CHECK_EQ(item->id.generation, id.generation);
    CHECK_EQ(item->x, x);
    CHECK_EQ(item->y, y);
    CHECK_EQ(item->value.quantity, 3U);
    CHECK_EQ(item->value.unit_mass, 300);

    ItemValue invalid = make_food();
    invalid.quantity = 0;
    CHECK(!world.update_item(id, invalid).ok());
    CHECK_EQ(world.item(id)->value.quantity, 3U);

    ItemId stale{id.slot, id.generation + 1};
    CHECK(!world.update_item(stale, changed).ok());
}

TEST(world_item_cycle_generation_and_stale_ids) {
    World world;
    CHECK(create_world(32, 32, world));
    int x = 0;
    int y = 0;
    CHECK(find_empty(world, x, y));
    ItemId first{};
    CHECK(world.add_item(make_food(), x, y, first).ok());
    CHECK(world.remove_item(first).ok());
    CHECK_EQ(world.item_count(), 0U);

    ItemId second{};
    CHECK(world.add_item(make_food(), x, y, second).ok());
    CHECK_EQ(second.slot, first.slot);
    CHECK_EQ(second.generation, first.generation + 1);
    CHECK(world.item(first) == nullptr);
    CHECK(!world.remove_item(first).ok());
    CHECK(world.item(second) != nullptr);
}

TEST(world_item_generation_retirement) {
    World world;
    CHECK(create_world(32, 32, world));
    int x = 0;
    int y = 0;
    CHECK(find_empty(world, x, y));
    ItemId first{};
    CHECK(world.add_item(make_food(), x, y, first).ok());
    CHECK_EQ(first.slot, 0U);
    CHECK(world.remove_item(first).ok());
    nw::WorldTestAccess::set_item_generation(
        world, 0, std::numeric_limits<std::uint32_t>::max());

    ItemId second{};
    CHECK(world.add_item(make_food(), x, y, second).ok());
    CHECK_EQ(second.slot, 1U);
    CHECK_EQ(second.generation, 1U);
    CHECK(world.remove_item(second).ok());

    ItemId third{};
    CHECK(world.add_item(make_food(), x, y, third).ok());
    CHECK_EQ(third.slot, 1U);
    CHECK_EQ(third.generation, 2U);
}

TEST(world_item_capacity_exhaustion) {
    World world;
    CHECK(create_world(16, 16, world));
    for (int y = 0; y < static_cast<int>(world.height()); ++y) {
        for (int x = 0; x < static_cast<int>(world.width()); ++x) {
            CHECK(nw::WorldTestAccess::set_cell(world, x, y,
                                                CellType::Empty));
        }
    }

    for (std::uint32_t i = 0; i < nw::kMaxItems; ++i) {
        const int x = static_cast<int>(i % world.width());
        const int y = static_cast<int>(i / world.width());
        ItemId id{};
        CHECK(world.add_item(make_material(), x, y, id).ok());
    }
    CHECK_EQ(world.item_count(), nw::kMaxItems);

    const int x = static_cast<int>(nw::kMaxItems % world.width());
    const int y = static_cast<int>(nw::kMaxItems / world.width());
    ItemId out{ItemId{3, 4}};
    CHECK(!world.add_item(make_material(), x, y, out).ok());
    CHECK(!out.is_valid());
    CHECK_EQ(world.item_count(), nw::kMaxItems);
}

TEST(world_item_blocks_bodies_and_soil) {
    World world;
    CHECK(create_world(32, 32, world));
    int x = 0;
    int y = 0;
    CHECK(find_empty(world, x, y));
    ItemId id{};
    CHECK(world.add_item(make_food(), x, y, id).ok());

    CHECK(!world.can_place_body(nw::Body{x, y, 1, 1}));
    BodyId body{};
    CHECK(!world.add_body(nw::Body{x, y, 1, 1}, body).ok());

    CHECK(nw::WorldTestAccess::set_cell(world, x, y - 1, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, x, y - 2, CellType::Empty));
    CHECK(nw::WorldTestAccess::set_cell(world, x, y + 1, CellType::Soil));
    CHECK(world.item(id) != nullptr);
    CHECK(world.stabilize().ok());
    CHECK_EQ(world.cell(x, y), CellType::Empty);
    CHECK(world.item(id) != nullptr);
}

TEST(world_item_move_soil_target_rejected) {
    World world;
    CHECK(create_world(32, 32, world));
    int x = 0;
    int y = 0;
    CHECK(find_empty(world, x, y));
    ItemId id{};
    CHECK(world.add_item(make_food(), x, y, id).ok());
    CHECK(nw::WorldTestAccess::set_cell(world, x - 1, y, CellType::Soil));
    const Status status = world.move_soil(x - 1, y, x, y);
    CHECK(!status.ok());
    CHECK_EQ(status.code, nw::ErrorCode::InvalidArgument);
    CHECK_EQ(world.cell(x - 1, y), CellType::Soil);
    CHECK_EQ(world.cell(x, y), CellType::Empty);
    CHECK(world.item(id) != nullptr);
}

TEST(world_item_deferred_removal_needs_stabilization) {
    World world;
    CHECK(create_world(32, 32, world));
    const int x = 4;
    const int y = 4;
    CHECK(nw::WorldTestAccess::set_cell(world, x, y, CellType::Empty));
    CHECK(nw::WorldTestAccess::set_cell(world, x, y - 1, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, x, y - 2, CellType::Empty));
    CHECK(nw::WorldTestAccess::set_cell(world, x, y + 1, CellType::Soil));
    ItemId id{};
    CHECK(world.add_item(make_food(), x, y, id).ok());
    CHECK(world.remove_item_deferred(id).ok());
    CHECK_EQ(world.cell(x, y), CellType::Empty);
    CHECK_EQ(world.cell(x, y - 1), CellType::Soil);
    CHECK(world.stabilize().ok());
    CHECK_EQ(world.cell(x, y), CellType::Soil);
    CHECK_EQ(world.cell(x, y - 1), CellType::Empty);
}

TEST(world_item_is_not_organism_support) {
    World world;
    CHECK(create_world(32, 32, world));
    const int x = 4;
    const int y = 4;
    for (int dy = 0; dy < 3; ++dy) {
        for (int dx = 0; dx < 3; ++dx) {
            CHECK(nw::WorldTestAccess::set_cell(world, x + dx, y + dy,
                                                CellType::Empty));
        }
    }
    CHECK(nw::WorldTestAccess::set_cell(world, x, y + 3, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, x + 1, y + 3, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, x + 2, y + 3,
                                        CellType::Empty));
    BodyId body{};
    CHECK(world.add_body(nw::Body{x, y, 3, 3}, body).ok());
    ItemId item{};
    CHECK(world.add_item(make_food(), x + 2, y + 3, item).ok());

    Organism organism{};
    organism.body = body;
    Sensors sensors{};
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.supported, 0U);
}

TEST(world_pristine_hash_preserves_legacy_value) {
    World world;
    CHECK(create_world(32, 32, world));
    CHECK(world.item_registry_is_pristine());
    CHECK_EQ(world.state_hash(), legacy_world_hash(world));
}

TEST(world_item_hash_and_deterministic_allocation) {
    World a;
    World b;
    CHECK(create_world(32, 32, a));
    CHECK(create_world(32, 32, b));
    CHECK_EQ(a.state_hash(), b.state_hash());
    CHECK(a.item_registry_is_pristine());
    CHECK(b.item_registry_is_pristine());
    const std::uint64_t pristine_hash = a.state_hash();

    int ax = 0;
    int ay = 0;
    int bx = 0;
    int by = 0;
    CHECK(find_empty(a, ax, ay));
    CHECK(find_empty(b, bx, by));
    CHECK_EQ(ax, bx);
    CHECK_EQ(ay, by);

    ItemId aid{};
    ItemId bid{};
    CHECK(a.add_item(make_food(), ax, ay, aid).ok());
    CHECK(b.add_item(make_food(), bx, by, bid).ok());
    CHECK_EQ(aid.slot, bid.slot);
    CHECK_EQ(aid.generation, bid.generation);
    CHECK_EQ(a.state_hash(), b.state_hash());
    CHECK_NE(a.state_hash(), pristine_hash);

    CHECK(a.remove_item(aid).ok());
    CHECK_NE(a.state_hash(), b.state_hash());
    CHECK(!a.item_registry_is_pristine());
}

TEST(simulation_item_api) {
    Config config{};
    config.world_width = 32;
    config.world_height = 32;
    config.seed = 9;
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    int x = 0;
    int y = 0;
    CHECK(find_empty(simulation.world(), x, y));
    ItemId id{};
    CHECK(simulation.spawn_item(make_food(), x, y, id).ok());
    CHECK_EQ(simulation.world().item_count(), 1U);
    CHECK(simulation.item(id) != nullptr);
    ItemId at{};
    CHECK(simulation.item_at(x, y, &at));
    CHECK_EQ(at.slot, id.slot);
    CHECK(simulation.remove_item(id).ok());
    CHECK(simulation.item(id) == nullptr);
    CHECK_EQ(simulation.world().item_count(), 0U);

    Simulation uninitialized;
    ItemId out{ItemId{2, 3}};
    CHECK(!uninitialized.spawn_item(make_food(), 0, 0, out).ok());
    CHECK(!out.is_valid());
}
