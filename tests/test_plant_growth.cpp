#include "test_framework.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

#include "neuralworld/controller.h"
#include "neuralworld/environment_tuning.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::CellType;
using nw::Config;
using nw::Environment;
using nw::FloraSpeciesTuning;
using nw::FloraTuning;
using nw::Plant;
using nw::PlantId;
using nw::PlantSegmentKind;
using nw::Simulation;

Config make_config(std::uint64_t seed = 7, std::uint32_t width = 32,
                   std::uint32_t height = 32) {
    Config config{};
    config.seed = seed;
    config.world_width = width;
    config.world_height = height;
    return config;
}

Environment suitable_environment() {
    Environment environment{};
    environment.day_phase = 0;
    environment.temperature_milli = 18000;
    environment.humidity_milli = 550;
    environment.precipitation_milli = 0;
    return environment;
}

Environment unsuitable_environment() {
    Environment environment = suitable_environment();
    environment.temperature_milli = 13000;
    environment.humidity_milli = 400;
    return environment;
}

bool find_anchor_cell(const Simulation& simulation, std::uint32_t& out) {
    const nw::World& world = simulation.world();
    for (std::int32_t y = 1;
         y + 1 < static_cast<std::int32_t>(world.height()); ++y) {
        for (std::int32_t x = 1;
             x + 1 < static_cast<std::int32_t>(world.width()); ++x) {
            if (world.cell(x, y) != CellType::Empty ||
                world.body_at(x, y, nullptr) ||
                world.item_at(x, y, nullptr) ||
                world.flora_ref(x, y) != 0xFFFFU) {
                continue;
            }
            out = static_cast<std::uint32_t>(world.index_of(x, y));
            return true;
        }
    }
    return false;
}

PlantId spawn(Simulation& simulation, std::uint8_t species) {
    std::uint32_t anchor = 0;
    CHECK(find_anchor_cell(simulation, anchor));
    PlantId id{};
    CHECK(simulation.spawn_plant(species, anchor, id).ok());
    return id;
}

void run_flora(Simulation& simulation, const Environment& environment) {
    CHECK(nw::SimulationTestAccess::run_flora(simulation, environment).ok());
}

std::uint64_t tissue_sum(const Plant& plant) {
    std::uint64_t sum = 0;
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        sum += plant.segments[i].remaining_tissue_milli;
    }
    return sum;
}

std::uint16_t ref_at(const Simulation& simulation, std::uint32_t cell) {
    return simulation.world().flora_ref(
        static_cast<int>(cell % simulation.world().width()),
        static_cast<int>(cell / simulation.world().width()));
}

struct NoopController final : nw::Controller {
    nw::ActionCommand decide(const nw::Sensors&,
                             const nw::Organism&) const noexcept override {
        return nw::ActionCommand{};
    }
};

} // namespace

TEST(flora_age_increments_with_suitability) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    CHECK_EQ(plant.age_ticks, 0U);

    run_flora(simulation, suitable_environment());
    CHECK_EQ(plant.age_ticks, 1U);
    CHECK_EQ(plant.biomass_milli, 12008);

    run_flora(simulation, unsuitable_environment());
    CHECK_EQ(plant.age_ticks, 2U);
    CHECK_EQ(plant.biomass_milli, 12008);

    plant.age_ticks = std::numeric_limits<std::uint32_t>::max();
    run_flora(simulation, suitable_environment());
    CHECK_EQ(plant.age_ticks, std::numeric_limits<std::uint32_t>::max());
}

TEST(flora_zero_tissue_compaction_preserves_overlay) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 1);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    const std::uint32_t removed_cell = plant.segments[2].cell_index;
    const std::uint32_t shifted_cell = plant.segments[3].cell_index;
    const std::uint32_t generation = plant.generation;

    plant.segments[2].remaining_tissue_milli = 0;
    run_flora(simulation, unsuitable_environment());

    CHECK_EQ(plant.segment_count, 3U);
    CHECK_EQ(plant.segments[0].kind, PlantSegmentKind::Root);
    CHECK_EQ(plant.segments[1].kind, PlantSegmentKind::Stem);
    CHECK_EQ(plant.segments[2].kind, PlantSegmentKind::Leaf);
    CHECK_EQ(plant.segments[2].cell_index, shifted_cell);
    CHECK_EQ(ref_at(simulation, removed_cell), 0xFFFFU);
    CHECK_EQ(ref_at(simulation, plant.segments[0].cell_index),
             static_cast<std::uint16_t>(id.slot * 8U));
    CHECK_EQ(ref_at(simulation, plant.segments[1].cell_index),
             static_cast<std::uint16_t>(id.slot * 8U + 1U));
    CHECK_EQ(ref_at(simulation, plant.segments[2].cell_index),
             static_cast<std::uint16_t>(id.slot * 8U + 2U));
    CHECK_EQ(plant.generation, generation);
}

