#include "test_framework.h"

#include <array>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "neuralworld/config.h"
#include "neuralworld/controller.h"
#include "neuralworld/item.h"
#include "neuralworld/neural_controller.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "inventory_test_access.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::Simulation;

nw::Config make_config(std::uint32_t width, std::uint32_t height,
                       std::uint64_t seed) {
    nw::Config c;
    c.world_width = width;
    c.world_height = height;
    c.seed = seed;
    return c;
}

nw::Physiology make_physiology(nw::Milli energy, nw::Milli health) {
    nw::Physiology p;
    p.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    p.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    p.energy = energy;
    p.health = health;
    p.age_ticks = 0;
    p.alive = true;
    return p;
}

nw::ItemValue make_test_item() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = 1;
    value.unit_mass = 100;
    value.unit_nutrition = 50;
    value.freshness = 1000;
    value.decay_per_tick = 1;
    return value;
}

class StepController final : public nw::Controller {
public:
    explicit StepController(nw::MoveDir direction) : direction_(direction) {}
    nw::ActionCommand decide(const nw::Sensors&, const nw::Organism&) const
        noexcept override {
        return nw::ActionCommand{direction_};
    }

private:
    nw::MoveDir direction_ = nw::MoveDir::None;
};

class DecisionController final : public nw::Controller {
public:
    explicit DecisionController(nw::ActionCommand command) : command_(command) {}
    nw::ActionCommand decide(const nw::Sensors&, const nw::Organism&) const
        noexcept override {
        return command_;
    }

private:
    nw::ActionCommand command_{};
};

nw::NetworkResult build_eat_east_network(
    nw::Network& out, const nw::NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    out.set_schema_versions(2, 2);
    nw::NeuronId id{};
    if (!out.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity, 2,
                        256, id).ok()) {
        out.clear();
        return nw::NetworkResult{nw::NetworkError::InvalidChannel};
    }
    if (!out.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity, 10,
                        256, id).ok()) {
        out.clear();
        return nw::NetworkResult{nw::NetworkError::InvalidChannel};
    }
    out.set_schema_versions(2, 2);
    const nw::NetworkResult result = out.validate();
    if (!result.ok()) {
        out.clear();
    }
    return result;
}

class SlotDecisionController final : public nw::Controller {
public:
    SlotDecisionController(nw::ActionCommand first, nw::ActionCommand second)
        : first_(first), second_(second) {}
    nw::ActionCommand decide(const nw::Sensors&,
                             const nw::Organism& self) const noexcept override {
        return self.id.slot == 0 ? first_ : second_;
    }

private:
    nw::ActionCommand first_{};
    nw::ActionCommand second_{};
};

void clear_world(Simulation& simulation) {
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            (void)nw::WorldTestAccess::set_cell(world, static_cast<int>(x),
                                                static_cast<int>(y),
                                                nw::CellType::Empty);
        }
    }
}

bool rects_overlap(const nw::Body& a, const nw::Body& b) {
    const std::int64_t ax0 = a.x;
    const std::int64_t ay0 = a.y;
    const std::int64_t ax1 = ax0 + a.width;
    const std::int64_t ay1 = ay0 + a.height;
    const std::int64_t bx0 = b.x;
    const std::int64_t by0 = b.y;
    const std::int64_t bx1 = bx0 + b.width;
    const std::int64_t by1 = by0 + b.height;
    return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
}

// Independent cave-first expected sequence for the current world state.
std::vector<nw::Body> expected_cave_positions(const nw::World& world,
                                              std::uint32_t limit) {
    std::vector<nw::Body> out;
    const nw::World::CellRect cave = world.start_cave();
    if (cave.width < 3 || cave.height < 3) {
        return out;
    }
    const int max_x = cave.x + cave.width - 3;
    const int max_y = cave.y + cave.height - 3;
    for (int y = cave.y; y <= max_y; ++y) {
        for (int x = cave.x; x <= max_x; ++x) {
            const nw::Body candidate{x, y, 3, 3};
            if (!world.can_place_body(candidate)) {
                continue;
            }
            bool overlaps = false;
            for (const nw::Body& accepted : out) {
                if (rects_overlap(candidate, accepted)) {
                    overlaps = true;
                    break;
                }
            }
            if (overlaps) {
                continue;
            }
            out.push_back(candidate);
            if (out.size() >= limit) {
                return out;
            }
        }
    }
    return out;
}

std::uint32_t cave_capacity(const nw::World& world) {
    return static_cast<std::uint32_t>(
        expected_cave_positions(world, nw::kMaxOrganisms).size());
}

bool find_outside_cave_position(const nw::World& world, nw::Body& out) {
    const nw::World::CellRect cave = world.start_cave();
    const nw::Body cave_rect{cave.x, cave.y, cave.width, cave.height};
    for (int y = 0; y + 3 <= static_cast<int>(world.height()); ++y) {
        for (int x = 0; x + 3 <= static_cast<int>(world.width()); ++x) {
            const nw::Body candidate{x, y, 3, 3};
            if (rects_overlap(candidate, cave_rect)) {
                continue;
            }
            if (world.can_place_body(candidate)) {
                out = candidate;
                return true;
            }
        }
    }
    return false;
}

} // namespace

TEST(simulation_create_and_invalid_config) {
    Simulation a, b;
    const nw::Config cfg = make_config(64, 32, 7);
    CHECK(Simulation::create(cfg, a).ok());
    CHECK(Simulation::create(cfg, b).ok());
    CHECK_EQ(a.world().width(), 64u);
    CHECK_EQ(a.world().height(), 32u);
    CHECK_EQ(a.organism_count(), std::size_t{0});
    CHECK_EQ(a.state_hash(), b.state_hash());

    nw::Config bad;
    bad.world_width = 0;
    bad.world_height = 32;
    bad.seed = 1;
    Simulation invalid;
    CHECK(!Simulation::create(bad, invalid).ok());
    CHECK_EQ(invalid.world().width(), 0u);
    CHECK_EQ(invalid.organism_count(), std::size_t{0});
    nw::OrganismId id{};
    CHECK(!invalid.spawn_in_cave(make_physiology(1000, 1000), id).ok());
}

TEST(simulation_start_cave_bounds) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::World::CellRect cave = sim.world().start_cave();
    CHECK_EQ(cave.x, 120);
    CHECK_EQ(cave.y, 60);
    CHECK_EQ(cave.width, 16);
    CHECK_EQ(cave.height, 8);

    Simulation tiny;
    CHECK(Simulation::create(make_config(1, 1, 1), tiny).ok());
    const nw::World::CellRect tiny_cave = tiny.world().start_cave();
    CHECK_EQ(tiny_cave.width, 0);
    CHECK_EQ(tiny_cave.height, 0);
}

TEST(simulation_spawn_and_body_association) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);
    const std::vector<nw::Body> expected =
        expected_cave_positions(sim.world(), 1);
    CHECK_EQ(expected.size(), std::size_t{1});

    nw::OrganismId id{};
    CHECK(sim.spawn_in_cave(initial, id).ok());
    CHECK_EQ(id.slot, 0u);
    CHECK_EQ(id.generation, 1u);
    CHECK_EQ(sim.organism_count(), std::size_t{1});

    const nw::Organism* org = sim.organism(id);
    CHECK(org != nullptr);
    if (org != nullptr) {
        CHECK_EQ(org->id.slot, id.slot);
        CHECK_EQ(org->id.generation, id.generation);
        CHECK(org->body.is_valid());
        CHECK_EQ(org->phys.energy, initial.energy);
        CHECK_EQ(org->phys.health, initial.health);
        CHECK_EQ(org->phys.age_ticks, initial.age_ticks);
        CHECK(org->phys.alive);
        CHECK(org->intent == nw::MoveDir::None);
        const nw::Body* body = sim.world().body(org->body);
        CHECK(body != nullptr);
        if (body != nullptr) {
            CHECK_EQ(body->x, expected[0].x);
            CHECK_EQ(body->y, expected[0].y);
            CHECK_EQ(body->width, 3);
            CHECK_EQ(body->height, 3);
        }
        nw::BodyId at{};
        CHECK(sim.world().body_at(expected[0].x, expected[0].y, &at));
        CHECK_EQ(at.slot, org->body.slot);
        CHECK_EQ(at.generation, org->body.generation);
    }
    CHECK(!sim.organism(nw::OrganismId{0, 2}));
    CHECK(!sim.organism(nw::OrganismId{1, 1}));
}

