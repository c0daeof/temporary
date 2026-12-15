#include "test_framework.h"

#include <array>
#include <cstdint>
#include <limits>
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

Physiology make_physiology(Milli energy = 80000, Milli fatigue = 0) {
    Physiology physiology{};
    physiology.energy = energy;
    physiology.max_energy = 100000;
    physiology.health = 100000;
    physiology.max_health = 100000;
    physiology.fatigue = fatigue;
    physiology.max_fatigue = 100000;
    physiology.alive = true;
    return physiology;
}

ItemValue make_food(std::uint16_t quantity = 5, Milli unit_mass = 120) {
    ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = quantity;
    value.unit_mass = unit_mass;
    value.unit_nutrition = 4000;
    value.freshness = 900;
    value.decay_per_tick = 0;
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
                   Milli energy = 80000, Milli fatigue = 0) {
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, slot, x, y, make_physiology(energy, fatigue),
        MoveDir::None, 1));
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

Status run_tick(Simulation& simulation, ActionCommand command) {
    FixedController controller(command);
    return simulation.tick(controller);
}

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

} // namespace

TEST(carry_pickup_food_and_material_preserves_item) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);

    const ItemValue food = make_food(5, 120); // 600 mass
    const ItemValue material = make_material(1, 300);
    ItemId food_id{};
    ItemId material_id{};
    CHECK(simulation.spawn_item(food, 8, 6, food_id).ok());   // E probe
    CHECK(simulation.spawn_item(material, 6, 8, material_id).ok()); // S probe

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
    CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Pickup)).ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK_EQ(organism->inventory.size(), std::size_t{2});
    CHECK(organism->inventory.contains(food_id));
    CHECK(organism->inventory.contains(material_id));
    CHECK(simulation.world().item_is_carried(food_id));
    CHECK(simulation.world().item_is_carried(material_id));
    CHECK(!simulation.world().item_at(8, 6, nullptr));
    CHECK(!simulation.world().item_at(6, 8, nullptr));
    CHECK_EQ(simulation.inventory_mass(id), 900);
    CHECK(simulation.inventory_ownership_is_consistent());

    const nw::Item* carried = simulation.item(food_id);
    CHECK(carried != nullptr);
    if (carried != nullptr) {
        CHECK_EQ(carried->value.quantity, food.quantity);
        CHECK_EQ(carried->value.unit_mass, food.unit_mass);
        CHECK_EQ(carried->value.freshness, food.freshness);
        CHECK_EQ(carried->value.category, nw::ItemCategory::Food);
    }
    CHECK(simulation.item(material_id) != nullptr);
}

TEST(carry_pickup_without_item_is_noop) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 80000, 50);
    const std::uint64_t hash_before = simulation.state_hash();

    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK(organism->inventory.empty());
    CHECK_EQ(organism->phys.energy, 79990); // basal only, no pickup cost
    CHECK_EQ(organism->phys.fatigue, 40);   // normal idle recovery
    CHECK_EQ(simulation.world().item_count(), std::size_t{0});
    CHECK(simulation.state_hash() != hash_before);
}

TEST(carry_pickup_requires_direction) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    ItemId item{};
    CHECK(simulation.spawn_item(make_food(), 8, 6, item).ok());

    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Pickup)).ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK(organism->inventory.empty());
    CHECK(simulation.world().item_at(8, 6, nullptr));
    CHECK(!simulation.world().item_is_carried(item));
}

