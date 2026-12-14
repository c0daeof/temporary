#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "neuralworld/environment_tuning.h"
#include "neuralworld/flora_tuning.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/snapshot.h"
#include "simulation_test_access.h"
#include "snapshot_v3_simulation_layout.h"
#include "snapshot_v3_test_support.h"

namespace {

namespace v3s = nw::test::snapshot_v3_simulation;
namespace sup = nw::test::snapshot_v3_support;

void expect_writer_error(const nw::Simulation& sim,
                         nw::SnapshotError expected) {
    sup::CaptureSink sink;
    CHECK(sup::write_simulation_to(sim, sink) == expected);
    CHECK(sink.bytes.empty());
    CHECK_EQ(sink.calls, 0U);
}

void expect_parser_error(const std::vector<std::uint8_t>& bytes,
                         nw::Simulation& target,
                         nw::SnapshotError expected) {
    CHECK(sup::parse_simulation(bytes, v3s::kSectionSize, target) == expected);
}

} // namespace

// S1: empty Organism Registry, exact size, seed/tick, canonical slots.
TEST(snapshot_v3_simulation_empty_registry) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16, 7));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3s::kSectionSize);
    CHECK_EQ(sup::read_u64(bytes, v3s::kTickOffset), 0ULL);
    CHECK_EQ(sup::read_u64(bytes, v3s::kSeedOffset), 7ULL);
    CHECK_EQ(sup::read_u32(bytes, v3s::kActiveOrganismsOffset), 0U);
    for (std::uint32_t slot = 0; slot < nw::kMaxOrganisms; ++slot) {
        const std::size_t base = v3s::organism_slot_offset(slot);
        CHECK_EQ(sup::read_u8(bytes, base + v3s::kStateOffset), 0U);
        CHECK_EQ(sup::read_u32(bytes, base + v3s::kGenerationOffset), 0U);
        CHECK_EQ(sup::read_u32(bytes, base + v3s::kUniformCounterOffset),
                 0U);
    }

    const std::vector<std::uint8_t> again =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(bytes == again);

    nw::Simulation target;
    CHECK(sup::create_cleared(target, 16, 16, 7));
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::simulations_equal(sim, target));
    CHECK(sup::write_simulation(target, error) == bytes);
}

// S2: one Active Organism with every field offset and the +87 counter.
TEST(snapshot_v3_simulation_single_organism_exact_offsets) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16, 7));
    CHECK(sup::install_organism(sim, 0, 1, 1,
                                 sup::make_physiology(80000, 100000), 1));
    nw::SimulationTestAccess::organism_payload(sim, 0)
        .uniform_attempt_counter = 12345U;
    const nw::Organism organism =
        nw::SimulationTestAccess::organism_payload(sim, 0);
    CHECK_EQ(organism.phys.max_fatigue, 100000);

    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3s::kSectionSize);
    CHECK_EQ(sup::read_u32(bytes, v3s::kActiveOrganismsOffset), 1U);

    const std::size_t base = v3s::organism_slot_offset(0);
    CHECK_EQ(sup::read_u8(bytes, base + v3s::kStateOffset), 1U);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kGenerationOffset),
             organism.id.generation);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kIdSlotOffset),
             organism.id.slot);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kIdGenerationOffset),
             organism.id.generation);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kBodySlotOffset),
             organism.body.slot);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kBodyGenerationOffset),
             organism.body.generation);
    CHECK_EQ(sup::read_i32(bytes, base + v3s::kEnergyOffset),
             organism.phys.energy);
    CHECK_EQ(sup::read_i32(bytes, base + v3s::kMaxEnergyOffset),
             organism.phys.max_energy);
    CHECK_EQ(sup::read_i32(bytes, base + v3s::kHealthOffset),
             organism.phys.health);
    CHECK_EQ(sup::read_i32(bytes, base + v3s::kMaxHealthOffset),
             organism.phys.max_health);
    CHECK_EQ(sup::read_i32(bytes, base + v3s::kFatigueOffset),
             organism.phys.fatigue);
    CHECK_EQ(sup::read_i32(bytes, base + v3s::kMaxFatigueOffset),
             organism.phys.max_fatigue);
    CHECK_EQ(sup::read_u64(bytes, base + v3s::kAgeOffset),
             organism.phys.age_ticks);
    CHECK_EQ(sup::read_u8(bytes, base + v3s::kAliveOffset),
             organism.phys.alive ? 1U : 0U);
    CHECK_EQ(sup::read_u8(bytes, base + v3s::kIntentOffset),
             static_cast<std::uint8_t>(organism.intent));
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kUniformCounterOffset),
             12345U);

    nw::Simulation target = sim;
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::simulations_equal(sim, target));
    CHECK(sup::write_simulation(target, error) == bytes);
}

