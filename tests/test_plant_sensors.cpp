#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neuralworld/neural_io.h"
#include "neuralworld/plant.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::CellType;
using nw::Config;
using nw::MoveDir;
using nw::Organism;
using nw::Plant;
using nw::PlantId;
using nw::Sensors;
using nw::Simulation;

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

PlantId spawn_plant(Simulation& simulation, int x, int y) {
    PlantId id{};
    const std::uint32_t cell = static_cast<std::uint32_t>(
        simulation.world().index_of(x, y));
    CHECK(simulation.spawn_plant(0, cell, id).ok());
    return id;
}

struct ProbeDirection {
    MoveDir direction;
    int dx;
    int dy;
};

constexpr std::array<ProbeDirection, 8> kProbeDirections{{
    {MoveDir::N, 0, -1},
    {MoveDir::NE, 1, -1},
    {MoveDir::E, 1, 0},
    {MoveDir::SE, 1, 1},
    {MoveDir::S, 0, 1},
    {MoveDir::SW, -1, 1},
    {MoveDir::W, -1, 0},
    {MoveDir::NW, -1, -1},
}};

bool install_actor(Simulation& simulation, std::uint32_t slot, int x, int y) {
    return nw::SimulationTestAccess::install_organism(
        simulation, slot, x, y, make_physiology(), MoveDir::None);
}

bool spawn_edible_at_probe(Simulation& simulation, int probe_x, int probe_y,
                           PlantId& out) {
    const nw::World& world = simulation.world();
    const std::uint32_t probe_cell = static_cast<std::uint32_t>(
        world.index_of(probe_x, probe_y));
    const int offsets[][2] = {{1, 0},  {-1, 0}, {0, 1},  {0, -1},
                              {1, 1},  {1, -1}, {-1, 1}, {-1, -1}};
    for (const auto& offset : offsets) {
        const int ax = probe_x + offset[0];
        const int ay = probe_y + offset[1];
        if (!world.in_bounds(ax, ay) ||
            world.cell(ax, ay) != CellType::Empty ||
            world.body_at(ax, ay, nullptr) ||
            world.item_at(ax, ay, nullptr) ||
            world.flora_ref(ax, ay) != 0xFFFFU) {
            continue;
        }
        PlantId candidate{};
        const std::uint32_t anchor = static_cast<std::uint32_t>(
            world.index_of(ax, ay));
        if (!simulation.spawn_plant(0, anchor, candidate).ok()) {
            continue;
        }
        const Plant* plant = simulation.plant(candidate);
        if (plant != nullptr) {
            for (std::uint8_t i = 0; i < plant->segment_count; ++i) {
                if (plant->segments[i].cell_index == probe_cell &&
                    plant->segments[i].kind != nw::PlantSegmentKind::Root) {
                    out = candidate;
                    return true;
                }
            }
        }
        CHECK(simulation.remove_plant(candidate).ok());
    }
    return false;
}

Sensors gather_flora_sensors(Simulation& simulation, std::uint32_t slot) {
    Sensors sensors{};
    const Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, slot);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(nw::gather_sensors(simulation, *organism, sensors,
                                 simulation.physiology_tuning()));
    }
    return sensors;
}

} // namespace

TEST(plant_sensors_root_present_but_not_edible) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_actor(simulation, 0, 4, 4));
    const PlantId plant_id = spawn_plant(simulation, 7, 5);
    Plant* plant = &nw::SimulationTestAccess::plant_slot(simulation, plant_id.slot);
    CHECK(plant != nullptr);
    CHECK_EQ(plant->segments[0].kind, nw::PlantSegmentKind::Root);
    const Sensors sensors = gather_flora_sensors(simulation, 0);
    CHECK_EQ(sensors.plant_present[2], 1U);
    CHECK_EQ(sensors.plant_edible[2], 0U);
}

