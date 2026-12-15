#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "neuralworld/config.h"
#include "neuralworld/controller.h"
#include "neuralworld/organism.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::ActionCommand;
using nw::BodyId;
using nw::CellType;
using nw::Controller;
using nw::MoveDir;
using nw::Organism;
using nw::OrganismId;
using nw::Sensors;
using nw::Simulation;

nw::Config make_config(std::uint32_t width, std::uint32_t height,
                       std::uint64_t seed) {
    nw::Config c;
    c.world_width = width;
    c.world_height = height;
    c.seed = seed;
    return c;
}

nw::Physiology make_physiology() {
    nw::Physiology p;
    p.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    p.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    p.energy = nw::kDefaultPhysiologyTuning.initial_energy;
    p.health = nw::kDefaultPhysiologyTuning.initial_health;
    p.age_ticks = 0;
    p.alive = true;
    return p;
}

Simulation make_simulation(std::uint32_t width, std::uint32_t height,
                           std::uint64_t seed) {
    Simulation sim;
    (void)Simulation::create(make_config(width, height, seed), sim);
    return sim;
}

void clear_world(Simulation& sim) {
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            (void)nw::WorldTestAccess::set_cell(
                world, static_cast<int>(x), static_cast<int>(y),
                CellType::Empty);
        }
    }
}

bool install(Simulation& sim, std::uint32_t slot, int x, int y,
             MoveDir intent = MoveDir::None) {
    return nw::SimulationTestAccess::install_organism(
        sim, slot, x, y, make_physiology(), intent);
}

void set_cell(Simulation& sim, int x, int y, CellType type) {
    (void)nw::WorldTestAccess::set_cell(
        nw::SimulationTestAccess::world_mut(sim), x, y, type);
}

Organism* organism_slot(Simulation& sim, std::uint32_t slot) {
    return nw::SimulationTestAccess::organism_slot(sim, slot);
}

struct Position {
    int x = 0;
    int y = 0;
};

bool body_position(Simulation& sim, std::uint32_t slot, Position& out) {
    Organism* organism = organism_slot(sim, slot);
    if (organism == nullptr) {
        return false;
    }
    const nw::Body* body = sim.world().body(organism->body);
    if (body == nullptr) {
        return false;
    }
    out.x = body->x;
    out.y = body->y;
    return true;
}

bool sensors_equal(const Sensors& a, const Sensors& b) {
    for (std::size_t i = 0; i < 8; ++i) {
        if (a.terrain[i] != b.terrain[i]) return false;
        if (a.neighbour_body[i] != b.neighbour_body[i]) return false;
    }
    return a.body_x == b.body_x && a.body_y == b.body_y &&
           a.supported == b.supported && a.last_intent == b.last_intent &&
           a.energy == b.energy && a.max_energy == b.max_energy &&
           a.health == b.health && a.max_health == b.max_health &&
           a.age_ticks == b.age_ticks && a.alive == b.alive;
}

class FixedController final : public Controller {
public:
    explicit FixedController(MoveDir direction) : direction_(direction) {}

    ActionCommand decide(const Sensors&, const Organism&) const
        noexcept override {
        return ActionCommand{direction_};
    }

private:
    MoveDir direction_;
};

class SlotController final : public Controller {
public:
    void set(std::uint32_t slot, MoveDir direction) {
        if (slot < nw::kMaxOrganisms) {
            commands_[slot] = direction;
        }
    }

    ActionCommand decide(const Sensors&, const Organism& self) const
        noexcept override {
        if (self.id.slot < nw::kMaxOrganisms) {
            return ActionCommand{commands_[self.id.slot]};
        }
        return ActionCommand{};
    }

private:
    std::array<MoveDir, nw::kMaxOrganisms> commands_{};
};

class CountingController final : public Controller {
public:
    mutable std::size_t calls = 0;

    ActionCommand decide(const Sensors&, const Organism&) const
        noexcept override {
        ++calls;
        return ActionCommand{};
    }
};

class RecordingController final : public Controller {
public:
    const nw::World* world = nullptr;
    std::array<MoveDir, nw::kMaxOrganisms> commands{};

    mutable std::array<OrganismId, nw::kMaxOrganisms> call_ids{};
    mutable std::array<std::uint64_t, nw::kMaxOrganisms> world_hashes{};
    mutable std::array<Sensors, nw::kMaxOrganisms> seen{};
    mutable std::size_t count = 0;

