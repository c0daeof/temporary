#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neuralworld/config.h"
#include "neuralworld/controller.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::ActionCommand;
using nw::BodyId;
using nw::CellType;
using nw::MoveDir;
using nw::Organism;
using nw::OrganismId;
using nw::Simulation;

using Commands = std::array<ActionCommand, nw::kMaxOrganisms>;
using Present = std::array<std::uint8_t, nw::kMaxOrganisms>;
using Moved = std::array<std::uint8_t, nw::kMaxOrganisms>;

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

nw::Status run_move_phase(Simulation& sim, const Commands& commands,
                          const Present& present) {
    return nw::SimulationTestAccess::run_move_phase(sim, commands, present);
}

nw::Status run_move_phase(Simulation& sim, const Commands& commands,
                          const Present& present, Moved& moved) {
    return nw::SimulationTestAccess::run_move_phase(sim, commands, present,
                                                    moved);
}

bool all_zero(const Moved& moved) {
    for (std::uint8_t value : moved) {
        if (value != 0) {
            return false;
        }
    }
    return true;
}

Commands default_commands() {
    return Commands{};
}

Present default_present() {
    return Present{};
}

} // namespace

TEST(movement_all_eight_directions) {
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
        Commands commands = default_commands();
        Present present = default_present();
        commands[0].move = c.direction;
        present[0] = 1;
        const std::uint64_t sim_before = sim.state_hash();
        const std::uint64_t world_before = sim.world().state_hash();
        CHECK(run_move_phase(sim, commands, present).ok());
        Position pos;
        CHECK(body_position(sim, 0, pos));
        CHECK_EQ(pos.x, 5 + c.dx);
        CHECK_EQ(pos.y, 5 + c.dy);
        Organism* organism = organism_slot(sim, 0);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK(organism->intent == c.direction);
            const nw::Body* body = sim.world().body(organism->body);
            CHECK(body != nullptr);
            if (body != nullptr) {
                CHECK_EQ(body->width, 3);
                CHECK_EQ(body->height, 3);
            }
        }
        CHECK(sim.state_hash() != sim_before);
        CHECK(sim.world().state_hash() != world_before);
    }
}

TEST(movement_none_resets_intent_without_moving) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::None;
    present[0] = 1;
    const std::uint64_t sim_before = sim.state_hash();
    const std::uint64_t world_before = sim.world().state_hash();
    CHECK(run_move_phase(sim, commands, present).ok());
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 5);
    CHECK_EQ(pos.y, 5);
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::None);
    }
    CHECK(sim.state_hash() != sim_before);
    CHECK_EQ(sim.world().state_hash(), world_before);
}

TEST(movement_blocked_by_soil_updates_intent) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    set_cell(sim, 6, 4, CellType::Soil);
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::N;
    present[0] = 1;
    const std::uint64_t sim_before = sim.state_hash();
    const std::uint64_t world_before = sim.world().state_hash();
    CHECK(run_move_phase(sim, commands, present).ok());
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 5);
    CHECK_EQ(pos.y, 5);
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::N);
    }
    CHECK(sim.state_hash() != sim_before);
    CHECK_EQ(sim.world().state_hash(), world_before);
}

TEST(movement_blocked_by_world_bounds) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 0, 0));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::N;
    present[0] = 1;
    const std::uint64_t world_before = sim.world().state_hash();
    CHECK(run_move_phase(sim, commands, present).ok());
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 0);
    CHECK_EQ(pos.y, 0);
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::N);
    }
    CHECK_EQ(sim.world().state_hash(), world_before);
}

TEST(movement_blocked_by_another_organism) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 8, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    present[0] = 1;
    present[1] = 1;
    const std::uint64_t world_before = sim.world().state_hash();
    CHECK(run_move_phase(sim, commands, present).ok());
    Position a;
    Position b;
    CHECK(body_position(sim, 0, a));
    CHECK(body_position(sim, 1, b));
    CHECK_EQ(a.x, 5);
    CHECK_EQ(a.y, 5);
    CHECK_EQ(b.x, 8);
    CHECK_EQ(b.y, 5);
    Organism* oa = organism_slot(sim, 0);
    CHECK(oa != nullptr);
    if (oa != nullptr) {
        CHECK(oa->intent == MoveDir::E);
    }
    CHECK_EQ(sim.world().state_hash(), world_before);
}

TEST(movement_diagonal_corner_cut_allowed) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    // This cell would block an E move, but not the final SE footprint.
    set_cell(sim, 8, 5, CellType::Soil);
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::SE;
    present[0] = 1;
    CHECK(run_move_phase(sim, commands, present).ok());
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 6);
    CHECK_EQ(pos.y, 6);
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::SE);
    }
}

