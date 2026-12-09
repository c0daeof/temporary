#include "test_framework.h"

#include <cstdint>
#include <limits>

#include "neuralworld/milli.h"
#include "neuralworld/organism.h"
#include "neuralworld/physiology_tuning.h"

namespace {

using nw::Milli;
using nw::MoveDir;
using nw::Organism;
using nw::OrganismId;
using nw::Physiology;
using nw::PhysiologyTuning;

PhysiologyTuning make_tuning(Milli max_energy, Milli max_health,
                             Milli initial_energy, Milli initial_health,
                             Milli basal, Milli starvation, Milli regen,
                             Milli move) {
    return PhysiologyTuning{max_energy, max_health, initial_energy,
                            initial_health, basal, starvation, regen, move};
}

bool phys_equal(const Physiology& a, const Physiology& b) {
    return a.energy == b.energy && a.max_energy == b.max_energy &&
           a.health == b.health && a.max_health == b.max_health &&
           a.fatigue == b.fatigue && a.max_fatigue == b.max_fatigue &&
           a.age_ticks == b.age_ticks && a.alive == b.alive;
}

} // namespace

TEST(milli_scale_and_whole_conversion) {
    CHECK_EQ(nw::kMilliPerUnit, 1000);
    CHECK_EQ(nw::milli_from_whole(0), 0);
    CHECK_EQ(nw::milli_from_whole(1), 1000);
    CHECK_EQ(nw::milli_from_whole(-1), 0);
    CHECK_EQ(nw::milli_from_whole(1000), nw::kMaxPhysiologyMilli);
    CHECK_EQ(nw::milli_from_whole(1001), nw::kMaxPhysiologyMilli);

    CHECK_EQ(nw::milli_to_whole(0), 0);
    CHECK_EQ(nw::milli_to_whole(999), 0);
    CHECK_EQ(nw::milli_to_whole(1000), 1);
    CHECK_EQ(nw::milli_to_whole(1999), 1);
    CHECK_EQ(nw::milli_to_whole(2000), 2);
    CHECK_EQ(nw::milli_to_whole(nw::kMaxPhysiologyMilli), 1000);
}

TEST(milli_clamp_and_validity) {
    CHECK_EQ(nw::clamp_milli(-1), 0);
    CHECK_EQ(nw::clamp_milli(0), 0);
    CHECK_EQ(nw::clamp_milli(500), 500);
    CHECK_EQ(nw::clamp_milli(nw::kMaxPhysiologyMilli), nw::kMaxPhysiologyMilli);
    CHECK_EQ(nw::clamp_milli(nw::kMaxPhysiologyMilli + 1),
             nw::kMaxPhysiologyMilli);

    CHECK(nw::is_valid_milli(0));
    CHECK(nw::is_valid_milli(500));
    CHECK(nw::is_valid_milli(nw::kMaxPhysiologyMilli));
    CHECK(!nw::is_valid_milli(-1));
    CHECK(!nw::is_valid_milli(nw::kMaxPhysiologyMilli + 1));
}

TEST(milli_add_sub_saturation) {
    CHECK_EQ(nw::milli_add_sat(400, 400), 800);
    CHECK_EQ(nw::milli_add_sat(900000, 200000), nw::kMaxPhysiologyMilli);
    CHECK_EQ(nw::milli_add_sat(0, -5), 0);
    CHECK_EQ(nw::milli_sub_sat(800, 300), 500);
    CHECK_EQ(nw::milli_sub_sat(100, 200), 0);
    CHECK_EQ(nw::milli_sub_sat(nw::kMaxPhysiologyMilli, 0),
             nw::kMaxPhysiologyMilli);
}

TEST(milli_mul_div_rounding_and_overflow) {
    CHECK_EQ(nw::milli_mul_div(1500, 2, 3), 1000);
    CHECK_EQ(nw::milli_mul_div(1000, 1, 2), 500);
    CHECK_EQ(nw::milli_mul_div(1001, 1, 2), 500); // truncation toward zero
    CHECK_EQ(nw::milli_mul_div(999, 1, 2), 499);
    CHECK_EQ(nw::milli_mul_div(1, 1, 3), 0);
    CHECK_EQ(nw::milli_mul_div(1000, 0, 5), 0);
    CHECK_EQ(nw::milli_mul_div(1000, -1, 2), 0); // negative clamps to zero
    CHECK_EQ(nw::milli_mul_div(1000, 1, 0), 0);  // invalid denominator
    CHECK_EQ(nw::milli_mul_div(1000, 1, -2), 0);
    CHECK_EQ(nw::milli_mul_div(nw::kMaxPhysiologyMilli, 1000, 1000),
             nw::kMaxPhysiologyMilli);
}