// S3: multiple Active Organisms.
TEST(snapshot_v3_simulation_multiple_organisms) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 32, 32));
    CHECK(sup::install_organism(sim, 0, 1, 1,
                                 sup::make_physiology(80000, 100000), 1));
    CHECK(sup::install_organism(sim, 1, 6, 1,
                                 sup::make_physiology(50000, 90000), 2));
    CHECK(sup::install_organism(sim, 2, 11, 1,
                                 sup::make_physiology(0, 50000), 3));
    nw::SimulationTestAccess::organism_payload(sim, 2)
        .uniform_attempt_counter = 0xFFFFFFFFU;

    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(sup::read_u32(bytes, v3s::kActiveOrganismsOffset), 3U);

    nw::Simulation target = sim;
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK_EQ(target.organism_count(), 3U);
    CHECK(sup::simulations_equal(sim, target));
    CHECK(sup::write_simulation(target, error) == bytes);
}

// S4: Free slot with generation history (canonical payload, zero counter).
TEST(snapshot_v3_simulation_free_generation_history) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    CHECK(sup::install_organism(sim, 0, 1, 1,
                                 sup::make_physiology(), 1));
    CHECK(sim.remove_organism(nw::OrganismId{0, 1}).ok());
    CHECK_EQ(nw::SimulationTestAccess::organism_state(sim, 0), 0U);
    CHECK_EQ(nw::SimulationTestAccess::organism_generation(sim, 0), 1U);

    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t base = v3s::organism_slot_offset(0);
    CHECK_EQ(sup::read_u8(bytes, base + v3s::kStateOffset), 0U);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kGenerationOffset), 1U);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kUniformCounterOffset), 0U);

    nw::Simulation target;
    CHECK(sup::create_cleared(target, 16, 16));
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::simulations_equal(sim, target));
}

// S5: Retired canonical tombstone (test-access construction).
TEST(snapshot_v3_simulation_retired_tombstone) {
    nw::Simulation sim;
    CHECK(sup::create_cleared(sim, 16, 16));
    nw::SimulationTestAccess::set_state(sim, 2, 2);
    nw::SimulationTestAccess::set_generation(sim, 2, 0xFFFFFFFFU);
    CHECK_EQ(nw::SimulationTestAccess::organism_state(sim, 2), 2U);

    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(sim, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t base = v3s::organism_slot_offset(2);
    CHECK_EQ(sup::read_u8(bytes, base + v3s::kStateOffset), 2U);
    CHECK_EQ(sup::read_u32(bytes, base + v3s::kGenerationOffset),
             0xFFFFFFFFU);

    nw::Simulation target;
    CHECK(sup::create_cleared(target, 16, 16));
    CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::SimulationTestAccess::organism_state(target, 2), 2U);
    CHECK_EQ(nw::SimulationTestAccess::organism_generation(target, 2),
             0xFFFFFFFFU);
    CHECK(sup::simulations_equal(sim, target));
}

// S6: Active generation boundaries 1 and 0xFFFFFFFE.
TEST(snapshot_v3_simulation_active_generation_boundary) {
    for (const std::uint32_t generation : {1U, 0xFFFFFFFEU}) {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), generation));
        nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
        const std::vector<std::uint8_t> bytes =
            sup::write_simulation(sim, error);
        CHECK(error == nw::SnapshotError::None);
        nw::Simulation target = sim;
        CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
              nw::SnapshotError::None);
        CHECK_EQ(nw::SimulationTestAccess::organism_generation(target, 0),
                 generation);
        CHECK(sup::simulations_equal(sim, target));
    }
}