TEST(simulation_group_row_major_and_order) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);
    const std::uint32_t count = 5;
    const std::vector<nw::Body> expected =
        expected_cave_positions(sim.world(), count);
    CHECK_EQ(expected.size(), static_cast<std::size_t>(count));

    std::array<nw::OrganismId, count> ids{};
    CHECK(sim.spawn_initial_group(initial, count, ids.data(), ids.size()).ok());
    CHECK_EQ(sim.organism_count(), static_cast<std::size_t>(count));

    for (std::uint32_t i = 0; i < count; ++i) {
        CHECK_EQ(ids[i].slot, i);
        CHECK_EQ(ids[i].generation, 1u);
        const nw::Organism* org = sim.organism(ids[i]);
        CHECK(org != nullptr);
        if (org != nullptr) {
            const nw::Body* body = sim.world().body(org->body);
            CHECK(body != nullptr);
            if (body != nullptr) {
                CHECK_EQ(body->x, expected[i].x);
                CHECK_EQ(body->y, expected[i].y);
            }
        }
    }
    // Row-major: y is non-decreasing; within a row x increases.
    for (std::size_t i = 1; i < expected.size(); ++i) {
        if (expected[i].y == expected[i - 1].y) {
            CHECK(expected[i].x > expected[i - 1].x);
        } else {
            CHECK(expected[i].y > expected[i - 1].y);
        }
    }
}

TEST(simulation_sequential_spawn_skips_occupied) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);

    const std::vector<nw::Body> first = expected_cave_positions(sim.world(), 1);
    CHECK_EQ(first.size(), std::size_t{1});
    nw::OrganismId a{};
    CHECK(sim.spawn_in_cave(initial, a).ok());
    const nw::Organism* oa = sim.organism(a);
    CHECK(oa != nullptr);
    if (oa != nullptr) {
        const nw::Body* ba = sim.world().body(oa->body);
        CHECK(ba != nullptr);
        if (ba != nullptr) {
            CHECK_EQ(ba->x, first[0].x);
            CHECK_EQ(ba->y, first[0].y);
        }
    }

    const std::vector<nw::Body> second = expected_cave_positions(sim.world(), 1);
    CHECK_EQ(second.size(), std::size_t{1});
    nw::OrganismId b{};
    CHECK(sim.spawn_in_cave(initial, b).ok());
    const nw::Organism* ob = sim.organism(b);
    CHECK(ob != nullptr);
    if (ob != nullptr) {
        const nw::Body* bb = sim.world().body(ob->body);
        CHECK(bb != nullptr);
        if (bb != nullptr) {
            CHECK_EQ(bb->x, second[0].x);
            CHECK_EQ(bb->y, second[0].y);
        }
    }
}

TEST(simulation_insufficient_cave_is_atomic) {
    Simulation sim;
    CHECK(Simulation::create(make_config(8, 8, 1), sim).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);
    const std::uint32_t capacity = cave_capacity(sim.world());
    CHECK(capacity >= 1);
    const std::uint32_t request = capacity + 1;

    std::array<nw::OrganismId, nw::kMaxOrganisms> ids{};
    for (nw::OrganismId& id : ids) {
        id = nw::OrganismId{123, 456};
    }
    const std::uint64_t before = sim.state_hash();
    const std::uint64_t world_before = sim.world().state_hash();
    const nw::Status status =
        sim.spawn_initial_group(initial, request, ids.data(), request);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::PlacementFailed);
    CHECK_EQ(sim.state_hash(), before);
    CHECK_EQ(sim.world().state_hash(), world_before);
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    for (std::uint32_t i = 0; i < request; ++i) {
        CHECK_EQ(ids[i].slot, 123u);
        CHECK_EQ(ids[i].generation, 456u);
    }

    // The untouched initial state must yield slot 0 / generation 1 and the
    // expected first placement.
    const std::vector<nw::Body> expected = expected_cave_positions(sim.world(), 1);
    CHECK_EQ(expected.size(), std::size_t{1});
    nw::OrganismId id{};
    CHECK(sim.spawn_in_cave(initial, id).ok());
    CHECK_EQ(id.slot, 0u);
    CHECK_EQ(id.generation, 1u);
    const nw::Organism* org = sim.organism(id);
    CHECK(org != nullptr);
    if (org != nullptr) {
        const nw::Body* body = sim.world().body(org->body);
        CHECK(body != nullptr);
        if (body != nullptr) {
            CHECK_EQ(body->x, expected[0].x);
            CHECK_EQ(body->y, expected[0].y);
        }
    }
}

TEST(simulation_capacity_exhaustion) {
    Simulation sim;
    CHECK(Simulation::create(make_config(512, 256, 1), sim).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);
    const std::vector<nw::Body> expected =
        expected_cave_positions(sim.world(), nw::kMaxOrganisms);
    CHECK(expected.size() >= static_cast<std::size_t>(nw::kMaxOrganisms));

    std::array<nw::OrganismId, nw::kMaxOrganisms> ids{};
    CHECK(sim.spawn_initial_group(initial, nw::kMaxOrganisms, ids.data(),
                                  ids.size()).ok());
    CHECK_EQ(sim.organism_count(),
             static_cast<std::size_t>(nw::kMaxOrganisms));
    const std::uint64_t before = sim.state_hash();

    nw::OrganismId extra{};
    const nw::Status status = sim.spawn_in_cave(initial, extra);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::CapacityExhausted);
    CHECK_EQ(extra.slot, 0u);
    CHECK_EQ(extra.generation, 0u);
    CHECK_EQ(sim.state_hash(), before);
    CHECK_EQ(sim.organism_count(),
             static_cast<std::size_t>(nw::kMaxOrganisms));
}

TEST(simulation_output_buffer_and_invalid_physiology) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology valid = make_physiology(80000, 100000);
    const std::uint64_t before = sim.state_hash();

    nw::OrganismId id{};
    CHECK(!sim.spawn_initial_group(valid, 1, &id, 0).ok());
    CHECK(!sim.spawn_initial_group(valid, 1, nullptr, 1).ok());
    CHECK_EQ(sim.state_hash(), before);

    nw::Physiology invalid = valid;
    invalid.health = invalid.max_health + 1;
    CHECK(!sim.spawn_in_cave(invalid, id).ok());
    CHECK_EQ(sim.state_hash(), before);

    nw::Physiology dead = valid;
    dead.health = 0;
    dead.alive = false;
    CHECK(!sim.spawn_in_cave(dead, id).ok());
    CHECK_EQ(sim.state_hash(), before);

    std::array<nw::OrganismId, nw::kMaxOrganisms + 1> many{};
    const nw::Status over = sim.spawn_initial_group(
        valid, nw::kMaxOrganisms + 1, many.data(), many.size());
    CHECK(!over.ok());
    CHECK(over.code == nw::ErrorCode::CapacityExhausted);
    CHECK_EQ(sim.state_hash(), before);

    CHECK(sim.spawn_initial_group(valid, 0, nullptr, 0).ok());
    CHECK_EQ(sim.state_hash(), before);
}

