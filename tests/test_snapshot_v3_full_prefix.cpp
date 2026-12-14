#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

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

void make_full_source(nw::Simulation& source) {
    CHECK(sup::create_cleared(source, 32, 32));
    CHECK(sup::install_organism(source, 0, 1, 1,
                                 sup::make_physiology(), 1));
    CHECK(sup::install_organism(source, 1, 8, 1,
                                 sup::make_physiology(50000, 80000), 2));
    nw::World& world = nw::SimulationTestAccess::world_mut(source);
    nw::ItemId ground{};
    CHECK(world.add_item(sup::make_food(), 0, 0, ground).ok());
    nw::ItemId carried_a{};
    nw::ItemId carried_b{};
    CHECK(add_carried_item(source, 0, 8, carried_a));
    CHECK(add_carried_item(source, 1, 8, carried_b));
    CHECK(nw::SimulationTestAccess::organism_payload(source, 0)
              .inventory.add(carried_a));
    CHECK(nw::SimulationTestAccess::organism_payload(source, 1)
              .inventory.add(carried_b));
    nw::SimulationTestAccess::organism_payload(source, 0)
        .uniform_attempt_counter = 0xFFFFFFFFU;
    nw::SimulationTestAccess::organism_payload(source, 1)
        .uniform_attempt_counter = 77;
    nw::PlantId first{};
    nw::PlantId second{};
    CHECK(sup::spawn_plant(source, 0, first));
    CHECK(sup::spawn_plant(source, 1, second));
    nw::SimulationTestAccess::set_tick_count(source, 42);
}

void prepare_target(nw::Simulation& target, std::vector<std::uint8_t>& bytes,
                    std::uint64_t& hash) {
    CHECK(sup::create_cleared(target, 12, 10));
    CHECK(sup::install_organism(target, 0, 1, 1, sup::make_physiology(), 1));
    nw::PlantId plant{};
    CHECK(sup::spawn_plant(target, 0, plant));
    CHECK(sup::write_joint(target, bytes) == nw::SnapshotError::None);
    hash = nw::SimulationTestAccess::state_hash_v3(target);
}

void expect_unchanged(nw::Simulation& target,
                      const std::vector<std::uint8_t>& before_bytes,
                      std::uint64_t before_hash) {
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(target), before_hash);
    std::vector<std::uint8_t> after;
    CHECK(sup::write_joint(target, after) == nw::SnapshotError::None);
    CHECK(after == before_bytes);
}

struct EatEastController final : nw::Controller {
    nw::ActionCommand decide(const nw::Sensors&,
                             const nw::Organism&) const noexcept override {
        return nw::ActionCommand{nw::MoveDir::E, nw::ActionKind::Eat};
    }
};

std::uint32_t cell_index(const nw::Simulation& sim, int x, int y) {
    return static_cast<std::uint32_t>(sim.world().index_of(x, y));
}

// One organism with body at (7,9); East probe is (10,10), the Plant Root cell.
// The Plant has 4 segments (Root, Stem, Leaf, Leaf); the edible list is segment
// indices {1,2,3}. Zero growth/regen tuning isolates one bite per tick.
void build_uniform_fixture(nw::Simulation& sim, std::uint32_t counter) {
    CHECK(sup::create_cleared(sim, 32, 32));
    nw::FloraTuning flora = sim.flora_tuning();
    flora.species[0].growth_rate_milli = 0;
    flora.species[0].regen_rate_milli = 0;
    flora.species[1].growth_rate_milli = 0;
    flora.species[1].regen_rate_milli = 0;
    CHECK(nw::flora_tuning_is_valid(flora));
    nw::SimulationTestAccess::set_flora_tuning(sim, flora);

    CHECK(sup::install_organism(sim, 0, 7, 9,
                                sup::make_physiology(50000, 100000), 1));
    nw::SimulationTestAccess::organism_payload(sim, 0)
        .uniform_attempt_counter = counter;

    nw::Plant plant{};
    plant.state = nw::PlantState::Active;
    plant.generation = 1;
    plant.species = 1;
    plant.biomass_milli = 27000;
    plant.max_biomass_milli = 63000;
    plant.segment_count = 4;
    plant.segments[0] =
        nw::PlantSegment{cell_index(sim, 10, 10),
                         nw::PlantSegmentKind::Root, 0, 0};
    plant.segments[1] =
        nw::PlantSegment{cell_index(sim, 11, 10),
                         nw::PlantSegmentKind::Stem, 0, 9000};
    plant.segments[2] =
        nw::PlantSegment{cell_index(sim, 12, 10),
                         nw::PlantSegmentKind::Leaf, 0, 9000};
    plant.segments[3] =
        nw::PlantSegment{cell_index(sim, 13, 10),
                         nw::PlantSegmentKind::Leaf, 0, 9000};
    nw::SimulationTestAccess::plant_slot(sim, 0) = plant;
    nw::SimulationTestAccess::set_plant_count(sim, 1);
    CHECK(nw::snapshot_v3_internal::rebuild_plant_overlay_v3(sim) ==
          nw::SnapshotError::None);
}

} // namespace