TEST(movement_diagonal_final_invalid_blocked) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    set_cell(sim, 8, 8, CellType::Soil); // inside final SE footprint
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::SE;
    present[0] = 1;
    CHECK(run_move_phase(sim, commands, present).ok());
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 5);
    CHECK_EQ(pos.y, 5);
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::SE);
    }
}

TEST(movement_earlier_success_blocks_later_overlapping_destination) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 5, 9));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::S;
    commands[1].move = MoveDir::N;
    present[0] = 1;
    present[1] = 1;
    CHECK(run_move_phase(sim, commands, present).ok());
    Position a;
    Position b;
    CHECK(body_position(sim, 0, a));
    CHECK(body_position(sim, 1, b));
    CHECK_EQ(a.x, 5);
    CHECK_EQ(a.y, 6);
    CHECK_EQ(b.x, 5);
    CHECK_EQ(b.y, 9);
    Organism* oa = organism_slot(sim, 0);
    Organism* ob = organism_slot(sim, 1);
    CHECK(oa != nullptr);
    CHECK(ob != nullptr);
    if (oa != nullptr) {
        CHECK(oa->intent == MoveDir::S);
    }
    if (ob != nullptr) {
        CHECK(ob->intent == MoveDir::N);
    }
}

TEST(movement_blocked_command_does_not_reserve_destination) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 6, 1));
    set_cell(sim, 5, 4, CellType::Soil); // blocks A's North move
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::N;
    commands[1].move = MoveDir::S;
    present[0] = 1;
    present[1] = 1;
    CHECK(run_move_phase(sim, commands, present).ok());
    Position a;
    Position b;
    CHECK(body_position(sim, 0, a));
    CHECK(body_position(sim, 1, b));
    CHECK_EQ(a.x, 5);
    CHECK_EQ(a.y, 5);
    CHECK_EQ(b.x, 6);
    CHECK_EQ(b.y, 2);
    Organism* oa = organism_slot(sim, 0);
    Organism* ob = organism_slot(sim, 1);
    CHECK(oa != nullptr);
    CHECK(ob != nullptr);
    if (oa != nullptr) {
        CHECK(oa->intent == MoveDir::N);
    }
    if (ob != nullptr) {
        CHECK(ob->intent == MoveDir::S);
    }
}

TEST(movement_swap_is_blocked) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 8, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    commands[1].move = MoveDir::W;
    present[0] = 1;
    present[1] = 1;
    CHECK(run_move_phase(sim, commands, present).ok());
    Position a;
    Position b;
    CHECK(body_position(sim, 0, a));
    CHECK(body_position(sim, 1, b));
    CHECK_EQ(a.x, 5);
    CHECK_EQ(a.y, 5);
    CHECK_EQ(b.x, 8);
    CHECK_EQ(b.y, 5);
    Organism* oa = organism_slot(sim, 0);
    Organism* ob = organism_slot(sim, 1);
    CHECK(oa != nullptr);
    CHECK(ob != nullptr);
    if (oa != nullptr) {
        CHECK(oa->intent == MoveDir::E);
    }
    if (ob != nullptr) {
        CHECK(ob->intent == MoveDir::W);
    }
}

TEST(movement_follow_into_vacated_edge) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 8, 5));
    CHECK(install(sim, 1, 5, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    commands[1].move = MoveDir::E;
    present[0] = 1;
    present[1] = 1;
    CHECK(run_move_phase(sim, commands, present).ok());
    Position a;
    Position b;
    CHECK(body_position(sim, 0, a));
    CHECK(body_position(sim, 1, b));
    CHECK_EQ(a.x, 9);
    CHECK_EQ(a.y, 5);
    CHECK_EQ(b.x, 6);
    CHECK_EQ(b.y, 5);
}

TEST(movement_into_moved_body_footprint_is_blocked) {
    // With 3x3 bodies and one-cell moves, a second organism cannot attempt the
    // exact old footprint of the first (its own body would overlap the first).
    // This covers the closest valid case: a target overlapping the moved body.
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 5, 9));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::S;
    commands[1].move = MoveDir::N;
    present[0] = 1;
    present[1] = 1;
    CHECK(run_move_phase(sim, commands, present).ok());
    Position b;
    CHECK(body_position(sim, 1, b));
    CHECK_EQ(b.x, 5);
    CHECK_EQ(b.y, 9);
    Organism* ob = organism_slot(sim, 1);
    CHECK(ob != nullptr);
    if (ob != nullptr) {
        CHECK(ob->intent == MoveDir::N);
    }
}