TEST(physiology_tuning_default_is_valid_and_centralized) {
    const PhysiologyTuning& t = nw::kDefaultPhysiologyTuning;
    CHECK(nw::physiology_tuning_is_valid(t));
    CHECK_EQ(t.default_max_energy, 100000);
    CHECK_EQ(t.default_max_health, 100000);
    CHECK_EQ(t.initial_energy, 80000);
    CHECK_EQ(t.initial_health, 100000);
    CHECK_EQ(t.basal_cost_per_tick, 10);
    CHECK_EQ(t.starvation_damage_per_tick, 50);
    CHECK_EQ(t.regeneration_per_tick, 10);
    CHECK_EQ(t.move_cost_per_tick, 20);
    CHECK(t.initial_energy <= t.default_max_energy);
    CHECK(t.initial_health <= t.default_max_health);
}

TEST(physiology_tuning_invalid_values_rejected) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;

    t.default_max_energy = 0;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.default_max_energy = nw::kMaxPhysiologyMilli + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.default_max_health = 0;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.initial_energy = t.default_max_energy + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.initial_health = 0;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.initial_health = t.default_max_health + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.basal_cost_per_tick = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.starvation_damage_per_tick = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.regeneration_per_tick = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.move_cost_per_tick = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
}

TEST(organism_initialization) {
    const PhysiologyTuning& t = nw::kDefaultPhysiologyTuning;
    Organism o;
    const OrganismId oid{3, 7};
    const nw::BodyId bid{5, 9};
    CHECK(nw::initialize_organism(o, oid, bid, t).ok());
    CHECK_EQ(o.id.slot, 3u);
    CHECK_EQ(o.id.generation, 7u);
    CHECK_EQ(o.body.slot, 5u);
    CHECK_EQ(o.body.generation, 9u);
    CHECK_EQ(o.phys.energy, t.initial_energy);
    CHECK_EQ(o.phys.max_energy, t.default_max_energy);
    CHECK_EQ(o.phys.health, t.initial_health);
    CHECK_EQ(o.phys.max_health, t.default_max_health);
    CHECK_EQ(o.phys.age_ticks, std::uint64_t{0});
    CHECK(o.phys.alive);
    CHECK(o.intent == MoveDir::None);
    CHECK(nw::physiology_is_valid(o.phys));
    CHECK_EQ(nw::hunger_milli(o.phys), t.default_max_energy - t.initial_energy);
}

TEST(organism_initialization_invalid_tuning) {
    PhysiologyTuning bad = nw::kDefaultPhysiologyTuning;
    bad.initial_health = 0;
    Organism o;
    o.phys.alive = true;
    const nw::Status s = nw::initialize_organism(o, OrganismId{1, 2},
                                                 nw::BodyId{3, 4}, bad);
    CHECK(!s.ok());
    CHECK(s.code == nw::ErrorCode::InvalidArgument);
    CHECK(!o.phys.alive);
    CHECK_EQ(o.id.slot, 0u);
    CHECK_EQ(o.body.slot, nw::BodyId::kInvalidSlot);
}