TEST(plant_sensors_stem_and_leaf_are_edible) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_actor(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_edible_at_probe(simulation, 7, 5, plant_id));
    const Plant* plant = simulation.plant(plant_id);
    CHECK(plant != nullptr);
    if (plant == nullptr) {
        return;
    }
    const Sensors sensors = gather_flora_sensors(simulation, 0);
    CHECK_EQ(sensors.plant_present[2], 1U);
    CHECK_EQ(sensors.plant_edible[2], 255U);

    Plant& mutable_plant = nw::SimulationTestAccess::plant_slot(
        simulation, plant_id.slot);
    std::uint8_t edible_index = 0;
    for (std::uint8_t i = 0; i < mutable_plant.segment_count; ++i) {
        if (mutable_plant.segments[i].cell_index ==
            simulation.world().index_of(7, 5) &&
            mutable_plant.segments[i].kind != nw::PlantSegmentKind::Root) {
            edible_index = i;
            break;
        }
    }
    mutable_plant.segments[edible_index].remaining_tissue_milli = 3000;
    const Sensors partial = gather_flora_sensors(simulation, 0);
    CHECK_EQ(partial.plant_present[2], 1U);
    CHECK_EQ(partial.plant_edible[2], 128U);

    mutable_plant.segments[edible_index].remaining_tissue_milli = 0;
    const Sensors zero = gather_flora_sensors(simulation, 0);
    CHECK_EQ(zero.plant_present[2], 1U);
    CHECK_EQ(zero.plant_edible[2], 0U);
}

TEST(plant_sensors_no_plant_and_dead_plant_are_zero) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(), MoveDir::None));
    const Sensors no_plant = gather_flora_sensors(simulation, 0);
    for (std::size_t i = 0; i < 8; ++i) {
        CHECK_EQ(no_plant.plant_present[i], 0U);
        CHECK_EQ(no_plant.plant_edible[i], 0U);
    }

    Simulation dead;
    CHECK(Simulation::create(make_config(), dead).ok());
    clear_world(dead);
    CHECK(install_actor(dead, 0, 4, 4));
    const PlantId plant_id = spawn_plant(dead, 7, 5);
    Plant* plant = &nw::SimulationTestAccess::plant_slot(dead, plant_id.slot);
    CHECK(plant != nullptr);
    CHECK(dead.remove_plant(plant_id).ok());
    const Sensors sensors = gather_flora_sensors(dead, 0);
    CHECK_EQ(sensors.plant_present[2], 0U);
    CHECK_EQ(sensors.plant_edible[2], 0U);
}

TEST(plant_sensors_stale_and_invalid_refs_are_ignored) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(nw::SimulationTestAccess::install_organism(
        simulation, 0, 4, 4, make_physiology(), MoveDir::None));
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_overlay_ref(
        world, static_cast<std::size_t>(world.index_of(7, 5)), 0x0100U);
    CHECK(nw::WorldTestAccess::set_cell(world, 7, 5, CellType::Empty));
    const Sensors reserved = gather_flora_sensors(simulation, 0);
    CHECK_EQ(reserved.plant_present[2], 0U);
    CHECK_EQ(reserved.plant_edible[2], 0U);

    nw::WorldTestAccess::set_overlay_ref(
        world, static_cast<std::size_t>(world.index_of(7, 5)), 0x00F8U);
    const Sensors stale = gather_flora_sensors(simulation, 0);
    CHECK_EQ(stale.plant_present[2], 0U);
    CHECK_EQ(stale.plant_edible[2], 0U);
}

TEST(plant_sensors_all_directions_match_probe_cells) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_actor(simulation, 0, 4, 4));
    const PlantId plant_id = spawn_plant(simulation, 7, 5);
    CHECK(simulation.plant(plant_id) != nullptr);
    const Sensors sensors = gather_flora_sensors(simulation, 0);
    const nw::World& world = simulation.world();
    bool found_plant = false;
    for (std::size_t i = 0; i < kProbeDirections.size(); ++i) {
        const ProbeDirection& direction = kProbeDirections[i];
        const int x = 5 + 2 * direction.dx;
        const int y = 5 + 2 * direction.dy;
        bool has_plant = false;
        if (world.in_bounds(x, y)) {
            has_plant = simulation.plant_at_cell(
                static_cast<std::uint32_t>(world.index_of(x, y))) != nullptr;
        }
        CHECK_EQ(sensors.plant_present[i], has_plant ? 1U : 0U);
        found_plant = found_plant || has_plant;
    }
    CHECK(found_plant);
}