    ActionCommand decide(const Sensors& sensors, const Organism& self) const
        noexcept override {
        if (count < nw::kMaxOrganisms) {
            call_ids[count] = self.id;
            world_hashes[count] = world != nullptr ? world->state_hash() : 0;
            seen[count] = sensors;
            ++count;
        }
        if (self.id.slot < nw::kMaxOrganisms) {
            return ActionCommand{commands[self.id.slot]};
        }
        return ActionCommand{};
    }
};

std::size_t dir_index(MoveDir direction) {
    for (std::size_t i = 0; i < nw::kSensorDirections.size(); ++i) {
        if (nw::kSensorDirections[i] == direction) {
            return i;
        }
    }
    return nw::kSensorDirections.size();
}

} // namespace

TEST(tick_without_organisms_succeeds_and_increments) {
    Simulation sim = make_simulation(16, 16, 1);
    FixedController controller(MoveDir::None);
    const std::uint64_t before = sim.state_hash();
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(sim.tick_count(), std::uint64_t{1});
    CHECK(sim.state_hash() != before);
}

TEST(tick_counter_increments_sequentially) {
    Simulation sim = make_simulation(16, 16, 1);
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK(sim.tick(controller).ok());
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(sim.tick_count(), std::uint64_t{3});
}

TEST(tick_counter_saturates_at_max) {
    Simulation sim = make_simulation(16, 16, 1);
    nw::SimulationTestAccess::set_tick_count(
        sim, std::numeric_limits<std::uint64_t>::max());
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(sim.tick_count(), std::numeric_limits<std::uint64_t>::max());
}

TEST(tick_uninitialized_errors_without_controller) {
    Simulation sim;
    CountingController controller;
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(tick_preflight_stale_body_errors_without_controller) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->body = BodyId{0, 999};
    CountingController controller;
    const std::uint64_t sim_hash = sim.state_hash();
    const std::uint64_t world_hash = sim.world().state_hash();
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
    CHECK_EQ(sim.state_hash(), sim_hash);
    CHECK_EQ(sim.world().state_hash(), world_hash);
}

TEST(tick_preflight_invalid_organism_id_errors_without_controller) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->id.generation += 1;
    CountingController controller;
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(tick_preflight_invalid_physiology_errors_without_controller) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->phys.health = organism->phys.max_health + 1;
    CountingController controller;
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(tick_preflight_wrong_body_size_errors_without_controller) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    BodyId one{};
    CHECK(world.add_body(nw::Body{0, 0, 1, 1}, one).ok());
    organism->body = one;
    CountingController controller;
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(tick_preflight_failure_preserves_hashes) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->phys.alive = true;
    organism->phys.health = 0; // invalid alive/health combination
    CountingController controller;
    const std::uint64_t sim_hash = sim.state_hash();
    const std::uint64_t world_hash = sim.world().state_hash();
    CHECK(!sim.tick(controller).ok());
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.state_hash(), sim_hash);
    CHECK_EQ(sim.world().state_hash(), world_hash);
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(tick_sensing_and_decisions_precede_movement) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 4, 5));
    CHECK(install(sim, 1, 8, 5));
    RecordingController controller;
    controller.world = &sim.world();
    controller.commands[0] = MoveDir::E;
    controller.commands[1] = MoveDir::None;

    std::array<Sensors, nw::kMaxOrganisms> expected{};
    for (std::uint32_t slot = 0; slot < 2; ++slot) {
        Organism* organism = organism_slot(sim, slot);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK(nw::gather_sensors(sim.world(), *organism, expected[slot]));
        }
    }
    CHECK_EQ(expected[1].neighbour_body[dir_index(MoveDir::W)],
             std::uint8_t{0});
    const std::uint64_t pre_world_hash = sim.world().state_hash();

    CHECK(sim.tick(controller).ok());
    CHECK_EQ(controller.count, std::size_t{2});
    CHECK_EQ(controller.call_ids[0].slot, 0u);
    CHECK_EQ(controller.call_ids[1].slot, 1u);
    for (std::size_t k = 0; k < controller.count; ++k) {
        CHECK_EQ(controller.world_hashes[k], pre_world_hash);
        const std::uint32_t slot = controller.call_ids[k].slot;
        CHECK(sensors_equal(controller.seen[k], expected[slot]));
    }
    // Slot 0 moved into the W probe of slot 1; sensors were pre-move.
    CHECK_EQ(controller.seen[1].neighbour_body[dir_index(MoveDir::W)],
             std::uint8_t{0});
}