// R1: valid WORLD+ITEMS+PLANTS+SIMULATION round trip.
TEST(snapshot_v3_full_prefix_round_trip) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t expected =
        nw::test::snapshot_v3_world::section_size(1024) +
        nw::test::snapshot_v3_items::kSectionSize + v3p::kSectionSize +
        v3s::kSectionSize;
    CHECK_EQ(bytes.size(), expected);

    nw::Simulation target;
    CHECK(sup::parse_joint(bytes, 32, 32, 1024, target) ==
          nw::SnapshotError::None);
    CHECK(sup::simulations_equal(source, target));
    CHECK_EQ(target.organism_count(), 2U);
    CHECK_EQ(target.world().body_count(), 2U);
    CHECK(sup::capture_overlay(source) == sup::capture_overlay(target));
    std::vector<std::uint8_t> rewritten;
    CHECK(sup::write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// R2: malformed SIMULATION after valid earlier sections; output unchanged.
TEST(snapshot_v3_full_prefix_malformed_simulation) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t sim_start = simulation_offset(1024);
    auto bad = bytes;
    sup::put_u8(bad, sim_start + v3s::organism_slot_offset(0) +
                         v3s::kStateOffset,
                3);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, before, hash);
    CHECK(sup::parse_joint(bad, 32, 32, 1024, target) ==
          nw::SnapshotError::InvalidOrganism);
    expect_unchanged(target, before, hash);
}

// R3: truncated SIMULATION; output unchanged.
TEST(snapshot_v3_full_prefix_truncated_simulation) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t sim_start = simulation_offset(1024);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, before, hash);
    for (const std::size_t cut :
         {sim_start, sim_start + 8, sim_start + 192 + 10,
          bytes.size() - 1}) {
        std::vector<std::uint8_t> truncated(
            bytes.begin(),
            bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        CHECK(sup::parse_joint(truncated, 32, 32, 1024, target) ==
              nw::SnapshotError::Truncated);
        expect_unchanged(target, before, hash);
    }
}

// R4: source I/O failure during SIMULATION; output unchanged.
TEST(snapshot_v3_full_prefix_source_io_simulation) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t sim_start = simulation_offset(1024);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, before, hash);

    struct Fault {
        std::size_t at;
        nw::SnapshotReadResult result;
        nw::SnapshotError expected;
    };
    const std::array<Fault, 2> faults{{
        {sim_start + v3s::kFloraOffset,
         nw::SnapshotReadResult::EndOfStream, nw::SnapshotError::Truncated},
        {sim_start + v3s::kFloraOffset, nw::SnapshotReadResult::IoError,
         nw::SnapshotError::IoError},
    }};
    for (const Fault& fault_case : faults) {
        sup::FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = fault_case.at;
        fault.fault_result = fault_case.result;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &sup::FaultSource::read;
        input.rewind = &sup::FaultSource::rewind;
        input.size = &sup::FaultSource::size;
        CHECK(sup::parse_joint_source(input, 32, 32, 1024, target) ==
              fault_case.expected);
        expect_unchanged(target, before, hash);
    }
}

// R5: invalid ownership after all sections parse; output unchanged.
TEST(snapshot_v3_full_prefix_invalid_ownership) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t sim_start = simulation_offset(1024);
    const std::size_t inventory =
        sim_start + v3s::inventory_slot_offset(0, 0);
    auto bad = bytes;
    sup::put_u32(bad, inventory, nw::ItemId::kInvalidSlot);
    sup::put_u32(bad, inventory + 4, 0);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, before, hash);
    CHECK(sup::parse_joint(bad, 32, 32, 1024, target) ==
          nw::SnapshotError::InvalidOrganism);
    expect_unchanged(target, before, hash);
}

// R6: invalid Plant/tuning combination; output unchanged.
TEST(snapshot_v3_full_prefix_invalid_tuning_plants) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t species0 = simulation_offset(1024) +
                                 v3s::kFloraOffset +
                                 v3s::kFloraSpeciesOffset;
    auto bad = bytes;
    sup::put_i32(bad, species0, 26000);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, before, hash);
    CHECK(sup::parse_joint(bad, 32, 32, 1024, target) ==
          nw::SnapshotError::InvalidFlora);
    expect_unchanged(target, before, hash);
}