TEST(plant_sensors_old_overload_leaves_plant_channels_zero) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_actor(simulation, 0, 4, 4));
    const PlantId plant_id = spawn_plant(simulation, 7, 5);
    CHECK(simulation.plant(plant_id) != nullptr);
    const Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, 0);
    CHECK(organism != nullptr);
    Sensors sensors{};
    sensors.plant_present.fill(1);
    sensors.plant_edible.fill(255);
    CHECK(nw::gather_sensors(simulation.world(), *organism, sensors,
                             simulation.physiology_tuning()));
    for (std::size_t i = 0; i < 8; ++i) {
        CHECK_EQ(sensors.plant_present[i], 0U);
        CHECK_EQ(sensors.plant_edible[i], 0U);
    }
}

TEST(plant_sensors_zero_biomass_and_zero_species_capacity) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_actor(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_edible_at_probe(simulation, 7, 5, plant_id));
    Plant& plant =
        nw::SimulationTestAccess::plant_slot(simulation, plant_id.slot);
    plant.biomass_milli = 0;
    Sensors zero_biomass = gather_flora_sensors(simulation, 0);
    CHECK_EQ(zero_biomass.plant_present[2], 1U);
    CHECK_EQ(zero_biomass.plant_edible[2], 0U);

    nw::FloraTuning tuning = nw::kDefaultFloraTuning;
    tuning.species[0].max_segment_tissue_milli = 0;
    nw::SimulationTestAccess::set_flora_tuning(simulation, tuning);
    Sensors zero_capacity = gather_flora_sensors(simulation, 0);
    CHECK_EQ(zero_capacity.plant_present[2], 1U);
    CHECK_EQ(zero_capacity.plant_edible[2], 0U);
}

TEST(plant_sensors_reads_are_deterministic) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    clear_world(simulation);
    CHECK(install_actor(simulation, 0, 4, 4));
    PlantId plant_id{};
    CHECK(spawn_edible_at_probe(simulation, 7, 5, plant_id));
    const Sensors first = gather_flora_sensors(simulation, 0);
    const Sensors second = gather_flora_sensors(simulation, 0);
    for (std::size_t i = 0; i < 8; ++i) {
        CHECK_EQ(first.plant_present[i], second.plant_present[i]);
        CHECK_EQ(first.plant_edible[i], second.plant_edible[i]);
    }
}

TEST(plant_sensors_neural_encoding_boundaries) {
    Sensors sensors{};
    sensors.plant_present[0] = 1;
    sensors.plant_edible[0] = 0;
    sensors.plant_present[1] = 0;
    sensors.plant_edible[1] = 255;
    sensors.plant_edible[2] = 128;
    nw::NeuralInputs inputs{};
    nw::encode_sensors(sensors, inputs);
    CHECK_EQ(inputs.values[64], 256);
    CHECK_EQ(inputs.values[72], 0);
    CHECK_EQ(inputs.values[65], 0);
    CHECK_EQ(inputs.values[73], 256);
    CHECK_EQ(inputs.values[74], 129);
}

TEST(plant_sensors_schema_counts_are_unchanged) {
    nw::Network network;
    network.set_schema_versions(1, 1);
    CHECK_EQ(network.input_channel_count(), 40U);
    network.set_schema_versions(2, 2);
    CHECK_EQ(network.input_channel_count(), 64U);
    network.set_schema_versions(3, 3);
    CHECK_EQ(network.input_channel_count(), 80U);
}
