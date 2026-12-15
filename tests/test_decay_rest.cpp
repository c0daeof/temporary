#include "test_framework.h"

#include <array>
#include <cstdint>
#include <utility>

#include "neuralworld/config.h"
#include "neuralworld/controller.h"
#include "neuralworld/item.h"
#include "neuralworld/neural_io.h"
#include "neuralworld/organism.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::ActionCommand;
using nw::ActionKind;
using nw::Body;
using nw::BodyId;
using nw::CellType;
using nw::Config;
using nw::ItemId;
using nw::ItemValue;
using nw::Milli;
using nw::MoveDir;
using nw::Organism;
using nw::OrganismId;
using nw::Physiology;
using nw::PhysiologyTuning;
using nw::Simulation;
using nw::Status;
using nw::World;

constexpr std::uint32_t kWidth = 32;
constexpr std::uint32_t kHeight = 32;
constexpr std::uint64_t kSeed = 7;

Config make_config() {
    Config config{};
    config.seed = kSeed;
    config.world_width = kWidth;
    config.world_height = kHeight;
    return config;
}

Physiology make_physiology(Milli energy = 50000, Milli fatigue = 0,
                           Milli health = 100000) {
    Physiology physiology{};
    physiology.energy = energy;
    physiology.max_energy = 100000;
    physiology.health = health;
    physiology.max_health = 100000;
    physiology.fatigue = fatigue;
    physiology.max_fatigue = 100000;
    physiology.alive = true;
    return physiology;
}

ItemValue make_food(std::uint16_t quantity = 1, Milli unit_mass = 100,
                    Milli unit_nutrition = 50, std::uint16_t freshness = 1000,
                    std::uint16_t decay = 0) {
    ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = quantity;
    value.unit_mass = unit_mass;
    value.unit_nutrition = unit_nutrition;
    value.freshness = freshness;
    value.decay_per_tick = decay;
    return value;
}

ItemValue make_material(std::uint16_t quantity = 1, Milli unit_mass = 300) {
    ItemValue value{};
    value.category = nw::ItemCategory::Material;
    value.kind = nw::ItemKind::TestMaterial;
    value.quantity = quantity;
    value.unit_mass = unit_mass;
    value.unit_nutrition = 0;
    value.freshness = nw::kMilliPerUnit;
    value.decay_per_tick = 0;
    return value;
}

void clear_world(Simulation& simulation) {
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            CHECK(nw::WorldTestAccess::set_cell(world, static_cast<int>(x),
                                                static_cast<int>(y),
                                                CellType::Empty));
        }
    }
}

OrganismId install(Simulation& simulation, std::uint32_t slot, int x, int y,
                   Milli energy = 50000, Milli fatigue = 0) {
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, slot, x, y, make_physiology(energy, fatigue), MoveDir::None,
        1));
    return OrganismId{slot, 1};
}

ActionCommand make_command(MoveDir move, ActionKind action) {
    ActionCommand command{};
    command.move = move;
    command.action = action;
    return command;
}

class FixedController final : public nw::Controller {
public:
    explicit FixedController(ActionCommand command) : command_(command) {}
    ActionCommand decide(const nw::Sensors&,
                         const Organism&) const noexcept override {
        return command_;
    }

private:
    ActionCommand command_;
};

class PerSlotController final : public nw::Controller {
public:
    std::array<ActionCommand, nw::kMaxOrganisms> commands{};

    ActionCommand decide(const nw::Sensors&,
                         const Organism& self) const noexcept override {
        if (self.id.slot < nw::kMaxOrganisms) {
            return commands[self.id.slot];
        }
        return ActionCommand{};
    }
};

Status run_tick(Simulation& simulation, ActionCommand command) {
    FixedController controller(command);
    return simulation.tick(controller);
}

ItemId give_carried_item(Simulation& simulation, OrganismId organism_id,
                         const ItemValue& value, int x, int y) {
    ItemId item{};
    CHECK(simulation.spawn_item(value, x, y, item).ok());
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(world.set_item_carried(item).ok());
    Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, organism_id.slot);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->inventory.add(item));
    }
    return item;
}

} // namespace

