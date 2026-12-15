#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neural_controller_test_access.h"
#include "neural_network_test_access.h"
#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "snapshot_v3_controller_layout.h"
#include "snapshot_v3_controller_support.h"
#include "snapshot_v3_plants_layout.h"
#include "snapshot_v3_test_support.h"

namespace {

namespace cs = nw::test::snapshot_v3_controller_support;
namespace sup = nw::test::snapshot_v3_support;

nw::Network make_action_network() {
    nw::Network network;
    network.clear();
    network.set_schema_versions(3, 3);
    nw::NeuronId sense;
    nw::NeuronId move_out;
    nw::NeuronId eat_out;
    // Input channel 34 is the Q8.8 energy ratio, always positive here.
    (void)network.add_neuron(nw::NeuronKind::Input, nw::Activation::Identity,
                             34, 0, sense);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             2, 0, move_out);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             10, 0, eat_out);
    nw::SynapseId synapse;
    (void)network.add_synapse(sense, move_out, 256, synapse);
    (void)network.add_synapse(sense, eat_out, 256, synapse);
    return network;
}

nw::Network make_old_empty_schema3() {
    nw::Network network;
    network.clear();
    network.set_schema_versions(3, 3);
    for (std::uint8_t channel = 0; channel < nw::kNeuralInputChannels;
         ++channel) {
        nw::NeuronId id{};
        (void)network.add_neuron(nw::NeuronKind::Input,
                                 nw::Activation::Identity, channel, 0, id);
    }
    for (std::uint8_t channel = 0; channel < nw::kNeuralOutputChannels;
         ++channel) {
        nw::NeuronId id{};
        (void)network.add_neuron(nw::NeuronKind::Output,
                                 nw::Activation::Identity, channel, 0, id);
    }
    return network;
}

std::uint32_t cell_index(const nw::Simulation& sim, int x, int y) {
    return static_cast<std::uint32_t>(sim.world().index_of(x, y));
}

bool build_action_session(nw::SimulationSession& session, bool bind_custom) {
    if (!cs::create_session(session, 32, 32, 7)) {
        return false;
    }
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::FloraTuning flora = simulation.flora_tuning();
    flora.species[0].growth_rate_milli = 0;
    flora.species[0].regen_rate_milli = 0;
    flora.species[1].growth_rate_milli = 0;
    flora.species[1].regen_rate_milli = 0;
    nw::SimulationTestAccess::set_flora_tuning(simulation, flora);

    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            if (!nw::WorldTestAccess::set_cell(world, x, y,
                                                nw::CellType::Empty)) {
                return false;
            }
        }
    }
    if (!sup::install_organism(simulation, 0, 7, 9,
                                sup::make_physiology(50000, 100000), 1)) {
        return false;
    }
    for (int y = 12; y < 32; ++y) {
        for (int x = 7; x <= 9; ++x) {
            if (!nw::WorldTestAccess::set_cell(world, x, y,
                                               nw::CellType::Soil)) {
                return false;
            }
        }
    }
    nw::Plant plant{};
    plant.state = nw::PlantState::Active;
    plant.generation = 1;
    plant.species = 1;
    plant.biomass_milli = 27000;
    plant.max_biomass_milli = 63000;
    plant.segment_count = 4;
    plant.segments[0] =
        nw::PlantSegment{cell_index(simulation, 10, 10),
                         nw::PlantSegmentKind::Root, 0, 0};
    plant.segments[1] =
        nw::PlantSegment{cell_index(simulation, 11, 10),
                         nw::PlantSegmentKind::Stem, 0, 9000};
    plant.segments[2] =
        nw::PlantSegment{cell_index(simulation, 12, 10),
                         nw::PlantSegmentKind::Leaf, 0, 9000};
    plant.segments[3] =
        nw::PlantSegment{cell_index(simulation, 13, 10),
                         nw::PlantSegmentKind::Leaf, 0, 9000};
    nw::SimulationTestAccess::plant_slot(simulation, 0) = plant;
    nw::SimulationTestAccess::set_plant_count(simulation, 1);
    if (nw::snapshot_v3_internal::rebuild_plant_overlay_v3(simulation) !=
        nw::SnapshotError::None) {
        return false;
    }
    if (bind_custom) {
        cs::set_bound_network(
            nw::SimulationSessionTestAccess::controller(session), 0,
            nw::OrganismId{0, 1}, make_action_network());
    }
    return true;
}

