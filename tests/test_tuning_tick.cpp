#include "test_framework.h"

#include <array>
#include <cstdint>
#include <limits>

#include "neuralworld/config.h"
#include "neuralworld/milli.h"
#include "neuralworld/organism.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/simulation.h"
#include "simulation_test_access.h"

namespace {

using nw::MoveDir;
using nw::PhysiologyTuning;
using nw::Simulation;

nw::Config make_config(std::uint32_t width, std::uint32_t height,
                       std::uint64_t seed) {
    nw::Config c;
    c.world_width = width;
    c.world_height = height;
    c.seed = seed;
    return c;
}

bool tuning_equal(const PhysiologyTuning& a, const PhysiologyTuning& b) {
    return a.default_max_energy == b.default_max_energy &&
           a.default_max_health == b.default_max_health &&
           a.initial_energy == b.initial_energy &&
           a.initial_health == b.initial_health &&
           a.basal_cost_per_tick == b.basal_cost_per_tick &&
           a.starvation_damage_per_tick == b.starvation_damage_per_tick &&
           a.regeneration_per_tick == b.regeneration_per_tick &&
           a.move_cost_per_tick == b.move_cost_per_tick;
}

nw::Physiology make_physiology() {
    nw::Organism organism;
    (void)nw::initialize_organism(organism, nw::OrganismId{}, nw::BodyId{},
                                  nw::kDefaultPhysiologyTuning);
    return organism.phys;
}

PhysiologyTuning tuning_with_energy(nw::Milli default_max_energy) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.default_max_energy = default_max_energy;
    return t;
}

void expect_invalid_tuning(const PhysiologyTuning& tuning) {
    Simulation sim;
    const nw::Status status =
        Simulation::create(make_config(32, 32, 1), tuning, sim);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(sim.world().width(), 0u);
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

bool hash_differs_for_tuning(const PhysiologyTuning& custom) {
    Simulation base;
    Simulation other;
    if (!Simulation::create(make_config(32, 32, 1), base).ok()) {
        return false;
    }
    if (!Simulation::create(make_config(32, 32, 1), custom, other).ok()) {
        return false;
    }
    return base.state_hash() != other.state_hash();
}

} // namespace

TEST(simulation_old_create_uses_default_tuning) {
    Simulation sim;
    CHECK(Simulation::create(make_config(64, 32, 1), sim).ok());
    CHECK(tuning_equal(sim.physiology_tuning(), nw::kDefaultPhysiologyTuning));
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
    CHECK_EQ(sim.world().width(), 64u);
}

TEST(simulation_custom_tuning_is_copied_exactly) {
    PhysiologyTuning custom = nw::kDefaultPhysiologyTuning;
    custom.default_max_energy = 110000;
    custom.default_max_health = 120000;
    custom.initial_energy = 70000;
    custom.initial_health = 90000;
    custom.basal_cost_per_tick = 11;
    custom.starvation_damage_per_tick = 51;
    custom.regeneration_per_tick = 12;
    custom.move_cost_per_tick = 21;
    CHECK(nw::physiology_tuning_is_valid(custom));

    Simulation sim;
    CHECK(Simulation::create(make_config(64, 32, 1), custom, sim).ok());
    const PhysiologyTuning& stored = sim.physiology_tuning();
    CHECK(tuning_equal(stored, custom));
    CHECK_EQ(stored.default_max_energy, 110000);
    CHECK_EQ(stored.move_cost_per_tick, 21);
}

TEST(simulation_equal_tuning_produces_equal_hash) {
    Simulation a;
    Simulation b;
    CHECK(Simulation::create(make_config(32, 32, 1), a).ok());
    CHECK(Simulation::create(make_config(32, 32, 1), b).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());
}

TEST(simulation_invalid_tuning_leaves_output_invalid) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    nw::Organism organism;
    CHECK(nw::initialize_organism(organism, nw::OrganismId{}, nw::BodyId{},
                                  nw::kDefaultPhysiologyTuning).ok());
    nw::OrganismId id{};
    CHECK(sim.spawn_in_cave(organism.phys, id).ok());
    CHECK_EQ(sim.organism_count(), std::size_t{1});

    PhysiologyTuning invalid = nw::kDefaultPhysiologyTuning;
    invalid.initial_health = 0;
    const nw::Status status =
        Simulation::create(make_config(64, 32, 1), invalid, sim);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(sim.world().width(), 0u);
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(simulation_valid_tuning_boundaries) {
    PhysiologyTuning min = nw::kDefaultPhysiologyTuning;
    min.default_max_energy = 1;
    min.default_max_health = 1;
    min.initial_energy = 0;
    min.initial_health = 1;
    min.basal_cost_per_tick = 0;
    min.starvation_damage_per_tick = 0;
    min.regeneration_per_tick = 0;
    min.move_cost_per_tick = 0;
    min.fatigue_cost_at_max = 0; // must not exceed default_max_energy == 1
    CHECK(nw::physiology_tuning_is_valid(min));
    Simulation min_sim;
    CHECK(Simulation::create(make_config(32, 32, 1), min, min_sim).ok());
    CHECK(tuning_equal(min_sim.physiology_tuning(), min));

    PhysiologyTuning max = nw::kDefaultPhysiologyTuning;
    max.default_max_energy = nw::kMaxPhysiologyMilli;
    max.default_max_health = nw::kMaxPhysiologyMilli;
    max.initial_energy = nw::kMaxPhysiologyMilli;
    max.initial_health = nw::kMaxPhysiologyMilli;
    max.basal_cost_per_tick = nw::kMaxPhysiologyMilli;
    max.starvation_damage_per_tick = nw::kMaxPhysiologyMilli;
    max.regeneration_per_tick = nw::kMaxPhysiologyMilli;
    max.move_cost_per_tick = nw::kMaxPhysiologyMilli;
    CHECK(nw::physiology_tuning_is_valid(max));
    Simulation max_sim;
    CHECK(Simulation::create(make_config(32, 32, 1), max, max_sim).ok());
    CHECK(tuning_equal(max_sim.physiology_tuning(), max));
}