TEST(carry_pickup_full_inventory_is_noop) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);

    // Four materials fit in both capacity (1200 <= 2000) and inventory (4).
    // Gravity moves the unsupported body down after each tick, so place each
    // item at the current probe cell before its pickup tick.
    const std::array<MoveDir, 4> directions{
        MoveDir::E, MoveDir::S, MoveDir::W, MoveDir::N};
    const std::array<std::pair<int, int>, 4> vectors{
        std::pair<int, int>{1, 0}, std::pair<int, int>{0, 1},
        std::pair<int, int>{-1, 0}, std::pair<int, int>{0, -1}};
    for (std::size_t i = 0; i < directions.size(); ++i) {
        const Organism* current = simulation.organism(id);
        CHECK(current != nullptr);
        if (current == nullptr) return;
        const Body* body = simulation.world().body(current->body);
        CHECK(body != nullptr);
        if (body == nullptr) return;
        const int px = body->x + 1 + 2 * vectors[i].first;
        const int py = body->y + 1 + 2 * vectors[i].second;
        ItemId item{};
        CHECK(simulation.spawn_item(make_material(), px, py, item).ok());
        CHECK(run_tick(simulation, make_command(directions[i], ActionKind::Pickup)).ok());
    }
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK_EQ(organism->inventory.size(), nw::Inventory::capacity());
    CHECK(organism->inventory.full());
    CHECK_EQ(simulation.inventory_mass(id), 1200);

    const Body* body_before_extra = simulation.world().body(organism->body);
    CHECK(body_before_extra != nullptr);
    if (body_before_extra == nullptr) return;
    const int extra_x = body_before_extra->x + 1 + 2;
    const int extra_y = body_before_extra->y + 1 - 2;
    ItemId extra{};
    CHECK(simulation.spawn_item(make_material(), extra_x, extra_y, extra).ok()); // NE
    CHECK(run_tick(simulation, make_command(MoveDir::NE, ActionKind::Pickup)).ok());
    CHECK_EQ(organism->inventory.size(), nw::Inventory::capacity());
    CHECK(simulation.world().item_at(extra_x, extra_y, nullptr));
    CHECK(!simulation.world().item_is_carried(extra));
}

TEST(carry_pickup_capacity_boundary_and_overload) {
    PhysiologyTuning tuning = nw::kDefaultPhysiologyTuning;
    tuning.base_carry_mass = 2000;

    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), tuning, simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        ItemId exact{};
        CHECK(simulation.spawn_item(make_food(2, 1000), 8, 6, exact).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(simulation.inventory_mass(id), 2000);
            CHECK_EQ(organism->inventory.size(), std::size_t{1});
        }
        const Body* body = organism == nullptr ? nullptr
                                               : simulation.world().body(
                                                     organism->body);
        CHECK(body != nullptr);
        if (body != nullptr) {
            const int target_x = body->x + 1;
            const int target_y = body->y + 1 + 2;
            ItemId extra{};
            CHECK(simulation
                      .spawn_item(make_material(1, 300), target_x, target_y,
                                  extra)
                      .ok());
            CHECK(run_tick(simulation,
                           make_command(MoveDir::S, ActionKind::Pickup))
                      .ok());
            if (organism != nullptr) {
                CHECK_EQ(organism->inventory.size(), std::size_t{1});
            }
            CHECK(simulation.world().item_at(target_x, target_y, nullptr));
            CHECK(!simulation.world().item_is_carried(extra));
        }
    }

    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), tuning, simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        ItemId heavy{};
        CHECK(simulation.spawn_item(make_food(1, 2001), 8, 6, heavy).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK(organism->inventory.empty());
        }
        CHECK(simulation.world().item_at(8, 6, nullptr));
        CHECK(!simulation.world().item_is_carried(heavy));
    }
}