TEST(simulation_removal_reuse_and_stale_ids) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);

    nw::OrganismId first{};
    CHECK(sim.spawn_in_cave(initial, first).ok());
    const nw::Organism* org = sim.organism(first);
    CHECK(org != nullptr);
    CHECK(org != nullptr ? org->body.is_valid() : false);
    const nw::BodyId body = org != nullptr ? org->body : nw::BodyId{};
    CHECK(sim.world().body(body) != nullptr);

    CHECK(sim.remove_organism(first).ok());
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    CHECK(sim.organism(first) == nullptr);
    CHECK(sim.world().body(body) == nullptr);
    const std::uint64_t after_remove = sim.state_hash();
    CHECK(!sim.remove_organism(first).ok());
    CHECK_EQ(sim.state_hash(), after_remove);

    nw::OrganismId second{};
    CHECK(sim.spawn_in_cave(initial, second).ok());
    CHECK_EQ(second.slot, 0u);
    CHECK_EQ(second.generation, 2u);
    CHECK(sim.organism(first) == nullptr);
    CHECK(sim.world().body(body) == nullptr);
    CHECK(sim.organism(second) != nullptr);
    CHECK(sim.organism(nw::OrganismId{999, 1}) == nullptr);
    CHECK(!sim.remove_organism(nw::OrganismId{999, 1}).ok());
}

TEST(simulation_generation_wrap_retires_slot) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);

    nw::OrganismId first{};
    CHECK(sim.spawn_in_cave(initial, first).ok());
    CHECK_EQ(first.slot, 0u);
    CHECK(sim.remove_organism(first).ok());
    nw::SimulationTestAccess::set_generation(
        sim, 0, std::numeric_limits<std::uint32_t>::max());

    nw::OrganismId second{};
    CHECK(sim.spawn_in_cave(initial, second).ok());
    CHECK_EQ(second.slot, 1u); // slot 0 retired on wrap
    CHECK_EQ(second.generation, 1u);
    CHECK(sim.remove_organism(second).ok());

    nw::OrganismId third{};
    CHECK(sim.spawn_in_cave(initial, third).ok());
    CHECK_EQ(third.slot, 1u);
    CHECK_EQ(third.generation, 2u); // retired slot 0 never reused

    const nw::OrganismId retired{0,
                                 std::numeric_limits<std::uint32_t>::max()};
    CHECK(sim.organism(retired) == nullptr);
    CHECK(!sim.remove_organism(retired).ok());
}

TEST(simulation_no_outside_cave_fallback) {
    std::uint64_t seed = 0;
    bool found = false;
    nw::Body outside{};
    for (std::uint64_t candidate_seed = 0; candidate_seed < 200 && !found;
         ++candidate_seed) {
        nw::World world;
        if (!nw::World::create(256, 128, candidate_seed, world).ok()) {
            continue;
        }
        if (find_outside_cave_position(world, outside)) {
            seed = candidate_seed;
            found = true;
        }
    }
    CHECK(found);
    if (found) {
        Simulation sim;
        CHECK(Simulation::create(make_config(256, 128, seed), sim).ok());
        const nw::Physiology initial = make_physiology(80000, 100000);
        const std::uint32_t capacity = cave_capacity(sim.world());
        CHECK(capacity >= 1);
        CHECK(capacity <= nw::kMaxOrganisms);
        CHECK(sim.world().can_place_body(outside));

        std::array<nw::OrganismId, nw::kMaxOrganisms> ids{};
        CHECK(sim.spawn_initial_group(initial, capacity, ids.data(),
                                      ids.size()).ok());
        CHECK_EQ(sim.organism_count(), static_cast<std::size_t>(capacity));
        CHECK(sim.world().can_place_body(outside)); // outside remains free

        const std::uint64_t before = sim.state_hash();
        nw::OrganismId extra{};
        const nw::Status status = sim.spawn_in_cave(initial, extra);
        CHECK(!status.ok());
        CHECK(status.code == nw::ErrorCode::PlacementFailed);
        CHECK_EQ(sim.state_hash(), before);
    }
}

TEST(simulation_state_hash_deterministic_and_sensitive) {
    const nw::Config cfg = make_config(256, 128, 1);
    Simulation a, b;
    CHECK(Simulation::create(cfg, a).ok());
    CHECK(Simulation::create(cfg, b).ok());
    const nw::Physiology initial = make_physiology(80000, 100000);
    CHECK_EQ(a.state_hash(), b.state_hash());

    std::array<nw::OrganismId, 5> ids_a{};
    std::array<nw::OrganismId, 5> ids_b{};
    CHECK(a.spawn_initial_group(initial, 5, ids_a.data(), ids_a.size()).ok());
    CHECK(b.spawn_initial_group(initial, 5, ids_b.data(), ids_b.size()).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());
    for (std::size_t i = 0; i < ids_a.size(); ++i) {
        CHECK_EQ(ids_a[i].slot, ids_b[i].slot);
        CHECK_EQ(ids_a[i].generation, ids_b[i].generation);
    }

    CHECK(a.remove_organism(ids_a[2]).ok());
    CHECK(b.remove_organism(ids_b[2]).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());

    nw::OrganismId ra{}, rb{};
    CHECK(a.spawn_in_cave(initial, ra).ok());
    CHECK(b.spawn_in_cave(initial, rb).ok());
    CHECK_EQ(ra.slot, rb.slot);
    CHECK_EQ(ra.generation, rb.generation);
    CHECK_EQ(a.state_hash(), b.state_hash());

    // Physiology differences must affect the hash.
    Simulation c, d;
    CHECK(Simulation::create(cfg, c).ok());
    CHECK(Simulation::create(cfg, d).ok());
    nw::OrganismId ic{}, id{};
    CHECK(c.spawn_in_cave(make_physiology(80000, 100000), ic).ok());
    CHECK(d.spawn_in_cave(make_physiology(70000, 100000), id).ok());
    CHECK(c.state_hash() != d.state_hash());
}


TEST(simulation_inventory_mass_state_and_tick_physiology) {
    const nw::Config config = make_config(32, 32, 21);
    nw::PhysiologyTuning tuning = nw::kDefaultPhysiologyTuning;
    tuning.max_fatigue = 100000;
    tuning.initial_fatigue = 0;
    tuning.fatigue_per_move = 10;
    tuning.fatigue_per_carried_mass = 100;
    tuning.fatigue_recovery_per_tick = 7;
    tuning.carry_cost_per_mass = 0;

    Simulation simulation;
    CHECK(Simulation::create(config, tuning, simulation).ok());
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            CHECK(nw::WorldTestAccess::set_cell(world, static_cast<int>(x),
                                                static_cast<int>(y),
                                                nw::CellType::Empty));
        }
    }
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);

    nw::ItemId item{};
    CHECK(simulation.spawn_item(make_test_item(), 10, 10, item).ok());
    CHECK(simulation.world().item_at(10, 10, nullptr));
    nw::WorldTestAccess::set_item_carried(world, item, true);
    CHECK(!simulation.world().item_at(10, 10, nullptr));
    CHECK(organism->inventory.add(item));
    CHECK(simulation.inventory_is_consistent(organism->id));
    CHECK_EQ(simulation.inventory_mass(organism->id), 100);
    CHECK(!organism->inventory.add(item));

    const std::uint64_t hash_with_inventory = simulation.state_hash();
    CHECK(hash_with_inventory != 0);
    CHECK_EQ(organism->phys.fatigue, 0);
    CHECK_EQ(organism->phys.age_ticks, 0U);
    StepController step(nw::MoveDir::E);
    CHECK(simulation.tick(step).ok());
    CHECK_EQ(organism->phys.age_ticks, 1U);
    CHECK_EQ(organism->phys.fatigue, 20); // 10 movement + 10 carried mass
    CHECK_EQ(organism->phys.energy, 49970);
    CHECK(simulation.state_hash() != hash_with_inventory);
}