std::uint64_t session_hash(const nw::SimulationSession& session) {
    return nw::snapshot_v3_internal::session_state_hash_v3(session);
}

std::uint64_t simulation_hash(const nw::SimulationSession& session) {
    return nw::snapshot_v3_internal::simulation_state_hash_v3(
        session.simulation());
}

void expect_equivalent(const nw::SimulationSession& a,
                       const nw::SimulationSession& b) {
    CHECK(cs::controller_equal(
        nw::SimulationSessionTestAccess::controller(a),
        nw::SimulationSessionTestAccess::controller(b)));
    CHECK_EQ(simulation_hash(a), simulation_hash(b));
    CHECK_EQ(session_hash(a), session_hash(b));
    CHECK(sup::simulations_equal(a.simulation(), b.simulation()));
    CHECK(sup::capture_overlay(a.simulation()) ==
          sup::capture_overlay(b.simulation()));
}

} // namespace

// Behavioral: the controller state changes the observed action.
TEST(snapshot_v3_behavioral_controller_affects_action) {
    nw::SimulationSession custom;
    nw::SimulationSession control;
    CHECK(build_action_session(custom, true));
    CHECK(build_action_session(control, false));

    CHECK(custom.tick().ok());
    CHECK(control.tick().ok());

    const nw::Plant& custom_plant =
        nw::SimulationTestAccess::plant_slot(custom.simulation(), 0);
    const nw::Plant& control_plant =
        nw::SimulationTestAccess::plant_slot(control.simulation(), 0);
    CHECK_EQ(custom_plant.biomass_milli, 26750);   // Eat East: one bite
    CHECK_EQ(custom_plant.segments[1].remaining_tissue_milli, 8750U);
    CHECK_EQ(control_plant.biomass_milli, 27000);  // default network: no Eat
    CHECK_EQ(control_plant.segments[1].remaining_tissue_milli, 9000U);

    const nw::Milli custom_energy =
        nw::SimulationTestAccess::organism_payload(custom.simulation(), 0)
            .phys.energy;
    const nw::Milli control_energy =
        nw::SimulationTestAccess::organism_payload(control.simulation(), 0)
            .phys.energy;
    CHECK(custom_energy > control_energy);

    const nw::Network& network = nw::NeuralControllerTestAccess::network(
        nw::SimulationSessionTestAccess::controller(custom), 0);
    CHECK(nw::NetworkTestAccess::neuron(network, 1).output_q8_8 > 0);
    CHECK(nw::NetworkTestAccess::neuron(network, 2).output_q8_8 > 0);
}