// ---------------------------- Food Decay ----------------------------------

TEST(decay_ground_and_carried_food_same_rate_material_untouched) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);

    ItemId ground{};
    CHECK(simulation.spawn_item(make_food(1, 100, 50, 1000, 25), 8, 6, ground)
              .ok());
    const ItemId carried =
        give_carried_item(simulation, id, make_food(1, 100, 50, 1000, 25), 20,
                          20);
    ItemId material{};
    CHECK(simulation.spawn_item(make_material(), 4, 8, material).ok());
    CHECK(simulation.inventory_ownership_is_consistent());

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK_EQ(simulation.item(ground)->value.freshness, std::uint16_t{975});
    CHECK_EQ(simulation.item(carried)->value.freshness, std::uint16_t{975});
    CHECK_EQ(simulation.item(material)->value.freshness,
             std::uint16_t{1000});
    CHECK_EQ(simulation.item(material)->value.decay_per_tick,
             std::uint16_t{0});
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(decay_zero_and_zero_freshness_are_stable) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    install(simulation, 0, 5, 5);
    ItemId no_decay{};
    CHECK(simulation.spawn_item(make_food(1, 100, 50, 500, 0), 8, 6, no_decay)
              .ok());
    ItemId empty{};
    CHECK(simulation.spawn_item(make_food(1, 100, 50, 0, 25), 4, 8, empty).ok());

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK_EQ(simulation.item(no_decay)->value.freshness, std::uint16_t{500});
    CHECK_EQ(simulation.item(empty)->value.freshness, std::uint16_t{0});
}

TEST(decay_clamps_at_zero) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    install(simulation, 0, 5, 5);
    ItemId food{};
    CHECK(simulation.spawn_item(make_food(1, 100, 50, 10, 25), 8, 6, food).ok());

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{0});
    // A second tick keeps it at zero and does not remove it.
    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK(simulation.item(food) != nullptr);
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{0});
}

TEST(decay_preserves_identity_mass_quantity_position_and_carried) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    ItemId food{};
    CHECK(simulation.spawn_item(make_food(3, 120, 50, 800, 40), 8, 6, food)
              .ok());
    const ItemId carried =
        give_carried_item(simulation, id, make_food(2, 90, 50, 700, 40), 20,
                          20);

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());

    const nw::Item* ground = simulation.item(food);
    CHECK(ground != nullptr);
    if (ground != nullptr) {
        CHECK_EQ(ground->id.slot, food.slot);
        CHECK_EQ(ground->id.generation, food.generation);
        CHECK_EQ(ground->x, 8);
        CHECK_EQ(ground->y, 6);
        CHECK_EQ(ground->value.quantity, std::uint16_t{3});
        CHECK_EQ(ground->value.unit_mass, 120);
        CHECK_EQ(ground->value.category, nw::ItemCategory::Food);
        CHECK_EQ(ground->value.freshness, std::uint16_t{760});
        CHECK(!simulation.world().item_is_carried(food));
    }
    const nw::Item* held = simulation.item(carried);
    CHECK(held != nullptr);
    if (held != nullptr) {
        CHECK_EQ(held->value.quantity, std::uint16_t{2});
        CHECK_EQ(held->value.unit_mass, 90);
        CHECK_EQ(held->value.freshness, std::uint16_t{660});
        CHECK(simulation.world().item_is_carried(carried));
    }
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(decay_one_step_per_tick_is_deterministic) {
    const auto setup = [](Simulation& simulation) {
        clear_world(simulation);
        install(simulation, 0, 5, 5);
        ItemId food{};
        CHECK(simulation.spawn_item(make_food(5, 100, 50, 1000, 10), 8, 6,
                                    food)
                  .ok());
    };
    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(), first).ok());
    CHECK(Simulation::create(make_config(), second).ok());
    setup(first);
    setup(second);
    CHECK_EQ(first.state_hash(), second.state_hash());
    for (int i = 0; i < 5; ++i) {
        const std::uint64_t before = first.state_hash();
        CHECK(run_tick(first, make_command(MoveDir::None, ActionKind::Move))
                  .ok());
        CHECK(run_tick(second, make_command(MoveDir::None, ActionKind::Move))
                  .ok());
        CHECK_EQ(first.state_hash(), second.state_hash());
        CHECK(first.state_hash() != before);
        ItemId id{};
        CHECK(first.world().item_at(8, 6, &id));
        CHECK_EQ(first.item(id)->value.freshness,
                 static_cast<std::uint16_t>(1000 - 10 * (i + 1)));
    }
}

