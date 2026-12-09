#include "test_framework.h"

#include <array>
#include <cstdint>
#include <utility>

#include "neuralworld/organism.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "world_test_access.h"

namespace {

using nw::BodyId;
using nw::CellType;
using nw::Milli;
using nw::MoveDir;
using nw::Organism;
using nw::Sensors;

void clear_region(nw::World& world, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            (void)nw::WorldTestAccess::set_cell(world, x, y, CellType::Empty);
        }
    }
}

bool place_body(nw::World& world, int x, int y, int width, int height,
                BodyId& out) {
    for (int yy = y; yy < y + height; ++yy) {
        for (int xx = x; xx < x + width; ++xx) {
            if (!nw::WorldTestAccess::set_cell(world, xx, yy, CellType::Empty)) {
                return false;
            }
        }
    }
    return world.add_body(nw::Body{x, y, width, height}, out).ok();
}

Organism make_organism(BodyId body, Milli energy, Milli max_energy,
                       Milli health, Milli max_health, std::uint64_t age,
                       bool alive, MoveDir intent) {
    Organism o;
    o.id = nw::OrganismId{1, 1};
    o.body = body;
    o.phys.energy = energy;
    o.phys.max_energy = max_energy;
    o.phys.health = health;
    o.phys.max_health = max_health;
    o.phys.age_ticks = age;
    o.phys.alive = alive;
    o.intent = intent;
    return o;
}

Organism make_default_organism(BodyId body) {
    return make_organism(body, 80000, 100000, 100000, 100000, 0, true,
                         MoveDir::None);
}

std::pair<int, int> probe(int bx, int by, MoveDir direction) {
    const int cx = bx + 1;
    const int cy = by + 1;
    switch (direction) {
    case MoveDir::N:  return {cx, cy - 2};
    case MoveDir::NE: return {cx + 2, cy - 2};
    case MoveDir::E:  return {cx + 2, cy};
    case MoveDir::SE: return {cx + 2, cy + 2};
    case MoveDir::S:  return {cx, cy + 2};
    case MoveDir::SW: return {cx - 2, cy + 2};
    case MoveDir::W:  return {cx - 2, cy};
    case MoveDir::NW: return {cx - 2, cy - 2};
    case MoveDir::None: break;
    }
    return {cx, cy};
}

std::size_t dir_index(MoveDir direction) {
    for (std::size_t i = 0; i < nw::kSensorDirections.size(); ++i) {
        if (nw::kSensorDirections[i] == direction) {
            return i;
        }
    }
    return nw::kSensorDirections.size();
}

bool sensors_equal(const Sensors& a, const Sensors& b) {
    for (std::size_t i = 0; i < 8; ++i) {
        if (a.terrain[i] != b.terrain[i]) return false;
        if (a.neighbour_body[i] != b.neighbour_body[i]) return false;
        if (a.item_present[i] != b.item_present[i]) return false;
        if (a.item_is_food[i] != b.item_is_food[i]) return false;
        if (a.item_freshness[i] != b.item_freshness[i]) return false;
    }
    return a.body_x == b.body_x && a.body_y == b.body_y &&
           a.supported == b.supported && a.last_intent == b.last_intent &&
           a.energy == b.energy && a.max_energy == b.max_energy &&
           a.health == b.health && a.max_health == b.max_health &&
           a.fatigue == b.fatigue && a.max_fatigue == b.max_fatigue &&
           a.carried_mass == b.carried_mass &&
           a.max_carry_mass == b.max_carry_mass &&
           a.carried_items == b.carried_items && a.age_ticks == b.age_ticks &&
           a.alive == b.alive;
}

nw::ItemValue make_sensor_food(std::uint16_t freshness) {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = 2;
    value.unit_mass = 100;
    value.unit_nutrition = 50;
    value.freshness = freshness;
    value.decay_per_tick = 1;
    return value;
}

} // namespace