// R7: invalid Uniform counter in a Free slot; output unchanged.
TEST(snapshot_v3_full_prefix_invalid_inactive_counter) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::uint32_t free_slot = 2;
    const std::size_t counter =
        simulation_offset(1024) +
        v3s::organism_slot_offset(free_slot) +
        v3s::kUniformCounterOffset;
    auto bad = bytes;
    sup::put_u32(bad, counter, 1);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, before, hash);
    CHECK(sup::parse_joint(bad, 32, 32, 1024, target) ==
          nw::SnapshotError::InvalidOrganism);
    expect_unchanged(target, before, hash);
}

// R8: overlay remains unchanged on a failed transaction (explicit check).
TEST(snapshot_v3_full_prefix_overlay_unchanged) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> bytes;
    CHECK(sup::write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t sim_start = simulation_offset(1024);
    auto bad = bytes;
    sup::put_u8(bad, sim_start + v3s::organism_slot_offset(0) +
                         v3s::kStateOffset,
                3);

    nw::Simulation target;
    CHECK(sup::create_cleared(target, 16, 16));
    nw::PlantId target_plant{};
    CHECK(sup::spawn_plant(target, 0, target_plant));
    const std::vector<std::uint16_t> before_overlay =
        sup::capture_overlay(target);
    CHECK(sup::parse_joint(bad, 32, 32, 1024, target) ==
          nw::SnapshotError::InvalidOrganism);
    CHECK(sup::capture_overlay(target) == before_overlay);
}