TEST(simulation_inventory_mass_uses_int64) {
    const nw::Config config = make_config(32, 32, 23);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            CHECK(nw::WorldTestAccess::set_cell(world, static_cast<int>(x),
                                                static_cast<int>(y),
                                                nw::CellType::Empty));
        }
    }
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);

    nw::ItemValue value = make_test_item();
    value.quantity = std::numeric_limits<std::uint16_t>::max();
    value.unit_mass = nw::kMaxPhysiologyMilli;
    for (int i = 0; i < nw::kInventoryCapacity; ++i) {
        nw::ItemId item{};
        CHECK(simulation.spawn_item(value, 10 + i, 10, item).ok());
        nw::WorldTestAccess::set_item_carried(world, item, true);
        CHECK(organism->inventory.add(item));
    }
    CHECK(simulation.inventory_is_consistent(organism->id));
    const std::int64_t expected =
        static_cast<std::int64_t>(nw::kInventoryCapacity) *
        static_cast<std::int64_t>(value.quantity) * value.unit_mass;
    CHECK_EQ(simulation.inventory_mass(organism->id), expected);
    CHECK(expected > std::numeric_limits<std::int32_t>::max());
}

TEST(simulation_inventory_consistency_rejects_ground_and_stale_ids) {
    const nw::Config config = make_config(32, 32, 22);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            CHECK(nw::WorldTestAccess::set_cell(world, static_cast<int>(x),
                                                static_cast<int>(y),
                                                nw::CellType::Empty));
        }
    }
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    nw::ItemId item{};
    CHECK(simulation.spawn_item(make_test_item(), 10, 10, item).ok());
    CHECK(organism->inventory.add(item));
    CHECK(!simulation.inventory_is_consistent(organism->id)); // still ground
    const std::uint64_t tick_before = simulation.tick_count();
    StepController idle(nw::MoveDir::None);
    CHECK(!simulation.tick(idle).ok());
    CHECK_EQ(simulation.tick_count(), tick_before);

    nw::WorldTestAccess::set_item_carried(world, item, true);
    CHECK(simulation.inventory_is_consistent(organism->id));
    const std::uint64_t hash_before_reject = simulation.state_hash();
    // A carried item cannot be deleted through the public item API; the
    // rejected call must not mutate anything.
    CHECK(!simulation.remove_item(item).ok());
    CHECK(simulation.item(item) != nullptr);
    CHECK(simulation.world().item_is_carried(item));
    CHECK(simulation.inventory_is_consistent(organism->id));
    CHECK_EQ(simulation.state_hash(), hash_before_reject);
    // The next tick still succeeds and keeps the inventory consistent.
    CHECK(simulation.tick(idle).ok());
    CHECK(simulation.inventory_is_consistent(organism->id));
}


TEST(simulation_inventory_ownership_rejects_duplicates_and_ownerless_items) {
    const nw::Config config = make_config(32, 32, 24);
    nw::PhysiologyTuning tuning = nw::kDefaultPhysiologyTuning;
    Simulation simulation;
    CHECK(Simulation::create(config, tuning, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 1, 8, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* first =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    nw::Organism* second =
        nw::SimulationTestAccess::organism_slot(simulation, 1);
    CHECK(first != nullptr);
    CHECK(second != nullptr);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);

    nw::ItemId carried{};
    CHECK(simulation.spawn_item(make_test_item(), 20, 20, carried).ok());
    nw::WorldTestAccess::set_item_carried(world, carried, true);
    CHECK(first->inventory.add(carried));
    CHECK(simulation.inventory_ownership_is_consistent());

    // The same carried ItemId in a second organism is rejected.
    CHECK(second->inventory.add(carried));
    CHECK(!simulation.inventory_ownership_is_consistent());
    CHECK(second->inventory.remove(carried));
    CHECK(simulation.inventory_ownership_is_consistent());

    // A carried item with no inventory owner is rejected.
    nw::ItemId ownerless{};
    CHECK(simulation.spawn_item(make_test_item(), 21, 20, ownerless).ok());
    nw::WorldTestAccess::set_item_carried(world, ownerless, true);
    CHECK(!simulation.inventory_ownership_is_consistent());
    CHECK(first->inventory.add(ownerless));
    CHECK(simulation.inventory_ownership_is_consistent());

    // A ground item placed in inventory is rejected.
    nw::ItemId ground{};
    CHECK(simulation.spawn_item(make_test_item(), 22, 20, ground).ok());
    CHECK(first->inventory.add(ground));
    CHECK(!simulation.inventory_ownership_is_consistent());
    CHECK(first->inventory.remove(ground));

    // A carried item cannot be removed through the public item API; the
    // ownership invariant must survive the rejected operation.
    const std::uint64_t hash_before_reject = simulation.state_hash();
    CHECK(!simulation.remove_item(carried).ok());
    CHECK(simulation.item(carried) != nullptr);
    CHECK(simulation.world().item_is_carried(carried));
    CHECK(simulation.inventory_ownership_is_consistent());
    CHECK_EQ(simulation.state_hash(), hash_before_reject);
}

TEST(simulation_inventory_ownership_rejects_duplicate_in_one_inventory) {
    const nw::Config config = make_config(32, 32, 25);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::ItemId item{};
    CHECK(simulation.spawn_item(make_test_item(), 20, 20, item).ok());
    nw::WorldTestAccess::set_item_carried(world, item, true);
    CHECK(organism->inventory.add(item));
    CHECK(simulation.inventory_ownership_is_consistent());
    nw::InventoryTestAccess::set_slot(organism->inventory, 1, item);
    CHECK(!simulation.inventory_ownership_is_consistent());
}

TEST(simulation_tick_rejects_inconsistent_inventory_before_mutation) {
    const nw::Config config = make_config(32, 32, 26);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    nw::ItemId item{};
    CHECK(simulation.spawn_item(make_test_item(), 20, 20, item).ok());
    CHECK(organism->inventory.add(item)); // ground item in inventory

    const std::uint64_t hash_before = simulation.state_hash();
    const std::uint64_t tick_before = simulation.tick_count();
    StepController idle(nw::MoveDir::None);
    CHECK(!simulation.tick(idle).ok());
    CHECK_EQ(simulation.state_hash(), hash_before);
    CHECK_EQ(simulation.tick_count(), tick_before);
}

TEST(simulation_inventory_ownership_accepts_valid_ground_and_carried) {
    const nw::Config config = make_config(32, 32, 27);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);

    nw::ItemId ground{};
    CHECK(simulation.spawn_item(make_test_item(), 20, 20, ground).ok());
    CHECK(world.item_at(20, 20, nullptr));
    nw::ItemId carried{};
    CHECK(simulation.spawn_item(make_test_item(), 21, 20, carried).ok());
    nw::WorldTestAccess::set_item_carried(world, carried, true);
    CHECK(organism->inventory.add(carried));
    CHECK(!world.item_at(21, 20, nullptr));
    CHECK(simulation.inventory_ownership_is_consistent());
    StepController idle(nw::MoveDir::None);
    CHECK(simulation.tick(idle).ok());
    CHECK_EQ(organism->phys.age_ticks, 1U);
}


