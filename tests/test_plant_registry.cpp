#include "test_framework.h"

#include "snapshot_v2_layout.h"

#include <array>
#include <cstdint>
#include <cstdlib>

#include "neuralworld/controller.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/snapshot.h"
#include "simulation_test_access.h"
#include "world_test_access.h"

namespace {

using nw::ActionCommand;
using nw::CellType;
using nw::Config;
using nw::Controller;
using nw::Organism;
using nw::Plant;
using nw::PlantId;
using nw::PlantSegment;
using nw::PlantSegmentKind;
using nw::PlantState;
using nw::Simulation;
using nw::Status;

struct NoopController final : Controller {
    ActionCommand decide(const nw::Sensors&,
                         const Organism&) const noexcept override {
        return ActionCommand{};
    }
};

Config make_config(std::uint32_t width = 32, std::uint32_t height = 32,
                   std::uint64_t seed = 7) {
    Config config{};
    config.world_width = width;
    config.world_height = height;
    config.seed = seed;
    return config;
}

bool find_anchor_cell(const Simulation& simulation, std::uint32_t& out) {
    const nw::World& world = simulation.world();
    if (world.width() == 0 || world.height() == 0) {
        return false;
    }
    for (std::int32_t y = 1; y + 1 < static_cast<std::int32_t>(world.height());
         ++y) {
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

void spawn_a(Simulation& simulation, PlantId& id) {
    std::uint32_t anchor = 0;
    CHECK(find_anchor_cell(simulation, anchor));
    CHECK(simulation.spawn_plant(0, anchor, id).ok());
}

bool same_plant(const Plant& a, const Plant& b) {
    if (a.state != b.state || a.generation != b.generation ||
        a.species != b.species || a.flags != b.flags ||
        a.age_ticks != b.age_ticks || a.biomass_milli != b.biomass_milli ||
        a.max_biomass_milli != b.max_biomass_milli ||
        a.segment_count != b.segment_count) {
        return false;
    }
    for (std::uint8_t i = 0; i < a.segment_count; ++i) {
        const PlantSegment& sa = a.segments[i];
        const PlantSegment& sb = b.segments[i];
        if (sa.cell_index != sb.cell_index || sa.kind != sb.kind ||
            sa.flags != sb.flags ||
            sa.remaining_tissue_milli != sb.remaining_tissue_milli) {
            return false;
        }
    }
    return true;
}

bool same_overlay(const nw::World& a, const nw::World& b) {
    if (a.width() != b.width() || a.height() != b.height()) {
        return false;
    }
    for (std::uint32_t y = 0; y < a.height(); ++y) {
        for (std::uint32_t x = 0; x < a.width(); ++x) {
            if (a.flora_ref(static_cast<int>(x), static_cast<int>(y)) !=
                b.flora_ref(static_cast<int>(x), static_cast<int>(y))) {
                return false;
            }
        }
    }
    return true;
}

bool cell_is_clean(const nw::World& world, std::uint32_t cell) {
    if (cell >= world.cell_count()) {
        return false;
    }
    int x = 0;
    int y = 0;
    world.coords_of(cell, x, y);
    return world.cell(x, y) == CellType::Empty &&
           !world.body_at(x, y, nullptr) &&
           !world.item_at(x, y, nullptr) &&
           world.flora_ref(x, y) == 0xFFFFU;
}

int cell_chebyshev_distance(const nw::World& world, std::uint32_t a,
                            std::uint32_t b) {
    int ax = 0;
    int ay = 0;
    int bx = 0;
    int by = 0;
    world.coords_of(a, ax, ay);
    world.coords_of(b, bx, by);
    const int dx = std::abs(ax - bx);
    const int dy = std::abs(ay - by);
    return dx > dy ? dx : dy;
}

bool cell_is_far_from_plant(const nw::World& world, const Plant& plant,
                            std::uint32_t cell, int min_distance) {
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        if (cell_chebyshev_distance(world, cell,
                                    plant.segments[i].cell_index) <
            min_distance) {
            return false;
        }
    }
    return true;
}

bool find_clean_cell_far(const Simulation& simulation, const Plant& plant,
                         std::uint32_t avoid, int min_distance,
                         std::uint32_t& out) {
    const nw::World& world = simulation.world();
    for (std::uint32_t cell = 0; cell < world.cell_count(); ++cell) {
        if (cell == avoid || !cell_is_clean(world, cell) ||
            !cell_is_far_from_plant(world, plant, cell, min_distance) ||
            cell_chebyshev_distance(world, cell, avoid) < min_distance) {
            continue;
        }
        out = cell;
        return true;
    }
    return false;
}

bool find_spawnable_anchor(Simulation& simulation, const Plant& plant,
                           std::uint32_t& out) {
    const nw::World& world = simulation.world();
    for (std::uint32_t cell = 0; cell < world.cell_count(); ++cell) {
        if (!cell_is_clean(world, cell) ||
            !cell_is_far_from_plant(world, plant, cell, 3)) {
            continue;
        }
        PlantId probe{};
        if (!simulation.spawn_plant(0, cell, probe).ok()) {
            continue;
        }
        if (!simulation.remove_plant(probe).ok()) {
            return false;
        }
        if (!cell_is_clean(simulation.world(), cell)) {
            continue;
        }
        out = cell;
        return true;
    }
    return false;
}

} // namespace

TEST(plant_overlay_sentinel_and_encoding) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    for (std::uint32_t y = 0; y < simulation.world().height(); ++y) {
        for (std::uint32_t x = 0; x < simulation.world().width(); ++x) {
            CHECK_EQ(simulation.world().flora_ref(static_cast<int>(x),
                                                  static_cast<int>(y)),
                     0xFFFFU);
        }
    }