// ------------------------- Eat / Pickup / Decay ---------------------------

TEST(eat_uses_pre_decay_freshness_and_remainder_decays) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 50000, 0);
    ItemId food{};
    CHECK(simulation.spawn_item(make_food(2, 100, 50, 1000, 100), 8, 6, food)
              .ok());

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Eat)).ok());
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        // nutrition 50 * 1000/1000 = 50, minus basal 10 (eat cost 0).
        CHECK_EQ(organism->phys.energy, 50040);
    }
    const nw::Item* remainder = simulation.item(food);
    CHECK(remainder != nullptr);
    if (remainder != nullptr) {
        CHECK_EQ(remainder->value.quantity, std::uint16_t{1});
        CHECK_EQ(remainder->value.freshness, std::uint16_t{900});
    }
}

TEST(eat_last_unit_is_removed_without_decay) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    install(simulation, 0, 5, 5);
    ItemId food{};
    CHECK(simulation.spawn_item(make_food(1, 100, 50, 1000, 100), 8, 6, food)
              .ok());

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Eat)).ok());
    CHECK(simulation.item(food) == nullptr);
    CHECK_EQ(simulation.world().item_count(), std::size_t{0});
}

TEST(pickup_and_drop_keep_freshness_but_add_one_decay_each_tick) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    ItemId food{};
    CHECK(simulation.spawn_item(make_food(1, 100, 50, 1000, 100), 8, 6, food)
              .ok());

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup))
              .ok());
    CHECK(simulation.world().item_is_carried(food));
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{900});
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->inventory.contains(food));
    }

    CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Drop)).ok());
    CHECK(!simulation.world().item_is_carried(food));
    ItemId ground{};
    CHECK(simulation.world().item_at(6, 9, &ground));
    CHECK_EQ(ground.slot, food.slot);
    CHECK_EQ(ground.generation, food.generation);
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{800});
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(drop_then_pickup_in_same_tick_decays_once) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId dropper = install(simulation, 0, 2, 2);
    const OrganismId picker = install(simulation, 1, 6, 4);
    const ItemId food =
        give_carried_item(simulation, dropper, make_food(1, 100, 50, 1000, 100),
                          20, 20);
    CHECK(simulation.inventory_ownership_is_consistent());

    PerSlotController controller;
    controller.commands[0] = make_command(MoveDir::E, ActionKind::Drop);
    controller.commands[1] = make_command(MoveDir::NW, ActionKind::Pickup);
    CHECK(simulation.tick(controller).ok());

    // Slot 0 drops at (5,3); slot 1 picks it up from the same cell.
    CHECK(simulation.world().item_is_carried(food));
    const Organism* holder = simulation.organism(picker);
    CHECK(holder != nullptr);
    if (holder != nullptr) {
        CHECK(holder->inventory.contains(food));
    }
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{900});
    CHECK(simulation.inventory_ownership_is_consistent());
}

// -------------------------------- Rest ------------------------------------

TEST(rest_recovers_fatigue_and_costs_energy) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 50000, 2500);

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Rest))
              .ok());
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->phys.fatigue, 1500);
        CHECK_EQ(organism->phys.energy, 49980); // basal 10 + rest 10
        CHECK_EQ(organism->phys.age_ticks, std::uint64_t{1});
    }
}