TEST(simulation_eat_ground_food_vertical) {
    const nw::Config config = make_config(32, 32, 28);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    CHECK(nw::WorldTestAccess::set_cell(
        nw::SimulationTestAccess::world_mut(simulation), 7, 5,
        nw::CellType::Empty));
    nw::ItemId food{};
    CHECK(simulation.spawn_item(make_test_item(), 7, 5, food).ok());
    CHECK(simulation.world().item_at(7, 5, nullptr));

    DecisionController eat(nw::ActionCommand{
        nw::MoveDir::E, nw::ActionKind::Eat});
    const nw::Milli before = organism->phys.energy;
    CHECK(simulation.tick(eat).ok());
    CHECK(organism->phys.energy > before);
    CHECK(simulation.item(food) == nullptr);
    CHECK_EQ(simulation.world().item_count(), 0U);
    CHECK_EQ(organism->phys.age_ticks, 1U);

    DecisionController no_food(nw::ActionCommand{
        nw::MoveDir::E, nw::ActionKind::Eat});
    CHECK(simulation.tick(no_food).ok());
    CHECK_EQ(simulation.world().item_count(), 0U);
}

TEST(simulation_eat_carried_food_and_remove_inventory) {
    const nw::Config config = make_config(32, 32, 29);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::ItemId food{};
    CHECK(simulation.spawn_item(make_test_item(), 20, 20, food).ok());
    nw::WorldTestAccess::set_item_carried(world, food, true);
    CHECK(organism->inventory.add(food));
    CHECK(simulation.inventory_ownership_is_consistent());

    DecisionController eat(nw::ActionCommand{
        nw::MoveDir::None, nw::ActionKind::Eat});
    const nw::Milli before = organism->phys.energy;
    CHECK(simulation.tick(eat).ok());
    CHECK(organism->phys.energy > before);
    CHECK_EQ(organism->inventory.size(), 0U);
    CHECK(simulation.item(food) == nullptr);
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(simulation_eat_material_is_noop) {
    const nw::Config config = make_config(32, 32, 30);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    nw::ItemId material{};
    CHECK(simulation.spawn_item(nw::ItemValue{
        nw::ItemCategory::Material, nw::ItemKind::TestMaterial, 1, 100, 0,
        1000, 0}, 7, 5, material).ok());
    DecisionController eat(nw::ActionCommand{
        nw::MoveDir::E, nw::ActionKind::Eat});
    const nw::Milli before = organism->phys.energy;
    CHECK(simulation.tick(eat).ok());
    CHECK_EQ(organism->phys.energy,
             before - nw::kDefaultPhysiologyTuning.basal_cost_per_tick);
    CHECK(simulation.item(material) != nullptr);
}

TEST(simulation_invalid_action_rejected_before_mutation) {
    const nw::Config config = make_config(32, 32, 31);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    DecisionController invalid(nw::ActionCommand{
        nw::MoveDir::None, static_cast<nw::ActionKind>(99)});
    const std::uint64_t hash = simulation.state_hash();
    const std::uint64_t ticks = simulation.tick_count();
    CHECK(!simulation.tick(invalid).ok());
    CHECK_EQ(simulation.state_hash(), hash);
    CHECK_EQ(simulation.tick_count(), ticks);
}


TEST(simulation_eat_ground_conflict_ascending_slot) {
    const nw::Config config = make_config(32, 32, 32);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 1, 8, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* first =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    nw::Organism* second =
        nw::SimulationTestAccess::organism_slot(simulation, 1);
    CHECK(first != nullptr);
    CHECK(second != nullptr);
    nw::ItemId food{};
    CHECK(simulation.spawn_item(make_test_item(), 7, 5, food).ok());

    SlotDecisionController controller(
        nw::ActionCommand{nw::MoveDir::E, nw::ActionKind::Eat},
        nw::ActionCommand{nw::MoveDir::W, nw::ActionKind::Eat});
    CHECK(simulation.tick(controller).ok());
    CHECK(simulation.item(food) == nullptr);
    CHECK(first->phys.energy > second->phys.energy);
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(simulation_eat_freshness_and_energy_cap) {
    const nw::Config config = make_config(32, 32, 33);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    organism->phys.max_energy = 1000;
    organism->phys.energy = 990;
    nw::ItemValue food = make_test_item();
    food.unit_nutrition = 100;
    food.freshness = 500; // 50 nutrition
    nw::ItemId item{};
    CHECK(simulation.spawn_item(food, 7, 5, item).ok());
    DecisionController eat(
        nw::ActionCommand{nw::MoveDir::E, nw::ActionKind::Eat});
    CHECK(simulation.tick(eat).ok());
    CHECK_EQ(organism->phys.energy, 990); // capped, then basal cost
    CHECK(simulation.item(item) == nullptr);
}


TEST(simulation_neural_controller_eat_vertical) {
    const nw::Config config = make_config(32, 32, 34);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    nw::ItemId food{};
    CHECK(simulation.spawn_item(make_test_item(), 7, 5, food).ok());
    nw::NeuralController controller(nw::NetworkFactory{
        &build_eat_east_network, 0});
    const nw::Milli before = organism->phys.energy;
    CHECK(simulation.tick(controller).ok());
    CHECK(organism->phys.energy > before);
    CHECK(simulation.item(food) == nullptr);
}

TEST(simulation_action_diagnostics_record_command_and_outcome) {
    const nw::Config config = make_config(32, 32, 41);
    Simulation simulation;
    CHECK(Simulation::create(config, simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(50000, 100000),
        nw::MoveDir::None));
    for (int y = 7; y < static_cast<int>(simulation.world().height()); ++y) {
        for (int x = 4; x <= 7; ++x) {
            CHECK(nw::WorldTestAccess::set_cell(
                nw::SimulationTestAccess::world_mut(simulation), x, y,
                nw::CellType::Soil));
        }
    }
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    const nw::OrganismId id{0, 1};
    CHECK(!simulation.last_action_diagnostics(id).valid);

    DecisionController move_east(
        nw::ActionCommand{nw::MoveDir::E, nw::ActionKind::Move});
    CHECK(simulation.tick(move_east).ok());
    nw::ActionExecutionDiagnostics d =
        simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(d.command.move == nw::MoveDir::E);
    CHECK(d.command.action == nw::ActionKind::Move);
    CHECK(d.moved);
    CHECK(!d.ate && !d.picked && !d.dropped && !d.rested);
    {
        const nw::Body* body = simulation.world().body(organism->body);
        CHECK(body != nullptr);
        if (body != nullptr) {
            CHECK_EQ(body->x, 5);
        }
    }

    CHECK(nw::WorldTestAccess::set_cell(
        nw::SimulationTestAccess::world_mut(simulation), 4, 4,
        nw::CellType::Soil));
    DecisionController move_west(
        nw::ActionCommand{nw::MoveDir::W, nw::ActionKind::Move});
    CHECK(simulation.tick(move_west).ok());
    d = simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(d.command.move == nw::MoveDir::W);
    CHECK(!d.moved);

    DecisionController eat_east(
        nw::ActionCommand{nw::MoveDir::E, nw::ActionKind::Eat});
    nw::ItemId food{};
    CHECK(simulation.spawn_item(make_test_item(), 8, 5, food).ok());
    CHECK(simulation.tick(eat_east).ok());
    d = simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(d.command.move == nw::MoveDir::E);
    CHECK(d.command.action == nw::ActionKind::Eat);
    CHECK(!d.moved);
    CHECK(d.ate);
    CHECK(simulation.item(food) == nullptr);

    CHECK(simulation.tick(eat_east).ok());
    d = simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(d.command.action == nw::ActionKind::Eat);
    CHECK(!d.ate);

    organism = nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        organism->phys.fatigue = 1000;
        DecisionController rest(
            nw::ActionCommand{nw::MoveDir::None, nw::ActionKind::Rest});
        CHECK(simulation.tick(rest).ok());
        d = simulation.last_action_diagnostics(id);
        CHECK(d.valid);
        CHECK(d.command.action == nw::ActionKind::Rest);
        CHECK(d.rested);

        organism = nw::SimulationTestAccess::organism_slot(simulation, 0);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            organism->phys.fatigue = 0;
            CHECK(simulation.tick(rest).ok());
            d = simulation.last_action_diagnostics(id);
            CHECK(d.valid);
            CHECK(d.command.action == nw::ActionKind::Rest);
            CHECK(!d.rested);
        }
    }

    nw::ItemId pickup_item{};
    CHECK(simulation.spawn_item(make_test_item(), 8, 5, pickup_item).ok());
    DecisionController pickup(
        nw::ActionCommand{nw::MoveDir::E, nw::ActionKind::Pickup});
    CHECK(simulation.tick(pickup).ok());
    d = simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(d.command.action == nw::ActionKind::Pickup);
    CHECK(d.picked);
    CHECK(!d.moved && !d.ate && !d.dropped && !d.rested);
    CHECK(simulation.tick(pickup).ok());
    d = simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(!d.picked);

    DecisionController drop(
        nw::ActionCommand{nw::MoveDir::E, nw::ActionKind::Drop});
    CHECK(simulation.tick(drop).ok());
    d = simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(d.command.action == nw::ActionKind::Drop);
    CHECK(d.dropped);
    CHECK(simulation.tick(drop).ok());
    d = simulation.last_action_diagnostics(id);
    CHECK(d.valid);
    CHECK(!d.dropped);

    DecisionController invalid(nw::ActionCommand{
        nw::MoveDir::None, static_cast<nw::ActionKind>(99)});
    CHECK(!simulation.tick(invalid).ok());
    CHECK(!simulation.last_action_diagnostics(id).valid);
    CHECK(!simulation.last_action_diagnostics(nw::OrganismId{0, 99}).valid);
    CHECK(!simulation.last_action_diagnostics(nw::OrganismId{32, 1}).valid);
}