TEST(sensors_probe_geometry_all_directions) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    const Organism organism = make_default_organism(self);

    for (std::size_t i = 0; i < nw::kSensorDirections.size(); ++i) {
        const std::pair<int, int> p = probe(5, 5, nw::kSensorDirections[i]);
        CHECK(nw::WorldTestAccess::set_cell(world, p.first, p.second,
                                            CellType::Empty));
    }

    for (std::size_t i = 0; i < nw::kSensorDirections.size(); ++i) {
        const std::pair<int, int> p = probe(5, 5, nw::kSensorDirections[i]);
        CHECK(nw::WorldTestAccess::set_cell(world, p.first, p.second,
                                            CellType::Soil));
        Sensors sensors;
        CHECK(nw::gather_sensors(world, organism, sensors));
        CHECK_EQ(sensors.terrain[i], std::int8_t{1});
        for (std::size_t j = 0; j < nw::kSensorDirections.size(); ++j) {
            if (j != i) {
                CHECK_EQ(sensors.terrain[j], std::int8_t{0});
            }
        }
        CHECK(nw::WorldTestAccess::set_cell(world, p.first, p.second,
                                            CellType::Empty));
    }
}

TEST(sensors_diagonal_probes_outside_footprint) {
    const MoveDir diagonals[4] = {MoveDir::NE, MoveDir::SE, MoveDir::SW,
                                  MoveDir::NW};
    for (MoveDir direction : diagonals) {
        const std::pair<int, int> p = probe(5, 5, direction);
        const bool inside_x = p.first >= 5 && p.first <= 7;
        const bool inside_y = p.second >= 5 && p.second <= 7;
        CHECK(!(inside_x && inside_y));
    }
}

TEST(sensors_terrain_soil_empty_oob) {
    nw::World world;
    CHECK(nw::World::create(8, 8, 1, world).ok());
    clear_region(world, 0, 0, 7, 7);
    BodyId self{};
    CHECK(place_body(world, 0, 0, 3, 3, self));
    const Organism organism = make_default_organism(self);

    CHECK(nw::WorldTestAccess::set_cell(world, 3, 1, CellType::Empty)); // E
    CHECK(nw::WorldTestAccess::set_cell(world, 3, 3, CellType::Soil));  // SE
    CHECK(nw::WorldTestAccess::set_cell(world, 1, 3, CellType::Empty)); // S

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::N)], std::int8_t{-1});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::NE)], std::int8_t{-1});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::E)], std::int8_t{0});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::SE)], std::int8_t{1});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::S)], std::int8_t{0});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::SW)], std::int8_t{-1});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::W)], std::int8_t{-1});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::NW)], std::int8_t{-1});
    for (std::size_t i = 0; i < sensors.neighbour_body.size(); ++i) {
        CHECK_EQ(sensors.neighbour_body[i], std::uint8_t{0});
    }
}

TEST(sensors_body_covered_probe_reports_empty_terrain_and_body) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    BodyId foreign{};
    const std::pair<int, int> east = probe(5, 5, MoveDir::E);
    CHECK(place_body(world, east.first, east.second, 1, 1, foreign));
    const Organism organism = make_default_organism(self);

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    const std::size_t e = dir_index(MoveDir::E);
    CHECK_EQ(sensors.terrain[e], std::int8_t{0});
    CHECK_EQ(sensors.neighbour_body[e], std::uint8_t{1});
}

TEST(sensors_foreign_body_detected_in_each_direction) {
    for (std::size_t i = 0; i < nw::kSensorDirections.size(); ++i) {
        nw::World world;
        CHECK(nw::World::create(16, 16, 1, world).ok());
        clear_region(world, 0, 0, 15, 15);
        BodyId self{};
        CHECK(place_body(world, 5, 5, 3, 3, self));
        const std::pair<int, int> p = probe(5, 5, nw::kSensorDirections[i]);
        BodyId foreign{};
        CHECK(place_body(world, p.first, p.second, 1, 1, foreign));
        const Organism organism = make_default_organism(self);

        Sensors sensors;
        CHECK(nw::gather_sensors(world, organism, sensors));
        CHECK_EQ(sensors.neighbour_body[i], std::uint8_t{1});
        for (std::size_t j = 0; j < nw::kSensorDirections.size(); ++j) {
            if (j != i) {
                CHECK_EQ(sensors.neighbour_body[j], std::uint8_t{0});
            }
        }
    }
}