// S7: Uniform counter round trip, including 0xFFFFFFFF; inactive is zero.
TEST(snapshot_v3_simulation_uniform_counter_round_trip) {
    for (const std::uint32_t counter :
         {0U, 1U, 12345U, 0x7FFFFFFFU, 0xFFFFFFFFU}) {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::organism_payload(sim, 0)
            .uniform_attempt_counter = counter;
        nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
        const std::vector<std::uint8_t> bytes =
            sup::write_simulation(sim, error);
        CHECK(error == nw::SnapshotError::None);
        const std::size_t base = v3s::organism_slot_offset(0);
        CHECK_EQ(sup::read_u32(bytes, base + v3s::kUniformCounterOffset),
                 counter);
        nw::Simulation target = sim;
        CHECK(sup::parse_simulation(bytes, bytes.size(), target) ==
              nw::SnapshotError::None);
        CHECK_EQ(
            nw::SimulationTestAccess::organism_payload(target, 0)
                .uniform_attempt_counter,
            counter);
    }
}

// S8: Free/Retired nonzero counter rejected by writer and parser.
TEST(snapshot_v3_simulation_inactive_counter_rejected) {
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::SimulationTestAccess::organism_payload(sim, 0)
            .uniform_attempt_counter = 1;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::SimulationTestAccess::set_state(sim, 1, 2);
        nw::SimulationTestAccess::set_generation(sim, 1, 0xFFFFFFFFU);
        nw::SimulationTestAccess::organism_payload(sim, 1)
            .uniform_attempt_counter = 7;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }

    nw::Simulation source;
    CHECK(sup::create_cleared(source, 16, 16));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> base =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);
    {
        auto bad = base;
        sup::put_u32(bad, v3s::organism_slot_offset(0) +
                              v3s::kUniformCounterOffset,
                     1);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        const std::size_t base_slot = v3s::organism_slot_offset(1);
        sup::put_u8(bad, base_slot + v3s::kStateOffset, 2);
        sup::put_u32(bad, base_slot + v3s::kGenerationOffset, 0xFFFFFFFFU);
        sup::put_u32(bad, base_slot + v3s::kUniformCounterOffset, 3);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
}

// S9: invalid slot state and generation.
TEST(snapshot_v3_simulation_invalid_state_and_generation) {
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::SimulationTestAccess::set_state(sim, 0, 3);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::set_generation(sim, 0, 0);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::set_generation(sim, 0, 0xFFFFFFFFU);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::SimulationTestAccess::set_state(sim, 0, 0);
        nw::SimulationTestAccess::set_generation(sim, 0, 0xFFFFFFFFU);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::SimulationTestAccess::set_state(sim, 0, 2);
        nw::SimulationTestAccess::set_generation(sim, 0, 0);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }

    nw::Simulation source;
    CHECK(sup::create_cleared(source, 16, 16));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> base =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);
    {
        auto bad = base;
        sup::put_u8(bad, v3s::organism_slot_offset(0) + v3s::kStateOffset,
                    3);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        sup::put_u32(bad,
                     v3s::organism_slot_offset(0) +
                         v3s::kGenerationOffset,
                     0xFFFFFFFFU);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
}

// S10: Active count mismatch.
TEST(snapshot_v3_simulation_invalid_active_count) {
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
        nw::SimulationTestAccess::set_organism_count(sim, 0);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }

    nw::Simulation source;
    CHECK(sup::create_cleared(source, 16, 16));
    CHECK(sup::install_organism(source, 0, 1, 1,
                                 sup::make_physiology(), 1));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> base =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);
    for (const std::uint32_t count : {0U, 2U, 33U}) {
        auto bad = base;
        sup::put_u32(bad, v3s::kActiveOrganismsOffset, count);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
}

