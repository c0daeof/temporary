#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "inventory_test_access.h"
#include "neuralworld/environment_tuning.h"
#include "neuralworld/flora_tuning.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/snapshot.h"
#include "simulation_test_access.h"
#include "snapshot_v3_plants_layout.h"
#include "snapshot_v3_simulation_layout.h"
#include "snapshot_v3_test_support.h"
#include "snapshot_v3_world_layout.h"

namespace {

namespace v3s = nw::test::snapshot_v3_simulation;
namespace v3p = nw::test::snapshot_v3_plants;
namespace sup = nw::test::snapshot_v3_support;

std::size_t simulation_offset(std::uint32_t cell_count) {
    return nw::test::snapshot_v3_world::section_size(cell_count) +
           nw::test::snapshot_v3_items::kSectionSize +
           v3p::kSectionSize;
}

bool add_carried_item(nw::Simulation& sim, int x, int y,
                      nw::ItemId& out) {
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    if (!world.add_item(sup::make_food(), x, y, out).ok()) {
        return false;
    }
    return world.set_item_carried(out).ok();
}

void expect_writer_error(const nw::Simulation& sim,
                         nw::SnapshotError expected) {
    sup::CaptureSink sink;
    CHECK(sup::write_simulation_to(sim, sink) == expected);
    CHECK(sink.bytes.empty());
    CHECK_EQ(sink.calls, 0U);
}

void expect_unchanged(nw::Simulation& target,
                      const std::vector<std::uint8_t>& before_bytes,
                      std::uint64_t before_hash) {
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(target), before_hash);
    std::vector<std::uint8_t> after;
    CHECK(sup::write_joint(target, after) == nw::SnapshotError::None);
    CHECK(after == before_bytes);
}

void prepare_target(nw::Simulation& target, std::uint32_t width,
                    std::uint32_t height, std::vector<std::uint8_t>& bytes,
                    std::uint64_t& hash) {
    CHECK(sup::create_cleared(target, width, height));
    CHECK(sup::install_organism(target, 0, 1, 1, sup::make_physiology(), 1));
    CHECK(sup::write_joint(target, bytes) == nw::SnapshotError::None);
    hash = nw::SimulationTestAccess::state_hash_v3(target);
}

} // namespace

// U1: valid Body-to-Organism and Item-to-Inventory ownership.
TEST(snapshot_v3_ownership_valid_body_and_item) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::ItemId item{};
    CHECK(add_carried_item(sim, 0, 0, item));
    CHECK(nw::SimulationTestAccess::organism_payload(sim, 0)
              .inventory.add(item));

    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    nw::Simulation target = sim;
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::simulations_equal(sim, target));
    CHECK(nw::SimulationTestAccess::organism_payload(target, 0)
              .inventory.contains(item));
}

// U2: missing Body owner (Active body with no Organism).
TEST(snapshot_v3_ownership_missing_body) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    nw::BodyId extra{};
    CHECK(world.add_body(nw::Body{10, 10, 1, 1}, extra).ok());
    expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
}

// U3/U4: stale Body generation and invalid body slot.
TEST(snapshot_v3_ownership_stale_or_invalid_body) {
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::organism_payload(sim, 0)
            .body.generation += 1;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::organism_payload(sim, 0).body.slot =
            static_cast<std::uint32_t>(nw::kMaxBodies);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
}

// U5: duplicate Body ownership.
TEST(snapshot_v3_ownership_duplicate_owner) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 32, 32));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    CHECK(sup::install_organism(sim, 1, 8, 1, sup::make_physiology(), 2));
    nw::SimulationTestAccess::organism_payload(sim, 1).body =
        nw::SimulationTestAccess::organism_payload(sim, 0).body;
    expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
}

// U6: carried Item without an Inventory owner.
TEST(snapshot_v3_ownership_carried_without_owner) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::ItemId item{};
    CHECK(add_carried_item(sim, 0, 0, item));
    expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
}