    PlantId id{};
    spawn_a(simulation, id);
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) {
        return;
    }
    CHECK_EQ(simulation.plant_count(), 1U);
    CHECK_EQ(plant->state, PlantState::Active);
    CHECK_EQ(plant->species, 0);
    CHECK_EQ(plant->segment_count, 3);
    CHECK_EQ(plant->segments[0].kind, PlantSegmentKind::Root);
    CHECK_EQ(plant->segments[1].kind, PlantSegmentKind::Stem);
    CHECK_EQ(plant->segments[2].kind, PlantSegmentKind::Leaf);
    CHECK_EQ(plant->segments[0].remaining_tissue_milli, 0);
    CHECK_EQ(plant->segments[1].remaining_tissue_milli, 6000);
    CHECK_EQ(plant->segments[2].remaining_tissue_milli, 6000);
    CHECK_EQ(plant->biomass_milli, 12000);
    CHECK_EQ(plant->max_biomass_milli, 24000);

    for (std::uint8_t i = 0; i < plant->segment_count; ++i) {
        const PlantSegment& segment = plant->segments[i];
        int x = 0;
        int y = 0;
        simulation.world().coords_of(segment.cell_index, x, y);
        CHECK_EQ(simulation.world().flora_ref(x, y),
                 static_cast<std::uint16_t>(id.slot * 8U + i));
        CHECK(simulation.plant_at_cell(segment.cell_index) == plant);
    }
}

TEST(plant_species_b_structure) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    std::uint32_t anchor = 0;
    CHECK(find_anchor_cell(simulation, anchor));
    PlantId id{};
    CHECK(simulation.spawn_plant(1, anchor, id).ok());
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) return;
    CHECK_EQ(plant->species, 1);
    CHECK_EQ(plant->segment_count, 4);
    CHECK_EQ(plant->segments[0].kind, PlantSegmentKind::Root);
    CHECK_EQ(plant->segments[1].kind, PlantSegmentKind::Stem);
    CHECK_EQ(plant->segments[2].kind, PlantSegmentKind::Leaf);
    CHECK_EQ(plant->segments[3].kind, PlantSegmentKind::Leaf);
    CHECK_EQ(plant->segments[1].remaining_tissue_milli, 9000);
    CHECK_EQ(plant->segments[2].remaining_tissue_milli, 9000);
    CHECK_EQ(plant->segments[3].remaining_tissue_milli, 9000);
    CHECK_EQ(plant->biomass_milli, 27000);
    CHECK_EQ(plant->max_biomass_milli, 63000);
}