// S11: invalid Organism fields.
TEST(snapshot_v3_simulation_invalid_organism_fields) {
    auto make_active = [](nw::Simulation& sim) {
        CHECK(sup::create_cleared(sim, 16, 16));
        CHECK(sup::install_organism(sim, 0, 1, 1,
                                     sup::make_physiology(), 1));
    };
    {
        nw::Simulation sim;
        make_active(sim);
        nw::Organism& organism =
            nw::SimulationTestAccess::organism_payload(sim, 0);
        organism.phys.energy = organism.phys.max_energy + 1;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        make_active(sim);
        nw::SimulationTestAccess::organism_payload(sim, 0)
            .phys.alive = false;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        make_active(sim);
        nw::SimulationTestAccess::organism_payload(sim, 0).intent =
            static_cast<nw::MoveDir>(9);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        make_active(sim);
        nw::SimulationTestAccess::organism_payload(sim, 0).id.slot = 1;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        make_active(sim);
        nw::SimulationTestAccess::organism_payload(sim, 0).body.slot =
            nw::kMaxBodies;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        make_active(sim);
        nw::SimulationTestAccess::organism_payload(sim, 0)
            .body.generation = 0;
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }

    nw::Simulation source;
    make_active(source);
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> base =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t base_slot = v3s::organism_slot_offset(0);
    {
        auto bad = base;
        sup::put_u8(bad, base_slot + v3s::kAliveOffset, 2);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        sup::put_u8(bad, base_slot + v3s::kIntentOffset, 9);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        sup::put_i32(bad, base_slot + v3s::kEnergyOffset, 200000);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        sup::put_u32(bad, base_slot + v3s::kIdSlotOffset, 1);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        sup::put_u32(bad, base_slot + v3s::kBodySlotOffset,
                     static_cast<std::uint32_t>(nw::kMaxBodies));
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        sup::put_u32(bad, base_slot + v3s::kBodyGenerationOffset, 0);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
}

// S12: invalid tuning values.
TEST(snapshot_v3_simulation_invalid_tuning) {
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::PhysiologyTuning tuning = sim.physiology_tuning();
        tuning.default_max_energy = 0;
        nw::SimulationTestAccess::set_physiology_tuning(sim, tuning);
        expect_writer_error(sim, nw::SnapshotError::InvalidOrganism);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::FloraTuning tuning = sim.flora_tuning();
        tuning.species[0].max_biomass_milli = 0;
        nw::SimulationTestAccess::set_flora_tuning(sim, tuning);
        expect_writer_error(sim, nw::SnapshotError::InvalidFlora);
    }
    {
        nw::Simulation sim;
        CHECK(sup::create_cleared(sim, 16, 16));
        nw::EnvironmentTuning tuning = sim.environment_tuning();
        tuning.day_cycle_ticks = 0;
        nw::SimulationTestAccess::set_environment_tuning(sim, tuning);
        expect_writer_error(sim, nw::SnapshotError::SchemaMismatch);
    }

    nw::Simulation source;
    CHECK(sup::create_cleared(source, 16, 16));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> base =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);
    {
        auto bad = base;
        sup::put_i32(bad, v3s::kPhysiologyOffset, 0);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidOrganism);
    }
    {
        auto bad = base;
        sup::put_i32(bad,
                     v3s::kFloraOffset + v3s::kFloraSpeciesOffset,
                     0);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidFlora);
    }
    {
        auto bad = base;
        sup::put_u8(bad, v3s::kFloraOffset + v3s::kFloraReservedOffset, 1);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::InvalidFlora);
    }
    {
        auto bad = base;
        sup::put_u32(bad, v3s::kEnvironmentOffset +
                              v3s::kEnvironmentDayCycleOffset,
                     0);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::SchemaMismatch);
    }
    {
        auto bad = base;
        sup::put_u16(bad,
                     v3s::kEnvironmentOffset +
                         v3s::kEnvironmentReservedOffset,
                     1);
        nw::Simulation target = source;
        expect_parser_error(bad, target, nw::SnapshotError::SchemaMismatch);
    }
}