TEST(rest_at_zero_fatigue_is_noop_without_action_cost) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 50000, 0);

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Rest))
              .ok());
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->phys.fatigue, 0);
        CHECK_EQ(organism->phys.energy, 49990); // basal only
    }
}

TEST(rest_replaces_passive_recovery) {
    Simulation rest_sim;
    Simulation idle_sim;
    CHECK(Simulation::create(make_config(), rest_sim).ok());
    CHECK(Simulation::create(make_config(), idle_sim).ok());
    clear_world(rest_sim);
    clear_world(idle_sim);
    const OrganismId rest_id = install(rest_sim, 0, 5, 5, 50000, 500);
    const OrganismId idle_id = install(idle_sim, 0, 5, 5, 50000, 500);

    CHECK(run_tick(rest_sim, make_command(MoveDir::None, ActionKind::Rest))
              .ok());
    CHECK(run_tick(idle_sim, make_command(MoveDir::None, ActionKind::Move))
              .ok());

    const Organism* rest = rest_sim.organism(rest_id);
    const Organism* idle = idle_sim.organism(idle_id);
    CHECK(rest != nullptr);
    CHECK(idle != nullptr);
    if (rest != nullptr && idle != nullptr) {
        CHECK_EQ(rest->phys.fatigue, 0);      // 500 - 1000, clamped
        CHECK_EQ(idle->phys.fatigue, 490);    // 500 - 10 passive
        CHECK_EQ(rest->phys.energy, 49980);   // basal + rest cost
        CHECK_EQ(idle->phys.energy, 49990);   // basal only
    }
}

TEST(rest_does_not_move_or_charge_move_costs) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 50000, 5000);
    for (int y = 8; y < static_cast<int>(simulation.world().height()); ++y) {
        for (int x = 5; x <= 7; ++x) {
            CHECK(nw::WorldTestAccess::set_cell(
                nw::SimulationTestAccess::world_mut(simulation), x, y,
                CellType::Soil));
        }
    }
    const ItemId load =
        give_carried_item(simulation, id, make_material(1, 1000), 20, 20);

    const Body* before =
        simulation.world().body(simulation.organism(id)->body);
    CHECK(before != nullptr);
    const int bx = before->x;
    const int by = before->y;

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Rest))
              .ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        const Body* after = simulation.world().body(organism->body);
        CHECK(after != nullptr);
        if (after != nullptr) {
            CHECK_EQ(after->x, bx);
            CHECK_EQ(after->y, by);
        }
        // Only basal + rest cost; no move/load/fatigue move cost.
        CHECK_EQ(organism->phys.energy, 49980);
        CHECK_EQ(organism->phys.fatigue, 4000);
        CHECK(organism->inventory.contains(load));
    }
}

TEST(rest_starvation_and_regeneration_follow_existing_rules) {
    // Rest pushes energy to zero -> starvation damage applies.
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5, 5, 2000);
        CHECK(run_tick(simulation,
                       make_command(MoveDir::None, ActionKind::Rest))
                  .ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->phys.energy, 0);
            CHECK_EQ(organism->phys.health, 99950); // starvation 50
            CHECK(organism->phys.alive);
        }
    }
    // Rest keeps positive energy -> regeneration applies.
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5, 100, 2000);
        CHECK(run_tick(simulation,
                       make_command(MoveDir::None, ActionKind::Rest))
                  .ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->phys.energy, 80);
            CHECK_EQ(organism->phys.health, 100000); // clamped
        }
    }
}

TEST(passive_recovery_preserved_for_non_move_non_rest_ticks) {
    const std::array<ActionCommand, 3> commands{
        make_command(MoveDir::None, ActionKind::Move),
        make_command(MoveDir::E, ActionKind::Pickup), // no item -> no-op
        make_command(MoveDir::None, ActionKind::Drop), // empty inventory -> no-op
    };
    for (const ActionCommand& command : commands) {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5, 50000, 100);
        CHECK(run_tick(simulation, command).ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->phys.fatigue, 90);
            CHECK_EQ(organism->phys.energy, 49990);
        }
    }
}