TEST(carry_drop_preserves_id_and_value) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    ItemId item{};
    const ItemValue food = make_food(3, 100);
    CHECK(simulation.spawn_item(food, 8, 6, item).ok());
    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
    CHECK(simulation.world().item_is_carried(item));

    CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Drop)).ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->inventory.empty());
    }
    CHECK(!simulation.world().item_is_carried(item));
    CHECK(simulation.world().item_at(6, 9, nullptr));
    const nw::Item* dropped = simulation.item(item);
    CHECK(dropped != nullptr);
    if (dropped != nullptr) {
        CHECK_EQ(dropped->id.slot, item.slot);
        CHECK_EQ(dropped->id.generation, item.generation);
        CHECK_EQ(dropped->x, 6);
        CHECK_EQ(dropped->y, 9);
        CHECK_EQ(dropped->value.quantity, food.quantity);
        CHECK_EQ(dropped->value.unit_mass, food.unit_mass);
        CHECK_EQ(dropped->value.freshness, food.freshness);
    }
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(carry_drop_empty_inventory_is_noop) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5, 80000, 50);

    CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Drop)).ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->inventory.empty());
        CHECK_EQ(organism->phys.energy, 79990);
        CHECK_EQ(organism->phys.fatigue, 40);
    }
    CHECK_EQ(simulation.world().item_count(), std::size_t{0});
}

TEST(carry_drop_blocked_targets_are_noop) {
    // Soil target.
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        ItemId item{};
        CHECK(simulation.spawn_item(make_food(), 8, 6, item).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        CHECK(nw::WorldTestAccess::set_cell(
            nw::SimulationTestAccess::world_mut(simulation), 6, 9,
            CellType::Soil));
        CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Drop)).ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->inventory.size(), std::size_t{1});
        }
        CHECK(simulation.world().item_is_carried(item));
    }

    // Body target.
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        ItemId item{};
        CHECK(simulation.spawn_item(make_food(), 8, 6, item).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        const OrganismId second_id = install(simulation, 1, 5, 9);
        CHECK_EQ(second_id.slot, 1U);
        CHECK_EQ(second_id.generation, 1U);
        CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Drop)).ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->inventory.size(), std::size_t{1});
        }
        CHECK(simulation.world().item_is_carried(item));
    }

    // Ground item target.
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        ItemId item{};
        CHECK(simulation.spawn_item(make_food(), 8, 6, item).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        ItemId blocker{};
        CHECK(simulation.spawn_item(make_material(), 6, 9, blocker).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Drop)).ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->inventory.size(), std::size_t{1});
        }
        CHECK(simulation.world().item_is_carried(item));
        CHECK(simulation.world().item_at(6, 9, nullptr));
    }

    // Out-of-bounds target.
    {
        Simulation simulation;
        CHECK(Simulation::create(make_config(), simulation).ok());
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 0, 0);
        ItemId item{};
        CHECK(simulation.spawn_item(make_food(), 3, 1, item).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        CHECK(run_tick(simulation, make_command(MoveDir::W, ActionKind::Drop)).ok());
        const Organism* organism = simulation.organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->inventory.size(), std::size_t{1});
        }
        CHECK(simulation.world().item_is_carried(item));
    }
}

TEST(carry_drop_uses_first_inventory_slot) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    ItemId food_id{};
    ItemId material_id{};
    CHECK(simulation.spawn_item(make_food(1, 120), 8, 6, food_id).ok());
    CHECK(simulation.spawn_item(make_material(1, 300), 6, 8, material_id).ok());
    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());
    CHECK(run_tick(simulation, make_command(MoveDir::S, ActionKind::Pickup)).ok());

    CHECK(run_tick(simulation, make_command(MoveDir::W, ActionKind::Drop)).ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->inventory.size(), std::size_t{1});
        CHECK(organism->inventory.contains(material_id));
        CHECK(!organism->inventory.contains(food_id));
    }
    CHECK(!simulation.world().item_is_carried(food_id));
    CHECK(simulation.world().item_at(4, 7, nullptr));
    CHECK(simulation.world().item_is_carried(material_id));
}