TEST(flora_death_clears_overlay_and_allows_slot_reuse) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    const std::uint32_t old_generation = plant.generation;
    std::uint32_t cells[3] = {plant.segments[0].cell_index,
                              plant.segments[1].cell_index,
                              plant.segments[2].cell_index};

    plant.age_ticks = 40;
    plant.segments[1].remaining_tissue_milli = 0;
    run_flora(simulation, unsuitable_environment());

    CHECK_EQ(simulation.plant_count(), 0U);
    CHECK_EQ(plant.state, nw::PlantState::Free);
    CHECK_EQ(plant.age_ticks, 0U);
    for (std::uint32_t i = 0; i < 3; ++i) {
        CHECK_EQ(ref_at(simulation, cells[i]), 0xFFFFU);
    }

    const PlantId reused = spawn(simulation, 0);
    CHECK_EQ(reused.slot, id.slot);
    CHECK(reused.generation > old_generation);
    Plant& replacement =
        nw::SimulationTestAccess::plant_slot(simulation, reused.slot);
    CHECK_EQ(replacement.state, nw::PlantState::Active);
    CHECK_EQ(replacement.age_ticks, 0U);
    for (std::uint8_t i = 0; i < replacement.segment_count; ++i) {
        CHECK_EQ(ref_at(simulation, replacement.segments[i].cell_index),
                 static_cast<std::uint16_t>(reused.slot * 8U + i));
    }
    run_flora(simulation, unsuitable_environment());
    CHECK_EQ(replacement.age_ticks, 1U);
}

TEST(flora_death_without_root_or_stem) {
    Simulation no_root;
    CHECK(Simulation::create(make_config(7), no_root).ok());
    const PlantId root_id = spawn(no_root, 0);
    Plant& root_plant =
        nw::SimulationTestAccess::plant_slot(no_root, root_id.slot);
    root_plant.segments[0].kind = PlantSegmentKind::Leaf;
    root_plant.segments[0].remaining_tissue_milli = 1;
    run_flora(no_root, unsuitable_environment());
    CHECK_EQ(no_root.plant_count(), 0U);

    Simulation no_stem;
    CHECK(Simulation::create(make_config(7), no_stem).ok());
    const PlantId stem_id = spawn(no_stem, 0);
    Plant& stem_plant =
        nw::SimulationTestAccess::plant_slot(no_stem, stem_id.slot);
    stem_plant.segments[1].remaining_tissue_milli = 0;
    run_flora(no_stem, unsuitable_environment());
    CHECK_EQ(no_stem.plant_count(), 0U);
}

TEST(flora_regeneration_priority_and_limits) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    plant.segments[1].remaining_tissue_milli = 5900;
    plant.segments[2].remaining_tissue_milli = 5900;

    run_flora(simulation, suitable_environment());
    CHECK_EQ(plant.segments[1].remaining_tissue_milli, 5940U);
    CHECK_EQ(plant.segments[2].remaining_tissue_milli, 5900U);
    CHECK_EQ(plant.biomass_milli, 12040);
    CHECK_EQ(plant.segment_count, 3U);
    CHECK_EQ(plant.age_ticks, 1U);

    Simulation full;
    CHECK(Simulation::create(make_config(), full).ok());
    const PlantId full_id = spawn(full, 0);
    Plant& full_plant = nw::SimulationTestAccess::plant_slot(full, full_id.slot);
    full_plant.segments[1].remaining_tissue_milli = 5990;
    full_plant.segments[2].remaining_tissue_milli = 5990;
    run_flora(full, suitable_environment());
    CHECK_EQ(full_plant.segments[1].remaining_tissue_milli, 6000U);
    CHECK_EQ(full_plant.segments[2].remaining_tissue_milli, 6000U);
    CHECK_EQ(full_plant.biomass_milli, 12020);
    CHECK_EQ(full_plant.segment_count, 3U);
}

