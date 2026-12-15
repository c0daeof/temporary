#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "neuralworld/neural_controller.h"
#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neural_controller_test_access.h"
#include "neural_network_test_access.h"
#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "snapshot_v3_controller_layout.h"
#include "snapshot_v3_controller_support.h"
#include "snapshot_v3_test_support.h"

namespace {

namespace cs = nw::test::snapshot_v3_controller_support;
namespace sup = nw::test::snapshot_v3_support;

nw::Network make_action_network() {
    nw::Network network;
    network.clear();
    network.set_schema_versions(3, 3);
    nw::NeuronId hidden;
    nw::NeuronId move_out;
    nw::NeuronId eat_out;
    (void)network.add_neuron(nw::NeuronKind::Hidden, nw::Activation::Identity,
                             0, 256, hidden);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             2, 0, move_out);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             10, 0, eat_out);
    nw::SynapseId synapse;
    (void)network.add_synapse(hidden, move_out, 256, synapse);
    (void)network.add_synapse(hidden, eat_out, 256, synapse);
    return network;
}

struct Fixture {
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t session_hash = 0;
};

bool make_base_session(nw::SimulationSession& session, Fixture& fixture) {
    if (!cs::create_session(session, 16, 16, 7)) {
        return false;
    }
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    if (!sup::install_organism(simulation, 0, 1, 1,
                                sup::make_physiology(50000, 100000), 1)) {
        return false;
    }
    nw::PlantId plant{};
    if (!sup::spawn_plant(simulation, 0, plant)) {
        return false;
    }
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(session), 0,
        nw::OrganismId{0, 1}, make_action_network());
    nw::SimulationTestAccess::organism_payload(simulation, 0)
        .uniform_attempt_counter = 3;
    nw::SimulationTestAccess::set_tick_count(simulation, 5);
    fixture.simulation_hash =
        nw::snapshot_v3_internal::simulation_state_hash_v3(simulation);
    fixture.controller_hash = nw::snapshot_v3_internal::controller_state_hash_v3(
        nw::SimulationSessionTestAccess::controller(session));
    fixture.session_hash =
        nw::snapshot_v3_internal::session_state_hash_v3(session);
    return true;
}

std::uint64_t session_hash(const nw::SimulationSession& session) {
    return nw::snapshot_v3_internal::session_state_hash_v3(session);
}

} // namespace

// H1: Equivalent independently constructed sessions hash identically.
TEST(snapshot_v3_hash_equivalent_sessions) {
    nw::SimulationSession first;
    nw::SimulationSession second;
    Fixture a{};
    Fixture b{};
    CHECK(make_base_session(first, a));
    CHECK(make_base_session(second, b));
    CHECK_EQ(a.simulation_hash, b.simulation_hash);
    CHECK_EQ(a.controller_hash, b.controller_hash);
    CHECK_EQ(a.session_hash, b.session_hash);
    CHECK_EQ(session_hash(first), session_hash(second));
}

// H2: Full restore preserves all three hashes.
TEST(snapshot_v3_hash_full_restore_preserves) {
    nw::SimulationSession source;
    Fixture fixture{};
    CHECK(make_base_session(source, fixture));
    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession target;
    CHECK(cs::parse_full(bytes, target) == nw::SnapshotError::None);
    CHECK_EQ(nw::snapshot_v3_internal::simulation_state_hash_v3(
                 target.simulation()),
             fixture.simulation_hash);
    CHECK_EQ(nw::snapshot_v3_internal::controller_state_hash_v3(
                 nw::SimulationSessionTestAccess::controller(target)),
             fixture.controller_hash);
    CHECK_EQ(session_hash(target), fixture.session_hash);
}