TEST(movement_invalid_direction_leaves_state_unchanged) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = static_cast<MoveDir>(200);
    present[0] = 1;
    const std::uint64_t sim_before = sim.state_hash();
    const std::uint64_t world_before = sim.world().state_hash();
    const nw::Status status = run_move_phase(sim, commands, present);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 5);
    CHECK_EQ(pos.y, 5);
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::E);
    }
    CHECK_EQ(sim.state_hash(), sim_before);
    CHECK_EQ(sim.world().state_hash(), world_before);
}

TEST(movement_missing_decision_leaves_state_unchanged) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Commands commands = default_commands();
    Present present = default_present();
    const std::uint64_t sim_before = sim.state_hash();
    const nw::Status status = run_move_phase(sim, commands, present);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(sim.state_hash(), sim_before);
}

TEST(movement_stale_body_id_leaves_state_unchanged) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    organism->body = BodyId{0, 999};
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    present[0] = 1;
    const std::uint64_t sim_before = sim.state_hash();
    const std::uint64_t world_before = sim.world().state_hash();
    const nw::Status status = run_move_phase(sim, commands, present);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK(organism->intent == MoveDir::E);
    CHECK_EQ(organism->body.slot, 0u);
    CHECK_EQ(organism->body.generation, 999u);
    CHECK_EQ(sim.state_hash(), sim_before);
    CHECK_EQ(sim.world().state_hash(), world_before);
}

TEST(movement_invalid_later_slot_prevents_earlier_mutation) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 8, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    commands[1].move = static_cast<MoveDir>(201);
    present[0] = 1;
    present[1] = 1;
    const std::uint64_t sim_before = sim.state_hash();
    const std::uint64_t world_before = sim.world().state_hash();
    const nw::Status status = run_move_phase(sim, commands, present);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    Position a;
    CHECK(body_position(sim, 0, a));
    CHECK_EQ(a.x, 5);
    CHECK_EQ(a.y, 5);
    Organism* oa = organism_slot(sim, 0);
    CHECK(oa != nullptr);
    if (oa != nullptr) {
        CHECK(oa->intent == MoveDir::None);
    }
    CHECK_EQ(sim.state_hash(), sim_before);
    CHECK_EQ(sim.world().state_hash(), world_before);
}

TEST(movement_dead_organism_is_skipped) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    organism->phys.alive = false;
    organism->phys.health = 0;
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = static_cast<MoveDir>(202);
    present[0] = 1;
    const std::uint64_t sim_before = sim.state_hash();
    const std::uint64_t world_before = sim.world().state_hash();
    CHECK(run_move_phase(sim, commands, present).ok());
    CHECK(organism->intent == MoveDir::E);
    CHECK_EQ(organism->phys.alive, false);
    CHECK_EQ(sim.state_hash(), sim_before);
    CHECK_EQ(sim.world().state_hash(), world_before);

    // Dead organism with a stale BodyId is also ignored.
    organism->body = BodyId{0, 1234};
    CHECK(run_move_phase(sim, commands, present).ok());
    CHECK_EQ(organism->body.slot, 0u);
    CHECK_EQ(organism->body.generation, 1234u);
}

TEST(movement_invalid_presence_mask_rejected) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::None;
    present[0] = 1;
    present[5] = 2;
    const std::uint64_t sim_before = sim.state_hash();
    const nw::Status status = run_move_phase(sim, commands, present);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK_EQ(sim.state_hash(), sim_before);
}

TEST(movement_hash_and_determinism) {
    Simulation a = make_simulation(16, 16, 1);
    Simulation b = make_simulation(16, 16, 1);
    clear_world(a);
    clear_world(b);
    CHECK(install(a, 0, 5, 5));
    CHECK(install(a, 1, 5, 9));
    CHECK(install(b, 0, 5, 5));
    CHECK(install(b, 1, 5, 9));
    CHECK_EQ(a.state_hash(), b.state_hash());

    Commands commands_a = default_commands();
    Commands commands_b = default_commands();
    Present present = default_present();
    // Construct the arrays in different assignment orders.
    commands_a[0].move = MoveDir::S;
    commands_a[1].move = MoveDir::N;
    commands_b[1].move = MoveDir::N;
    commands_b[0].move = MoveDir::S;
    present[0] = 1;
    present[1] = 1;

    CHECK(run_move_phase(a, commands_a, present).ok());
    CHECK(run_move_phase(b, commands_b, present).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());
    CHECK_EQ(a.world().state_hash(), b.world().state_hash());
    Position a0;
    Position a1;
    Position b0;
    Position b1;
    CHECK(body_position(a, 0, a0));
    CHECK(body_position(a, 1, a1));
    CHECK(body_position(b, 0, b0));
    CHECK(body_position(b, 1, b1));
    CHECK_EQ(a0.x, b0.x);
    CHECK_EQ(a0.y, b0.y);
    CHECK_EQ(a1.x, b1.x);
    CHECK_EQ(a1.y, b1.y);
}