TEST(plant_spawn_is_deterministic) {
    Simulation first;
    Simulation second;
    CHECK(Simulation::create(make_config(), first).ok());
    CHECK(Simulation::create(make_config(), second).ok());
    std::uint32_t a = 0;
    std::uint32_t b = 0;
    CHECK(find_anchor_cell(first, a));
    CHECK(find_anchor_cell(second, b));
    CHECK_EQ(a, b);
    PlantId ia{};
    PlantId ib{};
    CHECK(first.spawn_plant(1, a, ia).ok());
    CHECK(second.spawn_plant(1, b, ib).ok());
    CHECK_EQ(ia.slot, ib.slot);
    CHECK_EQ(ia.generation, ib.generation);
    CHECK(same_plant(*first.plant(ia), *second.plant(ib)));
    CHECK(same_overlay(first.world(), second.world()));
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(first),
             nw::SimulationTestAccess::state_hash_v3(second));
}

TEST(plant_atomic_spawn_failure_and_remove_cleanup) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId first{};
    spawn_a(simulation, first);
    const Plant before = *simulation.plant(first);
    const std::uint64_t v3_before =
        nw::SimulationTestAccess::state_hash_v3(simulation);
    PlantId failed{};
    CHECK(simulation.spawn_plant(0, before.segments[0].cell_index, failed)
              .code == nw::ErrorCode::PlacementFailed);
    CHECK_EQ(simulation.plant_count(), 1U);
    CHECK(same_plant(before, *simulation.plant(first)));
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(simulation), v3_before);

    CHECK(simulation.remove_plant(first).ok());
    CHECK_EQ(simulation.plant_count(), 0U);
    for (std::uint8_t i = 0; i < before.segment_count; ++i) {
        int x = 0;
        int y = 0;
        simulation.world().coords_of(before.segments[i].cell_index, x, y);
        CHECK_EQ(simulation.world().flora_ref(x, y), 0xFFFFU);
    }

    PlantId reused{};
    std::uint32_t anchor = 0;
    CHECK(find_anchor_cell(simulation, anchor));
    CHECK(simulation.spawn_plant(0, anchor, reused).ok());
    CHECK_EQ(reused.slot, first.slot);
    CHECK_EQ(reused.generation, first.generation + 1U);
    const Plant* reused_plant = simulation.plant(reused);
    CHECK(reused_plant != nullptr);
    if (reused_plant != nullptr) {
        CHECK(simulation.plant_at_cell(reused_plant->segments[0].cell_index) ==
              reused_plant);
    }
}

TEST(plant_body_and_item_placement_blocked) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) return;
    int x = 0;
    int y = 0;
    simulation.world().coords_of(plant->segments[0].cell_index, x, y);
    CHECK(!simulation.world().can_place_body(nw::Body{x, y, 1, 1}));
    CHECK(!simulation.world().can_place_item(x, y));
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(world.move_soil(x, y, x, y).code == nw::ErrorCode::InvalidArgument);
}

TEST(plant_preflight_rejects_stale_and_invalid_overlay) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) return;
    const std::uint32_t cell = plant->segments[0].cell_index;
    nw::WorldTestAccess::set_overlay_ref(world, cell, 0xFFFFU);
    const std::uint64_t hash_before =
        nw::SimulationTestAccess::state_hash_v3(simulation);
    NoopController controller;
    CHECK(!simulation.tick(controller).ok());
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(simulation), hash_before);
}

TEST(plant_preflight_rejects_invalid_registry) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    plant.segments[0].kind = PlantSegmentKind::Leaf;
    NoopController controller;
    CHECK(!simulation.tick(controller).ok());
}