// S13: truncation, wrong size, null source and source I/O errors.
TEST(snapshot_v3_simulation_truncation_and_sources) {
    nw::Simulation source;
    CHECK(sup::create_cleared(source, 16, 16));
    CHECK(sup::install_organism(source, 0, 1, 1,
                                 sup::make_physiology(), 1));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> bytes =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);

    const std::array<std::size_t, 10> cuts{
        0,
        1,
        7,
        8,
        v3s::kPhysiologyOffset,
        v3s::kFloraOffset,
        v3s::kEnvironmentOffset,
        v3s::kActiveOrganismsOffset,
        v3s::organism_slot_offset(0) + 10,
        bytes.size() - 1};
    for (const std::size_t cut : cuts) {
        std::vector<std::uint8_t> truncated(
            bytes.begin(),
            bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        nw::Simulation target = source;
        CHECK(sup::parse_simulation(truncated, v3s::kSectionSize, target) ==
              nw::SnapshotError::Truncated);
    }

    {
        nw::Simulation target = source;
        nw::SnapshotSource input{};
        CHECK(nw::snapshot_v3_internal::parse_simulation_section_v3(
                  input, v3s::kSectionSize, target) ==
              nw::SnapshotError::InvalidSource);
    }
    {
        nw::Simulation target = source;
        CHECK(sup::parse_simulation(bytes, v3s::kSectionSize - 1,
                                    target) ==
              nw::SnapshotError::SchemaMismatch);
        CHECK(sup::parse_simulation(bytes, v3s::kSectionSize + 1,
                                    target) ==
              nw::SnapshotError::SchemaMismatch);
    }
    for (const std::size_t at :
         {std::size_t{0}, v3s::kFloraOffset,
          v3s::organism_slot_offset(0) + 10}) {
        sup::FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = at;
        fault.fault_result = nw::SnapshotReadResult::EndOfStream;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &sup::FaultSource::read;
        input.rewind = &sup::FaultSource::rewind;
        input.size = &sup::FaultSource::size;
        nw::Simulation target = source;
        CHECK(nw::snapshot_v3_internal::parse_simulation_section_v3(
                  input, v3s::kSectionSize, target) ==
              nw::SnapshotError::Truncated);
    }
    for (const std::size_t at :
         {std::size_t{0}, v3s::kFloraOffset,
          v3s::organism_slot_offset(0) + 10}) {
        sup::FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = at;
        fault.fault_result = nw::SnapshotReadResult::IoError;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &sup::FaultSource::read;
        input.rewind = &sup::FaultSource::rewind;
        input.size = &sup::FaultSource::size;
        nw::Simulation target = source;
        CHECK(nw::snapshot_v3_internal::parse_simulation_section_v3(
                  input, v3s::kSectionSize, target) ==
              nw::SnapshotError::IoError);
    }
}

// S14: writer sink failure reports IoError and leaves the source unchanged.
TEST(snapshot_v3_simulation_writer_sink_failure) {
    nw::Simulation source;
    CHECK(sup::create_cleared(source, 16, 16));
    CHECK(sup::install_organism(source, 0, 1, 1,
                                 sup::make_physiology(), 1));
    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> baseline =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);

    sup::FailingSink counter;
    {
        nw::SnapshotSink out{};
        out.context = &counter;
        out.write = &sup::FailingSink::write;
        CHECK(nw::snapshot_v3_internal::write_simulation_section_v3(
                  source, out) == nw::SnapshotError::None);
    }
    CHECK(counter.calls > 1);
    CHECK(counter.bytes == baseline);

    for (const std::size_t fail : {std::size_t{1}, counter.calls}) {
        sup::FailingSink sink;
        sink.fail_on_call = fail;
        nw::SnapshotSink out{};
        out.context = &sink;
        out.write = &sup::FailingSink::write;
        CHECK(nw::snapshot_v3_internal::write_simulation_section_v3(
                  source, out) == nw::SnapshotError::IoError);
        CHECK_EQ(sink.calls, fail);
    }

    CHECK(sup::write_simulation(source, error) == baseline);
    CHECK(error == nw::SnapshotError::None);
}

// S15: deterministic repeated writes and parse stability.
TEST(snapshot_v3_simulation_deterministic_repeated_writes) {
    nw::Simulation source;
    CHECK(sup::create_cleared(source, 32, 32));
    CHECK(sup::install_organism(source, 0, 1, 1,
                                 sup::make_physiology(), 1));
    CHECK(sup::install_organism(source, 1, 6, 1,
                                 sup::make_physiology(40000, 60000), 2));
    nw::SimulationTestAccess::organism_payload(source, 1)
        .uniform_attempt_counter = 0xFFFFFFFEU;

    nw::SnapshotError error = nw::SnapshotError::InvalidOrganism;
    const std::vector<std::uint8_t> first =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::vector<std::uint8_t> second =
        sup::write_simulation(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(first == second);

    nw::Simulation target = source;
    CHECK(sup::parse_simulation(first, first.size(), target) ==
          nw::SnapshotError::None);
    CHECK(sup::write_simulation(target, error) == first);
    CHECK(error == nw::SnapshotError::None);
}