TEST(carry_pickup_conflict_first_slot_wins) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId first = install(simulation, 0, 5, 5);
    const OrganismId second = install(simulation, 1, 9, 5);
    ItemId item{};
    CHECK(simulation.spawn_item(make_food(), 8, 6, item).ok());

    PerSlotController controller;
    controller.commands[0] = make_command(MoveDir::E, ActionKind::Pickup);
    controller.commands[1] = make_command(MoveDir::W, ActionKind::Pickup);
    CHECK(simulation.tick(controller).ok());

    const Organism* a = simulation.organism(first);
    const Organism* b = simulation.organism(second);
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    if (a != nullptr && b != nullptr) {
        CHECK(a->inventory.contains(item));
        CHECK(!b->inventory.contains(item));
        CHECK(b->inventory.empty());
    }
    CHECK(simulation.world().item_is_carried(item));
    CHECK(!simulation.world().item_at(8, 6, nullptr));
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(carry_drop_conflict_first_landing_wins) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId first = install(simulation, 0, 5, 5);
    const OrganismId second = install(simulation, 1, 9, 5);

    ItemId a{};
    ItemId b{};
    CHECK(simulation.spawn_item(make_material(1, 300), 0, 0, a).ok());
    CHECK(simulation.spawn_item(make_material(1, 300), 1, 0, b).ok());
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(world.set_item_carried(a).ok());
    CHECK(world.set_item_carried(b).ok());
    Organism* first_organism = nw::SimulationTestAccess::organism_slot(
        simulation, first.slot);
    Organism* second_organism = nw::SimulationTestAccess::organism_slot(
        simulation, second.slot);
    CHECK(first_organism != nullptr);
    CHECK(second_organism != nullptr);
    if (first_organism == nullptr || second_organism == nullptr) {
        return;
    }
    CHECK(first_organism->inventory.add(a));
    CHECK(second_organism->inventory.add(b));
    CHECK(simulation.inventory_ownership_is_consistent());

    PerSlotController controller;
    controller.commands[0] = make_command(MoveDir::E, ActionKind::Drop);
    controller.commands[1] = make_command(MoveDir::W, ActionKind::Drop);
    CHECK(simulation.tick(controller).ok());

    CHECK(simulation.world().item_at(8, 6, nullptr));
    ItemId landed{};
    CHECK(simulation.world().item_at(8, 6, &landed));
    CHECK_EQ(landed.slot, a.slot);
    CHECK_EQ(landed.generation, a.generation);
    CHECK(!simulation.world().item_is_carried(a));
    CHECK(simulation.world().item_is_carried(b));
    CHECK(first_organism->inventory.empty());
    CHECK_EQ(second_organism->inventory.size(), std::size_t{1});
    CHECK(second_organism->inventory.contains(b));
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(carry_success_costs_only_on_successful_actions) {
    // Pickup success vs no-op.
    {
        Simulation success;
        Simulation noop;
        CHECK(Simulation::create(make_config(), success).ok());
        CHECK(Simulation::create(make_config(), noop).ok());
        clear_world(success);
        clear_world(noop);
        const OrganismId success_id = install(success, 0, 5, 5, 80000, 50);
        const OrganismId noop_id = install(noop, 0, 5, 5, 80000, 50);
        ItemId item{};
        CHECK(success.spawn_item(make_food(), 8, 6, item).ok());
        CHECK(run_tick(success, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        CHECK(run_tick(noop, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        const Organism* a = success.organism(success_id);
        const Organism* b = noop.organism(noop_id);
        CHECK(a != nullptr);
        CHECK(b != nullptr);
        if (a != nullptr && b != nullptr) {
            CHECK_EQ(a->phys.energy, 79985); // basal + pickup cost
            CHECK_EQ(b->phys.energy, 79990); // basal only
            CHECK_EQ(a->phys.fatigue, 40);
            CHECK_EQ(b->phys.fatigue, 40);
        }
    }

    // Drop success vs no-op.
    {
        Simulation success;
        Simulation noop;
        CHECK(Simulation::create(make_config(), success).ok());
        CHECK(Simulation::create(make_config(), noop).ok());
        clear_world(success);
        clear_world(noop);
        const OrganismId success_id = install(success, 0, 5, 5);
        const OrganismId noop_id = install(noop, 0, 5, 5);
        ItemId item{};
        CHECK(success.spawn_item(make_food(), 8, 6, item).ok());
        CHECK(run_tick(success, make_command(MoveDir::E, ActionKind::Pickup)).ok());
        CHECK(run_tick(success, make_command(MoveDir::S, ActionKind::Drop)).ok());
        CHECK(run_tick(noop, make_command(MoveDir::S, ActionKind::Drop)).ok());
        const Organism* a = success.organism(success_id);
        const Organism* b = noop.organism(noop_id);
        CHECK(a != nullptr);
        CHECK(b != nullptr);
        if (a != nullptr && b != nullptr) {
            CHECK_EQ(a->phys.energy, 79970); // pickup + drop + 2 basal
            CHECK_EQ(b->phys.energy, 79990); // basal only
        }
    }
}

TEST(carry_load_move_energy_and_fatigue) {
    PhysiologyTuning tuning = nw::kDefaultPhysiologyTuning;
    tuning.carry_cost_per_mass = 10;
    tuning.fatigue_per_carried_mass = 10;

    Simulation loaded;
    Simulation empty;
    CHECK(Simulation::create(make_config(), tuning, loaded).ok());
    CHECK(Simulation::create(make_config(), tuning, empty).ok());
    clear_world(loaded);
    clear_world(empty);
    const OrganismId loaded_id = install(loaded, 0, 5, 5, 80000, 0);
    const OrganismId empty_id = install(empty, 0, 5, 5, 80000, 0);

    ItemId item{};
    CHECK(loaded.spawn_item(make_food(5, 120), 0, 0, item).ok()); // mass 600
    World& world = nw::SimulationTestAccess::world_mut(loaded);
    CHECK(world.set_item_carried(item).ok());
    Organism* organism =
        nw::SimulationTestAccess::organism_slot(loaded, loaded_id.slot);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK(organism->inventory.add(item));

    CHECK(run_tick(loaded, make_command(MoveDir::E, ActionKind::Move)).ok());
    CHECK(run_tick(empty, make_command(MoveDir::E, ActionKind::Move)).ok());

    const Organism* a = loaded.organism(loaded_id);
    const Organism* b = empty.organism(empty_id);
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    if (a != nullptr && b != nullptr) {
        CHECK_EQ(a->phys.energy, 79964); // 10 basal + 20 move + 6 load
        CHECK_EQ(b->phys.energy, 79970); // 10 basal + 20 move
        CHECK_EQ(a->phys.fatigue, 106);  // 100 move + 600 mass * 10 / 1000
        CHECK_EQ(b->phys.fatigue, 100);  // movement fatigue only
    }
}

TEST(carry_sensors_and_neural_load_ratio) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    ItemId item{};
    CHECK(simulation.spawn_item(make_food(5, 120), 8, 6, item).ok());
    CHECK(run_tick(simulation, make_command(MoveDir::E, ActionKind::Pickup)).ok());

    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    nw::Sensors sensors{};
    CHECK(nw::gather_sensors(simulation.world(), *organism, sensors,
                             nw::kDefaultPhysiologyTuning));
    CHECK_EQ(sensors.carried_mass, 600);
    CHECK_EQ(sensors.max_carry_mass, 2000);
    CHECK_EQ(sensors.carried_items, 1U);

    nw::NeuralInputs inputs{};
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[37], 77); // round(600 * 256 / 2000)
}

TEST(carry_determinism_and_hash_sensitivity) {
    const auto run = [](Simulation& simulation) {
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        ItemId item{};
        CHECK(simulation.spawn_item(make_food(), 8, 6, item).ok());
        return id;
    };

    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(), first).ok());
    CHECK(Simulation::create(make_config(), second).ok());
    run(first);
    run(second);
    CHECK_EQ(first.state_hash(), second.state_hash());

    const std::uint64_t initial_hash = first.state_hash();
    CHECK(run_tick(first, make_command(MoveDir::E, ActionKind::Pickup)).ok());
    CHECK(run_tick(second, make_command(MoveDir::E, ActionKind::Pickup)).ok());
    CHECK_EQ(first.state_hash(), second.state_hash());
    CHECK(first.state_hash() != initial_hash);

    const std::uint64_t pickup_hash = first.state_hash();
    CHECK(run_tick(first, make_command(MoveDir::S, ActionKind::Drop)).ok());
    CHECK(run_tick(second, make_command(MoveDir::S, ActionKind::Drop)).ok());
    CHECK_EQ(first.state_hash(), second.state_hash());
    CHECK(first.state_hash() != pickup_hash);
}