TEST(sensors_does_not_detect_self) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    const Organism organism = make_default_organism(self);

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    for (std::size_t i = 0; i < sensors.neighbour_body.size(); ++i) {
        CHECK_EQ(sensors.neighbour_body[i], std::uint8_t{0});
    }
}

TEST(sensors_supported_when_all_three_below_solid) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    CHECK(nw::WorldTestAccess::set_cell(world, 5, 8, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, 6, 8, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, 7, 8, CellType::Soil));
    const Organism organism = make_default_organism(self);

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.supported, std::uint8_t{1});
}

TEST(sensors_support_requires_all_three_cells) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    CHECK(nw::WorldTestAccess::set_cell(world, 5, 8, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, 6, 8, CellType::Empty));
    CHECK(nw::WorldTestAccess::set_cell(world, 7, 8, CellType::Soil));
    const Organism organism = make_default_organism(self);

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.supported, std::uint8_t{0});
}

TEST(sensors_body_below_does_not_count_as_support) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    CHECK(nw::WorldTestAccess::set_cell(world, 5, 8, CellType::Soil));
    CHECK(nw::WorldTestAccess::set_cell(world, 7, 8, CellType::Soil));
    BodyId foreign{};
    CHECK(place_body(world, 6, 8, 1, 1, foreign));
    const Organism organism = make_default_organism(self);

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.supported, std::uint8_t{0});
    CHECK_EQ(sensors.terrain[dir_index(MoveDir::S)], std::int8_t{0});
    CHECK_EQ(sensors.neighbour_body[dir_index(MoveDir::S)], std::uint8_t{1});
}

TEST(sensors_internal_readings_match_organism) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    Organism organism = make_organism(self, 1234, 5000, 2345, 6000, 77, true,
                                      MoveDir::SW);

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.body_x, 5);
    CHECK_EQ(sensors.body_y, 5);
    CHECK_EQ(sensors.energy, 1234);
    CHECK_EQ(sensors.max_energy, 5000);
    CHECK_EQ(sensors.health, 2345);
    CHECK_EQ(sensors.max_health, 6000);
    CHECK_EQ(sensors.age_ticks, std::uint64_t{77});
    CHECK_EQ(sensors.alive, std::uint8_t{1});
    CHECK(sensors.last_intent == MoveDir::SW);

    organism.phys.alive = false;
    organism.phys.health = 0;
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.alive, std::uint8_t{0});
}

TEST(sensors_invalid_stale_and_non3x3_body_fail) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());

    Sensors out;
    out.energy = 1;
    out.terrain[0] = 1;
    CHECK(!nw::gather_sensors(world, make_default_organism(BodyId{}), out));
    CHECK(sensors_equal(out, Sensors{}));

    BodyId one_by_one{};
    CHECK(place_body(world, 5, 5, 1, 1, one_by_one));
    out.energy = 1;
    CHECK(!nw::gather_sensors(world, make_default_organism(one_by_one), out));
    CHECK(sensors_equal(out, Sensors{}));

    BodyId stale{};
    CHECK(place_body(world, 8, 8, 3, 3, stale));
    CHECK(world.remove_body(stale).ok());
    out.energy = 1;
    CHECK(!nw::gather_sensors(world, make_default_organism(stale), out));
    CHECK(sensors_equal(out, Sensors{}));
}