TEST(movement_soil_stabilization_affects_later_organism) {
    Simulation a = make_simulation(16, 16, 1);
    Simulation b = make_simulation(16, 16, 1);
    for (Simulation* sim : {&a, &b}) {
        clear_world(*sim);
        CHECK(install(*sim, 0, 5, 5));
        CHECK(install(*sim, 1, 2, 5));
        set_cell(*sim, 5, 4, CellType::Soil);
        for (int y = 8; y < 16; ++y) {
            set_cell(*sim, 5, y, CellType::Soil);
        }
    }
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    commands[1].move = MoveDir::E;
    present[0] = 1;
    present[1] = 1;

    CHECK(run_move_phase(a, commands, present).ok());
    CHECK(run_move_phase(b, commands, present).ok());

    Position a0;
    Position a1;
    Position b0;
    Position b1;
    CHECK(body_position(a, 0, a0));
    CHECK(body_position(a, 1, a1));
    CHECK(body_position(b, 0, b0));
    CHECK(body_position(b, 1, b1));
    CHECK_EQ(a0.x, 6);
    CHECK_EQ(a0.y, 5);
    CHECK_EQ(a1.x, 2);
    CHECK_EQ(a1.y, 5);
    CHECK_EQ(a0.x, b0.x);
    CHECK_EQ(a0.y, b0.y);
    CHECK_EQ(a1.x, b1.x);
    CHECK_EQ(a1.y, b1.y);
    CHECK_EQ(a.world().cell(5, 4), CellType::Empty);
    CHECK_EQ(a.world().cell(5, 7), CellType::Soil);
    CHECK_EQ(a.world().state_hash(), b.world().state_hash());
    CHECK_EQ(a.state_hash(), b.state_hash());

    Organism* oa = organism_slot(a, 0);
    Organism* ob = organism_slot(a, 1);
    CHECK(oa != nullptr);
    CHECK(ob != nullptr);
    if (oa != nullptr) {
        CHECK(oa->intent == MoveDir::E);
    }
    if (ob != nullptr) {
        CHECK(ob->intent == MoveDir::E);
    }
}

TEST(movement_outcome_success_all_eight_directions) {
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
        Commands commands = default_commands();
        Present present = default_present();
        commands[0].move = c.direction;
        present[0] = 1;
        Moved moved;
        moved.fill(0xAA);
        CHECK(run_move_phase(sim, commands, present, moved).ok());
        CHECK_EQ(moved[0], std::uint8_t{1});
        for (std::size_t i = 1; i < moved.size(); ++i) {
            CHECK_EQ(moved[i], std::uint8_t{0});
        }
        Position pos;
        CHECK(body_position(sim, 0, pos));
        CHECK_EQ(pos.x, 5 + c.dx);
        CHECK_EQ(pos.y, 5 + c.dy);
    }
}

TEST(movement_outcome_none_is_zero) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::None;
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK(all_zero(moved));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::None);
    }
}

TEST(movement_outcome_blocked_by_soil_is_zero_and_intent_updates) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    set_cell(sim, 6, 4, CellType::Soil);
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::N;
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK(all_zero(moved));
    Position pos;
    CHECK(body_position(sim, 0, pos));
    CHECK_EQ(pos.x, 5);
    CHECK_EQ(pos.y, 5);
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::N);
    }
}

TEST(movement_outcome_blocked_by_world_bounds_is_zero) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 0, 0));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::N;
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK(all_zero(moved));
}

TEST(movement_outcome_blocked_by_other_body_is_zero) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    CHECK(install(sim, 1, 8, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    present[0] = 1;
    present[1] = 1;
    Moved moved;
    moved.fill(0xAA);
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK(all_zero(moved));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == MoveDir::E);
    }
}

TEST(movement_outcome_dead_organism_is_zero) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    organism->phys.alive = false;
    organism->phys.health = 0;
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    const std::uint64_t before = sim.state_hash();
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK(all_zero(moved));
    CHECK_EQ(sim.state_hash(), before);
}

TEST(movement_outcome_inactive_slots_are_zero) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::None;
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK(all_zero(moved));
}