TEST(carry_invalid_commands_do_not_mutate_state) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    install(simulation, 0, 5, 5);
    const std::uint64_t before = simulation.state_hash();

    ActionCommand invalid_action =
        make_command(MoveDir::E, static_cast<ActionKind>(99));
    CHECK(!run_tick(simulation, invalid_action).ok());
    CHECK_EQ(simulation.state_hash(), before);

    ActionCommand invalid_move =
        make_command(static_cast<MoveDir>(99), ActionKind::Move);
    CHECK(!run_tick(simulation, invalid_move).ok());
    CHECK_EQ(simulation.state_hash(), before);
}

TEST(carry_item_total_mass_is_overflow_safe) {
    std::int64_t mass = -1;
    ItemValue value = make_food(65535, 1000000);
    CHECK(nw::item_total_mass(value, mass));
    CHECK_EQ(mass, 65535000000LL);

    value.quantity = 0;
    CHECK(!nw::item_total_mass(value, mass));
    CHECK_EQ(mass, 0);

    value = make_food(1, 0);
    CHECK(!nw::item_total_mass(value, mass));
    CHECK_EQ(mass, 0);
}

TEST(carry_world_transfer_api) {
    World world;
    CHECK(World::create(16, 16, 1, world).ok());
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            CHECK(nw::WorldTestAccess::set_cell(
                world, static_cast<int>(x), static_cast<int>(y),
                CellType::Empty));
        }
    }
    BodyId body{};
    CHECK(world.add_body(Body{2, 2, 3, 3}, body).ok());
    ItemId item{};
    CHECK(world.add_item(make_material(), 8, 8, item).ok());

    CHECK(world.can_place_item(0, 0));
    CHECK(!world.can_place_item(8, 8)); // occupied by item
    CHECK(!world.can_place_item(3, 3)); // occupied by body
    CHECK(!world.can_place_item(-1, 0)); // out of bounds

    CHECK(!world.place_item(item, 0, 0).ok()); // not carried yet
    CHECK(world.set_item_carried(item).ok());
    CHECK(world.item_is_carried(item));
    CHECK(!world.set_item_carried(item).ok()); // already carried
    CHECK(!world.item_at(8, 8, nullptr));
    CHECK(world.place_item(item, 9, 9).ok());
    CHECK(!world.item_is_carried(item));
    CHECK(world.item_at(9, 9, nullptr));
    const nw::Item* placed = world.item(item);
    CHECK(placed != nullptr);
    if (placed != nullptr) {
        CHECK_EQ(placed->x, 9);
        CHECK_EQ(placed->y, 9);
    }
}