TEST(snapshot_v2_rejects_plant_state) {
    nw::SimulationSessionConfig config{};
    config.config = make_config();
    config.factory = nw::NetworkFactory{};
    config.factory.build = &nw::build_default_network_schema2;
    nw::SimulationSession session;
    CHECK(nw::SimulationSession::create(config, session).ok());
    std::uint32_t anchor = 0;
    CHECK(find_anchor_cell(session.simulation(), anchor));
    PlantId id{};
    CHECK(session.spawn_plant(0, anchor, id).ok());
    std::uint64_t size = 0;
    CHECK(nw::snapshot_measure_v2(session, size) ==
          nw::SnapshotError::SchemaMismatch);
}

TEST(plant_preflight_rejects_reserved_overlay_ref) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) return;
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_overlay_ref(world, plant->segments[0].cell_index,
                                         0x0100U);
    NoopController controller;
    CHECK(!simulation.tick(controller).ok());
}

TEST(plant_preflight_rejects_duplicate_registry_cells) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    plant.segments[1].cell_index = plant.segments[0].cell_index;
    NoopController controller;
    CHECK(!simulation.tick(controller).ok());
}

TEST(plant_preflight_rejects_invalid_tissue) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    Plant& plant = nw::SimulationTestAccess::plant_slot(simulation, id.slot);
    plant.segments[0].remaining_tissue_milli = 1;
    NoopController controller;
    CHECK(!simulation.tick(controller).ok());
}

TEST(plant_blocks_soil_movement) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    std::uint32_t anchor = 0;
    CHECK(find_anchor_cell(simulation, anchor));
    int ax = 0;
    int ay = 0;
    simulation.world().coords_of(anchor, ax, ay);
    PlantId id{};
    CHECK(simulation.spawn_plant(0, anchor, id).ok());
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) return;
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);

    int source_x = -1;
    int source_y = -1;
    const int dxs[4] = {0, 0, -1, 1};
    const int dys[4] = {-1, 1, 0, 0};
    for (int i = 0; i < 4; ++i) {
        const int sx = ax + dxs[i];
        const int sy = ay + dys[i];
        if (sx < 0 || sy < 0 ||
            sx >= static_cast<int>(world.width()) ||
            sy >= static_cast<int>(world.height()) ||
            world.cell(sx, sy) != CellType::Empty ||
            world.body_at(sx, sy, nullptr) ||
            world.item_at(sx, sy, nullptr) ||
            world.flora_ref(sx, sy) != 0xFFFFU) {
            continue;
        }
        source_x = sx;
        source_y = sy;
        break;
    }
    CHECK(source_x >= 0);
    if (source_x < 0) return;
    CHECK(nw::WorldTestAccess::set_cell(world, source_x, source_y,
                                        CellType::Soil));
    CHECK(world.move_soil(source_x, source_y, ax, ay).code ==
          nw::ErrorCode::InvalidArgument);
    CHECK(simulation.remove_plant(id).ok());
    CHECK_EQ(world.flora_ref(ax, ay), 0xFFFFU);
}