namespace {

nw::Physiology gravity_physiology(nw::Milli energy = 50000,
                                 nw::Milli fatigue = 0,
                                 nw::Milli health = 100000) {
    nw::Physiology physiology{};
    physiology.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    physiology.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    physiology.max_fatigue = nw::kDefaultPhysiologyTuning.max_fatigue;
    physiology.energy = energy;
    physiology.health = health;
    physiology.fatigue = fatigue;
    physiology.alive = true;
    return physiology;
}

void gravity_install(Simulation& simulation, std::uint32_t slot, int x, int y,
                     nw::Milli energy = 50000, nw::Milli fatigue = 0,
                     nw::Milli health = 100000) {
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, slot, x, y, gravity_physiology(energy, fatigue, health),
        nw::MoveDir::None, 1));
}

void gravity_set_soil(Simulation& simulation, int x, int y) {
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(nw::WorldTestAccess::set_cell(world, x, y, nw::CellType::Soil));
}

void gravity_support_columns(Simulation& simulation, int x, int top_y) {
    for (int y = top_y; y < static_cast<int>(simulation.world().height());
         ++y) {
        for (int dx = 0; dx < 3; ++dx) {
            gravity_set_soil(simulation, x + dx, y);
        }
    }
}

nw::Body gravity_body(Simulation& simulation, std::uint32_t slot) {
    const nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, slot);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return nw::Body{};
    }
    const nw::Body* body = simulation.world().body(organism->body);
    CHECK(body != nullptr);
    return body == nullptr ? nw::Body{} : *body;
}

bool gravity_supported(Simulation& simulation, std::uint32_t slot) {
    const nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, slot);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return false;
    }
    nw::Sensors sensors{};
    CHECK(nw::gather_sensors(simulation, *organism, sensors,
                             simulation.physiology_tuning()));
    return sensors.supported != 0;
}

void gravity_clear(Simulation& simulation) {
    clear_world(simulation);
}

} // namespace

TEST(gravity_stands_on_soil_and_is_blocked) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_support_columns(simulation, 4, 31);
    gravity_install(simulation, 0, 4, 28);
    CHECK(gravity_supported(simulation, 0));
    const std::uint64_t before = simulation.state_hash();
    DecisionController idle(nw::ActionCommand{});
    CHECK(simulation.tick(idle).ok());
    const nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 4);
    CHECK_EQ(body.y, 28);
    CHECK(gravity_supported(simulation, 0));
    const nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid);
    CHECK(!gravity.fell);
    CHECK_NE(simulation.state_hash(), before);
}

TEST(gravity_hangs_over_void_and_falls_one_cell_per_tick) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4);
    CHECK(!gravity_supported(simulation, 0));
    DecisionController idle(nw::ActionCommand{});
    CHECK(simulation.tick(idle).ok());
    nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 4);
    CHECK_EQ(body.y, 5);
    CHECK(!gravity_supported(simulation, 0));
    nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid && gravity.fell);
    CHECK(simulation.tick(idle).ok());
    body = gravity_body(simulation, 0);
    CHECK_EQ(body.y, 6);
    CHECK(simulation.tick(idle).ok());
    body = gravity_body(simulation, 0);
    CHECK_EQ(body.y, 7);
    CHECK(!gravity_supported(simulation, 0));
}

TEST(gravity_loses_support_after_horizontal_move) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_support_columns(simulation, 4, 31);
    gravity_install(simulation, 0, 4, 28);
    CHECK(gravity_supported(simulation, 0));
    DecisionController east(nw::ActionCommand{nw::MoveDir::E,
                                              nw::ActionKind::Move});
    CHECK(simulation.tick(east).ok());
    nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 5);
    CHECK_EQ(body.y, 28); // partial Soil x5,6 blocks Gravity
    CHECK(!gravity_supported(simulation, 0));
    CHECK(simulation.tick(east).ok());
    body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 6);
    CHECK_EQ(body.y, 28); // one Soil x6 blocks Gravity
    CHECK(simulation.tick(east).ok());
    body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 7);
    CHECK_EQ(body.y, 29); // no Soil in x7..9 -> Move E then Gravity fall
    CHECK(!gravity_supported(simulation, 0));
    const nw::ActionExecutionDiagnostics action =
        simulation.last_action_diagnostics(nw::OrganismId{0, 1});
    CHECK(action.moved);
    const nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid && gravity.fell);
}

TEST(gravity_falls_onto_soil) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_support_columns(simulation, 4, 12);
    gravity_install(simulation, 0, 4, 4);
    DecisionController idle(nw::ActionCommand{});
    for (int tick = 0; tick < 6; ++tick) {
        CHECK(simulation.tick(idle).ok());
    }
    const nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 4);
    CHECK_EQ(body.y, 9); // rows 9..11; Soil row 12 blocks
    CHECK(gravity_supported(simulation, 0));
    const nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid && !gravity.fell);
}

TEST(gravity_stops_at_bottom_world_boundary) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 58);
    DecisionController idle(nw::ActionCommand{});
    for (int tick = 0; tick < 4; ++tick) {
        CHECK(simulation.tick(idle).ok());
    }
    const nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 4);
    CHECK_EQ(body.y, 61); // rows 61..63 at height 64; y+1 out of bounds
    CHECK(gravity_supported(simulation, 0)); // OOB row y+3=64 is_solid
    const nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid && !gravity.fell);
}

