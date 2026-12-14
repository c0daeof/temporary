#include "test_framework.h"

#include "snapshot_v2_layout.h"

#include <array>
#include <cstdint>
#include <limits>

#include "neuralworld/controller.h"
#include "neuralworld/flora_tuning.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/snapshot.h"
#include "neuralworld/world.h"
#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::ActionCommand;
using nw::ActionKind;
using nw::BodyId;
using nw::CellType;
using nw::Config;
using nw::MoveDir;
using nw::Organism;
using nw::OrganismId;
using nw::Plant;
using nw::PlantId;
using nw::Simulation;

struct FixedController final : nw::Controller {
    explicit FixedController(ActionCommand value) : command(value) {}
    ActionCommand command{};
    nw::ActionCommand decide(const nw::Sensors&,
                             const nw::Organism&) const noexcept override {
        return command;
    }
};

struct SlotController final : nw::Controller {
    std::array<ActionCommand, nw::kMaxOrganisms> commands{};
    nw::ActionCommand decide(const nw::Sensors&,
                             const nw::Organism& self) const noexcept override {
        return commands[self.id.slot];
    }
};

Config make_config() {
    Config config{};
    config.world_width = 32;
    config.world_height = 32;
    config.seed = 7;
    return config;
}

nw::Physiology make_physiology() {
    nw::Physiology physiology{};
    physiology.energy = 50000;
    physiology.max_energy = 100000;
    physiology.health = 100000;
    physiology.max_health = 100000;
    physiology.max_fatigue = 100000;
    physiology.alive = true;
    return physiology;
}

void clear_world(Simulation& simulation) {
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            (void)nw::WorldTestAccess::set_cell(
                world, static_cast<int>(x), static_cast<int>(y),
                CellType::Empty);
        }
    }
}

bool install_organism(Simulation& simulation, std::uint32_t slot, int x,
                      int y) {
    return nw::SimulationTestAccess::install_organism(
        simulation, slot, x, y, make_physiology(), MoveDir::None);
}

bool spawn_probe_plant(Simulation& simulation, PlantId& out) {
    const nw::World& world = simulation.world();
    const std::uint32_t probe = static_cast<std::uint32_t>(
        world.index_of(7, 5));
    return simulation.spawn_plant(0, probe, out).ok();
}

Organism* organism_at(Simulation& simulation, std::uint32_t slot) {
    return nw::SimulationTestAccess::organism_slot(simulation, slot);
}

Plant* plant_at(Simulation& simulation, PlantId id) {
    return &nw::SimulationTestAccess::plant_slot(simulation, id.slot);
}

nw::Milli expected_energy_after_eat(nw::Milli initial,
                                    std::int64_t nutrition) {
    const nw::PhysiologyTuning& tuning = nw::kDefaultPhysiologyTuning;
    std::int64_t energy = static_cast<std::int64_t>(initial) + nutrition -
                          tuning.basal_cost_per_tick -
                          tuning.eat_action_cost;
    if (energy < 0) {
        energy = 0;
    }
    if (energy > nw::kMaxPhysiologyMilli) {
        energy = nw::kMaxPhysiologyMilli;
    }
    return static_cast<nw::Milli>(energy);
}

} // namespace

TEST(plant_eat_formula_priority_and_counter) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_probe_plant(simulation, plant_id));
    Organism* organism = organism_at(simulation, 0);
    Plant* plant = plant_at(simulation, plant_id);
    CHECK(organism != nullptr);
    CHECK(plant != nullptr);
    CHECK_EQ(plant->segments[1].kind, nw::PlantSegmentKind::Stem);
    CHECK_EQ(plant->segments[2].kind, nw::PlantSegmentKind::Leaf);
    const nw::Milli initial_energy = organism->phys.energy;
    const std::int32_t initial_biomass = plant->biomass_milli;
    const std::uint16_t initial_stem = plant->segments[1].remaining_tissue_milli;
    const std::uint16_t initial_leaf = plant->segments[2].remaining_tissue_milli;

    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(organism->uniform_attempt_counter, 1U);
    CHECK_EQ(plant->biomass_milli, initial_biomass - 250);
    CHECK_EQ(plant->segments[1].remaining_tissue_milli,
             static_cast<std::uint16_t>(initial_stem - 250));
    CHECK_EQ(plant->segments[2].remaining_tissue_milli, initial_leaf);
    CHECK_EQ(organism->phys.energy,
             expected_energy_after_eat(initial_energy, 625));
    CHECK_EQ(simulation.world().item_count(), 0U);
}