// R9: repeated full-prefix round trips are deterministic.
TEST(snapshot_v3_full_prefix_deterministic) {
    nw::Simulation source;
    make_full_source(source);
    std::vector<std::uint8_t> first;
    std::vector<std::uint8_t> second;
    CHECK(sup::write_joint(source, first) == nw::SnapshotError::None);
    CHECK(sup::write_joint(source, second) == nw::SnapshotError::None);
    CHECK(first == second);

    nw::Simulation target_a;
    nw::Simulation target_b;
    CHECK(sup::parse_joint(first, 32, 32, 1024, target_a) ==
          nw::SnapshotError::None);
    CHECK(sup::parse_joint(second, 32, 32, 1024, target_b) ==
          nw::SnapshotError::None);
    CHECK(sup::simulations_equal(target_a, target_b));
    CHECK(sup::capture_overlay(target_a) == sup::capture_overlay(target_b));
    std::vector<std::uint8_t> rewritten;
    CHECK(sup::write_joint(target_a, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == first);
}

// Behavioral continuation: a restored Simulation must select the same Uniform
// Eat target, consume the same tissue and spend the same energy as the
// continuously running reference. Selection uses the pre-increment counter:
//   index = (counter_before + organism.id.slot) % edible_count
// The counter then increments once (unsigned wraparound).
TEST(snapshot_v3_uniform_counter_continuation) {
    struct Case {
        std::uint32_t counter;
        std::uint8_t selected_segment;
    };
    // edible list = {1, 2, 3}; organism slot = 0.
    const std::array<Case, 3> cases{{
        {1U, 2U},           // (1 + 0) % 3 = 1 -> segment 2
        {2U, 3U},           // (2 + 0) % 3 = 2 -> segment 3
        {0xFFFFFFFFU, 1U},  // pre-increment % 3 = 0 -> segment 1; wrap -> 0
    }};

    for (const Case& test_case : cases) {
        nw::Simulation reference;
        build_uniform_fixture(reference, test_case.counter);
        CHECK_EQ(reference.world().item_count(), 0U);
        CHECK(nw::SimulationTestAccess::organism_payload(reference, 0)
                  .inventory.empty());
        CHECK(reference.plant_at_cell(cell_index(reference, 10, 10)) !=
              nullptr);

        std::vector<std::uint8_t> bytes;
        CHECK(sup::write_joint(reference, bytes) ==
              nw::SnapshotError::None);
        nw::Simulation restored;
        CHECK(sup::parse_joint(bytes, 32, 32, 1024, restored) ==
              nw::SnapshotError::None);

        // Pre-Eat equivalence of relevant state (world/items/plants/sim).
        CHECK(sup::simulations_equal(reference, restored));
        CHECK(sup::capture_overlay(reference) ==
              sup::capture_overlay(restored));
        std::vector<std::uint8_t> rewritten_before;
        CHECK(sup::write_joint(restored, rewritten_before) ==
              nw::SnapshotError::None);
        CHECK(rewritten_before == bytes);
        CHECK_EQ(nw::SimulationTestAccess::organism_state(reference, 0),
                 1U);
        CHECK_EQ(nw::SimulationTestAccess::organism_state(restored, 0),
                 1U);
        CHECK_EQ(nw::SimulationTestAccess::organism_payload(reference, 0)
                     .id.slot,
                 0U);
        CHECK_EQ(nw::SimulationTestAccess::organism_payload(restored, 0)
                     .id.slot,
                 0U);
        CHECK_EQ(nw::SimulationTestAccess::organism_payload(reference, 0)
                     .uniform_attempt_counter,
                 test_case.counter);
        CHECK_EQ(nw::SimulationTestAccess::organism_payload(restored, 0)
                     .uniform_attempt_counter,
                 test_case.counter);
        CHECK(sup::physiology_tuning_equal(reference.physiology_tuning(),
                                           restored.physiology_tuning()));
        CHECK(sup::flora_tuning_equal(reference.flora_tuning(),
                                      restored.flora_tuning()));
        CHECK_EQ(reference.seed(), restored.seed());
        CHECK_EQ(reference.tick_count(), restored.tick_count());

        const nw::Plant pre_plant_ref =
            nw::SimulationTestAccess::plant_slot(reference, 0);
        const nw::Plant pre_plant_res =
            nw::SimulationTestAccess::plant_slot(restored, 0);
        CHECK(sup::plant_equal(pre_plant_ref, pre_plant_res));
        const nw::Milli pre_energy_ref =
            nw::SimulationTestAccess::organism_payload(reference, 0)
                .phys.energy;
        const nw::Milli pre_energy_res =
            nw::SimulationTestAccess::organism_payload(restored, 0)
                .phys.energy;
        CHECK_EQ(pre_energy_ref, pre_energy_res);

        // Exactly one equivalent Eat attempt in both branches.
        EatEastController controller;
        CHECK(reference.tick(controller).ok());
        CHECK(restored.tick(controller).ok());

        // Counter increments exactly once, including unsigned wrap.
        const std::uint32_t expected_counter =
            test_case.counter + 1U;  // defined for uint32_t
        CHECK_EQ(nw::SimulationTestAccess::organism_payload(reference, 0)
                     .uniform_attempt_counter,
                 expected_counter);
        CHECK_EQ(nw::SimulationTestAccess::organism_payload(restored, 0)
                     .uniform_attempt_counter,
                 expected_counter);

        // Post-Eat behavioral equality.
        CHECK(sup::simulations_equal(reference, restored));
        CHECK(sup::capture_overlay(reference) ==
              sup::capture_overlay(restored));

        const nw::Plant& post_ref =
            nw::SimulationTestAccess::plant_slot(reference, 0);
        const nw::Plant& post_res =
            nw::SimulationTestAccess::plant_slot(restored, 0);
        const std::uint8_t selected = test_case.selected_segment;
        for (std::uint8_t index = 1; index < 4; ++index) {
            const std::uint16_t expected =
                index == selected
                    ? static_cast<std::uint16_t>(
                          pre_plant_ref.segments[index]
                                  .remaining_tissue_milli -
                          250U)
                    : pre_plant_ref.segments[index]
                          .remaining_tissue_milli;
            CHECK_EQ(post_ref.segments[index].remaining_tissue_milli,
                     expected);
            CHECK_EQ(post_res.segments[index].remaining_tissue_milli,
                     expected);
        }
        CHECK_EQ(post_ref.segments[0].remaining_tissue_milli, 0U);
        CHECK_EQ(post_res.segments[0].remaining_tissue_milli, 0U);
        CHECK_EQ(post_ref.biomass_milli,
                 pre_plant_ref.biomass_milli - 250);
        CHECK_EQ(post_res.biomass_milli,
                 pre_plant_res.biomass_milli - 250);
        CHECK_EQ(post_ref.segment_count, 4U);
        CHECK_EQ(post_res.segment_count, 4U);

        const nw::Milli post_energy_ref =
            nw::SimulationTestAccess::organism_payload(reference, 0)
                .phys.energy;
        const nw::Milli post_energy_res =
            nw::SimulationTestAccess::organism_payload(restored, 0)
                .phys.energy;
        CHECK(post_energy_ref > pre_energy_ref);
        CHECK_EQ(post_energy_ref - pre_energy_ref,
                 post_energy_res - pre_energy_res);
        CHECK_EQ(post_energy_ref, post_energy_res);
    }
}