TEST(simulation_invalid_tuning_boundaries_rejected) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.default_max_energy = 0;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.default_max_energy = nw::kMaxPhysiologyMilli + 1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.default_max_health = 0;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.default_max_health = nw::kMaxPhysiologyMilli + 1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.initial_energy = -1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.initial_energy = t.default_max_energy + 1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.initial_health = 0;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.initial_health = t.default_max_health + 1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.basal_cost_per_tick = -1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.basal_cost_per_tick = nw::kMaxPhysiologyMilli + 1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.starvation_damage_per_tick = -1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.starvation_damage_per_tick = nw::kMaxPhysiologyMilli + 1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.regeneration_per_tick = -1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.regeneration_per_tick = nw::kMaxPhysiologyMilli + 1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.move_cost_per_tick = -1;
    expect_invalid_tuning(t);
    t = nw::kDefaultPhysiologyTuning;
    t.move_cost_per_tick = nw::kMaxPhysiologyMilli + 1;
    expect_invalid_tuning(t);
}

TEST(simulation_tick_count_starts_at_zero) {
    Simulation sim;
    CHECK(Simulation::create(make_config(32, 32, 1), sim).ok());
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(simulation_spawn_and_remove_do_not_change_tick_count) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology physiology = make_physiology();
    nw::OrganismId id{};
    CHECK(sim.spawn_in_cave(physiology, id).ok());
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
    CHECK(sim.remove_organism(id).ok());
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(simulation_move_phase_does_not_change_tick_count) {
    Simulation sim;
    CHECK(Simulation::create(make_config(256, 128, 1), sim).ok());
    const nw::Physiology physiology = make_physiology();
    nw::OrganismId id{};
    CHECK(sim.spawn_in_cave(physiology, id).ok());
    std::array<nw::ActionCommand, nw::kMaxOrganisms> commands{};
    std::array<std::uint8_t, nw::kMaxOrganisms> present{};
    commands[id.slot].move = MoveDir::None;
    present[id.slot] = 1;
    CHECK(nw::SimulationTestAccess::run_move_phase(sim, commands, present).ok());
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(simulation_tick_count_setter_and_getter) {
    Simulation sim;
    CHECK(Simulation::create(make_config(32, 32, 1), sim).ok());
    nw::SimulationTestAccess::set_tick_count(sim, 1);
    CHECK_EQ(sim.tick_count(), std::uint64_t{1});
    nw::SimulationTestAccess::set_tick_count(
        sim, std::numeric_limits<std::uint64_t>::max());
    CHECK_EQ(sim.tick_count(), std::numeric_limits<std::uint64_t>::max());
}

TEST(simulation_tick_count_changes_hash) {
    Simulation a;
    Simulation b;
    CHECK(Simulation::create(make_config(32, 32, 1), a).ok());
    CHECK(Simulation::create(make_config(32, 32, 1), b).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());
    nw::SimulationTestAccess::set_tick_count(a, 1);
    CHECK_NE(a.state_hash(), b.state_hash());
    nw::SimulationTestAccess::set_tick_count(b, 1);
    CHECK_EQ(a.state_hash(), b.state_hash());
}

TEST(simulation_hash_default_max_energy) {
    CHECK(hash_differs_for_tuning(tuning_with_energy(110000)));
}

TEST(simulation_hash_default_max_health) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.default_max_health = 110000;
    CHECK(hash_differs_for_tuning(t));
}

TEST(simulation_hash_initial_energy) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.initial_energy = 70000;
    CHECK(hash_differs_for_tuning(t));
}

TEST(simulation_hash_initial_health) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.initial_health = 90000;
    CHECK(hash_differs_for_tuning(t));
}

TEST(simulation_hash_basal_cost) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.basal_cost_per_tick = 11;
    CHECK(hash_differs_for_tuning(t));
}

TEST(simulation_hash_starvation_damage) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.starvation_damage_per_tick = 51;
    CHECK(hash_differs_for_tuning(t));
}

TEST(simulation_hash_regeneration) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.regeneration_per_tick = 11;
    CHECK(hash_differs_for_tuning(t));
}

TEST(simulation_hash_move_cost) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.move_cost_per_tick = 21;
    CHECK(hash_differs_for_tuning(t));
}

TEST(simulation_equal_custom_tuning_and_counter_hash) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.basal_cost_per_tick = 13;
    t.move_cost_per_tick = 23;
    Simulation a;
    Simulation b;
    CHECK(Simulation::create(make_config(32, 32, 1), t, a).ok());
    CHECK(Simulation::create(make_config(32, 32, 1), t, b).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());
    nw::SimulationTestAccess::set_tick_count(a, 7);
    nw::SimulationTestAccess::set_tick_count(b, 7);
    CHECK_EQ(a.state_hash(), b.state_hash());
}