TEST(gravity_falls_next_to_vertical_wall) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    for (int y = 0; y < 64; ++y) {
        gravity_set_soil(simulation, 0, y);
    }
    gravity_install(simulation, 0, 1, 4);
    DecisionController idle(nw::ActionCommand{});
    CHECK(simulation.tick(idle).ok());
    const nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 1);
    CHECK_EQ(body.y, 5);
    CHECK(gravity_supported(simulation, 0) == false);
    CHECK(simulation.world().cell(0, 4) == nw::CellType::Soil);
    CHECK(simulation.world().cell(0, 5) == nw::CellType::Soil);
}

TEST(gravity_organism_above_another_organism) {
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
        gravity_clear(simulation);
        gravity_install(simulation, 0, 4, 4); // top
        gravity_install(simulation, 1, 4, 7); // lower
        DecisionController idle(nw::ActionCommand{});
        CHECK(simulation.tick(idle).ok());
        const nw::Body top = gravity_body(simulation, 0);
        const nw::Body lower = gravity_body(simulation, 1);
        CHECK_EQ(top.x, 4);
        CHECK_EQ(top.y, 5);
        CHECK_EQ(lower.x, 4);
        CHECK_EQ(lower.y, 8);
        CHECK(!gravity_supported(simulation, 0));
        CHECK(!gravity_supported(simulation, 1));
        CHECK(simulation.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
        CHECK(simulation.last_gravity_diagnostics(nw::OrganismId{1, 1}).fell);
    }
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
        gravity_clear(simulation);
        gravity_support_columns(simulation, 4, 10);
        gravity_install(simulation, 0, 4, 4);
        gravity_install(simulation, 1, 4, 7);
        DecisionController idle(nw::ActionCommand{});
        CHECK(simulation.tick(idle).ok());
        const nw::Body top = gravity_body(simulation, 0);
        const nw::Body lower = gravity_body(simulation, 1);
        CHECK_EQ(top.y, 4);
        CHECK_EQ(lower.y, 7);
        CHECK(!gravity_supported(simulation, 0)); // lower body is not Soil
        CHECK(gravity_supported(simulation, 1));
        CHECK(!simulation.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
        CHECK(!simulation.last_gravity_diagnostics(nw::OrganismId{1, 1}).fell);
    }
}

TEST(gravity_two_organisms_fall_same_tick) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4);
    gravity_install(simulation, 1, 10, 4);
    DecisionController idle(nw::ActionCommand{});
    CHECK(simulation.tick(idle).ok());
    const nw::Body a = gravity_body(simulation, 0);
    const nw::Body b = gravity_body(simulation, 1);
    CHECK_EQ(a.x, 4);
    CHECK_EQ(a.y, 5);
    CHECK_EQ(b.x, 10);
    CHECK_EQ(b.y, 5);
    CHECK(simulation.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
    CHECK(simulation.last_gravity_diagnostics(nw::OrganismId{1, 1}).fell);
}

TEST(gravity_vertical_chain_falls_and_blocked_chain_stays) {
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
        gravity_clear(simulation);
        gravity_install(simulation, 0, 4, 4);  // top
        gravity_install(simulation, 1, 4, 7);  // mid
        gravity_install(simulation, 2, 4, 10); // bottom
        DecisionController idle(nw::ActionCommand{});
        CHECK(simulation.tick(idle).ok());
        CHECK_EQ(gravity_body(simulation, 0).y, 5);
        CHECK_EQ(gravity_body(simulation, 1).y, 8);
        CHECK_EQ(gravity_body(simulation, 2).y, 11);
    }
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
        gravity_clear(simulation);
        gravity_support_columns(simulation, 4, 13);
        gravity_install(simulation, 0, 4, 4);
        gravity_install(simulation, 1, 4, 7);
        gravity_install(simulation, 2, 4, 10);
        DecisionController idle(nw::ActionCommand{});
        CHECK(simulation.tick(idle).ok());
        CHECK_EQ(gravity_body(simulation, 0).y, 4);
        CHECK_EQ(gravity_body(simulation, 1).y, 7);
        CHECK_EQ(gravity_body(simulation, 2).y, 10);
        CHECK(!gravity_supported(simulation, 0));
        CHECK(!gravity_supported(simulation, 1));
        CHECK(gravity_supported(simulation, 2));
    }
}

TEST(gravity_falls_after_eat_removes_item_obstacle) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4);
    nw::ItemId food{};
    CHECK(simulation.spawn_item(make_test_item(), 5, 7, food).ok());
    CHECK(!gravity_supported(simulation, 0));
    DecisionController eat(nw::ActionCommand{nw::MoveDir::S,
                                             nw::ActionKind::Eat});
    CHECK(simulation.tick(eat).ok());
    CHECK(simulation.item(food) == nullptr);
    const nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 4);
    CHECK_EQ(body.y, 5);
    const nw::ActionExecutionDiagnostics action =
        simulation.last_action_diagnostics(nw::OrganismId{0, 1});
    CHECK(action.valid);
    CHECK(action.command.action == nw::ActionKind::Eat);
    CHECK(action.command.move == nw::MoveDir::S);
    CHECK(!action.moved);
    CHECK(action.ate);
    const nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid && gravity.fell);

    // If the item remains (quantity 2), it stays a physical obstacle.
    Simulation still_blocked;
    CHECK(Simulation::create(make_config(32, 64, 7), still_blocked).ok());
    gravity_clear(still_blocked);
    gravity_install(still_blocked, 0, 4, 4);
    nw::ItemValue two_units = make_test_item();
    two_units.quantity = 2;
    nw::ItemId remaining{};
    CHECK(still_blocked.spawn_item(two_units, 5, 7, remaining).ok());
    CHECK(still_blocked.tick(eat).ok());
    const nw::Body blocked_body = gravity_body(still_blocked, 0);
    CHECK_EQ(blocked_body.y, 4);
    CHECK(still_blocked.item(remaining) != nullptr);
    CHECK(!still_blocked.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
}

TEST(gravity_falls_after_plant_segment_disappears) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4);
    nw::PlantId plant_id{};
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    const std::uint32_t anchor = static_cast<std::uint32_t>(
        world.index_of(7, 7));
    CHECK(simulation.spawn_plant(0, anchor, plant_id).ok());
    // Reposition the valid 3-segment plant so the root is outside the body's
    // 3x3 destination, the stem blocks its destination cell, and the leaf is
    // elsewhere. A single Eat bite exhausts the stem, then update_flora
    // removes the stemless plant and clears the overlay.
    nw::Plant& plant = nw::SimulationTestAccess::plant_slot(
        simulation, plant_id.slot);
    CHECK_EQ(plant.segment_count, std::uint8_t{3});
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        nw::WorldTestAccess::set_overlay_ref(
            world, plant.segments[i].cell_index, 0xFFFFU);
    }
    plant.segments[0] = nw::PlantSegment{
        static_cast<std::uint32_t>(world.index_of(7, 7)),
        nw::PlantSegmentKind::Root, 0, 0};
    plant.segments[1] = nw::PlantSegment{
        static_cast<std::uint32_t>(world.index_of(5, 7)),
        nw::PlantSegmentKind::Stem, 0, 1};
    plant.segments[2] = nw::PlantSegment{
        static_cast<std::uint32_t>(world.index_of(8, 7)),
        nw::PlantSegmentKind::Leaf, 0, 1};
    plant.biomass_milli = 2;
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        nw::WorldTestAccess::set_overlay_ref(
            world, plant.segments[i].cell_index,
            static_cast<std::uint16_t>(
                plant_id.slot * nw::kMaxPlantSegments + i));
    }
    CHECK(!gravity_supported(simulation, 0));
    DecisionController eat(nw::ActionCommand{nw::MoveDir::S,
                                             nw::ActionKind::Eat});
    CHECK(simulation.tick(eat).ok());
    CHECK(simulation.plant(plant_id) == nullptr);
    const nw::Body body = gravity_body(simulation, 0);
    CHECK_EQ(body.x, 4);
    CHECK_EQ(body.y, 5);
    CHECK(simulation.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
}