// H3: Each included domain changes the hash.
TEST(snapshot_v3_hash_domain_sensitivity) {
    struct Case {
        const char* name;
        void (*mutate)(nw::SimulationSession&);
    };
    const std::array<Case, 13> cases{{
        {"tick", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             nw::SimulationTestAccess::set_tick_count(sim, sim.tick_count() + 1);
         }},
        {"simulation_seed", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             nw::SimulationTestAccess::set_seed(sim, sim.seed() + 1);
         }},
        {"config_seed", [](nw::SimulationSession& s) {
             nw::SimulationSessionTestAccess::config(s).seed += 1;
         }},
        {"physiology_tuning", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             nw::PhysiologyTuning tuning = sim.physiology_tuning();
             tuning.basal_cost_per_tick += 1;
             nw::SimulationTestAccess::set_physiology_tuning(sim, tuning);
         }},
        {"flora_tuning", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             nw::FloraTuning tuning = sim.flora_tuning();
             tuning.species[0].growth_rate_milli += 1;
             nw::SimulationTestAccess::set_flora_tuning(sim, tuning);
         }},
        {"environment_tuning", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             nw::EnvironmentTuning tuning = sim.environment_tuning();
             tuning.day_cycle_ticks += 1;
             nw::SimulationTestAccess::set_environment_tuning(sim, tuning);
         }},
        {"active_counter", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             ++nw::SimulationTestAccess::organism_payload(sim, 0)
                   .uniform_attempt_counter;
         }},
        {"organism_field", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             --nw::SimulationTestAccess::organism_payload(sim, 0)
                   .phys.energy;
         }},
        {"plant_field", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             nw::SimulationTestAccess::plant_slot(sim, 0).biomass_milli -= 1;
         }},
        {"world_cell", [](nw::SimulationSession& s) {
             nw::Simulation& sim = nw::SimulationSessionTestAccess::simulation(s);
             nw::World& world = nw::SimulationTestAccess::world_mut(sim);
             const nw::CellType current = world.cell(15, 15);
             nw::WorldTestAccess::set_cell(
                 world, 15, 15,
                 current == nw::CellType::Empty ? nw::CellType::Soil
                                                : nw::CellType::Empty);
         }},
        {"controller_state", [](nw::SimulationSession& s) {
             nw::NeuralController& controller =
                 nw::SimulationSessionTestAccess::controller(s);
             nw::NeuralControllerTestAccess::set_state(controller, 0, 2);
         }},
        {"controller_neuron", [](nw::SimulationSession& s) {
             nw::NeuralController& controller =
                 nw::SimulationSessionTestAccess::controller(s);
             nw::Network& network =
                 nw::NeuralControllerTestAccess::network(controller, 0);
             ++nw::NetworkTestAccess::neuron(network, 0).bias_q8_8;
         }},
        {"controller_synapse", [](nw::SimulationSession& s) {
             nw::NeuralController& controller =
                 nw::SimulationSessionTestAccess::controller(s);
             nw::Network& network =
                 nw::NeuralControllerTestAccess::network(controller, 0);
             ++nw::NetworkTestAccess::synapse(network, 0).weight_q8_8;
         }},
    }};

    nw::SimulationSession base;
    Fixture fixture{};
    CHECK(make_base_session(base, fixture));
    for (const Case& test_case : cases) {
        nw::SimulationSession session;
        Fixture local{};
        CHECK(make_base_session(session, local));
        CHECK_EQ(session_hash(session), fixture.session_hash);
        test_case.mutate(session);
        CHECK_NE(session_hash(session), fixture.session_hash);
    }
}

// H4: Controller factory identity and factory seed are included.
TEST(snapshot_v3_hash_factory_identity) {
    nw::SimulationSession base;
    Fixture fixture{};
    CHECK(make_base_session(base, fixture));

    nw::SimulationSession seed_changed;
    Fixture local{};
    CHECK(make_base_session(seed_changed, local));
    nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(seed_changed);
    nw::NetworkFactory factory =
        nw::NeuralControllerTestAccess::factory(controller);
    factory.seed += 1;
    nw::NeuralControllerTestAccess::set_factory(controller, factory);
    CHECK_NE(session_hash(seed_changed), fixture.session_hash);

    nw::SimulationSession kind_changed;
    Fixture local2{};
    CHECK(make_base_session(kind_changed, local2));
    nw::NeuralController& controller2 =
        nw::SimulationSessionTestAccess::controller(kind_changed);
    nw::NetworkFactory factory2 =
        nw::NeuralControllerTestAccess::factory(controller2);
    factory2.build = &nw::build_default_network_schema2;
    nw::NeuralControllerTestAccess::set_factory(controller2, factory2);
    CHECK_NE(session_hash(kind_changed), fixture.session_hash);
}