TEST(plant_supports_soil) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(64, 64, 13), simulation).ok());
    PlantId selected{};
    std::uint32_t support_segment_cell = 0;
    int support_x = -1;
    int support_y = -1;
    const nw::World& world = simulation.world();
    for (int y = 1; y + 1 < static_cast<int>(world.height()); ++y) {
        for (int x = 1; x + 1 < static_cast<int>(world.width()); ++x) {
            if (world.cell(x, y) != CellType::Empty ||
                world.body_at(x, y, nullptr) ||
                world.item_at(x, y, nullptr) ||
                world.flora_ref(x, y) != 0xFFFFU) {
                continue;
            }
            PlantId candidate{};
            if (!simulation.spawn_plant(0, static_cast<std::uint32_t>(
                                               world.index_of(x, y)),
                                        candidate)
                     .ok()) {
                continue;
            }
            const Plant* plant = simulation.plant(candidate);
            if (plant == nullptr) {
                continue;
            }
            bool found = false;
            for (std::uint8_t i = 0; i < plant->segment_count; ++i) {
                int sx = 0;
                int sy = 0;
                world.coords_of(plant->segments[i].cell_index, sx, sy);
                if (sy < 2 || world.cell(sx, sy - 1) != CellType::Empty ||
                    world.cell(sx, sy - 2) != CellType::Empty ||
                    world.body_at(sx, sy - 1, nullptr) ||
                    world.item_at(sx, sy - 1, nullptr) ||
                    world.flora_ref(sx, sy - 1) != 0xFFFFU) {
                    continue;
                }
                bool above_is_plant = false;
                for (std::uint8_t j = 0; j < plant->segment_count; ++j) {
                    int px = 0;
                    int py = 0;
                    world.coords_of(plant->segments[j].cell_index, px, py);
                    if (px == sx && py == sy - 1) {
                        above_is_plant = true;
                        break;
                    }
                }
                if (!above_is_plant) {
                    selected = candidate;
                    support_segment_cell = plant->segments[i].cell_index;
                    support_x = sx;
                    support_y = sy - 1;
                    found = true;
                    break;
                }
            }
            if (found) {
                break;
            }
            CHECK(simulation.remove_plant(candidate).ok());
        }
        if (support_x >= 0) {
            break;
        }
    }
    CHECK(selected.is_valid());
    CHECK(support_x >= 0);
    if (!selected.is_valid() || support_x < 0) {
        return;
    }
    nw::World& mutable_world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(nw::WorldTestAccess::set_cell(mutable_world, support_x, support_y,
                                        CellType::Soil));
    CHECK(mutable_world.stabilize().ok());
    CHECK_EQ(mutable_world.cell(support_x, support_y), CellType::Soil);

    CHECK(nw::WorldTestAccess::overlay_ref(mutable_world,
                                           support_segment_cell) != 0xFFFFU);
    nw::WorldTestAccess::set_overlay_ref(mutable_world, support_segment_cell,
                                         0xFFFFU);
    CHECK(mutable_world.stabilize().ok());
    CHECK(mutable_world.cell(support_x, support_y) != CellType::Soil);
}

TEST(plant_capacity_is_fixed) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(32, 32, 11), simulation).ok());
    for (std::uint32_t i = 0; i < nw::kMaxPlants; ++i) {
        Plant& slot = nw::SimulationTestAccess::plant_slot(simulation, i);
        slot = Plant{};
        slot.state = PlantState::Retired;
        slot.generation = 0xFFFFFFFFU;
    }
    PlantId id{};
    std::uint32_t anchor = 0;
    CHECK(find_anchor_cell(simulation, anchor));
    CHECK(simulation.spawn_plant(0, anchor, id).code ==
          nw::ErrorCode::CapacityExhausted);
}

TEST(plant_hash_scaffolding_preserves_public_v2_hash) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    const std::uint64_t v2_before = simulation.state_hash();
    const std::uint64_t v3_before =
        nw::SimulationTestAccess::state_hash_v3(simulation);
    PlantId id{};
    spawn_a(simulation, id);
    CHECK_EQ(simulation.state_hash(), v2_before);
    CHECK_NE(nw::SimulationTestAccess::state_hash_v3(simulation), v3_before);
}

TEST(plant_spawn_and_remove_reject_stale_overlay_without_mutation) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    const Plant before = *simulation.plant(id);

    std::uint32_t clean_anchor = 0;
    CHECK(find_spawnable_anchor(simulation, before, clean_anchor));
    std::uint32_t corrupt_cell = 0;
    CHECK(find_clean_cell_far(simulation, before, clean_anchor, 3,
                              corrupt_cell));
    CHECK(clean_anchor != corrupt_cell);

    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_overlay_ref(world, corrupt_cell, 0x00F0U);
    const std::uint64_t hash_after_corruption =
        nw::SimulationTestAccess::state_hash_v3(simulation);

    PlantId spawned{};
    CHECK(!simulation.spawn_plant(0, clean_anchor, spawned).ok());
    CHECK(same_plant(before, *simulation.plant(id)));
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(simulation),
             hash_after_corruption);
    CHECK_EQ(simulation.plant_count(), 1U);

    CHECK(!simulation.remove_plant(id).ok());
    CHECK(same_plant(before, *simulation.plant(id)));
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(simulation),
             hash_after_corruption);
    CHECK_EQ(simulation.plant_count(), 1U);
    int cx = 0;
    int cy = 0;
    world.coords_of(corrupt_cell, cx, cy);
    CHECK_EQ(world.flora_ref(cx, cy), 0x00F0U);
}