TEST(plant_eat_uniform_counter_selects_segment_and_wraps) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_probe_plant(simulation, plant_id));
    Organism* organism = organism_at(simulation, 0);
    Plant* plant = plant_at(simulation, plant_id);
    CHECK(organism != nullptr);
    CHECK(plant != nullptr);
    organism->uniform_attempt_counter = 1;
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(plant->segments[1].remaining_tissue_milli, 6000U);
    CHECK_EQ(plant->segments[2].remaining_tissue_milli, 5750U);
    CHECK_EQ(organism->uniform_attempt_counter, 2U);

    Simulation wrap;
    CHECK(Simulation::create(make_config(), wrap).ok());
    clear_world(wrap);
    CHECK(install_organism(wrap, 0, 4, 4));
    PlantId wrap_id{};
    CHECK(spawn_probe_plant(wrap, wrap_id));
    Organism* wrap_organism = organism_at(wrap, 0);
    Plant* wrap_plant = plant_at(wrap, wrap_id);
    CHECK(wrap_organism != nullptr);
    CHECK(wrap_plant != nullptr);
    wrap_organism->uniform_attempt_counter = 0xFFFFFFFFU;
    CHECK(wrap.tick(controller).ok());
    CHECK_EQ(wrap_plant->segments[2].remaining_tissue_milli, 5750U);
    CHECK_EQ(wrap_organism->uniform_attempt_counter, 0U);
}

TEST(plant_eat_no_food_and_zero_bite_increment_once_without_action_cost) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    Organism* organism = organism_at(simulation, 0);
    CHECK(organism != nullptr);
    const nw::Milli initial_energy = organism->phys.energy;
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(organism->uniform_attempt_counter, 1U);
    CHECK_EQ(organism->phys.energy,
             static_cast<nw::Milli>(
                 initial_energy - nw::kDefaultPhysiologyTuning.basal_cost_per_tick));

}

TEST(plant_eat_carried_food_has_priority_over_plant) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_probe_plant(simulation, plant_id));
    Organism* organism = organism_at(simulation, 0);
    Plant* plant = plant_at(simulation, plant_id);
    CHECK(organism != nullptr);
    CHECK(plant != nullptr);
    nw::ItemValue food{};
    food.category = nw::ItemCategory::Food;
    food.kind = nw::ItemKind::TestFood;
    food.quantity = 1;
    food.unit_mass = 10;
    food.unit_nutrition = 1000;
    food.freshness = 1000;
    nw::ItemId item{};
    CHECK(simulation.spawn_item(food, 20, 20, item).ok());
    CHECK(nw::SimulationTestAccess::world_mut(simulation)
              .set_item_carried(item)
              .ok());
    CHECK(organism->inventory.add(item));
    const std::int32_t biomass = plant->biomass_milli;
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(plant->biomass_milli, biomass);
    CHECK_EQ(organism->uniform_attempt_counter, 1U);
    CHECK_EQ(organism->inventory.size(), 0U);
    CHECK(simulation.item(item) == nullptr);
}

TEST(plant_eat_ground_food_priority_over_carried_food) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    Organism* organism = organism_at(simulation, 0);
    CHECK(organism != nullptr);

    nw::ItemValue food{};
    food.category = nw::ItemCategory::Food;
    food.kind = nw::ItemKind::TestFood;
    food.quantity = 1;
    food.unit_mass = 10;
    food.unit_nutrition = 1000;
    food.freshness = 1000;
    nw::ItemId ground{};
    nw::ItemId carried{};
    CHECK(simulation.spawn_item(food, 7, 5, ground).ok());
    CHECK(simulation.spawn_item(food, 20, 20, carried).ok());
    CHECK(nw::SimulationTestAccess::world_mut(simulation)
              .set_item_carried(carried)
              .ok());
    CHECK(organism->inventory.add(carried));
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK(simulation.item(ground) == nullptr);
    CHECK(simulation.item(carried) != nullptr);
    CHECK_EQ(organism->uniform_attempt_counter, 1U);
}

TEST(plant_eat_marks_segment_and_flora_removes_it) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_probe_plant(simulation, plant_id));
    Plant* plant = plant_at(simulation, plant_id);
    CHECK(plant != nullptr);
    plant->segments[1].remaining_tissue_milli = 100;
    plant->segments[2].remaining_tissue_milli = 100;
    plant->biomass_milli = 200;
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(simulation.plant_count(), 0U);
    CHECK_EQ(plant->state, nw::PlantState::Free);
    CHECK(nw::SimulationTestAccess::world_mut(simulation).flora_ref(7, 5) ==
          0xFFFFU);
}