TEST(rest_is_deterministic) {
    const auto run = [](Simulation& simulation) {
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5, 50000, 7777);
        (void)id;
        CHECK(run_tick(simulation,
                       make_command(MoveDir::None, ActionKind::Rest))
                  .ok());
    };
    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(), first).ok());
    CHECK(Simulation::create(make_config(), second).ok());
    run(first);
    run(second);
    CHECK_EQ(first.state_hash(), second.state_hash());
}

// --------------------- Fatigue-dependent Move cost ------------------------

TEST(movement_energy_cost_formula_and_truncation) {
    PhysiologyTuning tuning = nw::kDefaultPhysiologyTuning;
    tuning.move_cost_per_tick = 20;
    tuning.carry_cost_per_mass = 10;
    tuning.fatigue_cost_at_max = 100;
    tuning.max_fatigue = 100000;

    Physiology phys = make_physiology();
    phys.fatigue = 0;
    CHECK_EQ(nw::movement_energy_cost(phys, tuning, 600), 26LL);
    phys.fatigue = 50000;
    CHECK_EQ(nw::movement_energy_cost(phys, tuning, 600), 76LL);
    phys.fatigue = 99999;
    CHECK_EQ(nw::movement_energy_cost(phys, tuning, 0), 119LL); // trunc(99.999)
    phys.fatigue = 100000;
    CHECK_EQ(nw::movement_energy_cost(phys, tuning, 600), 126LL);
}

TEST(move_uses_fatigue_before_increase_and_charges_full_cost) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 50000, 50000);

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Move)).ok());
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        // basal 10 + move 20 + fatigue 50000*100/100000 = 50
        CHECK_EQ(organism->phys.energy, 49920);
        CHECK_EQ(organism->phys.fatigue, 50100);
    }
}

TEST(blocked_move_gets_no_move_or_fatigue_cost) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 50000, 50000);
    CHECK(nw::WorldTestAccess::set_cell(
        nw::SimulationTestAccess::world_mut(simulation), 6, 4, CellType::Soil));

    CHECK(run_tick(simulation, make_command(MoveDir::N, ActionKind::Move)).ok());
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->phys.energy, 49990); // basal only
        CHECK_EQ(organism->phys.fatigue, 49990); // passive recovery
    }
}

TEST(max_fatigue_move_cost_and_clamp) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 50000, 100000);

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Move)).ok());
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->phys.energy, 49870); // basal 10 + 20 + 100
        CHECK_EQ(organism->phys.fatigue, 100000); // clamped at max
    }
}

// ---------------------------- Death + Decay -------------------------------

TEST(death_inventory_food_decays_before_return_and_after) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    const ItemId food =
        give_carried_item(simulation, id, make_food(2, 100, 50, 1000, 100),
                          20, 20);
    const ItemId material =
        give_carried_item(simulation, id, make_material(1, 300), 22, 20);
    CHECK(simulation.inventory_ownership_is_consistent());

    Organism* organism = nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    const BodyId body = organism->body;
    organism->phys.energy = 0;
    organism->phys.health = 50;

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());

    CHECK_EQ(simulation.organism_count(), std::size_t{0});
    CHECK(simulation.organism(id) == nullptr);
    CHECK(simulation.world().body(body) == nullptr);
    // Food decayed once (1000 -> 900) before it was returned to the ground.
    CHECK(simulation.item(food) != nullptr);
    CHECK(!simulation.world().item_is_carried(food));
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{900});
    CHECK_EQ(simulation.item(food)->value.quantity, std::uint16_t{2});
    // Material is preserved and never decays.
    CHECK(simulation.item(material) != nullptr);
    CHECK(!simulation.world().item_is_carried(material));
    CHECK_EQ(simulation.item(material)->value.freshness,
             std::uint16_t{1000});
    CHECK_EQ(simulation.item(material)->value.quantity, std::uint16_t{1});
    CHECK(simulation.inventory_ownership_is_consistent());

    // The next tick decays the returned ground food once more.
    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{800});
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(death_inventory_decay_is_deterministic) {
    const auto setup = [](Simulation& simulation) {
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        (void)give_carried_item(simulation, id,
                                make_food(2, 100, 50, 1000, 100), 20, 20);
        Organism* organism =
            nw::SimulationTestAccess::organism_slot(simulation, 0);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            organism->phys.energy = 0;
            organism->phys.health = 50;
        }
    };
    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(), first).ok());
    CHECK(Simulation::create(make_config(), second).ok());
    setup(first);
    setup(second);
    CHECK_EQ(first.state_hash(), second.state_hash());
    CHECK(run_tick(first, make_command(MoveDir::None, ActionKind::Move)).ok());
    CHECK(run_tick(second, make_command(MoveDir::None, ActionKind::Move)).ok());
    CHECK_EQ(first.state_hash(), second.state_hash());
    CHECK(first.inventory_ownership_is_consistent());
    CHECK(second.inventory_ownership_is_consistent());
}