TEST(plant_spawn_and_remove_reject_invalid_high_overlay_without_mutation) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    const Plant before = *simulation.plant(id);

    std::uint32_t clean_anchor = 0;
    CHECK(find_spawnable_anchor(simulation, before, clean_anchor));
    std::uint32_t corrupt_cell = 0;
    CHECK(find_clean_cell_far(simulation, before, clean_anchor, 3,
                              corrupt_cell));
    CHECK(clean_anchor != corrupt_cell);

    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_overlay_ref(world, corrupt_cell, 0x0300U);
    const std::uint64_t hash_after_corruption =
        nw::SimulationTestAccess::state_hash_v3(simulation);

    PlantId spawned{};
    CHECK(!simulation.spawn_plant(0, clean_anchor, spawned).ok());
    CHECK(same_plant(before, *simulation.plant(id)));
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(simulation),
             hash_after_corruption);
    CHECK_EQ(simulation.plant_count(), 1U);

    CHECK(!simulation.remove_plant(id).ok());
    CHECK(same_plant(before, *simulation.plant(id)));
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(simulation),
             hash_after_corruption);
    CHECK_EQ(simulation.plant_count(), 1U);
    int cx = 0;
    int cy = 0;
    world.coords_of(corrupt_cell, cx, cy);
    CHECK_EQ(world.flora_ref(cx, cy), 0x0300U);
}

TEST(plant_flora_type_is_raw_classifier) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) return;
    int px = 0;
    int py = 0;
    simulation.world().coords_of(plant->segments[0].cell_index, px, py);
    CHECK(simulation.world().flora_type(px, py) == nw::FloraType::Plant);

    std::uint32_t empty = 0;
    CHECK(find_anchor_cell(simulation, empty));
    int ex = 0;
    int ey = 0;
    simulation.world().coords_of(empty, ex, ey);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_overlay_ref(world, empty, 0x00F0U);
    CHECK(world.flora_type(ex, ey) == nw::FloraType::Plant);
    CHECK(simulation.plant_at_cell(empty) == nullptr);

    nw::WorldTestAccess::set_overlay_ref(world, empty, 0x0100U);
    CHECK(world.flora_type(ex, ey) == nw::FloraType::None);
    nw::WorldTestAccess::set_overlay_ref(world, empty, 0x0300U);
    CHECK(world.flora_type(ex, ey) == nw::FloraType::None);
}

TEST(plant_direct_world_add_body_and_item_are_blocked) {
    Simulation simulation;
    CHECK(Simulation::create(make_config(), simulation).ok());
    PlantId id{};
    spawn_a(simulation, id);
    const Plant* plant = simulation.plant(id);
    CHECK(plant != nullptr);
    if (plant == nullptr) return;
    int x = 0;
    int y = 0;
    simulation.world().coords_of(plant->segments[0].cell_index, x, y);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::BodyId body_id{};
    CHECK(!world.add_body(nw::Body{x, y, 1, 1}, body_id).ok());
    nw::ItemValue food{};
    food.category = nw::ItemCategory::Food;
    food.kind = nw::ItemKind::TestFood;
    food.quantity = 1;
    food.unit_mass = 10;
    food.unit_nutrition = 10;
    food.freshness = 1000;
    nw::ItemId item{};
    CHECK(!world.add_item(food, x, y, item).ok());
    CHECK(world.flora_ref(x, y) != 0xFFFFU);
}