TEST(tick_controller_order_and_dead_inactive_skip) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 2, 2));
    CHECK(install(sim, 2, 8, 8));
    Organism* dead = organism_slot(sim, 0);
    CHECK(dead != nullptr);
    if (dead != nullptr) {
        dead->phys.alive = false;
        dead->phys.health = 0;
    }
    RecordingController controller;
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(controller.count, std::size_t{1});
    CHECK_EQ(controller.call_ids[0].slot, 2u);
}

TEST(tick_all_eight_directions) {
    struct Case {
        MoveDir direction;
        int dx;
        int dy;
    };
    const Case cases[8] = {
        {MoveDir::N, 0, -1},  {MoveDir::NE, 1, -1}, {MoveDir::E, 1, 0},
        {MoveDir::SE, 1, 1},  {MoveDir::S, 0, 1},   {MoveDir::SW, -1, 1},
        {MoveDir::W, -1, 0},  {MoveDir::NW, -1, -1},
    };
    for (const Case& c : cases) {
        Simulation sim = make_simulation(16, 16, 1);
        clear_world(sim);
        CHECK(install(sim, 0, 5, 5));
        FixedController controller(c.direction);
        CHECK(sim.tick(controller).ok());
        Position pos;
        CHECK(body_position(sim, 0, pos));
        CHECK_EQ(pos.x, 5 + c.dx);
        CHECK_EQ(pos.y, 5 + c.dy + 1); // Gravity drops one cell after Move
        Organism* organism = organism_slot(sim, 0);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->phys.energy, 79970);
            CHECK_EQ(organism->phys.health, 100000);
            CHECK_EQ(organism->phys.age_ticks, std::uint64_t{1});
            CHECK(organism->intent == c.direction);
        }
        CHECK_EQ(sim.tick_count(), std::uint64_t{1});
    }
}

TEST(tick_blocked_move_charges_basal_only) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    set_cell(sim, 6, 4, CellType::Soil);
    FixedController controller(MoveDir::N);
    CHECK(sim.tick(controller).ok());
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 5);
    CHECK_EQ(pos.y, 6); // Move blocked; Gravity drops one cell
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->phys.energy, 79990);
        CHECK_EQ(organism->phys.health, 100000);
        CHECK_EQ(organism->phys.age_ticks, std::uint64_t{1});
        CHECK(organism->intent == MoveDir::N);
    }
}

TEST(tick_none_charges_basal_only) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->phys.energy, 79990);
        CHECK(organism->intent == MoveDir::None);
        CHECK_EQ(organism->phys.age_ticks, std::uint64_t{1});
    }
}

TEST(tick_basal_cost_for_all_living) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 2, 2));
    CHECK(install(sim, 1, 8, 8));
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    for (std::uint32_t slot = 0; slot < 2; ++slot) {
        Organism* organism = organism_slot(sim, slot);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->phys.energy, 79990);
            CHECK_EQ(organism->phys.age_ticks, std::uint64_t{1});
        }
    }
}

TEST(tick_regeneration) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->phys.health = 50000;
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(organism->phys.energy, 79990);
    CHECK_EQ(organism->phys.health, 50010);
}

TEST(tick_starvation_damage) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->phys.energy = 0;
    organism->phys.health = 50000;
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(organism->phys.energy, 0);
    CHECK_EQ(organism->phys.health, 49950);
    CHECK_EQ(organism->phys.age_ticks, std::uint64_t{1});
    CHECK(organism->phys.alive);
}

TEST(tick_health_clamp) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->phys.health = organism->phys.max_health;
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(organism->phys.health, organism->phys.max_health);
}

TEST(tick_age_increments_once_per_tick) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    CHECK_EQ(organism->phys.age_ticks, std::uint64_t{1});
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(organism->phys.age_ticks, std::uint64_t{2});
}