// Behavioral: continuous vs fully restored session across multiple ticks.
TEST(snapshot_v3_behavioral_continuation) {
    nw::SimulationSession reference;
    CHECK(build_action_session(reference, true));
    const std::uint64_t pre_sim = simulation_hash(reference);
    const std::uint64_t pre_session = session_hash(reference);

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(reference, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);

    expect_equivalent(reference, restored);
    CHECK_EQ(simulation_hash(restored), pre_sim);
    CHECK_EQ(session_hash(restored), pre_session);

    for (int tick = 0; tick < 3; ++tick) {
        CHECK(reference.tick().ok());
        CHECK(restored.tick().ok());
        expect_equivalent(reference, restored);

        std::vector<std::uint8_t> reference_bytes;
        std::vector<std::uint8_t> restored_bytes;
        CHECK(cs::write_full(reference, reference_bytes) ==
              nw::SnapshotError::None);
        CHECK(cs::write_full(restored, restored_bytes) ==
              nw::SnapshotError::None);
        CHECK(reference_bytes == restored_bytes);
    }

    const nw::Plant& plant =
        nw::SimulationTestAccess::plant_slot(reference.simulation(), 0);
    CHECK_EQ(plant.biomass_milli, 26250);  // three 250-unit bites
    CHECK_EQ(plant.segments[1].remaining_tissue_milli, 8750U);
    CHECK_EQ(plant.segments[2].remaining_tissue_milli, 8750U);
    CHECK_EQ(plant.segments[3].remaining_tissue_milli, 8750U);
    CHECK_EQ(nw::SimulationTestAccess::organism_payload(
                 reference.simulation(), 0)
                 .uniform_attempt_counter,
             3U);
    CHECK_EQ(nw::SimulationTestAccess::organism_payload(
                 reference.simulation(), 0)
                 .phys.energy,
             nw::SimulationTestAccess::organism_payload(
                 restored.simulation(), 0)
                 .phys.energy);
}

// Old saved schema-3 networks with zero synapses restore without migration.
TEST(snapshot_v3_old_empty_schema3_restores_without_migration) {
    nw::SimulationSession reference;
    CHECK(cs::create_session(reference, 16, 16, 7));
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(reference);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            CHECK(nw::WorldTestAccess::set_cell(world, x, y,
                                                nw::CellType::Empty));
        }
    }
    for (int x = 0; x < 16; ++x) {
        CHECK(nw::WorldTestAccess::set_cell(world, x, 7, nw::CellType::Soil));
    }
    CHECK(sup::install_organism(simulation, 0, 4, 4,
                                sup::make_physiology(), 1));
    nw::ItemId food{};
    CHECK(simulation.spawn_item(sup::make_food(), 7, 5, food).ok());

    const nw::Network old_empty = make_old_empty_schema3();
    CHECK(old_empty.validate().ok());
    CHECK_EQ(old_empty.active_neuron_count(), 94U);
    CHECK_EQ(old_empty.active_synapse_count(), 0U);
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(reference), 0,
        nw::OrganismId{0, 1}, old_empty);

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(reference, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK(cs::controller_equal(
        nw::SimulationSessionTestAccess::controller(reference),
        nw::SimulationSessionTestAccess::controller(restored)));
    CHECK_EQ(simulation_hash(restored), simulation_hash(reference));
    CHECK_EQ(session_hash(restored), session_hash(reference));

    const nw::Network& restored_network =
        nw::NeuralControllerTestAccess::network(
            nw::SimulationSessionTestAccess::controller(restored), 0);
    CHECK_EQ(restored_network.active_neuron_count(), 94U);
    CHECK_EQ(restored_network.active_synapse_count(), 0U);
    CHECK(restored_network.validate().ok());
    CHECK(restored.simulation().item(food) != nullptr);

    const int before_x = 4;
    const int before_y = 4;
    for (int tick = 0; tick < 3; ++tick) {
        CHECK(reference.tick().ok());
        CHECK(restored.tick().ok());
        expect_equivalent(reference, restored);
        CHECK_EQ(restored.simulation().world().body(
                     restored.simulation().organism(nw::OrganismId{0, 1})
                         ->body)
                     ->x,
                 before_x);
        CHECK_EQ(restored.simulation().world().body(
                     restored.simulation().organism(nw::OrganismId{0, 1})
                         ->body)
                     ->y,
                 before_y);
        CHECK(restored.simulation().item(food) != nullptr);
    }
    const nw::Network& after_network =
        nw::NeuralControllerTestAccess::network(
            nw::SimulationSessionTestAccess::controller(restored), 0);
    CHECK_EQ(after_network.active_synapse_count(), 0U);
}