TEST(gravity_dead_at_start_is_skipped) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4); // living
    gravity_install(simulation, 1, 4, 7); // dead-at-start
    nw::Organism* dead =
        nw::SimulationTestAccess::organism_slot(simulation, 1);
    CHECK(dead != nullptr);
    if (dead != nullptr) {
        dead->phys.alive = false;
        dead->phys.health = 0;
    }
    DecisionController idle(nw::ActionCommand{});
    CHECK(simulation.tick(idle).ok());
    CHECK(simulation.organism(nw::OrganismId{1, 1}) == nullptr);
    const nw::Body living = gravity_body(simulation, 0);
    CHECK_EQ(living.x, 4);
    CHECK_EQ(living.y, 4); // blocked by dead body during Gravity
    CHECK(!gravity_supported(simulation, 0));
    CHECK(!simulation.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
    CHECK(!simulation.last_gravity_diagnostics(nw::OrganismId{1, 1}).valid);
    CHECK(simulation.tick(idle).ok());
    const nw::Body after = gravity_body(simulation, 0);
    CHECK_EQ(after.y, 5); // next tick after dead body removal
}

TEST(gravity_organism_dying_in_physiology_can_fall_before_removal) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4, 0, 0, 1);
    DecisionController idle(nw::ActionCommand{});
    CHECK(simulation.tick(idle).ok());
    CHECK(simulation.organism(nw::OrganismId{0, 1}) == nullptr);
    const nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid && gravity.fell);
    CHECK(!simulation.world().body_at(4, 7, nullptr));
    CHECK(!simulation.world().body_at(5, 7, nullptr));
}

TEST(gravity_deterministic_replay) {
    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(32, 64, 7), first).ok());
    CHECK(Simulation::create(make_config(32, 64, 7), second).ok());
    gravity_clear(first);
    gravity_clear(second);
    gravity_install(first, 0, 4, 4);
    gravity_install(second, 0, 4, 4);
    DecisionController idle(nw::ActionCommand{});
    for (int tick = 0; tick < 3; ++tick) {
        CHECK(first.tick(idle).ok());
        CHECK(second.tick(idle).ok());
        CHECK_EQ(first.state_hash(), second.state_hash());
        CHECK_EQ(gravity_body(first, 0).y, gravity_body(second, 0).y);
    }
    CHECK_EQ(gravity_body(first, 0).y, 7);
}

TEST(gravity_interaction_then_gravity_with_soil_stabilization) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4);
    // Soil at (7,4) is initially held by Food at probe East (7,5). Eating the
    // Food removes it, stabilize drops the Soil to the bottom, then Gravity
    // lowers the body.
    gravity_set_soil(simulation, 7, 4);
    nw::ItemId food{};
    CHECK(simulation.spawn_item(make_test_item(), 7, 5, food).ok());
    DecisionController eat(nw::ActionCommand{nw::MoveDir::E,
                                             nw::ActionKind::Eat});
    CHECK(simulation.tick(eat).ok());
    CHECK(simulation.item(food) == nullptr);
    CHECK(simulation.world().cell(7, 4) == nw::CellType::Empty);
    CHECK(simulation.world().cell(7, 63) == nw::CellType::Soil);
    CHECK_EQ(gravity_body(simulation, 0).x, 4);
    CHECK_EQ(gravity_body(simulation, 0).y, 5);
}

TEST(gravity_soil_stabilization_precedes_next_organism_check) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4); // lower
    gravity_install(simulation, 1, 5, 1); // upper, horizontally overlapping
    gravity_set_soil(simulation, 4, 3);   // rests on lower body top
    DecisionController idle(nw::ActionCommand{});
    CHECK(simulation.tick(idle).ok());
    // Lower fell first; its top row vacated; Soil at (4,3) fell into (4,4)
    // and is now supported by the fallen lower body.
    CHECK_EQ(gravity_body(simulation, 0).x, 4);
    CHECK_EQ(gravity_body(simulation, 0).y, 5);
    CHECK(simulation.world().cell(4, 3) == nw::CellType::Empty);
    CHECK(simulation.world().cell(4, 4) == nw::CellType::Soil);
    // Upper was checked after lower's move+stabilization using live occupancy.
    CHECK_EQ(gravity_body(simulation, 1).x, 5);
    CHECK_EQ(gravity_body(simulation, 1).y, 2);
    CHECK(simulation.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
    CHECK(simulation.last_gravity_diagnostics(nw::OrganismId{1, 1}).fell);
}

TEST(gravity_does_not_override_action_diagnostics) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 64, 7), simulation).ok());
    gravity_clear(simulation);
    gravity_install(simulation, 0, 4, 4);
    gravity_set_soil(simulation, 6, 4); // blocks Move North
    DecisionController north(nw::ActionCommand{nw::MoveDir::N,
                                               nw::ActionKind::Move});
    CHECK(simulation.tick(north).ok());
    const nw::ActionExecutionDiagnostics action =
        simulation.last_action_diagnostics(nw::OrganismId{0, 1});
    CHECK(action.valid);
    CHECK(action.command.action == nw::ActionKind::Move);
    CHECK(action.command.move == nw::MoveDir::N);
    CHECK(!action.moved); // Move was blocked; Gravity moved the body
    CHECK(!action.ate && !action.picked && !action.dropped && !action.rested);
    const nw::GravityExecutionDiagnostics gravity =
        simulation.last_gravity_diagnostics(nw::OrganismId{0, 1});
    CHECK(gravity.valid && gravity.fell);
    CHECK_EQ(gravity_body(simulation, 0).y, 5);
}

TEST(gravity_does_not_change_energy_or_fatigue) {
    Simulation supported;
    Simulation falling;
    CHECK(Simulation::create(make_config(32, 64, 7), supported).ok());
    CHECK(Simulation::create(make_config(32, 64, 7), falling).ok());
    gravity_clear(supported);
    gravity_clear(falling);
    gravity_support_columns(supported, 4, 31);
    gravity_install(supported, 0, 4, 28, 50000, 500);
    gravity_install(falling, 0, 4, 4, 50000, 500);
    DecisionController idle(nw::ActionCommand{});
    CHECK(supported.tick(idle).ok());
    CHECK(falling.tick(idle).ok());
    const nw::Organism* a =
        nw::SimulationTestAccess::organism_slot(supported, 0);
    const nw::Organism* b =
        nw::SimulationTestAccess::organism_slot(falling, 0);
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    if (a != nullptr && b != nullptr) {
        CHECK_EQ(a->phys.energy, b->phys.energy);
        CHECK_EQ(a->phys.fatigue, b->phys.fatigue);
        CHECK_EQ(a->phys.health, b->phys.health);
        CHECK_EQ(a->phys.age_ticks, b->phys.age_ticks);
    }
    CHECK_EQ(gravity_body(supported, 0).y, 28);
    CHECK_EQ(gravity_body(falling, 0).y, 5);
    CHECK(supported.last_gravity_diagnostics(nw::OrganismId{0, 1}).valid);
    CHECK(!supported.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
    CHECK(falling.last_gravity_diagnostics(nw::OrganismId{0, 1}).valid);
    CHECK(falling.last_gravity_diagnostics(nw::OrganismId{0, 1}).fell);
}