TEST(sensors_gathering_preserves_simulation_hashes) {
    nw::Simulation sim;
    CHECK(nw::Simulation::create(
              nw::Config{7, nw::LogLevel::Info, 256, 128}, sim).ok());
    nw::Organism proto;
    CHECK(nw::initialize_organism(proto, nw::OrganismId{}, BodyId{},
                                  nw::kDefaultPhysiologyTuning).ok());
    std::array<nw::OrganismId, 3> ids{};
    CHECK(sim.spawn_initial_group(proto.phys, 3, ids.data(), ids.size()).ok());

    const std::uint64_t sim_hash = sim.state_hash();
    const std::uint64_t world_hash = sim.world().state_hash();
    for (nw::OrganismId id : ids) {
        const nw::Organism* organism = sim.organism(id);
        CHECK(organism != nullptr);
        Sensors sensors;
        CHECK(nw::gather_sensors(sim.world(), *organism, sensors));
    }
    CHECK_EQ(sim.state_hash(), sim_hash);
    CHECK_EQ(sim.world().state_hash(), world_hash);
}

TEST(sensors_repeated_and_order_independent) {
    nw::Simulation sim;
    CHECK(nw::Simulation::create(
              nw::Config{7, nw::LogLevel::Info, 256, 128}, sim).ok());
    nw::Organism proto;
    CHECK(nw::initialize_organism(proto, nw::OrganismId{}, BodyId{},
                                  nw::kDefaultPhysiologyTuning).ok());
    std::array<nw::OrganismId, 3> ids{};
    CHECK(sim.spawn_initial_group(proto.phys, 3, ids.data(), ids.size()).ok());

    std::array<Sensors, 3> forward{};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const nw::Organism* organism = sim.organism(ids[i]);
        CHECK(organism != nullptr);
        CHECK(nw::gather_sensors(sim.world(), *organism, forward[i]));
    }
    std::array<Sensors, 3> forward_again{};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const nw::Organism* organism = sim.organism(ids[i]);
        CHECK(organism != nullptr);
        CHECK(nw::gather_sensors(sim.world(), *organism, forward_again[i]));
        CHECK(sensors_equal(forward[i], forward_again[i]));
    }

    std::array<Sensors, 3> reverse{};
    for (std::size_t k = ids.size(); k > 0; --k) {
        const std::size_t i = k - 1;
        const nw::Organism* organism = sim.organism(ids[i]);
        CHECK(organism != nullptr);
        CHECK(nw::gather_sensors(sim.world(), *organism, reverse[i]));
    }
    for (std::size_t i = 0; i < ids.size(); ++i) {
        CHECK(sensors_equal(forward[i], reverse[i]));
    }
}

TEST(sensors_adjacent_spawned_organisms_detect_each_other) {
    nw::Simulation sim;
    CHECK(nw::Simulation::create(
              nw::Config{1, nw::LogLevel::Info, 256, 128}, sim).ok());
    nw::Organism proto;
    CHECK(nw::initialize_organism(proto, nw::OrganismId{}, BodyId{},
                                  nw::kDefaultPhysiologyTuning).ok());
    std::array<nw::OrganismId, 2> ids{};
    CHECK(sim.spawn_initial_group(proto.phys, 2, ids.data(), ids.size()).ok());

    const nw::Organism* a = sim.organism(ids[0]);
    const nw::Organism* b = sim.organism(ids[1]);
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    if (a != nullptr && b != nullptr) {
        const nw::Body* ba = sim.world().body(a->body);
        const nw::Body* bb = sim.world().body(b->body);
        CHECK(ba != nullptr);
        CHECK(bb != nullptr);
        if (ba != nullptr && bb != nullptr) {
            CHECK_EQ(bb->x, ba->x + 3);
            CHECK_EQ(bb->y, ba->y);
        }
        Sensors sa;
        CHECK(nw::gather_sensors(sim.world(), *a, sa));
        CHECK_EQ(sa.neighbour_body[dir_index(MoveDir::E)],
                 std::uint8_t{1});
        Sensors sb;
        CHECK(nw::gather_sensors(sim.world(), *b, sb));
        CHECK_EQ(sb.neighbour_body[dir_index(MoveDir::W)],
                 std::uint8_t{1});
    }
}