TEST(plant_eat_damage_is_regenerated_by_flora_when_suitable) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_probe_plant(simulation, plant_id));
    Plant* plant = plant_at(simulation, plant_id);
    CHECK(plant != nullptr);
    nw::SimulationTestAccess::set_tick_count(simulation, 500);
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(plant->biomass_milli, 11790);
    CHECK_EQ(plant->segments[1].remaining_tissue_milli, 5790U);
}

TEST(plant_eat_counter_and_energy_are_deterministic) {
    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(), first).ok());
    CHECK(Simulation::create(make_config(), second).ok());
    clear_world(first);
    clear_world(second);
    CHECK(install_organism(first, 0, 4, 4));
    CHECK(install_organism(second, 0, 4, 4));
    PlantId first_plant{};
    PlantId second_plant{};
    CHECK(spawn_probe_plant(first, first_plant));
    CHECK(spawn_probe_plant(second, second_plant));
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(first.tick(controller).ok());
    CHECK(second.tick(controller).ok());
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(first),
             nw::SimulationTestAccess::state_hash_v3(second));
    CHECK_EQ(first.organism(OrganismId{0, 1})->uniform_attempt_counter,
             second.organism(OrganismId{0, 1})->uniform_attempt_counter);
}

TEST(plant_eat_counter_is_in_v3_hash_not_public_v2_hash) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    Organism* organism = organism_at(simulation, 0);
    CHECK(organism != nullptr);
    organism->uniform_attempt_counter = 1;
    const std::uint64_t public_hash = simulation.state_hash();
    const std::uint64_t v3_hash = nw::SimulationTestAccess::state_hash_v3(simulation);
    organism->uniform_attempt_counter = 2;
    CHECK_EQ(simulation.state_hash(), public_hash);
    CHECK_NE(nw::SimulationTestAccess::state_hash_v3(simulation), v3_hash);
}

TEST(plant_eat_inactive_counter_is_rejected) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    simulation.remove_organism(OrganismId{0, 1});
    // Free slot payload is canonical; write a stale counter through the slot
    // object only to verify preflight rejects it.
    nw::SimulationTestAccess::set_organism_counter(simulation, 0, 1);
    FixedController controller{ActionCommand{}};
    CHECK(!simulation.tick(controller).ok());
}

TEST(plant_eat_snapshot_v2_rejects_nonzero_counter) {
    nw::SimulationSessionConfig config{};
    config.config = make_config();
    config.factory = nw::NetworkFactory{};
    config.factory.build = &nw::build_default_network_schema2;
    nw::SimulationSession session;
    CHECK(nw::SimulationSession::create(config, session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    nw::Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    nw::SimulationTestAccess::organism_slot(simulation, id.slot)
        ->uniform_attempt_counter = 1;
    std::uint64_t size = 0;
    CHECK(nw::snapshot_measure_v2(session, size) ==
          nw::SnapshotError::SchemaMismatch);
}

TEST(uniform_counter_lifecycle_and_non_eat_actions) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    Organism* organism = organism_at(simulation, 0);
    CHECK(organism != nullptr);
    CHECK_EQ(organism->uniform_attempt_counter, 0U);
    const OrganismId first_id = organism->id;

    FixedController move{
        ActionCommand{MoveDir::N, ActionKind::Move}};
    CHECK(simulation.tick(move).ok());
    CHECK_EQ(organism->uniform_attempt_counter, 0U);

    organism->uniform_attempt_counter = 7;
    CHECK(simulation.remove_organism(first_id).ok());
    CHECK(install_organism(simulation, 0, 4, 4));
    Organism* replacement = organism_at(simulation, 0);
    CHECK(replacement != nullptr);
    if (replacement != nullptr) {
        CHECK_EQ(replacement->uniform_attempt_counter, 0U);
    }
}

TEST(uniform_counter_retired_is_rejected) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 0, 4, 4));
    nw::SimulationTestAccess::set_organism_counter(simulation, 0, 1);
    nw::SimulationTestAccess::set_state(simulation, 0, 2);
    FixedController controller{ActionCommand{}};
    CHECK(!simulation.tick(controller).ok());
}

TEST(plant_eat_uniform_selection_includes_registry_slot) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_organism(simulation, 1, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_probe_plant(simulation, plant_id));
    Plant* plant = plant_at(simulation, plant_id);
    CHECK(plant != nullptr);
    FixedController controller{
        ActionCommand{MoveDir::E, ActionKind::Eat}};
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(plant->segments[1].remaining_tissue_milli, 6000U);
    CHECK_EQ(plant->segments[2].remaining_tissue_milli, 5750U);
}