namespace {

ItemId give_carried_item(Simulation& simulation, OrganismId organism_id,
                         const ItemValue& value, int x, int y) {
    ItemId item{};
    CHECK(simulation.spawn_item(value, x, y, item).ok());
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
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

TEST(carry_remove_item_rejects_carried_and_preserves_state) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    const ItemId item =
        give_carried_item(simulation, id, make_material(), 20, 20);
    CHECK(simulation.inventory_ownership_is_consistent());
    const Organism* organism = simulation.organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    const std::size_t inventory_before = organism->inventory.size();
    const std::uint64_t hash_before = simulation.state_hash();
    const std::uint64_t world_hash_before = simulation.world().state_hash();

    CHECK(!simulation.remove_item(item).ok());
    CHECK(simulation.item(item) != nullptr);
    CHECK(simulation.world().item_is_carried(item));
    CHECK_EQ(organism->inventory.size(), inventory_before);
    CHECK(organism->inventory.contains(item));
    CHECK_EQ(simulation.state_hash(), hash_before);
    CHECK_EQ(simulation.world().state_hash(), world_hash_before);
    CHECK(simulation.inventory_ownership_is_consistent());

    // A ground item can still be removed through the same public API.
    ItemId ground{};
    CHECK(simulation.spawn_item(make_food(), 22, 20, ground).ok());
    const std::size_t ground_count = simulation.world().item_count();
    CHECK(simulation.remove_item(ground).ok());
    CHECK(simulation.item(ground) == nullptr);
    CHECK_EQ(simulation.world().item_count(), ground_count - 1);
    CHECK(simulation.inventory_ownership_is_consistent());

    // The next tick succeeds after both the rejected and successful removals.
    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK(simulation.inventory_ownership_is_consistent());
}

TEST(death_with_empty_inventory_keeps_ownership_and_ticks) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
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
    CHECK(simulation.inventory_ownership_is_consistent());
    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK_EQ(simulation.tick_count(), std::uint64_t{2});
}