TEST(tick_death_and_removal) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    const BodyId body = organism->body;
    organism->phys.energy = 0;
    organism->phys.health = 50;
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    CHECK(sim.organism(OrganismId{0, 1}) == nullptr);
    CHECK(sim.world().body(body) == nullptr);
    CHECK_EQ(sim.tick_count(), std::uint64_t{1});
}

TEST(tick_dead_at_start_removed_without_controller) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    const BodyId body = organism->body;
    organism->phys.alive = false;
    organism->phys.health = 0;
    CountingController controller;
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    CHECK(sim.world().body(body) == nullptr);
    CHECK_EQ(sim.tick_count(), std::uint64_t{1});
}

TEST(tick_multiple_deaths_removed) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 2, 2));
    CHECK(install(sim, 1, 8, 8));
    for (std::uint32_t slot = 0; slot < 2; ++slot) {
        Organism* organism = organism_slot(sim, slot);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            organism->phys.energy = 0;
            organism->phys.health = 50;
        }
    }
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{1});
}

TEST(tick_survivor_physiology_completes_before_removal) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 2, 2));
    CHECK(install(sim, 1, 8, 8));
    Organism* dying = organism_slot(sim, 0);
    CHECK(dying != nullptr);
    if (dying != nullptr) {
        dying->phys.energy = 0;
        dying->phys.health = 50;
    }
    FixedController controller(MoveDir::None);
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(sim.organism_count(), std::size_t{1});
    Organism* survivor = organism_slot(sim, 1);
    CHECK(survivor != nullptr);
    if (survivor != nullptr) {
        CHECK_EQ(survivor->phys.energy, 79990);
        CHECK_EQ(survivor->phys.age_ticks, std::uint64_t{1});
    }
}

TEST(tick_removal_stabilizes_soil) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->phys.alive = false;
    organism->phys.health = 0;
    set_cell(sim, 5, 4, CellType::Soil);
    for (int y = 8; y < 16; ++y) {
        set_cell(sim, 5, y, CellType::Soil);
    }
    CountingController controller;
    CHECK(sim.tick(controller).ok());
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.organism_count(), std::size_t{0});
    CHECK_EQ(sim.world().cell(5, 4), CellType::Empty);
    CHECK_EQ(sim.world().cell(5, 7), CellType::Soil);
}

TEST(tick_invalid_move_command_causes_error_before_mutation) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    RecordingController controller;
    controller.commands[0] = static_cast<MoveDir>(200);
    const std::uint64_t sim_hash = sim.state_hash();
    const std::uint64_t world_hash = sim.world().state_hash();
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.count, std::size_t{1});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
    CHECK_EQ(sim.state_hash(), sim_hash);
    CHECK_EQ(sim.world().state_hash(), world_hash);
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 5);
    CHECK_EQ(pos.y, 5);
}

TEST(tick_invalid_later_command_no_partial_mutation) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 8, 5));
    RecordingController controller;
    controller.commands[0] = MoveDir::E;
    controller.commands[1] = static_cast<MoveDir>(201);
    const std::uint64_t sim_hash = sim.state_hash();
    const std::uint64_t world_hash = sim.world().state_hash();
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.count, std::size_t{2});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
    CHECK_EQ(sim.state_hash(), sim_hash);
    CHECK_EQ(sim.world().state_hash(), world_hash);
    Position a;
    Position b;
    CHECK(body_position(sim, 0, a));
    CHECK(body_position(sim, 1, b));
    CHECK_EQ(a.x, 5);
    CHECK_EQ(a.y, 5);
    CHECK_EQ(b.x, 8);
    CHECK_EQ(b.y, 5);
}

TEST(tick_is_deterministic_across_identical_simulations) {
    Simulation a = make_simulation(16, 16, 1);
    Simulation b = make_simulation(16, 16, 1);
    clear_world(a);
    clear_world(b);
    CHECK(install(a, 0, 5, 5));
    CHECK(install(a, 1, 5, 9));
    CHECK(install(b, 0, 5, 5));
    CHECK(install(b, 1, 5, 9));
    SlotController controller_a;
    SlotController controller_b;
    controller_a.set(0, MoveDir::S);
    controller_a.set(1, MoveDir::N);
    controller_b.set(0, MoveDir::S);
    controller_b.set(1, MoveDir::N);
    for (int i = 0; i < 5; ++i) {
        CHECK(a.tick(controller_a).ok());
        CHECK(b.tick(controller_b).ok());
        CHECK_EQ(a.state_hash(), b.state_hash());
        CHECK_EQ(a.world().state_hash(), b.world().state_hash());
        CHECK_EQ(a.tick_count(), b.tick_count());
    }
}