// H5: Derived overlay and Free/Retired counters are excluded.
TEST(snapshot_v3_hash_exclusions) {
    nw::SimulationSession session;
    Fixture fixture{};
    CHECK(make_base_session(session, fixture));
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);

    const std::uint32_t plant_cell =
        nw::SimulationTestAccess::plant_slot(simulation, 0)
            .segments[0].cell_index;
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_overlay_ref(world, plant_cell, 0x0001U);
    CHECK_EQ(nw::snapshot_v3_internal::simulation_state_hash_v3(simulation),
             fixture.simulation_hash);
    CHECK_EQ(session_hash(session), fixture.session_hash);

    nw::SimulationTestAccess::organism_payload(simulation, 1)
        .uniform_attempt_counter = 9;
    CHECK_EQ(session_hash(session), fixture.session_hash);

    nw::SimulationTestAccess::set_state(simulation, 2, 2);
    nw::SimulationTestAccess::set_generation(simulation, 2, 0xFFFFFFFFU);
    const std::uint64_t retired_hash = session_hash(session);
    nw::SimulationTestAccess::organism_payload(simulation, 2)
        .uniform_attempt_counter = 7;
    CHECK_EQ(session_hash(session), retired_hash);
}

// H6: Stable cross-platform known vectors (explicit LE FNV-1a composition).
TEST(snapshot_v3_hash_known_vectors) {
    nw::SimulationSession empty;
    CHECK(cs::create_session(empty, 16, 16, 7));
    CHECK_EQ(nw::snapshot_v3_internal::simulation_state_hash_v3(
                 empty.simulation()),
             17509710344365467020ULL);
    CHECK_EQ(nw::snapshot_v3_internal::controller_state_hash_v3(
                 nw::SimulationSessionTestAccess::controller(empty)),
             14499015686607328917ULL);
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(empty),
             18314214409634354620ULL);

    nw::SimulationSession bound;
    CHECK(cs::create_session(bound, 16, 16, 7));
    nw::Network network;
    network.clear();
    network.set_schema_versions(3, 3);
    nw::NeuronId sense;
    nw::NeuronId move_out;
    nw::NeuronId eat_out;
    (void)network.add_neuron(nw::NeuronKind::Input, nw::Activation::Identity,
                             34, 0, sense);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             2, 0, move_out);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             10, 0, eat_out);
    nw::SynapseId synapse;
    (void)network.add_synapse(sense, move_out, 256, synapse);
    (void)network.add_synapse(sense, eat_out, 256, synapse);
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(bound), 0,
        nw::OrganismId{0, 1}, network);
    CHECK_EQ(nw::snapshot_v3_internal::controller_state_hash_v3(
                 nw::SimulationSessionTestAccess::controller(bound)),
             5722310749754782394ULL);
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(bound),
             4844478632590025774ULL);
}

// Production schema-3 default network serializes and hashes identically after
// a full restore; the unchanged empty-session vectors remain covered by H6.
TEST(snapshot_v3_hash_default_network_roundtrip) {
    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16, 7));
    nw::Network network;
    nw::NetworkBuildContext context{};
    CHECK(nw::build_default_network(network, context).ok());
    CHECK_EQ(network.active_synapse_count(), 50U);
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(session), 0,
        nw::OrganismId{0, 1}, network);

    const std::uint64_t sim_before =
        nw::snapshot_v3_internal::simulation_state_hash_v3(
            session.simulation());
    const std::uint64_t ctrl_before =
        nw::snapshot_v3_internal::controller_state_hash_v3(
            nw::SimulationSessionTestAccess::controller(session));
    const std::uint64_t session_before =
        nw::snapshot_v3_internal::session_state_hash_v3(session);

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(session, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(nw::snapshot_v3_internal::simulation_state_hash_v3(
                 restored.simulation()),
             sim_before);
    CHECK_EQ(nw::snapshot_v3_internal::controller_state_hash_v3(
                 nw::SimulationSessionTestAccess::controller(restored)),
             ctrl_before);
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(restored),
             session_before);
    CHECK(cs::controller_equal(
        nw::SimulationSessionTestAccess::controller(session),
        nw::SimulationSessionTestAccess::controller(restored)));
}