TEST(death_with_inventory_drops_items_on_ground) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    const ItemId food = give_carried_item(simulation, id, make_food(3, 120), 20, 20);
    const ItemId material =
        give_carried_item(simulation, id, make_material(1, 300), 22, 20);
    CHECK(simulation.inventory_ownership_is_consistent());
    const std::size_t item_count_before = simulation.world().item_count();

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
    // Both items remain in the world, now on the ground, with the same IDs.
    CHECK_EQ(simulation.world().item_count(), item_count_before);
    CHECK(simulation.item(food) != nullptr);
    CHECK(simulation.item(material) != nullptr);
    CHECK(!simulation.world().item_is_carried(food));
    CHECK(!simulation.world().item_is_carried(material));
    CHECK(simulation.world().item_at(5, 6, nullptr)); // footprint row-major (fell first)
    CHECK(simulation.world().item_at(6, 6, nullptr));
    CHECK(simulation.inventory_ownership_is_consistent());

    // No stale ItemId and no orphan carried item remain after the next tick.
    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK(simulation.inventory_ownership_is_consistent());
    CHECK(simulation.item(food) != nullptr);
    CHECK(simulation.item(material) != nullptr);
}

TEST(death_inventory_drop_is_deterministic) {
    const auto setup = [](Simulation& simulation) {
        clear_world(simulation);
        const OrganismId id = install(simulation, 0, 5, 5);
        (void)give_carried_item(simulation, id, make_food(3, 120), 20, 20);
        (void)give_carried_item(simulation, id, make_material(1, 300), 22, 20);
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
    CHECK_EQ(first.world().state_hash(), second.world().state_hash());
    CHECK(first.inventory_ownership_is_consistent());
    CHECK(second.inventory_ownership_is_consistent());
}

TEST(remove_organism_returns_carried_items_to_ground) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    const OrganismId id = install(simulation, 0, 5, 5);
    const ItemId item =
        give_carried_item(simulation, id, make_food(2, 150), 20, 20);
    CHECK(simulation.inventory_ownership_is_consistent());
    const std::size_t item_count_before = simulation.world().item_count();

    CHECK(simulation.remove_organism(id).ok());
    CHECK_EQ(simulation.organism_count(), std::size_t{0});
    CHECK(simulation.organism(id) == nullptr);
    CHECK_EQ(simulation.world().item_count(), item_count_before);
    CHECK(simulation.item(item) != nullptr);
    CHECK(!simulation.world().item_is_carried(item));
    CHECK(simulation.inventory_ownership_is_consistent());
    CHECK(run_tick(simulation, make_command(MoveDir::None, ActionKind::Move))
              .ok());
    CHECK(simulation.inventory_ownership_is_consistent());
}