TEST(flora_regeneration_blocks_growth_with_zero_rate_and_headroom) {
    Simulation zero_rate;
    CHECK(Simulation::create(make_config(), zero_rate).ok());
    FloraTuning tuning = nw::kDefaultFloraTuning;
    tuning.species[0].regen_rate_milli = 0;
    nw::SimulationTestAccess::set_flora_tuning(zero_rate, tuning);
    const PlantId id = spawn(zero_rate, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(zero_rate, id.slot);
    plant.segments[1].remaining_tissue_milli = 5990;
    run_flora(zero_rate, suitable_environment());
    CHECK_EQ(plant.segments[1].remaining_tissue_milli, 5990U);
    CHECK_EQ(plant.biomass_milli, 12000);
    CHECK_EQ(plant.segment_count, 3U);
    CHECK_EQ(plant.age_ticks, 1U);

    Simulation no_headroom;
    CHECK(Simulation::create(make_config(), no_headroom).ok());
    const PlantId headroom_id = spawn(no_headroom, 0);
    Plant& headroom_plant =
        nw::SimulationTestAccess::plant_slot(no_headroom, headroom_id.slot);
    headroom_plant.biomass_milli = 24000;
    headroom_plant.segments[1].remaining_tissue_milli = 5990;
    run_flora(no_headroom, suitable_environment());
    CHECK_EQ(headroom_plant.segments[1].remaining_tissue_milli, 5990U);
    CHECK_EQ(headroom_plant.biomass_milli, 24000);
    CHECK_EQ(headroom_plant.segment_count, 3U);
}

TEST(flora_growth_reserve_and_segment_type) {
    Simulation a_sim;
    CHECK(Simulation::create(make_config(), a_sim).ok());
    const PlantId a_id = spawn(a_sim, 0);
    Plant& a = nw::SimulationTestAccess::plant_slot(a_sim, a_id.slot);
    a.biomass_milli = 12000;
    run_flora(a_sim, suitable_environment());
    CHECK_EQ(a.biomass_milli, 12008);
    CHECK_EQ(a.segment_count, 3U);
    CHECK_EQ(tissue_sum(a), 12000U);

    a.biomass_milli = 24000;
    run_flora(a_sim, suitable_environment());
    CHECK_EQ(a.segment_count, 4U);
    CHECK_EQ(a.segments[3].kind, PlantSegmentKind::Leaf);
    CHECK_EQ(a.segments[3].remaining_tissue_milli, 6000U);
    CHECK_EQ(a.biomass_milli, 24000);
    CHECK_EQ(tissue_sum(a), 18000U);

    Simulation b_sim;
    CHECK(Simulation::create(make_config(), b_sim).ok());
    const PlantId b_id = spawn(b_sim, 1);
    Plant& b = nw::SimulationTestAccess::plant_slot(b_sim, b_id.slot);
    b.biomass_milli = 63000;
    run_flora(b_sim, suitable_environment());
    CHECK_EQ(b.segment_count, 5U);
    CHECK_EQ(b.segments[4].kind, PlantSegmentKind::Stem);
    CHECK_EQ(b.segments[4].remaining_tissue_milli, 9000U);
    CHECK_EQ(b.biomass_milli, 63000);
}

TEST(flora_growth_no_free_cell_preserves_reserve) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    plant.biomass_milli = 24000;
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        int x = 0;
        int y = 0;
        world.coords_of(plant.segments[i].cell_index, x, y);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) {
                    continue;
                }
                nw::WorldTestAccess::set_cell(world, x + dx, y + dy,
                                              CellType::Soil);
            }
        }
    }
    run_flora(simulation, suitable_environment());
    CHECK_EQ(plant.segment_count, 3U);
    CHECK_EQ(plant.biomass_milli, 24000);
    CHECK_EQ(tissue_sum(plant), 12000U);
}