// U7/U8: Inventory references a missing item or a stale generation.
TEST(snapshot_v3_ownership_inventory_missing_or_stale) {
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        CHECK(nw::SimulationTestAccess::organism_payload(sim, 0)
                  .inventory.add(nw::ItemId{5, 1}));
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::ItemId item{};
        CHECK(add_carried_item(sim, 0, 0, item));
        CHECK(nw::SimulationTestAccess::organism_payload(sim, 0)
                  .inventory.add(
                      nw::ItemId{item.slot, item.generation + 1}));
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
}

// U9: duplicate Inventory ItemId.
TEST(snapshot_v3_ownership_duplicate_inventory_id) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::ItemId item{};
    CHECK(add_carried_item(sim, 0, 0, item));
    nw::Inventory& inventory =
        nw::SimulationTestAccess::organism_payload(sim, 0).inventory;
    nw::InventoryTestAccess::set_slot(inventory, 0, item);
    nw::InventoryTestAccess::set_slot(inventory, 1, item);
    expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
}

// U10: ground Item incorrectly present in Inventory.
TEST(snapshot_v3_ownership_ground_item_in_inventory) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    nw::ItemId ground{};
    CHECK(world.add_item(sup::make_food(), 0, 0, ground).ok());
    CHECK(!world.item_is_carried(ground));
    CHECK(nw::SimulationTestAccess::organism_payload(sim, 0)
              .inventory.add(ground));
    expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
}

// U11: noncanonical empty Inventory entry.
TEST(snapshot_v3_ownership_noncanonical_empty_inventory) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::Inventory& inventory =
        nw::SimulationTestAccess::organism_payload(sim, 0).inventory;
    nw::InventoryTestAccess::set_slot(
        inventory, 0,
        nw::ItemId{nw::ItemId::kInvalidSlot, 5});
    expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
}

// U12: Free/Retired Organism cannot own an active payload.
TEST(snapshot_v3_ownership_free_retired_organism_rejected) {
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::organism_payload(sim, 0).body.slot = 0;
        nw::SimulationTestAccess::set_state(sim, 0, 0);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::organism_payload(sim, 0).body.slot = 0;
        nw::SimulationTestAccess::set_state(sim, 0, 2);
        nw::SimulationTestAccess::set_generation(sim, 0, 0xFFFFFFFFU);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
}

// U13: valid multiple-organism / multiple-item ownership round trip.
TEST(snapshot_v3_ownership_valid_multiple) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 32, 32));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    CHECK(sup::install_organism(sim, 1, 8, 1,
                                 sup::make_physiology(50000, 80000), 2));
    nw::ItemId first{};
    nw::ItemId second{};
    CHECK(add_carried_item(sim, 0, 0, first));
    CHECK(add_carried_item(sim, 1, 0, second));
    CHECK(nw::SimulationTestAccess::organism_payload(sim, 0)
              .inventory.add(first));
    CHECK(nw::SimulationTestAccess::organism_payload(sim, 1)
              .inventory.add(second));

    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    nw::Simulation target = sim;
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::simulations_equal(sim, target));
}