TEST(movement_outcome_inactive_elements_remain_zero_after_success) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK_EQ(moved[0], std::uint8_t{1});
    for (std::size_t i = 1; i < moved.size(); ++i) {
        CHECK_EQ(moved[i], std::uint8_t{0});
    }
}

TEST(movement_outcome_invalid_direction_zeros_moved_and_preserves_state) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = static_cast<MoveDir>(200);
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    const std::uint64_t before = sim.state_hash();
    const nw::Status status = run_move_phase(sim, commands, present, moved);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK(all_zero(moved));
    CHECK_EQ(sim.state_hash(), before);
}

TEST(movement_outcome_missing_decision_zeros_moved_and_preserves_state) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Commands commands = default_commands();
    Present present = default_present();
    Moved moved;
    moved.fill(0xAA);
    const std::uint64_t before = sim.state_hash();
    const nw::Status status = run_move_phase(sim, commands, present, moved);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK(all_zero(moved));
    CHECK_EQ(sim.state_hash(), before);
}

TEST(movement_outcome_stale_body_zeros_moved_and_preserves_state) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 5, 5, MoveDir::E));
    Organism* organism = organism_slot(sim, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    organism->body = BodyId{0, 999};
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    present[0] = 1;
    Moved moved;
    moved.fill(0xAA);
    const std::uint64_t before = sim.state_hash();
    const nw::Status status = run_move_phase(sim, commands, present, moved);
    CHECK(!status.ok());
    CHECK(status.code == nw::ErrorCode::InvalidArgument);
    CHECK(all_zero(moved));
    CHECK_EQ(sim.state_hash(), before);
}

TEST(movement_outcome_mixed_success_and_blocked_per_slot) {
    Simulation sim = make_simulation(16, 16, 1);
    clear_world(sim);
    CHECK(install(sim, 0, 2, 2));
    CHECK(install(sim, 1, 8, 8));
    CHECK(install(sim, 2, 12, 2));
    set_cell(sim, 9, 7, CellType::Soil); // blocks slot 1 north
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    commands[1].move = MoveDir::N;
    commands[2].move = MoveDir::S;
    present[0] = 1;
    present[1] = 1;
    present[2] = 1;
    Moved moved;
    moved.fill(0xAA);
    CHECK(run_move_phase(sim, commands, present, moved).ok());
    CHECK_EQ(moved[0], std::uint8_t{1});
    CHECK_EQ(moved[1], std::uint8_t{0});
    CHECK_EQ(moved[2], std::uint8_t{1});
    for (std::size_t i = 3; i < moved.size(); ++i) {
        CHECK_EQ(moved[i], std::uint8_t{0});
    }
    Position p0;
    Position p1;
    Position p2;
    CHECK(body_position(sim, 0, p0));
    CHECK(body_position(sim, 1, p1));
    CHECK(body_position(sim, 2, p2));
    CHECK_EQ(p0.x, 3);
    CHECK_EQ(p0.y, 2);
    CHECK_EQ(p1.x, 8);
    CHECK_EQ(p1.y, 8);
    CHECK_EQ(p2.x, 12);
    CHECK_EQ(p2.y, 3);
    Organism* o1 = organism_slot(sim, 1);
    CHECK(o1 != nullptr);
    if (o1 != nullptr) {
        CHECK(o1->intent == MoveDir::N);
    }
}

TEST(movement_outcome_repeatable) {
    Simulation a = make_simulation(16, 16, 1);
    Simulation b = make_simulation(16, 16, 1);
    clear_world(a);
    clear_world(b);
    CHECK(install(a, 0, 2, 2));
    CHECK(install(a, 1, 8, 8));
    CHECK(install(b, 0, 2, 2));
    CHECK(install(b, 1, 8, 8));
    set_cell(a, 9, 7, CellType::Soil);
    set_cell(b, 9, 7, CellType::Soil);
    Commands commands = default_commands();
    Present present = default_present();
    commands[0].move = MoveDir::E;
    commands[1].move = MoveDir::N;
    present[0] = 1;
    present[1] = 1;
    Moved ma;
    Moved mb;
    ma.fill(0xAA);
    mb.fill(0xAA);
    CHECK(run_move_phase(a, commands, present, ma).ok());
    CHECK(run_move_phase(b, commands, present, mb).ok());
    for (std::size_t i = 0; i < ma.size(); ++i) {
        CHECK_EQ(ma[i], mb[i]);
    }
    CHECK_EQ(a.state_hash(), b.state_hash());
    CHECK_EQ(a.world().state_hash(), b.world().state_hash());
}