TEST(sensors_supported_out_of_bounds_below) {
    nw::World world;
    CHECK(nw::World::create(8, 8, 1, world).ok());
    clear_region(world, 0, 0, 7, 7);
    BodyId self{};
    CHECK(place_body(world, 0, 5, 3, 3, self)); // bottom cells y=8 are OOB
    const Organism organism = make_default_organism(self);

    Sensors sensors;
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.supported, std::uint8_t{1});
}


TEST(sensors_ground_item_probes_food_material_and_freshness) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    const Organism organism = make_default_organism(self);

    const auto east = probe(5, 5, MoveDir::E);
    const auto north = probe(5, 5, MoveDir::N);
    nw::ItemId food{};
    CHECK(world.add_item(make_sensor_food(1000), east.first, east.second,
                         food).ok());
    nw::ItemValue material{};
    material.category = nw::ItemCategory::Material;
    material.kind = nw::ItemKind::TestMaterial;
    material.quantity = 1;
    material.unit_mass = 100;
    material.unit_nutrition = 0;
    material.freshness = 1000;
    material.decay_per_tick = 0;
    nw::ItemId material_id{};
    CHECK(world.add_item(material, north.first, north.second, material_id).ok());

    Sensors sensors{};
    CHECK(nw::gather_sensors(world, organism, sensors));
    const std::size_t east_i = dir_index(MoveDir::E);
    const std::size_t north_i = dir_index(MoveDir::N);
    CHECK_EQ(sensors.item_present[east_i], 1U);
    CHECK_EQ(sensors.item_is_food[east_i], 1U);
    CHECK_EQ(sensors.item_freshness[east_i], 255U);
    CHECK_EQ(sensors.item_present[north_i], 1U);
    CHECK_EQ(sensors.item_is_food[north_i], 0U);
    CHECK_EQ(sensors.item_freshness[north_i], 255U);
}

TEST(sensors_freshness_normalization_boundaries) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    Organism organism = make_default_organism(self);
    const auto east = probe(5, 5, MoveDir::E);
    const std::size_t east_i = dir_index(MoveDir::E);
    nw::ItemId id{};
    CHECK(world.add_item(make_sensor_food(0), east.first, east.second, id).ok());
    Sensors sensors{};
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.item_freshness[east_i], 0U);

    CHECK(world.update_item(id, make_sensor_food(1)).ok());
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.item_freshness[east_i], 0U);
    CHECK(world.update_item(id, make_sensor_food(500)).ok());
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.item_freshness[east_i], 128U);
    CHECK(world.update_item(id, make_sensor_food(1000)).ok());
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.item_freshness[east_i], 255U);
}

TEST(sensors_carried_items_are_not_directional_probes) {
    nw::World world;
    CHECK(nw::World::create(16, 16, 1, world).ok());
    clear_region(world, 0, 0, 15, 15);
    BodyId self{};
    CHECK(place_body(world, 5, 5, 3, 3, self));
    Organism organism = make_default_organism(self);
    const auto east = probe(5, 5, MoveDir::E);
    nw::ItemId id{};
    CHECK(world.add_item(make_sensor_food(1000), east.first, east.second,
                         id).ok());
    nw::WorldTestAccess::set_item_carried(world, id, true);
    CHECK(organism.inventory.add(id));

    Sensors sensors{};
    CHECK(nw::gather_sensors(world, organism, sensors));
    CHECK_EQ(sensors.item_present[dir_index(MoveDir::E)], 0U);
    CHECK_EQ(sensors.carried_items, 1U);
    CHECK_EQ(sensors.carried_mass, 200);
    CHECK_EQ(sensors.max_carry_mass, nw::kDefaultPhysiologyTuning.base_carry_mass);
    CHECK(!world.item_at(east.first, east.second, nullptr));
}