TEST(tick_long_deterministic_run) {
    Simulation a = make_simulation(16, 16, 1);
    Simulation b = make_simulation(16, 16, 1);
    clear_world(a);
    clear_world(b);
    CHECK(install(a, 0, 5, 5));
    CHECK(install(b, 0, 5, 5));
    FixedController controller_a(MoveDir::None);
    FixedController controller_b(MoveDir::None);
    for (int i = 0; i < 500; ++i) {
        CHECK(a.tick(controller_a).ok());
        CHECK(b.tick(controller_b).ok());
        CHECK_EQ(a.state_hash(), b.state_hash());
    }
    CHECK_EQ(a.tick_count(), std::uint64_t{500});
    Organism* organism_a = organism_slot(a, 0);
    Organism* organism_b = organism_slot(b, 0);
    CHECK(organism_a != nullptr);
    CHECK(organism_b != nullptr);
    if (organism_a != nullptr && organism_b != nullptr) {
        CHECK_EQ(organism_a->phys.energy, 75000);
        CHECK_EQ(organism_a->phys.health, 100000);
        CHECK_EQ(organism_a->phys.age_ticks, std::uint64_t{500});
        CHECK_EQ(organism_b->phys.energy, 75000);
        CHECK_EQ(organism_b->phys.age_ticks, std::uint64_t{500});
    }
}

TEST(tick_slot_order_determines_conflict_outcome) {
    Simulation a = make_simulation(16, 16, 1);
    Simulation b = make_simulation(16, 16, 1);
    clear_world(a);
    clear_world(b);
    // a: A slot0 at (5,5), B slot1 at (5,9); A South, B North.
    CHECK(install(a, 0, 5, 5));
    CHECK(install(a, 1, 5, 9));
    // b: B slot0 at (5,9), A slot1 at (5,5); slot0 North, slot1 South.
    CHECK(install(b, 0, 5, 9));
    CHECK(install(b, 1, 5, 5));
    SlotController ca;
    SlotController cb;
    ca.set(0, MoveDir::S);
    ca.set(1, MoveDir::N);
    cb.set(0, MoveDir::N);
    cb.set(1, MoveDir::S);
    CHECK(a.tick(ca).ok());
    CHECK(b.tick(cb).ok());
    Position a0;
    Position a1;
    Position b0;
    Position b1;
    CHECK(body_position(a, 0, a0));
    CHECK(body_position(a, 1, a1));
    CHECK(body_position(b, 0, b0));
    CHECK(body_position(b, 1, b1));
    CHECK_EQ(a0.x, 5);
    CHECK_EQ(a0.y, 7); // Move to 6, then Gravity to 7
    CHECK_EQ(a1.x, 5);
    CHECK_EQ(a1.y, 10); // Move blocked at 9, then Gravity to 10
    CHECK_EQ(b0.x, 5);
    CHECK_EQ(b0.y, 9); // Move to 8, then Gravity to 9
    CHECK_EQ(b1.x, 5);
    CHECK_EQ(b1.y, 6); // Move blocked at 5, then Gravity to 6
    CHECK_NE(a.state_hash(), b.state_hash());
}

TEST(tick_failure_does_not_increment_counter) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->body = BodyId{0, 999};
    CountingController controller;
    CHECK(!sim.tick(controller).ok());
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
}

TEST(tick_preflight_validates_dead_slot_before_removal) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) return;
    organism->phys.alive = false;
    organism->phys.health = 0;
    organism->body = BodyId{0, 999}; // corrupt dead-at-start body

    CountingController controller;
    const std::uint64_t sim_hash = sim.state_hash();
    const std::uint64_t world_hash = sim.world().state_hash();
    const nw::Status status = sim.tick(controller);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(controller.calls, std::size_t{0});
    CHECK_EQ(sim.state_hash(), sim_hash);
    CHECK_EQ(sim.world().state_hash(), world_hash);
    CHECK_EQ(sim.tick_count(), std::uint64_t{0});
    CHECK_EQ(sim.organism_count(), std::size_t{1});
    CHECK(sim.organism(OrganismId{0, 1}) != nullptr);
}