TEST(flora_growth_segment_cap_and_determinism) {
    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(), first).ok());
    CHECK(Simulation::create(make_config(), second).ok());
    const PlantId first_id = spawn(first, 1);
    const PlantId second_id = spawn(second, 1);
    Plant& a = nw::SimulationTestAccess::plant_slot(first, first_id.slot);
    Plant& b = nw::SimulationTestAccess::plant_slot(second, second_id.slot);
    a.biomass_milli = 63000;
    b.biomass_milli = 63000;

    for (int i = 0; i < 5; ++i) {
        run_flora(first, suitable_environment());
        run_flora(second, suitable_environment());
    }
    CHECK_EQ(a.segment_count, 8U);
    CHECK_EQ(b.segment_count, 8U);
    CHECK_EQ(a.biomass_milli, 63000);
    CHECK_EQ(b.biomass_milli, 63000);
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(first),
             nw::SimulationTestAccess::state_hash_v3(second));
    CHECK_EQ(a.age_ticks, 5U);
    CHECK_EQ(b.age_ticks, 5U);
}

TEST(flora_stabilize_after_occupancy_change) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    const std::uint32_t removed = plant.segments[2].cell_index;
    int x = 0;
    int y = 0;
    world.coords_of(removed, x, y);
    nw::WorldTestAccess::set_cell(world, x, y - 1, CellType::Soil);
    nw::WorldTestAccess::set_cell(world, x, y - 2, CellType::Empty);
    plant.segments[2].remaining_tissue_milli = 0;
    run_flora(simulation, unsuitable_environment());
    CHECK_EQ(ref_at(simulation, removed), 0xFFFFU);
    CHECK_EQ(world.cell(x, y - 1), CellType::Empty);
}

TEST(flora_unsuitable_environment_blocks_regeneration) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    plant.segments[1].remaining_tissue_milli = 5990;
    plant.segments[2].remaining_tissue_milli = 1;
    run_flora(simulation, unsuitable_environment());
    CHECK_EQ(plant.segments[1].remaining_tissue_milli, 5990U);
    CHECK_EQ(plant.segment_count, 3U);
    CHECK_EQ(plant.biomass_milli, 12000);
    CHECK_EQ(plant.age_ticks, 1U);
}

TEST(flora_tick_uses_current_environment_and_ages) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    nw::SimulationTestAccess::set_tick_count(simulation, 500);
    NoopController controller;
    CHECK(simulation.tick(controller).ok());
    CHECK_EQ(simulation.tick_count(), 501U);
    CHECK_EQ(plant.age_ticks, 1U);
    CHECK_EQ(plant.biomass_milli, 12008);
}

TEST(flora_growth_candidate_order_is_ascending) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const PlantId id = spawn(simulation, 0);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    plant.biomass_milli = 24000;
    const nw::World& world = simulation.world();
    std::array<std::uint32_t, 64> candidates{};
    std::size_t count = 0;
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        int x = 0;
        int y = 0;
        world.coords_of(plant.segments[i].cell_index, x, y);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) {
                    continue;
                }
                if (!world.in_bounds(x + dx, y + dy)) {
                    continue;
                }
                const std::uint32_t cell = static_cast<std::uint32_t>(
                    world.index_of(x + dx, y + dy));
                bool duplicate = false;
                for (std::size_t j = 0; j < count; ++j) {
                    if (candidates[j] == cell) {
                        duplicate = true;
                        break;
                    }
                }
                if (!duplicate) {
                    candidates[count++] = cell;
                }
            }
        }
    }
    std::sort(candidates.begin(), candidates.begin() + count);
    std::uint32_t expected = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t cell = candidates[i];
        if (i != 0 && cell == candidates[i - 1]) {
            continue;
        }
        bool own = false;
        for (std::uint8_t j = 0; j < plant.segment_count; ++j) {
            if (plant.segments[j].cell_index == cell) {
                own = true;
                break;
            }
        }
        int x = 0;
        int y = 0;
        world.coords_of(cell, x, y);
        if (!own && world.cell(x, y) == CellType::Empty &&
            !world.body_at(x, y, nullptr) &&
            !world.item_at(x, y, nullptr) &&
            world.flora_ref(x, y) == 0xFFFFU) {
            expected = cell;
            break;
        }
    }
    CHECK(expected != 0xFFFFFFFFU);
    run_flora(simulation, suitable_environment());
    CHECK_EQ(plant.segment_count, 4U);
    CHECK_EQ(plant.segments[3].cell_index, expected);
}