TEST(organism_initialization_boundaries) {
    // Minimum accepted initial health and zero initial energy.
    const PhysiologyTuning t =
        make_tuning(1000, 1000, 0, 1, 0, 0, 0, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    CHECK_EQ(o.phys.energy, 0);
    CHECK_EQ(o.phys.health, 1);
    CHECK(o.phys.alive);
    CHECK(nw::physiology_is_valid(o.phys));

    // Maximum accepted initial values.
    const PhysiologyTuning maxed =
        make_tuning(nw::kMaxPhysiologyMilli, nw::kMaxPhysiologyMilli,
                    nw::kMaxPhysiologyMilli, nw::kMaxPhysiologyMilli, 0, 0, 0, 0);
    Organism o2;
    CHECK(nw::initialize_organism(o2, OrganismId{}, nw::BodyId{}, maxed).ok());
    CHECK_EQ(o2.phys.energy, nw::kMaxPhysiologyMilli);
    CHECK_EQ(o2.phys.health, nw::kMaxPhysiologyMilli);
}

TEST(physiology_advance_resting_costs_and_regenerates) {
    const PhysiologyTuning t =
        make_tuning(100000, 100000, 1000, 50000, 10, 50, 10, 20);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    const Milli hunger_before = nw::hunger_milli(o.phys);
    nw::advance_physiology(o.phys, t); // activity cost defaults to 0
    CHECK_EQ(o.phys.energy, 990);
    CHECK_EQ(o.phys.health, 50010);
    CHECK_EQ(o.phys.age_ticks, std::uint64_t{1});
    CHECK(o.phys.alive);
    CHECK_EQ(nw::hunger_milli(o.phys), hunger_before + 10);
    CHECK(nw::physiology_is_valid(o.phys));
}

TEST(physiology_activity_cost_is_explicit) {
    const PhysiologyTuning t =
        make_tuning(100000, 100000, 1000, 50000, 10, 50, 10, 20);
    Organism a, b;
    CHECK(nw::initialize_organism(a, OrganismId{}, nw::BodyId{}, t).ok());
    CHECK(nw::initialize_organism(b, OrganismId{}, nw::BodyId{}, t).ok());

    nw::advance_physiology(a.phys, t, t.move_cost_per_tick);
    nw::advance_physiology(b.phys, t, 0);
    CHECK_EQ(a.phys.energy, 970);  // 10 basal + 20 activity
    CHECK_EQ(b.phys.energy, 990);  // 10 basal
    CHECK_EQ(a.phys.age_ticks, b.phys.age_ticks);

    // Negative activity cost is treated as zero.
    Organism c, d;
    CHECK(nw::initialize_organism(c, OrganismId{}, nw::BodyId{}, t).ok());
    CHECK(nw::initialize_organism(d, OrganismId{}, nw::BodyId{}, t).ok());
    nw::advance_physiology(c.phys, t, -100);
    nw::advance_physiology(d.phys, t, 0);
    CHECK_EQ(c.phys.energy, d.phys.energy);
}

TEST(physiology_energy_and_health_clamp) {
    const PhysiologyTuning t =
        make_tuning(1000, 1000, 5, 1000, 10, 50, 10, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(o.phys.energy, 0);          // clamped at zero
    CHECK_EQ(o.phys.health, 950);        // starvation damage, no regeneration
    CHECK(o.phys.alive);

    const PhysiologyTuning regen =
        make_tuning(1000, 1000, 500, 50, 0, 0, 10, 0);
    Organism r;
    CHECK(nw::initialize_organism(r, OrganismId{}, nw::BodyId{}, regen).ok());
    nw::advance_physiology(r.phys, regen);
    CHECK_EQ(r.phys.health, 60);
    nw::advance_physiology(r.phys, regen);
    CHECK_EQ(r.phys.health, 70);

    const PhysiologyTuning full =
        make_tuning(1000, 1000, 500, 1000, 0, 0, 10, 0);
    Organism f;
    CHECK(nw::initialize_organism(f, OrganismId{}, nw::BodyId{}, full).ok());
    nw::advance_physiology(f.phys, full);
    CHECK_EQ(f.phys.health, 1000);       // clamped at max
}

TEST(physiology_starvation_death_and_dead_state) {
    const PhysiologyTuning t =
        make_tuning(1000, 1000, 5, 50, 10, 50, 10, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(o.phys.energy, 0);
    CHECK_EQ(o.phys.health, 0);
    CHECK(!o.phys.alive);
    CHECK_EQ(o.phys.age_ticks, std::uint64_t{1});

    const Physiology before = o.phys;
    nw::advance_physiology(o.phys, t);
    CHECK(phys_equal(o.phys, before));   // dead organisms do not update
    CHECK_EQ(o.phys.age_ticks, std::uint64_t{1});
}

TEST(physiology_apply_damage_and_death) {
    const PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    const std::uint64_t age = o.phys.age_ticks;
    nw::apply_damage(o.phys, 30000);
    CHECK_EQ(o.phys.health, t.initial_health - 30000);
    CHECK(o.phys.alive);
    CHECK_EQ(o.phys.age_ticks, age);

    nw::apply_damage(o.phys, nw::kMaxPhysiologyMilli);
    CHECK_EQ(o.phys.health, 0);
    CHECK(!o.phys.alive);
    CHECK_EQ(o.phys.age_ticks, age);

    const Physiology before = o.phys;
    nw::apply_damage(o.phys, 1000);      // dead: no effect
    nw::advance_physiology(o.phys, t);   // dead: no effect
    CHECK(phys_equal(o.phys, before));
}

TEST(physiology_negative_damage_ignored) {
    const PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    const Milli health = o.phys.health;
    nw::apply_damage(o.phys, -100);
    CHECK_EQ(o.phys.health, health);
    CHECK(o.phys.alive);
}

TEST(physiology_age_saturation) {
    const PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    o.phys.age_ticks = std::numeric_limits<std::uint64_t>::max();
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(o.phys.age_ticks, std::numeric_limits<std::uint64_t>::max());
    CHECK(o.phys.alive);                 // physiology still ran
    CHECK_EQ(o.phys.energy, t.initial_energy - t.basal_cost_per_tick);
}

TEST(physiology_invariants_over_many_ticks) {
    const PhysiologyTuning t =
        make_tuning(100000, 100000, 100000, 100000, 10, 50, 10, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    for (std::uint64_t i = 0; i < 1000; ++i) {
        nw::advance_physiology(o.phys, t);
        CHECK(o.phys.energy >= 0);
        CHECK(o.phys.energy <= o.phys.max_energy);
        CHECK(o.phys.health >= 0);
        CHECK(o.phys.health <= o.phys.max_health);
        CHECK(nw::physiology_is_valid(o.phys));
        CHECK_EQ(o.phys.age_ticks, i + 1);
    }
    CHECK_EQ(o.phys.energy, 100000 - 10000);
    CHECK_EQ(o.phys.health, 100000);
}

TEST(physiology_is_valid_invariants) {
    Physiology p;
    p.max_energy = 1000;
    p.max_health = 1000;
    p.energy = 500;
    p.health = 500;
    p.alive = true;
    CHECK(nw::physiology_is_valid(p));

    p.energy = -1;
    CHECK(!nw::physiology_is_valid(p));
    p.energy = 1001;
    CHECK(!nw::physiology_is_valid(p));
    p.energy = 500;
    p.health = 1001;
    CHECK(!nw::physiology_is_valid(p));
    p.health = 500;
    p.max_energy = 0;
    CHECK(!nw::physiology_is_valid(p));
    p.max_energy = 1000;
    p.max_health = 0;
    CHECK(!nw::physiology_is_valid(p));
    p.max_health = 1000;
    p.alive = true;
    p.health = 0;
    CHECK(!nw::physiology_is_valid(p));
    p.alive = false;
    p.health = 0;
    CHECK(nw::physiology_is_valid(p));
    p.alive = false;
    p.health = 10;
    CHECK(!nw::physiology_is_valid(p));
}

TEST(physiology_does_not_modify_identity) {
    const PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{4, 11}, nw::BodyId{8, 3}, t).ok());
    o.intent = MoveDir::SE;
    const OrganismId id = o.id;
    const nw::BodyId body = o.body;
    const MoveDir intent = o.intent;

    nw::advance_physiology(o.phys, t, t.move_cost_per_tick);
    nw::apply_damage(o.phys, 1000);

    CHECK_EQ(o.id.slot, id.slot);
    CHECK_EQ(o.id.generation, id.generation);
    CHECK_EQ(o.body.slot, body.slot);
    CHECK_EQ(o.body.generation, body.generation);
    CHECK(o.intent == intent);
}

TEST(physiology_is_deterministic) {
    const PhysiologyTuning t =
        make_tuning(100000, 100000, 5000, 100000, 10, 50, 10, 20);
    Organism a, b;
    CHECK(nw::initialize_organism(a, OrganismId{}, nw::BodyId{}, t).ok());
    CHECK(nw::initialize_organism(b, OrganismId{}, nw::BodyId{}, t).ok());
    for (int i = 0; i < 200; ++i) {
        const Milli cost = (i % 3 == 0) ? t.move_cost_per_tick : 0;
        nw::advance_physiology(a.phys, t, cost);
        nw::advance_physiology(b.phys, t, cost);
    }
    CHECK(phys_equal(a.phys, b.phys));
}

TEST(physiology_hunger_is_derived) {
    const PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    CHECK_EQ(nw::hunger_milli(o.phys), t.default_max_energy - t.initial_energy);
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(nw::hunger_milli(o.phys),
             t.default_max_energy - (t.initial_energy - t.basal_cost_per_tick));

    Physiology full;
    full.max_energy = 1000;
    full.energy = 1000;
    CHECK_EQ(nw::hunger_milli(full), 0);
}

TEST(physiology_regeneration_does_not_increase_energy) {
    const PhysiologyTuning t =
        make_tuning(100000, 100000, 50000, 1000, 10, 50, 10, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    const Milli initial_energy = o.phys.energy;
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(o.phys.energy, 49990);      // exactly basal loss, no energy gain
    CHECK(o.phys.energy < initial_energy);
    CHECK_EQ(o.phys.health, 1010);       // regen applies to health only
    CHECK_EQ(o.phys.age_ticks, std::uint64_t{1});
}

TEST(physiology_positive_energy_prevents_health_loss) {
    // Starvation damage is nonzero, but energy stays positive this tick.
    const PhysiologyTuning t =
        make_tuning(100000, 100000, 1000, 1000, 10, 50, 0, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(o.phys.energy, 990);
    CHECK_EQ(o.phys.health, 1000);       // no starvation, no regen
    CHECK(o.phys.alive);
}

TEST(physiology_activity_over_energy_causes_same_tick_starvation) {
    const PhysiologyTuning t =
        make_tuning(1000, 1000, 5, 1000, 10, 50, 10, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    // basal 10 + activity 100 > remaining energy 5
    nw::advance_physiology(o.phys, t, 100);
    CHECK_EQ(o.phys.energy, 0);
    CHECK_EQ(o.phys.health, 950);        // starvation applied in the same tick
    CHECK_EQ(o.phys.age_ticks, std::uint64_t{1});
    CHECK(o.phys.alive);
}

TEST(physiology_zero_starvation_damage_does_not_reduce_health) {
    const PhysiologyTuning t =
        make_tuning(1000, 1000, 0, 500, 0, 0, 10, 0);
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(o.phys.energy, 0);
    CHECK_EQ(o.phys.health, 500);        // damage is zero; regen is disabled at 0 energy
    CHECK(o.phys.alive);
    nw::advance_physiology(o.phys, t);
    CHECK_EQ(o.phys.health, 500);
}


TEST(physiology_fatigue_initialization_and_validation) {
    PhysiologyTuning t =
        make_tuning(100000, 100000, 50000, 100000, 10, 50, 10, 20);
    t.max_fatigue = 1000;
    t.initial_fatigue = 123;
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    CHECK_EQ(o.phys.max_fatigue, 1000);
    CHECK_EQ(o.phys.fatigue, 123);
    CHECK(nw::physiology_is_valid(o.phys));

    Physiology invalid = o.phys;
    invalid.fatigue = invalid.max_fatigue + 1;
    CHECK(!nw::physiology_is_valid(invalid));
    invalid = o.phys;
    invalid.max_fatigue = 0;
    CHECK(!nw::physiology_is_valid(invalid));
}

TEST(physiology_fatigue_accumulates_and_recovers) {
    PhysiologyTuning t =
        make_tuning(100000, 100000, 50000, 100000, 10, 50, 10, 20);
    t.max_fatigue = 1000;
    t.initial_fatigue = 0;
    t.fatigue_per_move = 10;
    t.fatigue_per_carried_mass = 100;
    t.fatigue_recovery_per_tick = 7;
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());

    nw::advance_physiology(o.phys, t, 0, 1000, true);
    CHECK_EQ(o.phys.fatigue, 110);
    nw::advance_physiology(o.phys, t, 0, 0, false);
    CHECK_EQ(o.phys.fatigue, 103);

    o.phys.fatigue = t.max_fatigue - 1;
    nw::advance_physiology(o.phys, t, 0, 0, true);
    CHECK_EQ(o.phys.fatigue, t.max_fatigue);

    o.phys.fatigue = 3;
    nw::advance_physiology(o.phys, t, 0, 0, false);
    CHECK_EQ(o.phys.fatigue, 0);
    CHECK_EQ(o.phys.age_ticks, std::uint64_t{4});
}

TEST(physiology_fatigue_carry_cost) {
    PhysiologyTuning t =
        make_tuning(100000, 100000, 50000, 100000, 10, 50, 10, 20);
    t.max_fatigue = 1000;
    t.carry_cost_per_mass = 100; // extra 100 energy per 1000 mass
    Organism o;
    CHECK(nw::initialize_organism(o, OrganismId{}, nw::BodyId{}, t).ok());
    nw::advance_physiology(o.phys, t, 0, 1000, true);
    // basal 10 + movement 20 + carry 100 = 130
    CHECK_EQ(o.phys.energy, 49870);
    CHECK_EQ(o.phys.fatigue, 110); // 100 movement + 1000 mass * 10 / 1000
}

TEST(physiology_tuning_rejects_invalid_fatigue_fields) {
    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.max_fatigue = 0;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.max_fatigue = nw::kMaxPhysiologyMilli + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.initial_fatigue = t.max_fatigue + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.fatigue_per_move = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.fatigue_recovery_per_tick = nw::kMaxPhysiologyMilli + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
}