// ----------------------- Tuning and state hash ----------------------------

TEST(tuning_new_stage04_5_fields_validation) {
    CHECK(nw::physiology_tuning_is_valid(nw::kDefaultPhysiologyTuning));

    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.fatigue_cost_at_max = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.fatigue_cost_at_max = t.default_max_energy + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.fatigue_cost_at_max = 0;
    CHECK(nw::physiology_tuning_is_valid(t));

    t = nw::kDefaultPhysiologyTuning;
    t.rest_energy_cost_per_tick = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.rest_energy_cost_per_tick = nw::kMaxPhysiologyMilli + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));

    t = nw::kDefaultPhysiologyTuning;
    t.rest_recovery_per_tick = -1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.rest_recovery_per_tick = t.max_fatigue + 1;
    CHECK(!nw::physiology_tuning_is_valid(t));
    t = nw::kDefaultPhysiologyTuning;
    t.rest_recovery_per_tick = t.max_fatigue;
    CHECK(nw::physiology_tuning_is_valid(t));
}

TEST(state_hash_sensitive_to_new_stage04_5_tuning_fields) {
    const auto hash_with = [](const PhysiologyTuning& tuning) {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), tuning, simulation).ok());
        return simulation.state_hash();
    };
    const std::uint64_t base = hash_with(nw::kDefaultPhysiologyTuning);

    PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.fatigue_cost_at_max += 1;
    CHECK_NE(hash_with(t), base);
    t = nw::kDefaultPhysiologyTuning;
    t.rest_energy_cost_per_tick += 1;
    CHECK_NE(hash_with(t), base);
    t = nw::kDefaultPhysiologyTuning;
    t.rest_recovery_per_tick += 1;
    CHECK_NE(hash_with(t), base);
    t = nw::kDefaultPhysiologyTuning;
    t.fatigue_per_move += 1;
    CHECK_NE(hash_with(t), base);
}

TEST(decay_updates_sensors_and_neural_freshness_channels) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    for (int y = 8; y < static_cast<int>(simulation.world().height()); ++y) {
        for (int x = 5; x <= 7; ++x) {
            CHECK(nw::WorldTestAccess::set_cell(
                nw::SimulationTestAccess::world_mut(simulation), x, y,
                CellType::Soil));
        }
    }
    ItemId food{};
    CHECK(simulation.spawn_item(make_food(1, 100, 50, 1000, 100), 8, 6, food)
              .ok());

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK_EQ(simulation.item(food)->value.freshness, std::uint16_t{900});

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    nw::Sensors sensors{};
    CHECK(nw::gather_sensors(simulation.world(), *organism, sensors,
                             simulation.physiology_tuning()));
    const std::size_t east = 2; // kSensorDirections: N, NE, E, ...
    CHECK_EQ(sensors.item_present[east], std::uint8_t{1});
    CHECK_EQ(sensors.item_freshness[east], std::uint8_t{230});

    nw::NeuralInputs inputs{};
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[56 + east], static_cast<nw::NeuralValue>(231));
}