// U14: joint ownership mutations are rejected and leave output unchanged.
TEST(snapshot_v3_ownership_joint_inventory_mutations) {
    nw::Simulation source;
    CHECK(sup::create_cleared(source, 16, 16));
    CHECK(sup::install_organism(source, 0, 1, 1,
                                 sup::make_physiology(), 1));
    nw::ItemId carried{};
    CHECK(add_carried_item(source, 0, 0, carried));
    CHECK(nw::SimulationTestAccess::organism_payload(source, 0)
              .inventory.add(carried));
    nw::World& world = nw::SimulationTestAccess::world_mut(source);
    nw::ItemId ground{};
    CHECK(world.add_item(sup::make_food(), 4, 0, ground).ok());

    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t sim_start = simulation_offset(256);
    const std::size_t inv0 =
        sim_start + v3s::inventory_slot_offset(0, 0);
    const std::size_t inv1 =
        sim_start + v3s::inventory_slot_offset(0, 1);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, 12, 10, before, hash);

    {
        auto bad = bytes;
        sup::put_u32(bad, inv0, nw::ItemId::kInvalidSlot);
        sup::put_u32(bad, inv0 + 4, 0);
        CHECK(sup::parse_joint(bad, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidOrganism);
        expect_unchanged(target, before, hash);
    }
    {
        auto bad = bytes;
        sup::put_u32(bad, inv0 + 4, carried.generation + 1);
        CHECK(sup::parse_joint(bad, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidOrganism);
        expect_unchanged(target, before, hash);
    }
    {
        auto bad = bytes;
        sup::put_u32(bad, inv0, ground.slot);
        sup::put_u32(bad, inv0 + 4, ground.generation);
        CHECK(sup::parse_joint(bad, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidOrganism);
        expect_unchanged(target, before, hash);
    }
    {
        auto bad = bytes;
        sup::put_u32(bad, inv1, carried.slot);
        sup::put_u32(bad, inv1 + 4, carried.generation);
        CHECK(sup::parse_joint(bad, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidOrganism);
        expect_unchanged(target, before, hash);
    }
    {
        auto bad = bytes;
        sup::put_u32(bad, inv0, nw::ItemId::kInvalidSlot);
        sup::put_u32(bad, inv0 + 4, 5);
        CHECK(sup::parse_joint(bad, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidOrganism);
        expect_unchanged(target, before, hash);
    }
    {
        auto bad = bytes;
        sup::put_u32(
            bad, sim_start + v3s::organism_slot_offset(0) +
                     v3s::kBodyGenerationOffset,
            nw::SimulationTestAccess::organism_payload(source, 0)
                    .body.generation +
                1);
        CHECK(sup::parse_joint(bad, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidOrganism);
        expect_unchanged(target, before, hash);
    }
}

// T1: default tuning round trip.
TEST(snapshot_v3_tuning_default_round_trip) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    nw::Simulation target = sim;
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::physiology_tuning_equal(sim.physiology_tuning(),
                                       target.physiology_tuning()));
    CHECK(sup::flora_tuning_equal(sim.flora_tuning(),
                                  target.flora_tuning()));
    CHECK(sup::environment_tuning_equal(sim.environment_tuning(),
                                        target.environment_tuning()));
    CHECK_EQ(target.seed(), sim.seed());
    CHECK_EQ(target.tick_count(), sim.tick_count());
}

// T2: non-default supported tuning round trip.
TEST(snapshot_v3_tuning_nondefault_round_trip) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    nw::PhysiologyTuning physiology = sim.physiology_tuning();
    physiology.default_max_energy = 120000;
    physiology.initial_energy = 90000;
    physiology.default_max_health = 110000;
    physiology.initial_health = 110000;
    CHECK(nw::physiology_tuning_is_valid(physiology));
    nw::SimulationTestAccess::set_physiology_tuning(sim, physiology);

    nw::FloraTuning flora = sim.flora_tuning();
    flora.species[0].max_biomass_milli = 30000;
    flora.species[0].max_segment_tissue_milli = 7000;
    flora.species[0].growth_rate_milli = 9;
    flora.species[0].regen_rate_milli = 41;
    flora.species[0].nutrition_per_1000_biomass_milli = 2600;
    flora.species[1].max_biomass_milli = 70000;
    flora.species[1].max_segment_tissue_milli = 10000;
    CHECK(nw::flora_tuning_is_valid(flora));
    nw::SimulationTestAccess::set_flora_tuning(sim, flora);

    nw::EnvironmentTuning environment = sim.environment_tuning();
    environment.day_cycle_ticks = 5000;
    environment.temperature_base_milli = 17000;
    environment.temperature_amplitude_milli = 4000;
    environment.humidity_base_milli = 600;
    environment.humidity_amplitude_milli = 100;
    environment.precipitation_period_ticks = 8000;
    environment.precipitation_intensity_milli = 250;
    CHECK(nw::environment_tuning_is_valid(environment));
    nw::SimulationTestAccess::set_environment_tuning(sim, environment);

    CHECK(sup::install_organism(sim, 0, 1, 1, sup::make_physiology(), 1));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    nw::Simulation target = sim;
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::physiology_tuning_equal(sim.physiology_tuning(),
                                       target.physiology_tuning()));
    CHECK(sup::flora_tuning_equal(sim.flora_tuning(),
                                  target.flora_tuning()));
    CHECK(sup::environment_tuning_equal(sim.environment_tuning(),
                                        target.environment_tuning()));
}

// T3: Plants valid against a restored non-default tuning.
TEST(snapshot_v3_tuning_plants_valid_against_restored_tuning) {
    nw::Simulation source;
    CHECK(sup::create_cleared(source, 32, 32));
    nw::FloraTuning flora = source.flora_tuning();
    flora.species[0].max_biomass_milli = 30000;
    flora.species[0].max_segment_tissue_milli = 7000;
    CHECK(nw::flora_tuning_is_valid(flora));
    nw::SimulationTestAccess::set_flora_tuning(source, flora);
    nw::PlantId plant{};
    CHECK(sup::spawn_plant(source, 0, plant));

    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    nw::Simulation target;
    CHECK(sup::parse_joint(bytes, 32, 32, 1024, target) ==
          nw::SnapshotError::None);
    CHECK(sup::flora_tuning_equal(source.flora_tuning(),
                                  target.flora_tuning()));
    CHECK(sup::plants_equal(source, target));
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, plant.slot)
                 .max_biomass_milli,
             30000);

    CHECK_EQ(nw::snapshot_v3_internal::rebuild_plant_overlay_v3(target),
             nw::SnapshotError::None);
    const nw::Plant& restored =
        nw::SimulationTestAccess::plant_slot(target, plant.slot);
    for (std::uint8_t i = 0; i < restored.segment_count; ++i) {
        const std::uint32_t cell = restored.segments[i].cell_index;
        int x = 0;
        int y = 0;
        target.world().coords_of(cell, x, y);
        CHECK_EQ(target.world().flora_ref(x, y),
                 static_cast<std::uint16_t>(
                     plant.slot * nw::kMaxPlantSegments + i));
    }
    std::vector<std::uint8_t> rewritten;
    CHECK(sup::write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// T4/T5/T6: Plants invalid against the restored tuning (not default), output
// unchanged. The stored plant max matches the default (24000); the restored
// species cap is changed to 26000, so a default-only validator would accept it.
TEST(snapshot_v3_tuning_plants_invalid_against_restored_tuning) {
    nw::Simulation source;
    CHECK(sup::create_cleared(source, 32, 32));
    nw::PlantId plant{};
    CHECK(sup::spawn_plant(source, 0, plant));
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(source, plant.slot)
                 .max_biomass_milli,
             24000);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);

    const std::size_t species0 =
        simulation_offset(1024) + v3s::kFloraOffset +
        v3s::kFloraSpeciesOffset;
    auto bad = bytes;
    sup::put_i32(bad, species0, 26000);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, 12, 10, before, hash);
    CHECK(sup::parse_joint(bad, 32, 32, 1024, target) ==
          nw::SnapshotError::InvalidFlora);
    expect_unchanged(target, before, hash);
}

// T7: overlay reconstruction remains correct after SIMULATION parsing.
TEST(snapshot_v3_tuning_overlay_after_simulation) {
    nw::Simulation source;
    CHECK(sup::create_cleared(source, 32, 32));
    nw::PlantId first{};
    nw::PlantId second{};
    CHECK(sup::spawn_plant(source, 0, first));
    CHECK(sup::spawn_plant(source, 1, second));
    CHECK(sup::install_organism(source, 0, 1, 1,
                                 sup::make_physiology(), 1));
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);

    nw::Simulation target;
    CHECK(sup::parse_joint(bytes, 32, 32, 1024, target) ==
          nw::SnapshotError::None);
    CHECK(sup::capture_overlay(source) == sup::capture_overlay(target));
    CHECK(sup::plants_equal(source, target));
}
