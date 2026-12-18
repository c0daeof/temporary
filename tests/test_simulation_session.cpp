#include "test_framework.h"

#include <array>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "neural_controller_test_access.h"
#include "scripted_controller.h"
#include "simulation_test_access.h"
#include "world_test_access.h"
#include "simulation_session_test_access.h"
#include "neural_network_test_access.h"
#include "snapshot_v3_controller_support.h"
#include "neuralworld/hash.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/sensors.h"
#include "neuralworld/simulation_session.h"

namespace {

using nw::Config;
using nw::Network;
using nw::NetworkBuildContext;
using nw::NetworkFactory;
using nw::NetworkResult;
using nw::NeuralController;
using nw::OrganismId;
using nw::CellType;
using nw::Physiology;
using nw::Simulation;
using nw::SimulationSession;
using nw::World;
using nw::SimulationSessionConfig;

static_assert(!std::is_copy_constructible<SimulationSession>::value,
              "SimulationSession must not be copy constructible");
static_assert(!std::is_copy_assignable<SimulationSession>::value,
              "SimulationSession must not be copy assignable");
static_assert(!std::is_move_constructible<SimulationSession>::value,
              "SimulationSession must not be move constructible");
static_assert(!std::is_move_assignable<SimulationSession>::value,
              "SimulationSession must not be move assignable");

template <typename T, typename = void>
struct has_public_controller : std::false_type {};

template <typename T>
struct has_public_controller<
    T, std::void_t<decltype(std::declval<const T&>().controller())>>
    : std::true_type {};

static_assert(!has_public_controller<SimulationSession>::value,
              "SimulationSession must not expose NeuralController");

static_assert(noexcept(std::declval<const SimulationSession&>().simulation_hash()),
              "SimulationSession::simulation_hash must be noexcept");
static_assert(noexcept(std::declval<const SimulationSession&>().controller_hash()),
              "SimulationSession::controller_hash must be noexcept");
static_assert(noexcept(std::declval<const SimulationSession&>().state_hash()),
              "SimulationSession::state_hash must be noexcept");
static_assert(noexcept(std::declval<const nw::World&>().state_hash()),
              "World::state_hash must be noexcept");
static_assert(noexcept(std::declval<const nw::Simulation&>().state_hash()),
              "Simulation::state_hash must be noexcept");

Config make_config(std::uint32_t width = 256, std::uint32_t height = 128,
                   std::uint64_t seed = 1) {
    Config config{};
    config.world_width = width;
    config.world_height = height;
    config.seed = seed;
    return config;
}

SimulationSessionConfig make_session_config() {
    SimulationSessionConfig config{};
    config.config = make_config();
    config.tuning = nw::kDefaultPhysiologyTuning;
    config.factory = NetworkFactory{};
    return config;
}

Physiology make_physiology() {
    Physiology physiology{};
    physiology.energy = nw::kDefaultPhysiologyTuning.initial_energy;
    physiology.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    physiology.health = nw::kDefaultPhysiologyTuning.initial_health;
    physiology.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    physiology.age_ticks = 0;
    physiology.alive = true;
    return physiology;
}

NetworkResult custom_factory(Network& out,
                             const NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    return NetworkResult{};
}

bool controller_slots_equal(const NeuralController& a,
                            const NeuralController& b, std::uint32_t slot) {
    if (nw::NeuralControllerTestAccess::is_empty(a, slot) !=
            nw::NeuralControllerTestAccess::is_empty(b, slot) ||
        nw::NeuralControllerTestAccess::is_bound(a, slot) !=
            nw::NeuralControllerTestAccess::is_bound(b, slot) ||
        nw::NeuralControllerTestAccess::is_failed(a, slot) !=
            nw::NeuralControllerTestAccess::is_failed(b, slot)) {
        return false;
    }
    const OrganismId a_id = nw::NeuralControllerTestAccess::organism(a, slot);
    const OrganismId b_id = nw::NeuralControllerTestAccess::organism(b, slot);
    if (a_id.slot != b_id.slot || a_id.generation != b_id.generation) {
        return false;
    }
    const Network& a_network = nw::NeuralControllerTestAccess::network(a, slot);
    const Network& b_network = nw::NeuralControllerTestAccess::network(b, slot);
    if (a_network.active_neuron_count() != b_network.active_neuron_count() ||
        a_network.active_synapse_count() != b_network.active_synapse_count()) {
        return false;
    }
    for (std::uint16_t neuron = 0; neuron < nw::kMaxNeuronsPerNetwork;
         ++neuron) {
        if (nw::NetworkTestAccess::neuron(a_network, neuron).output_q8_8 !=
            nw::NetworkTestAccess::neuron(b_network, neuron).output_q8_8) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST(simulation_session_create_and_tick) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    CHECK_EQ(session.simulation().world().width(), 256u);
    CHECK_EQ(session.simulation().organism_count(), std::size_t{0});
    CHECK_EQ(session.simulation().tick_count(), 0u);
    CHECK(session.tick().ok());
    CHECK_EQ(session.simulation().tick_count(), 1u);
    CHECK(session.tick().ok());
    CHECK_EQ(session.simulation().tick_count(), 2u);
}

TEST(simulation_session_rejects_invalid_config_and_custom_factory) {
    SimulationSession invalid;
    SimulationSessionConfig invalid_config = make_session_config();
    invalid_config.config.world_width = 0;
    CHECK(!SimulationSession::create(invalid_config, invalid).ok());
    CHECK_EQ(invalid.simulation().world().width(), 0u);
    CHECK(!invalid.tick().ok());

    SimulationSession custom;
    SimulationSessionConfig custom_config = make_session_config();
    custom_config.factory = NetworkFactory{&custom_factory, 0};
    CHECK(!SimulationSession::create(custom_config, custom).ok());
    CHECK_EQ(custom.simulation().world().width(), 0u);

    SimulationSession before_create;
    OrganismId id{};
    CHECK(!before_create.tick().ok());
    CHECK(!before_create.spawn_in_cave(make_physiology(), id).ok());
    CHECK(!before_create.remove_organism(OrganismId{0, 1}).ok());
    CHECK(!before_create.reset().ok());
}

TEST(simulation_session_spawn_and_neural_binding) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    CHECK(nw::NeuralControllerTestAccess::is_empty(nw::SimulationSessionTestAccess::controller(session), 0));

    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK_EQ(id.slot, 0u);
    CHECK_EQ(id.generation, 1u);
    CHECK(nw::NeuralControllerTestAccess::is_empty(nw::SimulationSessionTestAccess::controller(session), 0));

    CHECK(session.tick().ok());
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 0));
    const OrganismId bound =
        nw::NeuralControllerTestAccess::organism(nw::SimulationSessionTestAccess::controller(session), 0);
    CHECK_EQ(bound.slot, id.slot);
    CHECK_EQ(bound.generation, id.generation);
    CHECK_EQ(nw::NeuralControllerTestAccess::network(nw::SimulationSessionTestAccess::controller(session), 0)
                 .active_neuron_count(),
             94u);

    CHECK(session.tick().ok());
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 0));
}

TEST(simulation_session_remove_and_reuse_generation) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    std::array<OrganismId, 2> ids{};
    CHECK(session.spawn_initial_group(make_physiology(), 2, ids.data(),
                                      ids.size())
              .ok());
    CHECK(session.tick().ok());
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 0));
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 1));

    CHECK(session.remove_organism(ids[0]).ok());
    OrganismId reused{};
    CHECK(session.spawn_in_cave(make_physiology(), reused).ok());
    CHECK_EQ(reused.slot, 0u);
    CHECK_EQ(reused.generation, 2u);
    CHECK(session.tick().ok());
    const OrganismId bound =
        nw::NeuralControllerTestAccess::organism(nw::SimulationSessionTestAccess::controller(session), 0);
    CHECK_EQ(bound.generation, 2u);
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 0));
}

TEST(simulation_session_reset_clears_simulation_and_controller) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    std::array<OrganismId, 3> ids{};
    CHECK(session.spawn_initial_group(make_physiology(), 3, ids.data(),
                                      ids.size())
              .ok());
    CHECK(session.tick().ok());
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 0));
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 1));
    CHECK(nw::NeuralControllerTestAccess::is_bound(nw::SimulationSessionTestAccess::controller(session), 2));

    CHECK(session.reset().ok());
    CHECK_EQ(session.simulation().tick_count(), 0u);
    CHECK_EQ(session.simulation().organism_count(), std::size_t{0});
    for (std::uint32_t slot = 0; slot < nw::kMaxOrganisms; ++slot) {
        CHECK(nw::NeuralControllerTestAccess::is_empty(nw::SimulationSessionTestAccess::controller(session),
                                                       slot));
    }

    CHECK(session.tick().ok());
    CHECK_EQ(session.simulation().tick_count(), 1u);
}

TEST(simulation_session_null_factory_normalizes) {
    SimulationSession session;
    SimulationSessionConfig config = make_session_config();
    config.factory.build = nullptr;
    CHECK(SimulationSession::create(config, session).ok());
    CHECK(session.tick().ok());
}

TEST(simulation_session_is_deterministic) {
    SimulationSession first;
    SimulationSession second;
    CHECK(SimulationSession::create(make_session_config(), first).ok());
    CHECK(SimulationSession::create(make_session_config(), second).ok());

    std::array<OrganismId, 2> first_ids{};
    std::array<OrganismId, 2> second_ids{};
    CHECK(first.spawn_initial_group(make_physiology(), 2, first_ids.data(),
                                    first_ids.size())
              .ok());
    CHECK(second.spawn_initial_group(make_physiology(), 2, second_ids.data(),
                                     second_ids.size())
              .ok());
    for (std::size_t i = 0; i < first_ids.size(); ++i) {
        CHECK_EQ(first_ids[i].slot, second_ids[i].slot);
        CHECK_EQ(first_ids[i].generation, second_ids[i].generation);
    }

    for (int tick = 0; tick < 6; ++tick) {
        CHECK(first.tick().ok());
        CHECK(second.tick().ok());
        CHECK_EQ(first.simulation().state_hash(),
                 second.simulation().state_hash());
        for (std::uint32_t slot = 0; slot < nw::kMaxOrganisms; ++slot) {
            CHECK(controller_slots_equal(nw::SimulationSessionTestAccess::controller(first),
                                         nw::SimulationSessionTestAccess::controller(second), slot));
        }
    }
}

TEST(simulation_session_hash_delegates_and_is_stable) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    CHECK_EQ(session.simulation_hash(), session.simulation().state_hash());
    CHECK_EQ(session.controller_hash(),
             nw::SimulationSessionTestAccess::controller(session).state_hash());

    const std::uint64_t first = session.state_hash();
    CHECK_EQ(session.state_hash(), first);
    CHECK(session.tick().ok());
    CHECK_NE(session.state_hash(), first);
}

TEST(simulation_session_hash_expected_encoding) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const Config& config = nw::SimulationSessionTestAccess::config(session);

    nw::Fnv1a64 expected;
    expected.update_u16(1);
    expected.update_u8(static_cast<std::uint8_t>(1));
    expected.update_u64(config.seed);
    const std::array<std::uint8_t, 4> simu{{
        static_cast<std::uint8_t>('S'), static_cast<std::uint8_t>('I'),
        static_cast<std::uint8_t>('M'), static_cast<std::uint8_t>('U')}};
    expected.update_bytes(simu.data(), simu.size());
    expected.update_u64(session.simulation_hash());
    const std::array<std::uint8_t, 4> neur{{
        static_cast<std::uint8_t>('N'), static_cast<std::uint8_t>('E'),
        static_cast<std::uint8_t>('U'), static_cast<std::uint8_t>('R')}};
    expected.update_bytes(neur.data(), neur.size());
    expected.update_u64(session.controller_hash());

    CHECK_EQ(expected.value(), session.state_hash());
}

TEST(simulation_session_hash_uninitialized_and_initialized) {
    SimulationSession empty;
    const std::uint64_t first = empty.state_hash();
    CHECK_EQ(empty.state_hash(), first);

    SimulationSession initialized;
    CHECK(SimulationSession::create(make_session_config(), initialized).ok());
    CHECK_NE(empty.state_hash(), initialized.state_hash());
}

TEST(simulation_session_hash_config_sensitivity) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    Config& config = nw::SimulationSessionTestAccess::config(session);
    const std::uint64_t first = session.state_hash();

    config.seed += 1;
    const std::uint64_t seed_changed = session.state_hash();
    CHECK_NE(seed_changed, first);

    config.log_level = nw::LogLevel::Debug;
    CHECK_EQ(session.state_hash(), seed_changed);
}

TEST(simulation_session_hash_simulation_and_world_sensitivity) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    const std::uint64_t first = session.state_hash();

    nw::SimulationTestAccess::set_tick_count(simulation, 9);
    const std::uint64_t tick_changed = session.state_hash();
    CHECK_NE(tick_changed, first);

    World& world = nw::SimulationTestAccess::world_mut(simulation);
    const CellType original = world.cell(0, 0);
    const CellType changed =
        original == CellType::Soil ? CellType::Empty : CellType::Soil;
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, changed));
    CHECK_NE(session.state_hash(), tick_changed);
}

TEST(simulation_session_hash_controller_sensitivity) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    const std::uint64_t first = session.state_hash();

    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    nw::NetworkTestAccess::neuron(network, 0).output_q8_8 = 7;
    CHECK_NE(session.state_hash(), first);
}

TEST(simulation_session_hash_spawn_sensitivity) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const std::uint64_t first = session.state_hash();
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK_NE(session.state_hash(), first);
}

TEST(simulation_session_hash_existing_organism_state_sensitivity) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());

    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }

    const std::uint64_t before = session.state_hash();
    organism->phys.energy += 1;
    const std::uint64_t changed = session.state_hash();
    CHECK_NE(changed, before);
    CHECK_EQ(session.state_hash(), changed);
}

TEST(simulation_session_hash_bound_recurrent_output_sensitivity) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());

    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);

    nw::Neuron* target = nullptr;
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        nw::Neuron& neuron = nw::NetworkTestAccess::neuron(network, slot);
        if (neuron.id.slot == slot &&
            neuron.kind != nw::NeuronKind::Input) {
            target = &neuron;
            break;
        }
    }
    CHECK(target != nullptr);
    if (target == nullptr) {
        return;
    }

    const std::uint64_t controller_before = session.controller_hash();
    const std::uint64_t state_before = session.state_hash();
    target->output_q8_8 = 7;
    const std::uint64_t controller_changed = session.controller_hash();
    const std::uint64_t state_changed = session.state_hash();
    CHECK_NE(controller_changed, controller_before);
    CHECK_NE(state_changed, state_before);
    CHECK_EQ(session.controller_hash(), controller_changed);
    CHECK_EQ(session.state_hash(), state_changed);
}

namespace {

nw::ItemValue make_session_food(std::uint16_t quantity = 5) {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = quantity;
    value.unit_mass = 100;
    value.unit_nutrition = 4000;
    value.freshness = 900;
    value.decay_per_tick = 0;
    return value;
}

nw::ItemValue make_session_material() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Material;
    value.kind = nw::ItemKind::TestMaterial;
    value.quantity = 1;
    value.unit_mass = 250;
    value.unit_nutrition = 0;
    value.freshness = nw::kMilliPerUnit;
    value.decay_per_tick = 0;
    return value;
}

bool find_free_cell(const nw::Simulation& simulation, int& x, int& y) {
    const nw::World& world = simulation.world();
    for (int row = 0; row < static_cast<int>(world.height()); ++row) {
        for (int column = 0; column < static_cast<int>(world.width());
             ++column) {
            if (world.cell(column, row) != nw::CellType::Empty) {
                continue;
            }
            if (world.body_at(column, row, nullptr) ||
                world.item_at(column, row, nullptr)) {
                continue;
            }
            x = column;
            y = row;
            return true;
        }
    }
    return false;
}

} // namespace

TEST(simulation_session_spawn_and_remove_item_passthrough) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());

    int food_x = 0;
    int food_y = 0;
    CHECK(find_free_cell(session.simulation(), food_x, food_y));
    nw::ItemId food_id{};
    CHECK(session.spawn_item(make_session_food(), food_x, food_y, food_id)
              .ok());
    CHECK(food_id.is_valid());
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
    const nw::Item* food = session.simulation().item(food_id);
    CHECK(food != nullptr);
    if (food != nullptr) {
        CHECK(food->value.category == nw::ItemCategory::Food);
        CHECK_EQ(food->value.quantity, std::uint16_t{5});
        CHECK_EQ(food->x, food_x);
        CHECK_EQ(food->y, food_y);
    }
    nw::ItemId at_cell{};
    CHECK(session.simulation().item_at(food_x, food_y, &at_cell));
    CHECK_EQ(at_cell.slot, food_id.slot);
    CHECK_EQ(at_cell.generation, food_id.generation);

    int material_x = 0;
    int material_y = 0;
    CHECK(find_free_cell(session.simulation(), material_x, material_y));
    nw::ItemId material_id{};
    CHECK(session.spawn_item(make_session_material(), material_x, material_y,
                             material_id)
              .ok());
    CHECK(material_id.is_valid());
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{2});

    CHECK(session.remove_item(food_id).ok());
    CHECK(session.simulation().item(food_id) == nullptr);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
    CHECK(session.simulation().item(material_id) != nullptr);
}

TEST(simulation_session_item_passthrough_matches_direct_simulation) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    int x = 0;
    int y = 0;
    CHECK(find_free_cell(session.simulation(), x, y));
    nw::ItemId session_id{};
    CHECK(session.spawn_item(make_session_food(), x, y, session_id).ok());

    Simulation direct;
    CHECK(Simulation::create(make_config(), direct).ok());
    nw::ItemId direct_id{};
    CHECK(direct.spawn_item(make_session_food(), x, y, direct_id).ok());

    CHECK_EQ(session.simulation_hash(), direct.state_hash());
    CHECK_EQ(session_id.slot, direct_id.slot);
    CHECK_EQ(session_id.generation, direct_id.generation);
}

TEST(simulation_session_item_scene_is_deterministic) {
    SimulationSession first;
    SimulationSession second;
    CHECK(SimulationSession::create(make_session_config(), first).ok());
    CHECK(SimulationSession::create(make_session_config(), second).ok());

    int first_x = 0;
    int first_y = 0;
    CHECK(find_free_cell(first.simulation(), first_x, first_y));
    nw::ItemId first_id{};
    CHECK(first.spawn_item(make_session_food(), first_x, first_y, first_id)
              .ok());

    int second_x = 0;
    int second_y = 0;
    CHECK(find_free_cell(second.simulation(), second_x, second_y));
    nw::ItemId second_id{};
    CHECK(second.spawn_item(make_session_food(), second_x, second_y, second_id)
              .ok());

    CHECK_EQ(first.simulation_hash(), second.simulation_hash());
    CHECK_EQ(first.state_hash(), second.state_hash());
    CHECK_EQ(first_id.slot, second_id.slot);
    CHECK_EQ(first_id.generation, second_id.generation);
}

TEST(simulation_session_item_passthrough_rejects_invalid_arguments) {
    SimulationSession uninitialized;
    nw::ItemId out{};
    CHECK(!uninitialized.spawn_item(make_session_food(), 0, 0, out).ok());
    CHECK(!out.is_valid());
    CHECK(!uninitialized.remove_item(nw::ItemId{0, 1}).ok());

    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    int x = 0;
    int y = 0;
    CHECK(find_free_cell(session.simulation(), x, y));

    nw::ItemValue invalid_quantity = make_session_food();
    invalid_quantity.quantity = 0;
    nw::ItemId rejected{};
    CHECK(!session.spawn_item(invalid_quantity, x, y, rejected).ok());
    CHECK(!rejected.is_valid());

    CHECK(!session.spawn_item(make_session_food(), -1, 0, rejected).ok());
    CHECK(!session.remove_item(nw::ItemId{}).ok());

    OrganismId organism{};
    CHECK(session.spawn_in_cave(make_physiology(), organism).ok());
    const nw::Organism* spawned = session.simulation().organism(organism);
    CHECK(spawned != nullptr);
    if (spawned != nullptr) {
        const nw::Body* body =
            session.simulation().world().body(spawned->body);
        CHECK(body != nullptr);
        if (body != nullptr) {
            CHECK(!session.spawn_item(make_session_food(), body->x, body->y,
                                      rejected)
                       .ok());
        }
    }
}

TEST(simulation_session_explicit_controller_moves_through_core) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const nw::Body* before_body = session.simulation().world().body(
        session.simulation().organism(id)->body);
    CHECK(before_body != nullptr);
    if (before_body == nullptr) {
        return;
    }
    const int start_x = before_body->x;
    const std::uint64_t controller_before = session.controller_hash();

    const std::array<nw::MoveDir, 1> sequence{nw::MoveDir::E};
    nw::test::ScriptedController<1> controller(sequence);
    CHECK(session.tick(controller).ok());
    CHECK_EQ(session.simulation().tick_count(), 1u);

    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        const nw::Body* moved = session.simulation().world().body(organism->body);
        CHECK(moved != nullptr);
        if (moved != nullptr) {
            CHECK_EQ(moved->x, start_x + 1);
            CHECK_EQ(organism->intent, nw::MoveDir::E);
        }
    }
    // The explicit-controller path must not touch the internal NeuralController.
    CHECK(nw::NeuralControllerTestAccess::is_empty(
        nw::SimulationSessionTestAccess::controller(session), 0));
    CHECK_EQ(session.controller_hash(), controller_before);
}

TEST(simulation_session_explicit_controller_is_deterministic) {
    const std::array<nw::MoveDir, 8> sequence{
        nw::MoveDir::E, nw::MoveDir::S, nw::MoveDir::E, nw::MoveDir::S,
        nw::MoveDir::W, nw::MoveDir::S, nw::MoveDir::E, nw::MoveDir::S};

    SimulationSession first;
    SimulationSession second;
    CHECK(SimulationSession::create(make_session_config(), first).ok());
    CHECK(SimulationSession::create(make_session_config(), second).ok());
    OrganismId first_id{};
    OrganismId second_id{};
    CHECK(first.spawn_in_cave(make_physiology(), first_id).ok());
    CHECK(second.spawn_in_cave(make_physiology(), second_id).ok());

    nw::test::ScriptedController<8> first_controller(sequence);
    nw::test::ScriptedController<8> second_controller(sequence);
    for (int i = 0; i < 40; ++i) {
        CHECK(first.tick(first_controller).ok());
        CHECK(second.tick(second_controller).ok());
    }
    CHECK_EQ(first.state_hash(), second.state_hash());
    CHECK_EQ(first.simulation().state_hash(), second.simulation().state_hash());

    const nw::Body* a = first.simulation().world().body(
        first.simulation().organism(first_id)->body);
    const nw::Body* b = second.simulation().world().body(
        second.simulation().organism(second_id)->body);
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    if (a != nullptr && b != nullptr) {
        CHECK_EQ(a->x, b->x);
        CHECK_EQ(a->y, b->y);
    }
}

TEST(simulation_session_explicit_controller_respects_world_bounds) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const nw::World::CellRect cave = session.simulation().world().start_cave();

    const std::array<nw::MoveDir, 1> sequence{nw::MoveDir::E};
    nw::test::ScriptedController<1> controller(sequence);
    for (int i = 0; i < 60; ++i) {
        CHECK(session.tick(controller).ok());
    }

    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        const nw::Body* body =
            session.simulation().world().body(organism->body);
        CHECK(body != nullptr);
        if (body != nullptr) {
            CHECK_EQ(body->x, cave.x + cave.width - 3);
            CHECK_EQ(body->y, cave.y + cave.height - 3);
        }
    }
    CHECK(session.simulation().world().body_count() == std::size_t{1});
}

TEST(simulation_session_normal_tick_still_uses_neural_controller) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());

    const std::array<nw::MoveDir, 1> sequence{nw::MoveDir::E};
    nw::test::ScriptedController<1> controller(sequence);
    CHECK(session.tick(controller).ok());
    CHECK(nw::NeuralControllerTestAccess::is_empty(
        nw::SimulationSessionTestAccess::controller(session), 0));
    const std::uint64_t controller_before = session.controller_hash();

    const nw::Body* before_body = session.simulation().world().body(
        session.simulation().organism(id)->body);
    CHECK(before_body != nullptr);
    if (before_body == nullptr) {
        return;
    }
    const int before_x = before_body->x;
    const int before_y = before_body->y;

    CHECK(session.tick().ok());
    CHECK(nw::NeuralControllerTestAccess::is_bound(
        nw::SimulationSessionTestAccess::controller(session), 0));
    CHECK_NE(session.controller_hash(), controller_before);

    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        const nw::Body* after_body =
            session.simulation().world().body(organism->body);
        CHECK(after_body != nullptr);
        if (after_body != nullptr) {
            // This cave-spawn fixture is unsupported, so the production
            // network emits no exploration Move; Gravity still lowers the
            // body by one cell in the same tick.
            CHECK_EQ(after_body->x, before_x);
            CHECK_EQ(after_body->y, before_y + 1);
        }
    }
    const nw::Network* network = session.network(id);
    CHECK(network != nullptr);
    if (network != nullptr) {
        CHECK_EQ(network->active_neuron_count(), 94u);
        CHECK_EQ(network->active_synapse_count(), 80u);
    }
}

TEST(simulation_session_explicit_controller_requires_initialized_session) {
    SimulationSession session;
    const std::array<nw::MoveDir, 1> sequence{nw::MoveDir::E};
    nw::test::ScriptedController<1> controller(sequence);
    CHECK(!session.tick(controller).ok());
}

TEST(simulation_session_network_is_read_only_and_null_before_bind) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());

    const std::uint64_t hash_before = session.state_hash();
    CHECK(session.network(id) == nullptr);
    CHECK(session.network(OrganismId{}) == nullptr);
    CHECK_EQ(session.state_hash(), hash_before);
    CHECK(nw::NeuralControllerTestAccess::is_empty(
        nw::SimulationSessionTestAccess::controller(session), 0));

    const std::array<nw::MoveDir, 1> sequence{nw::MoveDir::E};
    nw::test::ScriptedController<1> controller(sequence);
    CHECK(session.tick(controller).ok());
    // The explicit-controller path must not bind or mutate NeuralController.
    CHECK(session.network(id) == nullptr);
    CHECK(nw::NeuralControllerTestAccess::is_empty(
        nw::SimulationSessionTestAccess::controller(session), 0));
}

TEST(simulation_session_network_exposes_real_structure) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());

    const nw::Network* network = session.network(id);
    CHECK(network != nullptr);
    if (network == nullptr) {
        return;
    }
    CHECK_EQ(network->input_schema_version(), 3u);
    CHECK_EQ(network->output_schema_version(), 3u);
    CHECK_EQ(network->active_neuron_count(), nw::kNeuralInputChannels +
                                                nw::kNeuralOutputChannels);
    CHECK_EQ(network->active_synapse_count(), 80u);
    CHECK_EQ(network->input_channel_count(), nw::kNeuralInputChannels);
    CHECK_EQ(network->output_channel_count(), nw::kNeuralOutputChannels);
    CHECK_EQ(network->neuron_capacity(), nw::kMaxNeuronsPerNetwork);
    CHECK_EQ(network->synapse_capacity(), nw::kMaxSynapsesPerNetwork);

    std::uint16_t inputs = 0;
    std::uint16_t outputs = 0;
    std::uint16_t hidden = 0;
    std::uint16_t active_neurons = 0;
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        const nw::Neuron* neuron = network->neuron_at_slot(slot);
        if (neuron == nullptr) {
            continue;
        }
        CHECK_EQ(neuron->id.slot, slot);
        ++active_neurons;
        switch (neuron->kind) {
        case nw::NeuronKind::Input: ++inputs; break;
        case nw::NeuronKind::Output: ++outputs; break;
        case nw::NeuronKind::Hidden: ++hidden; break;
        }
    }
    CHECK_EQ(active_neurons, network->active_neuron_count());
    CHECK_EQ(inputs, nw::kNeuralInputChannels);
    CHECK_EQ(outputs, nw::kNeuralOutputChannels);
    CHECK_EQ(hidden, 0u);

    std::uint16_t active_synapses = 0;
    for (std::uint16_t slot = 0; slot < nw::kMaxSynapsesPerNetwork; ++slot) {
        if (network->synapse_at_slot(slot) != nullptr) {
            ++active_synapses;
        }
    }
    CHECK_EQ(active_synapses, network->active_synapse_count());
    CHECK_EQ(active_synapses, 80u);

    const std::uint64_t hash_before = session.state_hash();
    (void)session.network(id);
    (void)network->active_neuron_count();
    (void)network->active_synapse_count();
    (void)network->neuron_at_slot(0);
    (void)network->synapse_at_slot(0);
    CHECK_EQ(session.state_hash(), hash_before);
}

namespace {

constexpr std::uint32_t kProductionWorldWidth = 32;
constexpr std::uint32_t kProductionWorldHeight = 16;
constexpr int kProductionFloorY = 11;
constexpr int kProductionOrganismX = 8;
constexpr int kProductionOrganismY = 8;

nw::SimulationSessionConfig make_production_config() {
    nw::SimulationSessionConfig config{};
    config.config = make_config(kProductionWorldWidth,
                                kProductionWorldHeight, 7);
    config.tuning = nw::kDefaultPhysiologyTuning;
    config.factory = nw::NetworkFactory{};
    return config;
}

bool prepare_production_session(nw::SimulationSession& session,
                                bool food_at_north_probe) {
    if (!nw::SimulationSession::create(make_production_config(), session)
             .ok()) {
        return false;
    }
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            if (!nw::WorldTestAccess::set_cell(
                    world, static_cast<int>(x), static_cast<int>(y),
                    nw::CellType::Empty)) {
                return false;
            }
        }
    }
    for (std::uint32_t y = static_cast<std::uint32_t>(kProductionFloorY);
         y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            if (!nw::WorldTestAccess::set_cell(
                    world, static_cast<int>(x), static_cast<int>(y),
                    nw::CellType::Soil)) {
                return false;
            }
        }
    }
    if (!nw::SimulationTestAccess::install_organism(
            simulation, 0, kProductionOrganismX, kProductionOrganismY,
            make_physiology(), nw::MoveDir::None, 1)) {
        return false;
    }
    if (food_at_north_probe) {
        nw::ItemId item{};
        if (!simulation
                 .spawn_item(make_session_food(1),
                             kProductionOrganismX + 1,
                             kProductionOrganismY - 1, item)
                 .ok()) {
            return false;
        }
    }
    return true;
}

bool production_body_position(const nw::SimulationSession& session,
                              nw::OrganismId id, int& x, int& y) {
    const nw::Organism* organism = session.simulation().organism(id);
    if (organism == nullptr) {
        return false;
    }
    const nw::Body* body = session.simulation().world().body(organism->body);
    if (body == nullptr) {
        return false;
    }
    x = body->x;
    y = body->y;
    return true;
}

nw::NetworkResult build_variant_supported_e_weight_one(
    nw::Network& out, const nw::NetworkBuildContext& context) noexcept {
    const nw::NetworkResult built = nw::build_default_network(out, context);
    if (!built.ok()) {
        return built;
    }
    for (std::uint16_t slot = 0; slot < out.active_synapse_count(); ++slot) {
        nw::Synapse& synapse = nw::NetworkTestAccess::synapse(out, slot);
        if (synapse.id.slot == slot && synapse.from.slot == 24 &&
            synapse.to.slot ==
                static_cast<std::uint16_t>(nw::kNeuralInputChannels + 2)) {
            synapse.weight_q8_8 = 1;
            return nw::NetworkResult{};
        }
    }
    out.clear();
    nw::NetworkResult error{};
    error.error = nw::NetworkError::InvalidEndpoint;
    return error;
}

const nw::Synapse* find_synapse(const nw::Network& network,
                                std::uint16_t from_slot,
                                std::uint16_t to_slot) {
    for (std::uint16_t slot = 0; slot < network.active_synapse_count();
         ++slot) {
        const nw::Synapse* synapse = network.synapse_at_slot(slot);
        if (synapse != nullptr && synapse->from.slot == from_slot &&
            synapse->to.slot == to_slot) {
            return synapse;
        }
    }
    return nullptr;
}

} // namespace

TEST(simulation_session_production_network_moves_east) {
    nw::SimulationSession session;
    CHECK(prepare_production_session(session, false));
    const nw::OrganismId id{0, 1};
    int x = 0;
    int y = 0;
    CHECK(production_body_position(session, id, x, y));
    CHECK_EQ(x, kProductionOrganismX);
    CHECK_EQ(y, kProductionOrganismY);

    CHECK(session.tick().ok());

    CHECK(production_body_position(session, id, x, y));
    CHECK_EQ(x, kProductionOrganismX + 1);
    CHECK_EQ(y, kProductionOrganismY);
    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->intent == nw::MoveDir::E);
    }
    const nw::Network* network = session.network(id);
    CHECK(network != nullptr);
    if (network != nullptr) {
        CHECK_EQ(network->active_neuron_count(), 94u);
        CHECK_EQ(network->active_synapse_count(), 80u);
        const nw::Synapse* supported_e = find_synapse(*network, 24, 82);
        CHECK(supported_e != nullptr);
        if (supported_e != nullptr) {
            CHECK_EQ(supported_e->weight_q8_8, 8);
        }
    }
}

TEST(simulation_session_production_network_eats_north) {
    nw::SimulationSession session;
    CHECK(prepare_production_session(session, true));
    const nw::OrganismId id{0, 1};
    const nw::Organism* before_organism =
        session.simulation().organism(id);
    CHECK(before_organism != nullptr);
    if (before_organism == nullptr) {
        return;
    }
    const nw::Milli before_energy = before_organism->phys.energy;
    const nw::Body* body_before =
        session.simulation().world().body(before_organism->body);
    CHECK(body_before != nullptr);
    const int before_x = body_before != nullptr ? body_before->x : 0;
    const int before_y = body_before != nullptr ? body_before->y : 0;
    nw::ItemId food{};
    CHECK(session.simulation().item_at(kProductionOrganismX + 1,
                                       kProductionOrganismY - 1, &food));

    CHECK(session.tick().ok());

    CHECK(session.simulation().item(food) == nullptr);
    const nw::Organism* after_organism = session.simulation().organism(id);
    CHECK(after_organism != nullptr);
    if (after_organism != nullptr) {
        CHECK(after_organism->phys.energy > before_energy);
        const nw::Body* after_body =
            session.simulation().world().body(after_organism->body);
        CHECK(after_body != nullptr);
        if (after_body != nullptr) {
            CHECK_EQ(after_body->x, before_x);
            CHECK_EQ(after_body->y, before_y);
        }
    }
    const nw::Network* network = session.network(id);
    CHECK(network != nullptr);
    if (network != nullptr) {
        CHECK_EQ(network->active_synapse_count(), 80u);
        const nw::Neuron* north_output = network->neuron_at_slot(80);
        const nw::Neuron* eat_output = network->neuron_at_slot(90);
        CHECK(north_output != nullptr);
        CHECK(eat_output != nullptr);
        if (north_output != nullptr && eat_output != nullptr) {
            CHECK_EQ(north_output->channel, 0);
            CHECK_EQ(north_output->output_q8_8, 152);
            CHECK_EQ(eat_output->channel, 10);
            CHECK_EQ(eat_output->output_q8_8, 128);
        }
    }
}

TEST(simulation_session_production_network_causal_ab_trajectories) {
    nw::SimulationSession first;
    nw::SimulationSession second;
    CHECK(prepare_production_session(first, false));
    CHECK(prepare_production_session(second, false));
    const nw::OrganismId id{0, 1};
    CHECK_EQ(first.simulation_hash(), second.simulation_hash());
    int first_x = 0;
    int second_x = 0;
    int first_y = 0;
    int second_y = 0;
    CHECK(production_body_position(first, id, first_x, first_y));
    CHECK(production_body_position(second, id, second_x, second_y));
    CHECK_EQ(first_x, second_x);
    CHECK_EQ(first_y, second_y);

    nw::NeuralController& second_controller =
        nw::SimulationSessionTestAccess::controller(second);
    nw::NeuralControllerTestAccess::set_factory(
        second_controller,
        nw::NetworkFactory{&build_variant_supported_e_weight_one, 0});

    for (int tick = 0; tick < 3; ++tick) {
        CHECK(first.tick().ok());
        CHECK(second.tick().ok());
        CHECK(production_body_position(first, id, first_x, first_y));
        CHECK(production_body_position(second, id, second_x, second_y));
        CHECK_EQ(first_x, kProductionOrganismX + tick + 1);
        CHECK_EQ(second_x, kProductionOrganismX - tick - 1);
        CHECK_EQ(first_y, kProductionOrganismY);
        CHECK_EQ(second_y, kProductionOrganismY);
        const nw::Organism* first_organism =
            first.simulation().organism(id);
        const nw::Organism* second_organism =
            second.simulation().organism(id);
        CHECK(first_organism != nullptr);
        CHECK(second_organism != nullptr);
        if (first_organism != nullptr && second_organism != nullptr) {
            CHECK(first_organism->intent == nw::MoveDir::E);
            CHECK(second_organism->intent == nw::MoveDir::W);
        }
        CHECK_NE(first.simulation_hash(), second.simulation_hash());
    }
    const nw::Network* first_network = first.network(id);
    const nw::Network* second_network = second.network(id);
    CHECK(first_network != nullptr);
    CHECK(second_network != nullptr);
    if (first_network != nullptr && second_network != nullptr) {
        CHECK_EQ(first_network->active_synapse_count(), 80u);
        CHECK_EQ(second_network->active_synapse_count(), 80u);
        const nw::Synapse* first_weight = find_synapse(*first_network, 24, 82);
        const nw::Synapse* second_weight =
            find_synapse(*second_network, 24, 82);
        CHECK(first_weight != nullptr);
        CHECK(second_weight != nullptr);
        if (first_weight != nullptr && second_weight != nullptr) {
            CHECK_EQ(first_weight->weight_q8_8, 8);
            CHECK_EQ(second_weight->weight_q8_8, 1);
        }
    }
}


namespace {

nw::SimulationSessionConfig make_setup_config(std::uint32_t width,
                                               std::uint32_t height,
                                               std::uint64_t seed = 7) {
    nw::SimulationSessionConfig config{};
    config.config = make_config(width, height, seed);
    config.tuning = nw::kDefaultPhysiologyTuning;
    config.factory = nw::NetworkFactory{};
    return config;
}

void clear_setup_world(nw::SimulationSession& session) {
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            (void)nw::WorldTestAccess::set_cell(
                world, static_cast<int>(x), static_cast<int>(y),
                nw::CellType::Empty);
        }
    }
}

void set_setup_cell(nw::SimulationSession& session, int x, int y,
                    nw::CellType type) {
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(nw::WorldTestAccess::set_cell(world, x, y, type));
}

nw::ItemValue make_setup_item() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = 1;
    value.unit_mass = 1;
    value.unit_nutrition = 1;
    value.freshness = 1000;
    value.decay_per_tick = 0;
    return value;
}

class InvalidKindController final : public nw::Controller {
public:
    nw::ActionCommand decide(const nw::Sensors&,
                             const nw::Organism&) const noexcept override {
        nw::ActionCommand command{};
        command.action = static_cast<nw::ActionKind>(99);
        return command;
    }
};

} // namespace

TEST(scene_setup_spawn_organism_at_success_and_atomicity) {
    nw::SimulationSession session;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32), session)
              .ok());
    clear_setup_world(session);
    const nw::Physiology initial = make_physiology();
    const std::uint64_t before_hash = session.simulation_hash();

    nw::OrganismId first{99, 99};
    CHECK(session.spawn_organism_at(initial, 5, 4, first).ok());
    CHECK_EQ(first.slot, 0U);
    CHECK_EQ(first.generation, 1U);
    CHECK_NE(session.simulation_hash(), before_hash);
    const nw::Organism* organism = session.simulation().organism(first);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK_EQ(organism->id.slot, first.slot);
    CHECK_EQ(organism->id.generation, first.generation);
    const nw::Body* body = session.simulation().world().body(organism->body);
    CHECK(body != nullptr);
    if (body != nullptr) {
        CHECK_EQ(body->x, 5);
        CHECK_EQ(body->y, 4);
        CHECK_EQ(body->width, 3);
        CHECK_EQ(body->height, 3);
    }
    CHECK_EQ(session.simulation().organism_count(), std::size_t{1});
    CHECK_EQ(session.simulation().world().body_count(), std::size_t{1});
    for (int dy = 0; dy < 3; ++dy) {
        for (int dx = 0; dx < 3; ++dx) {
            nw::BodyId at_body{};
            CHECK(session.simulation().world().body_at(5 + dx, 4 + dy,
                                                       &at_body));
            CHECK_EQ(at_body.slot, organism->body.slot);
            CHECK_EQ(at_body.generation, organism->body.generation);
            CHECK(session.simulation().world().cell(5 + dx, 4 + dy) ==
                  nw::CellType::Empty);
        }
    }

    // Every one of the 9 cells of the existing body must block placement.
    const std::uint64_t occupied_hash = session.simulation_hash();
    for (int dy = 0; dy < 3; ++dy) {
        for (int dx = 0; dx < 3; ++dx) {
            nw::OrganismId rejected{77, 88};
            const nw::Status status = session.spawn_organism_at(
                initial, 5 + dx - 2, 4 + dy - 2, rejected);
            CHECK(!status.ok());
            CHECK_EQ(rejected.slot, 0U);
            CHECK_EQ(rejected.generation, 0U);
            CHECK_EQ(session.simulation_hash(), occupied_hash);
            CHECK_EQ(session.simulation().organism_count(), std::size_t{1});
            CHECK_EQ(session.simulation().world().body_count(), std::size_t{1});
        }
    }

    // A second organism at a different exact (x, y) succeeds with a new id.
    nw::OrganismId second{};
    CHECK(session.spawn_organism_at(initial, 12, 15, second).ok());
    CHECK_EQ(second.slot, 1U);
    CHECK_EQ(second.generation, 1U);
    CHECK(second.slot != first.slot || second.generation != first.generation);
    const nw::Organism* second_organism =
        session.simulation().organism(second);
    CHECK(second_organism != nullptr);
    if (second_organism != nullptr) {
        const nw::Body* second_body =
            session.simulation().world().body(second_organism->body);
        CHECK(second_body != nullptr);
        if (second_body != nullptr) {
            CHECK_EQ(second_body->x, 12);
            CHECK_EQ(second_body->y, 15);
        }
    }

    // Ground item occupancy also blocks all candidate cells.
    nw::ItemId item{};
    CHECK(session.spawn_item(make_setup_item(), 20, 5, item).ok());
    const std::uint64_t item_hash = session.simulation_hash();
    nw::OrganismId item_reject{33, 44};
    CHECK(!session.spawn_organism_at(initial, 18, 4, item_reject).ok());
    CHECK_EQ(item_reject.slot, 0U);
    CHECK_EQ(item_reject.generation, 0U);
    CHECK_EQ(session.simulation_hash(), item_hash);
}

TEST(scene_setup_spawn_organism_at_bounds_capacity_physiology) {
    {
        nw::SimulationSession session;
        CHECK(nw::SimulationSession::create(make_setup_config(16, 16),
                                            session)
                  .ok());
        clear_setup_world(session);
        const nw::Physiology initial = make_physiology();
        nw::OrganismId id{};
        CHECK(session.spawn_organism_at(initial, 0, 0, id).ok());
        CHECK_EQ(id.slot, 0U);
        CHECK_EQ(id.generation, 1U);
        nw::OrganismId corner{};
        CHECK(session.spawn_organism_at(initial, 13, 13, corner).ok());
        CHECK_EQ(corner.slot, 1U);
        CHECK_EQ(corner.generation, 1U);

        const std::uint64_t before = session.simulation_hash();
        const int invalid_xy[][2] = {
            {-1, 0}, {0, -1}, {14, 0}, {0, 14}, {14, 14},
        };
        for (const auto& xy : invalid_xy) {
            nw::OrganismId out{55, 66};
            const nw::Status status =
                session.spawn_organism_at(initial, xy[0], xy[1], out);
            CHECK(!status.ok());
            CHECK_EQ(status.code, nw::ErrorCode::InvalidArgument);
            CHECK_EQ(out.slot, 0U);
            CHECK_EQ(out.generation, 0U);
            CHECK_EQ(session.simulation_hash(), before);
        }

        nw::OrganismId dead_out{55, 66};
        nw::Physiology dead = initial;
        dead.alive = false;
        CHECK(!session.spawn_organism_at(dead, 5, 5, dead_out).ok());
        CHECK_EQ(dead_out.slot, 0U);
        CHECK_EQ(dead_out.generation, 0U);
        CHECK_EQ(session.simulation_hash(), before);

        nw::Physiology invalid = initial;
        invalid.max_energy = 0;
        nw::OrganismId invalid_out{55, 66};
        CHECK(!session.spawn_organism_at(invalid, 5, 5, invalid_out).ok());
        CHECK_EQ(invalid_out.slot, 0U);
        CHECK_EQ(invalid_out.generation, 0U);
        CHECK_EQ(session.simulation_hash(), before);
    }
    {
        // Organism slot capacity (32).
        nw::SimulationSession session;
        CHECK(nw::SimulationSession::create(make_setup_config(64, 64),
                                            session)
                  .ok());
        clear_setup_world(session);
        const nw::Physiology initial = make_physiology();
        for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
            const int x = static_cast<int>(i % 8U) * 8;
            const int y = static_cast<int>(i / 8U) * 8;
            nw::OrganismId id{};
            CHECK(session.spawn_organism_at(initial, x, y, id).ok());
            CHECK_EQ(id.slot, i);
            CHECK_EQ(id.generation, 1U);
        }
        const std::uint64_t before = session.simulation_hash();
        nw::OrganismId extra{77, 88};
        const nw::Status status =
            session.spawn_organism_at(initial, 60, 60, extra);
        CHECK(!status.ok());
        CHECK_EQ(status.code, nw::ErrorCode::CapacityExhausted);
        CHECK_EQ(extra.slot, 0U);
        CHECK_EQ(extra.generation, 0U);
        CHECK_EQ(session.simulation_hash(), before);
        CHECK_EQ(session.simulation().organism_count(),
                 std::size_t{nw::kMaxOrganisms});
    }
    {
        // Body slot capacity (64) is checked independently of organism slots.
        nw::SimulationSession session;
        CHECK(nw::SimulationSession::create(make_setup_config(32, 32),
                                            session)
                  .ok());
        clear_setup_world(session);
        nw::World& world = nw::SimulationTestAccess::world_mut(
            nw::SimulationSessionTestAccess::simulation(session));
        for (std::uint32_t i = 0; i < nw::kMaxBodies; ++i) {
            const int x = static_cast<int>(i % 8U) * 3;
            const int y = static_cast<int>(i / 8U) * 3;
            nw::BodyId body_id{};
            CHECK(world.add_body(nw::Body{x, y, 3, 3}, body_id).ok());
        }
        CHECK_EQ(world.body_count(), std::size_t{nw::kMaxBodies});
        const std::uint64_t before = session.simulation_hash();
        nw::OrganismId out{77, 88};
        const nw::Status status =
            session.spawn_organism_at(make_physiology(), 24, 0, out);
        CHECK(!status.ok());
        CHECK_EQ(status.code, nw::ErrorCode::CapacityExhausted);
        CHECK_EQ(out.slot, 0U);
        CHECK_EQ(out.generation, 0U);
        CHECK_EQ(session.simulation_hash(), before);
        CHECK_EQ(session.simulation().organism_count(), std::size_t{0});
        CHECK_EQ(session.simulation().world().body_count(),
                 std::size_t{nw::kMaxBodies});
    }
}

TEST(scene_setup_dig_and_move_soil_semantics) {
    nw::SimulationSession session;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32), session)
              .ok());
    clear_setup_world(session);
    const nw::Physiology initial = make_physiology();

    // dig success and repeat/not-soil errors.
    set_setup_cell(session, 2, 2, nw::CellType::Soil);
    const std::uint64_t before_dig = session.simulation_hash();
    CHECK(session.dig_cell(2, 2).ok());
    CHECK(session.simulation().world().cell(2, 2) == nw::CellType::Empty);
    CHECK_NE(session.simulation_hash(), before_dig);
    {
        const std::uint64_t before = session.simulation_hash();
        CHECK(!session.dig_cell(2, 2).ok());
        CHECK_EQ(session.simulation_hash(), before);
        CHECK(!session.dig_cell(-1, 0).ok());
        CHECK(!session.dig_cell(0, 32).ok());
        CHECK_EQ(session.simulation_hash(), before);
    }
    // Occupied non-Soil cells are rejected and nothing is removed.
    nw::OrganismId organism{};
    CHECK(session.spawn_organism_at(initial, 10, 10, organism).ok());
    nw::ItemId item{};
    CHECK(session.spawn_item(make_setup_item(), 6, 6, item).ok());
    {
        const std::uint64_t before = session.simulation_hash();
        CHECK(!session.dig_cell(10, 10).ok());
        CHECK(!session.dig_cell(6, 6).ok());
        CHECK_EQ(session.simulation_hash(), before);
        CHECK(session.simulation().organism(organism) != nullptr);
        CHECK(session.simulation().item(item) != nullptr);
        CHECK(session.simulation().world().body(
                  session.simulation().organism(organism)->body) != nullptr);
    }

    // move_soil success on bottom-row cells (stable result).
    set_setup_cell(session, 3, 31, nw::CellType::Soil);
    const std::uint64_t before_move = session.simulation_hash();
    CHECK(session.move_soil(3, 31, 4, 31).ok());
    CHECK(session.simulation().world().cell(3, 31) == nw::CellType::Empty);
    CHECK(session.simulation().world().cell(4, 31) == nw::CellType::Soil);
    CHECK_NE(session.simulation_hash(), before_move);

    // move_soil error paths must preserve state and occupancy.
    set_setup_cell(session, 5, 31, nw::CellType::Soil);
    set_setup_cell(session, 6, 31, nw::CellType::Empty);
    set_setup_cell(session, 8, 20, nw::CellType::Soil);
    set_setup_cell(session, 9, 20, nw::CellType::Empty);
    nw::ItemId target_item{};
    CHECK(session.spawn_item(make_setup_item(), 9, 20, target_item).ok());
    set_setup_cell(session, 13, 11, nw::CellType::Soil);
    {
        const std::uint64_t before = session.simulation_hash();
        CHECK(!session.move_soil(5, 5, 6, 5).ok());     // source not Soil
        CHECK(!session.move_soil(5, 31, 4, 31).ok());   // target not Empty
        CHECK(!session.move_soil(8, 20, 9, 20).ok());   // target item
        CHECK(!session.move_soil(13, 11, 12, 11).ok()); // target body cell
        CHECK(!session.move_soil(5, 31, 5, 31).ok());   // source == target
        CHECK(!session.move_soil(5, 31, 7, 31).ok());   // not adjacent
        CHECK(!session.move_soil(-1, 0, 0, 0).ok());    // source OOB
        CHECK(!session.move_soil(5, 31, 32, 31).ok());  // target OOB
        CHECK_EQ(session.simulation_hash(), before);
        CHECK(session.simulation().item(target_item) != nullptr);
        CHECK(session.simulation().organism(organism) != nullptr);
        CHECK(session.simulation().world().cell(5, 31) == nw::CellType::Soil);
        CHECK(session.simulation().world().cell(6, 31) == nw::CellType::Empty);
    }
}

TEST(scene_setup_lifecycle_rules) {
    nw::SimulationSession session;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32), session)
              .ok());
    clear_setup_world(session);
    set_setup_cell(session, 2, 31, nw::CellType::Soil);
    set_setup_cell(session, 26, 31, nw::CellType::Soil);
    set_setup_cell(session, 27, 31, nw::CellType::Empty);
    const nw::Physiology initial = make_physiology();

    nw::OrganismId id{};
    CHECK(session.spawn_organism_at(initial, 4, 4, id).ok());
    nw::OrganismId second{};
    CHECK(session.spawn_organism_at(initial, 10, 8, second).ok());
    CHECK(session.dig_cell(2, 31).ok());
    CHECK(session.move_soil(26, 31, 27, 31).ok());

    // Successful tick closes setup (world is cleared Empty, so no movement).
    CHECK(session.tick().ok());
    set_setup_cell(session, 28, 28, nw::CellType::Soil); // fixture only
    const std::uint64_t sim_before = session.simulation_hash();
    const std::uint64_t state_before = session.state_hash();
    const std::uint64_t ctrl_before = session.controller_hash();
    nw::OrganismId rejected{33, 44};
    const nw::Status spawn_status =
        session.spawn_organism_at(initial, 3, 30, rejected);
    CHECK(!spawn_status.ok());
    CHECK_EQ(spawn_status.code, nw::ErrorCode::InvalidArgument);
    CHECK_EQ(rejected.slot, 0U);
    CHECK_EQ(rejected.generation, 0U);
    CHECK(!session.dig_cell(28, 28).ok());
    CHECK(!session.move_soil(28, 28, 29, 28).ok());
    CHECK_EQ(session.simulation_hash(), sim_before);
    CHECK_EQ(session.state_hash(), state_before);
    CHECK_EQ(session.controller_hash(), ctrl_before);
    CHECK(session.simulation().world().cell(28, 28) == nw::CellType::Soil);

    // reset returns to the initial lifecycle: setup is open again.
    CHECK(session.reset().ok());
    clear_setup_world(session);
    nw::OrganismId after_reset{};
    CHECK(session.spawn_organism_at(initial, 4, 4, after_reset).ok());
    CHECK_EQ(after_reset.slot, 0U);
    CHECK_EQ(after_reset.generation, 1U);
    set_setup_cell(session, 5, 31, nw::CellType::Soil);
    set_setup_cell(session, 6, 31, nw::CellType::Soil);
    set_setup_cell(session, 7, 31, nw::CellType::Empty);
    CHECK(session.dig_cell(5, 31).ok());
    CHECK(session.move_soil(6, 31, 7, 31).ok());

    // A failed tick also closes setup and leaves simulation state unchanged.
    nw::SimulationSession failed_tick;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32),
                                        failed_tick)
              .ok());
    clear_setup_world(failed_tick);
    nw::OrganismId failed_id{};
    CHECK(failed_tick.spawn_organism_at(initial, 4, 4, failed_id).ok());
    const std::uint64_t failed_sim = failed_tick.simulation_hash();
    const std::uint64_t failed_state = failed_tick.state_hash();
    InvalidKindController invalid_controller;
    CHECK(!failed_tick.tick(invalid_controller).ok());
    CHECK_EQ(failed_tick.simulation_hash(), failed_sim);
    CHECK_EQ(failed_tick.state_hash(), failed_state);
    nw::OrganismId rejected_after_fail{55, 66};
    CHECK(!failed_tick
               .spawn_organism_at(initial, 10, 10, rejected_after_fail)
               .ok());
    CHECK_EQ(rejected_after_fail.slot, 0U);
    CHECK_EQ(rejected_after_fail.generation, 0U);
    CHECK(!failed_tick.dig_cell(0, 0).ok());
    CHECK(!failed_tick.move_soil(0, 0, 1, 0).ok());
    CHECK_EQ(failed_tick.simulation_hash(), failed_sim);
    CHECK_EQ(failed_tick.state_hash(), failed_state);

    // Explicit-controller tick() also closes setup.
    nw::SimulationSession explicit_tick;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32),
                                        explicit_tick)
              .ok());
    clear_setup_world(explicit_tick);
    nw::OrganismId explicit_id{};
    CHECK(explicit_tick.spawn_organism_at(initial, 4, 4, explicit_id).ok());
    const std::array<nw::MoveDir, 1> sequence{nw::MoveDir::None};
    nw::test::ScriptedController<1> scripted(sequence);
    CHECK(explicit_tick.tick(scripted).ok());
    nw::OrganismId explicit_reject{};
    CHECK(!explicit_tick
               .spawn_organism_at(initial, 10, 10, explicit_reject)
               .ok());
    CHECK_EQ(explicit_reject.slot, 0U);
    CHECK_EQ(explicit_reject.generation, 0U);
}

TEST(scene_setup_snapshot_restore_and_determinism) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    const nw::Physiology initial = make_physiology();

    nw::SimulationSession reference;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32), reference)
              .ok());
    clear_setup_world(reference);
    set_setup_cell(reference, 2, 31, nw::CellType::Soil);
    set_setup_cell(reference, 3, 31, nw::CellType::Soil);
    set_setup_cell(reference, 4, 31, nw::CellType::Empty);
    nw::OrganismId first{};
    nw::OrganismId second{};
    CHECK(reference.spawn_organism_at(initial, 5, 4, first).ok());
    CHECK(reference.spawn_organism_at(initial, 12, 18, second).ok());
    CHECK(reference.dig_cell(2, 31).ok());
    CHECK(reference.move_soil(3, 31, 4, 31).ok());
    nw::ItemId item{};
    CHECK(reference.spawn_item(make_setup_item(), 20, 20, item).ok());

    // Same config + same setup sequence => identical hashes.
    nw::SimulationSession equivalent;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32),
                                        equivalent)
              .ok());
    clear_setup_world(equivalent);
    set_setup_cell(equivalent, 2, 31, nw::CellType::Soil);
    set_setup_cell(equivalent, 3, 31, nw::CellType::Soil);
    set_setup_cell(equivalent, 4, 31, nw::CellType::Empty);
    nw::OrganismId eq_first{};
    nw::OrganismId eq_second{};
    CHECK(equivalent.spawn_organism_at(initial, 5, 4, eq_first).ok());
    CHECK(equivalent.spawn_organism_at(initial, 12, 18, eq_second).ok());
    CHECK(equivalent.dig_cell(2, 31).ok());
    CHECK(equivalent.move_soil(3, 31, 4, 31).ok());
    nw::ItemId eq_item{};
    CHECK(equivalent.spawn_item(make_setup_item(), 20, 20, eq_item).ok());
    CHECK_EQ(reference.simulation_hash(), equivalent.simulation_hash());
    CHECK_EQ(reference.controller_hash(), equivalent.controller_hash());
    CHECK_EQ(reference.state_hash(), equivalent.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(reference),
             nw::snapshot_v3_internal::session_state_hash_v3(equivalent));
    CHECK_EQ(first.slot, eq_first.slot);
    CHECK_EQ(first.generation, eq_first.generation);
    CHECK_EQ(second.slot, eq_second.slot);
    CHECK_EQ(second.generation, eq_second.generation);

    // Different spawn coordinates produce different state.
    nw::SimulationSession different;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32), different)
              .ok());
    clear_setup_world(different);
    set_setup_cell(different, 2, 31, nw::CellType::Soil);
    set_setup_cell(different, 3, 31, nw::CellType::Soil);
    set_setup_cell(different, 4, 31, nw::CellType::Empty);
    nw::OrganismId diff_first{};
    nw::OrganismId diff_second{};
    CHECK(different.spawn_organism_at(initial, 6, 4, diff_first).ok());
    CHECK(different.spawn_organism_at(initial, 12, 18, diff_second).ok());
    CHECK(different.dig_cell(2, 31).ok());
    CHECK(different.move_soil(3, 31, 4, 31).ok());
    nw::ItemId diff_item{};
    CHECK(different.spawn_item(make_setup_item(), 20, 20, diff_item).ok());
    CHECK_NE(reference.simulation_hash(), different.simulation_hash());

    // Full Snapshot v3 restore preserves scene state; setup stays closed even
    // at tick_count 0, and a normal tick works after restore.
    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(reference, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(restored.simulation_hash(), reference.simulation_hash());
    CHECK_EQ(restored.controller_hash(), reference.controller_hash());
    CHECK_EQ(restored.state_hash(), reference.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(restored),
             nw::snapshot_v3_internal::session_state_hash_v3(reference));
    CHECK(restored.simulation().organism(first) != nullptr);
    CHECK(restored.simulation().organism(second) != nullptr);
    CHECK(restored.simulation().item(item) != nullptr);
    CHECK(restored.simulation().world().cell(2, 31) == nw::CellType::Empty);
    CHECK(restored.simulation().world().cell(3, 31) == nw::CellType::Empty);
    CHECK(restored.simulation().world().cell(4, 31) == nw::CellType::Soil);

    const std::uint64_t restored_before = restored.simulation_hash();
    nw::OrganismId restored_reject{55, 66};
    CHECK(!restored
               .spawn_organism_at(initial, 1, 1, restored_reject)
               .ok());
    CHECK_EQ(restored_reject.slot, 0U);
    CHECK_EQ(restored_reject.generation, 0U);
    CHECK(!restored.dig_cell(4, 31).ok());
    CHECK(!restored.move_soil(4, 31, 4, 30).ok());
    CHECK_EQ(restored.simulation_hash(), restored_before);

    // Restore into a session that still had setup open must also close it.
    nw::SimulationSession open_target;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 32),
                                        open_target)
              .ok());
    clear_setup_world(open_target);
    nw::OrganismId open_id{};
    CHECK(open_target.spawn_organism_at(initial, 1, 1, open_id).ok());
    CHECK(cs::parse_full(bytes, open_target) == nw::SnapshotError::None);
    nw::OrganismId target_reject{};
    CHECK(!open_target.spawn_organism_at(initial, 2, 2, target_reject).ok());
    CHECK_EQ(target_reject.slot, 0U);
    CHECK_EQ(target_reject.generation, 0U);

    CHECK(restored.tick().ok());
    CHECK_EQ(restored.simulation().tick_count(), 1u);
    CHECK(!restored.dig_cell(4, 31).ok());
    CHECK(!restored.move_soil(4, 31, 4, 30).ok());
}


TEST(gravity_snapshot_restore_mid_fall_continues_deterministically) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    nw::SimulationSession source;
    CHECK(nw::SimulationSession::create(make_setup_config(32, 64, 7), source)
              .ok());
    clear_setup_world(source);
    const nw::Physiology initial = make_physiology();
    nw::OrganismId id{};
    CHECK(source.spawn_organism_at(initial, 4, 4, id).ok());
    CHECK(source.tick().ok()); // Gravity: y 4 -> 5
    CHECK(source.tick().ok()); // Gravity: y 5 -> 6
    const nw::Organism* source_before = source.simulation().organism(id);
    CHECK(source_before != nullptr);
    if (source_before == nullptr) {
        return;
    }
    const nw::Body* source_body_before =
        source.simulation().world().body(source_before->body);
    CHECK(source_body_before != nullptr);
    if (source_body_before == nullptr) {
        return;
    }
    CHECK_EQ(source_body_before->x, 4);
    CHECK_EQ(source_body_before->y, 6);

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(restored.simulation_hash(), source.simulation_hash());
    CHECK_EQ(restored.controller_hash(), source.controller_hash());
    CHECK_EQ(restored.state_hash(), source.state_hash());
    const nw::Body* restored_body_before =
        restored.simulation().world().body(
            restored.simulation().organism(id)->body);
    CHECK(restored_body_before != nullptr);
    if (restored_body_before == nullptr) {
        return;
    }
    CHECK_EQ(restored_body_before->x, 4);
    CHECK_EQ(restored_body_before->y, 6);

    CHECK(source.tick().ok());    // Gravity: y 6 -> 7
    CHECK(restored.tick().ok());  // same next Gravity phase
    const nw::Body* source_body_after =
        source.simulation().world().body(
            source.simulation().organism(id)->body);
    const nw::Body* restored_body_after =
        restored.simulation().world().body(
            restored.simulation().organism(id)->body);
    CHECK(source_body_after != nullptr);
    CHECK(restored_body_after != nullptr);
    if (source_body_after == nullptr || restored_body_after == nullptr) {
        return;
    }
    CHECK_EQ(source_body_after->x, 4);
    CHECK_EQ(source_body_after->y, 7);
    CHECK_EQ(restored_body_after->x, 4);
    CHECK_EQ(restored_body_after->y, 7);
    CHECK_EQ(source.state_hash(), restored.state_hash());
    CHECK(source.simulation().last_gravity_diagnostics(id).valid);
    CHECK(source.simulation().last_gravity_diagnostics(id).fell);
    CHECK(restored.simulation().last_gravity_diagnostics(id).valid);
    CHECK(restored.simulation().last_gravity_diagnostics(id).fell);
}

namespace {

using B1Outputs = std::array<nw::NeuralValue, nw::kNeuralOutputChannels>;

constexpr B1Outputs kExploreEastOutputs{{
    6, 4, 8, 0, 0, 0, 7, 1, 0, 0, 0, 0, 0, 0}};
constexpr B1Outputs kExploreWestOutputs{{
    6, 4, 0, 0, 0, 0, 7, 1, 0, 0, 0, 0, 0, 0}};
constexpr B1Outputs kExploreNorthOutputs{{
    6, 4, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0}};
constexpr B1Outputs kAllZeroOutputs{{
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
constexpr B1Outputs kFoodNorthOutputs{{
    152, 4, 8, 0, 0, 0, 7, 1, 0, 0, 128, 0, 0, 0}};
constexpr B1Outputs kFoodEastOutputs{{
    6, 4, 160, 0, 0, 0, 7, 1, 0, 0, 128, 0, 0, 0}};
constexpr B1Outputs kFoodSouthNoSupportOutputs{{
    0, 0, 0, 0, 137, 0, 0, 0, 0, 0, 128, 0, 0, 0}};
constexpr B1Outputs kPlantNeFullOutputs{{
    6, 256, 8, 0, 0, 0, 7, 1, 0, 0, 128, 0, 0, 0}};
constexpr B1Outputs kPlantNeSecondBiteOutputs{{
    6, 256, 8, 0, 0, 0, 7, 1, 0, 0, 123, 0, 0, 0}};
constexpr B1Outputs kRootOnlyNorthOutputs{{
    0, 4, 8, 0, 0, 0, 7, 1, 0, 0, 0, 0, 0, 0}};

bool b1_create_session(nw::SimulationSession& session, std::uint64_t seed) {
    return nw::SimulationSession::create(make_setup_config(32, 16, seed),
                                         session)
        .ok();
}

void b1_prepare_floor_scene(nw::SimulationSession& session,
                            std::uint64_t seed) {
    CHECK(b1_create_session(session, seed));
    clear_setup_world(session);
    const nw::World& world = session.simulation().world();
    for (int y = 11; y < static_cast<int>(world.height()); ++y) {
        for (int x = 0; x < static_cast<int>(world.width()); ++x) {
            set_setup_cell(session, x, y, nw::CellType::Soil);
        }
    }
}

void b1_prepare_platform_scene(nw::SimulationSession& session,
                               std::uint64_t seed, int platform_x,
                               int platform_width) {
    CHECK(b1_create_session(session, seed));
    clear_setup_world(session);
    const nw::World& world = session.simulation().world();
    for (int y = 11; y < static_cast<int>(world.height()); ++y) {
        for (int x = platform_x; x < platform_x + platform_width; ++x) {
            set_setup_cell(session, x, y, nw::CellType::Soil);
        }
    }
}

nw::OrganismId b1_spawn_organism(nw::SimulationSession& session, int x = 8,
                                 int y = 8) {
    nw::OrganismId id{};
    CHECK(session.spawn_organism_at(make_physiology(), x, y, id).ok());
    CHECK_EQ(id.slot, 0u);
    CHECK_EQ(id.generation, 1u);
    return id;
}

void b1_set_soil(nw::SimulationSession& session, int x, int y) {
    set_setup_cell(session, x, y, nw::CellType::Soil);
}

nw::ItemValue b1_food(std::uint16_t quantity = 1,
                      nw::Milli unit_nutrition = 1000,
                      std::uint16_t freshness = 1000) {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = quantity;
    value.unit_mass = 1;
    value.unit_nutrition = unit_nutrition;
    value.freshness = freshness;
    value.decay_per_tick = 0;
    return value;
}

void b1_expect_outputs(const nw::SimulationSession& session,
                       nw::OrganismId id, const B1Outputs& expected) {
    const nw::Network* network = session.network(id);
    CHECK(network != nullptr);
    if (network == nullptr) {
        return;
    }
    B1Outputs actual{};
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        const nw::Neuron* neuron = network->neuron_at_slot(slot);
        if (neuron == nullptr || neuron->kind != nw::NeuronKind::Output ||
            neuron->channel >= nw::kNeuralOutputChannels) {
            continue;
        }
        actual[neuron->channel] = neuron->output_q8_8;
    }
    for (std::size_t channel = 0; channel < expected.size(); ++channel) {
        CHECK_EQ(actual[channel], expected[channel]);
    }
}

void b1_expect_action(const nw::SimulationSession& session,
                      nw::OrganismId id, nw::ActionKind action,
                      nw::MoveDir move, bool moved, bool ate) {
    const nw::ActionExecutionDiagnostics diagnostics =
        session.simulation().last_action_diagnostics(id);
    CHECK(diagnostics.valid);
    CHECK(diagnostics.command.action == action);
    CHECK(diagnostics.command.move == move);
    CHECK_EQ(diagnostics.moved, moved);
    CHECK_EQ(diagnostics.ate, ate);
    CHECK(!diagnostics.picked);
    CHECK(!diagnostics.dropped);
    CHECK(!diagnostics.rested);
}

void b1_expect_gravity(const nw::SimulationSession& session,
                       nw::OrganismId id, bool fell) {
    const nw::GravityExecutionDiagnostics diagnostics =
        session.simulation().last_gravity_diagnostics(id);
    CHECK(diagnostics.valid);
    CHECK_EQ(diagnostics.fell, fell);
}

void b1_expect_body(const nw::SimulationSession& session,
                    nw::OrganismId id, int x, int y) {
    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    const nw::Body* body = session.simulation().world().body(organism->body);
    CHECK(body != nullptr);
    if (body == nullptr) {
        return;
    }
    CHECK_EQ(body->x, x);
    CHECK_EQ(body->y, y);
    CHECK_EQ(body->width, 3);
    CHECK_EQ(body->height, 3);
}

void b1_expect_phys(const nw::SimulationSession& session, nw::OrganismId id,
                    nw::Milli energy, nw::Milli fatigue, nw::Milli health,
                    std::uint64_t age, std::uint32_t counter,
                    nw::MoveDir intent) {
    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK(organism->phys.alive);
    CHECK_EQ(organism->phys.energy, energy);
    CHECK_EQ(organism->phys.fatigue, fatigue);
    CHECK_EQ(organism->phys.health, health);
    CHECK_EQ(organism->phys.age_ticks, age);
    CHECK_EQ(organism->uniform_attempt_counter, counter);
    CHECK(organism->intent == intent);
}

bool b1_supported(const nw::SimulationSession& session, nw::OrganismId id) {
    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return false;
    }
    nw::Sensors sensors{};
    CHECK(nw::gather_sensors(session.simulation(), *organism, sensors,
                             session.simulation().physiology_tuning()));
    return sensors.supported != 0;
}

void b1_check_same_observable_state(const nw::SimulationSession& a,
                                    const nw::SimulationSession& b,
                                    nw::OrganismId id,
                                    bool compare_diagnostics = true) {
    CHECK_EQ(a.simulation().tick_count(), b.simulation().tick_count());
    CHECK_EQ(a.simulation_hash(), b.simulation_hash());
    CHECK_EQ(a.controller_hash(), b.controller_hash());
    CHECK_EQ(a.state_hash(), b.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(a),
             nw::snapshot_v3_internal::session_state_hash_v3(b));
    CHECK_EQ(a.simulation().world().state_hash(),
             b.simulation().world().state_hash());

    const nw::Organism* oa = a.simulation().organism(id);
    const nw::Organism* ob = b.simulation().organism(id);
    CHECK(oa != nullptr);
    CHECK(ob != nullptr);
    if (oa == nullptr || ob == nullptr) {
        return;
    }
    CHECK_EQ(oa->phys.energy, ob->phys.energy);
    CHECK_EQ(oa->phys.max_energy, ob->phys.max_energy);
    CHECK_EQ(oa->phys.health, ob->phys.health);
    CHECK_EQ(oa->phys.max_health, ob->phys.max_health);
    CHECK_EQ(oa->phys.fatigue, ob->phys.fatigue);
    CHECK_EQ(oa->phys.max_fatigue, ob->phys.max_fatigue);
    CHECK_EQ(oa->phys.age_ticks, ob->phys.age_ticks);
    CHECK_EQ(oa->phys.alive, ob->phys.alive);
    CHECK_EQ(oa->uniform_attempt_counter, ob->uniform_attempt_counter);
    CHECK(oa->intent == ob->intent);

    const nw::Body* ba = a.simulation().world().body(oa->body);
    const nw::Body* bb = b.simulation().world().body(ob->body);
    CHECK(ba != nullptr);
    CHECK(bb != nullptr);
    if (ba != nullptr && bb != nullptr) {
        CHECK_EQ(ba->x, bb->x);
        CHECK_EQ(ba->y, bb->y);
        CHECK_EQ(ba->width, bb->width);
        CHECK_EQ(ba->height, bb->height);
    }

    if (!compare_diagnostics) {
        return;
    }
    const nw::ActionExecutionDiagnostics da =
        a.simulation().last_action_diagnostics(id);
    const nw::ActionExecutionDiagnostics db =
        b.simulation().last_action_diagnostics(id);
    CHECK_EQ(da.valid, db.valid);
    CHECK_EQ(da.command.action, db.command.action);
    CHECK_EQ(da.command.move, db.command.move);
    CHECK_EQ(da.moved, db.moved);
    CHECK_EQ(da.ate, db.ate);
    CHECK_EQ(da.picked, db.picked);
    CHECK_EQ(da.dropped, db.dropped);
    CHECK_EQ(da.rested, db.rested);

    const nw::GravityExecutionDiagnostics ga =
        a.simulation().last_gravity_diagnostics(id);
    const nw::GravityExecutionDiagnostics gb =
        b.simulation().last_gravity_diagnostics(id);
    CHECK_EQ(ga.valid, gb.valid);
    CHECK_EQ(ga.fell, gb.fell);
}

} // namespace

TEST(b1_exploration_open_fields_moves_east_and_mutates_world) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 101);
    const nw::OrganismId id = b1_spawn_organism(session);
    CHECK(b1_supported(session, id));

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::E);
    CHECK(b1_supported(session, id));
    CHECK(!session.simulation().world().body_at(8, 8, nullptr));
    CHECK(session.simulation().world().body_at(10, 8, nullptr));
    CHECK(session.simulation().world().body_at(11, 8, nullptr));
    CHECK(session.simulation().world().cell(11, 8) == nw::CellType::Empty);
}

TEST(b1_exploration_e_blocked_falls_back_to_west) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 102);
    b1_set_soil(session, 11, 9);
    b1_set_soil(session, 11, 10);
    const nw::OrganismId id = b1_spawn_organism(session);
    CHECK(b1_supported(session, id));

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kExploreWestOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::W, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 7, 8);
    b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::W);
    CHECK(session.simulation().world().body_at(7, 8, nullptr));
    CHECK(!session.simulation().world().body_at(10, 8, nullptr));
}

TEST(b1_exploration_e_w_blocked_moves_north_and_gravity_cancels_position) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 103);
    b1_set_soil(session, 11, 9);
    b1_set_soil(session, 11, 10);
    b1_set_soil(session, 7, 9);
    b1_set_soil(session, 7, 10);
    const nw::OrganismId id = b1_spawn_organism(session);
    CHECK(b1_supported(session, id));

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kExploreNorthOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::N, true,
                     false);
    b1_expect_gravity(session, id, true);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::N);
    CHECK(b1_supported(session, id));
}

TEST(b1_exploration_all_preferred_blocked_is_move_none) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 104);
    b1_set_soil(session, 11, 9);
    b1_set_soil(session, 11, 10);
    b1_set_soil(session, 7, 9);
    b1_set_soil(session, 7, 10);
    b1_set_soil(session, 9, 7);
    b1_set_soil(session, 11, 7);
    b1_set_soil(session, 7, 7);
    const nw::OrganismId id = b1_spawn_organism(session);
    CHECK(b1_supported(session, id));

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kAllZeroOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::None,
                     false, false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 79990, 0, 100000, 1, 0, nw::MoveDir::None);
    CHECK(b1_supported(session, id));
}

TEST(b1_food_north_eat_removes_single_item) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 111);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId food{};
    CHECK(session.spawn_item(b1_food(1), 9, 7, food).ok());
    CHECK(b1_supported(session, id));

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kFoodNorthOutputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::N, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK(session.simulation().item(food) == nullptr);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
    CHECK(session.simulation().world().item_at(9, 7, nullptr) == false);
    CHECK(b1_supported(session, id));
}

TEST(b1_food_east_eat_removes_single_item) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 112);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId food{};
    CHECK(session.spawn_item(b1_food(1), 11, 9, food).ok());

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kFoodEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::E, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK(session.simulation().item(food) == nullptr);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
    CHECK(session.simulation().world().item_at(11, 9, nullptr) == false);
    CHECK(b1_supported(session, id));
}

TEST(b1_food_quantity_three_repeats_eat_then_resumes_exploration) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 113);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId food{};
    CHECK(session.spawn_item(b1_food(3), 9, 7, food).ok());

    const std::array<nw::Milli, 4> expected_energy{{80990, 81980, 82970, 82940}};
    const std::array<std::uint32_t, 4> expected_counter{{1, 2, 3, 3}};
    const std::array<std::uint16_t, 3> expected_quantity{{2, 1, 0}};

    for (int tick = 0; tick < 3; ++tick) {
        CHECK(session.tick().ok());
        b1_expect_outputs(session, id, kFoodNorthOutputs);
        b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::N,
                         false, true);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(session, id, expected_energy[static_cast<std::size_t>(tick)],
                       0, 100000, static_cast<std::uint64_t>(tick) + 1,
                       expected_counter[static_cast<std::size_t>(tick)],
                       nw::MoveDir::None);
        if (expected_quantity[static_cast<std::size_t>(tick)] == 0) {
            CHECK(session.simulation().item(food) == nullptr);
            CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
        } else {
            const nw::Item* item = session.simulation().item(food);
            CHECK(item != nullptr);
            if (item != nullptr) {
                CHECK_EQ(item->value.quantity,
                         expected_quantity[static_cast<std::size_t>(tick)]);
                CHECK_EQ(item->x, 9);
                CHECK_EQ(item->y, 7);
            }
            CHECK(session.simulation().world().item_at(9, 7, nullptr));
        }
    }

    // Next tick after the last Food is gone: sensors no longer select Eat;
    // the network falls back to exploration Move E.
    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, expected_energy[3], 100, 100000, 4, 3,
                   nw::MoveDir::E);
    CHECK(session.simulation().item(food) == nullptr);
    CHECK(b1_supported(session, id));
}

TEST(b1_food_absent_does_not_eat_or_increment_counter) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 114);
    const nw::OrganismId id = b1_spawn_organism(session);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::E);
}

TEST(b1_food_eat_then_gravity_moves_body) {
    nw::SimulationSession session;
    CHECK(b1_create_session(session, 115));
    clear_setup_world(session);
    const nw::OrganismId id = b1_spawn_organism(session, 8, 4);
    nw::ItemId food{};
    CHECK(session.spawn_item(b1_food(1), 9, 7, food).ok());
    CHECK(!b1_supported(session, id));

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kFoodSouthNoSupportOutputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::S, false,
                     true);
    b1_expect_gravity(session, id, true);
    b1_expect_body(session, id, 8, 5);
    b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK(session.simulation().item(food) == nullptr);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
    CHECK(session.simulation().world().body_at(8, 5, nullptr));
}

TEST(b1_plant_edible_probe_eat_changes_biomass_tissue_energy_and_repeats) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 121);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(
        nw::SimulationSessionTestAccess::simulation(session));
    nw::PlantId plant_id{};
    const std::uint32_t anchor = static_cast<std::uint32_t>(
        world.index_of(12, 8));
    CHECK(session.spawn_plant(0, anchor, plant_id).ok());

    const nw::Plant* initial_plant = session.simulation().plant(plant_id);
    CHECK(initial_plant != nullptr);
    if (initial_plant == nullptr) {
        return;
    }
    CHECK_EQ(initial_plant->segment_count, std::uint8_t{3});
    auto segment_xy = [&world](const nw::PlantSegment& segment) {
        int x = 0;
        int y = 0;
        world.coords_of(segment.cell_index, x, y);
        return std::pair<int, int>{x, y};
    };
    const std::pair<int, int> root_xy =
        segment_xy(initial_plant->segments[0]);
    const std::pair<int, int> stem_xy =
        segment_xy(initial_plant->segments[1]);
    const std::pair<int, int> leaf_xy =
        segment_xy(initial_plant->segments[2]);
    CHECK_EQ(root_xy.first, 12);
    CHECK_EQ(root_xy.second, 8);
    CHECK_EQ(stem_xy.first, 11);
    CHECK_EQ(stem_xy.second, 7);
    CHECK_EQ(leaf_xy.first, 10);
    CHECK_EQ(leaf_xy.second, 6);
    CHECK_EQ(initial_plant->segments[0].remaining_tissue_milli,
             std::uint16_t{0});
    CHECK_EQ(initial_plant->segments[1].remaining_tissue_milli,
             std::uint16_t{6000});
    CHECK_EQ(initial_plant->segments[2].remaining_tissue_milli,
             std::uint16_t{6000});
    CHECK_EQ(initial_plant->biomass_milli, 12000);
    CHECK(world.flora_ref(12, 8) != 0xFFFFU);
    CHECK(world.flora_ref(11, 7) != 0xFFFFU);
    CHECK(world.flora_ref(10, 6) != 0xFFFFU);

    nw::Sensors sensors{};
    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK(nw::gather_sensors(session.simulation(), *organism, sensors,
                             session.simulation().physiology_tuning()));
    CHECK_EQ(sensors.plant_present[1], std::uint8_t{1}); // NE
    CHECK_EQ(sensors.plant_edible[1], std::uint8_t{255});

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kPlantNeFullOutputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::NE, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80615, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
    const nw::Plant* plant_after_one = session.simulation().plant(plant_id);
    CHECK(plant_after_one != nullptr);
    if (plant_after_one != nullptr) {
        CHECK_EQ(plant_after_one->biomass_milli, 11750);
        CHECK_EQ(plant_after_one->segments[0].remaining_tissue_milli,
                 std::uint16_t{0});
        CHECK_EQ(plant_after_one->segments[1].remaining_tissue_milli,
                 std::uint16_t{5750});
        CHECK_EQ(plant_after_one->segments[2].remaining_tissue_milli,
                 std::uint16_t{6000});
    }
    CHECK(world.flora_ref(12, 8) != 0xFFFFU);
    CHECK(world.flora_ref(11, 7) != 0xFFFFU);
    CHECK(world.flora_ref(10, 6) != 0xFFFFU);

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kPlantNeSecondBiteOutputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::NE, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 81230, 0, 100000, 2, 2, nw::MoveDir::None);
    const nw::Plant* plant_after_two = session.simulation().plant(plant_id);
    CHECK(plant_after_two != nullptr);
    if (plant_after_two != nullptr) {
        CHECK_EQ(plant_after_two->biomass_milli, 11500);
        CHECK_EQ(plant_after_two->segments[1].remaining_tissue_milli,
                 std::uint16_t{5750});
        CHECK_EQ(plant_after_two->segments[2].remaining_tissue_milli,
                 std::uint16_t{5750});
    }
    CHECK(world.flora_ref(12, 8) != 0xFFFFU);
    CHECK(world.flora_ref(11, 7) != 0xFFFFU);
    CHECK(world.flora_ref(10, 6) != 0xFFFFU);
}

TEST(b1_plant_full_depletion_removes_overlay_and_resumes_exploration) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 122);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(
        nw::SimulationSessionTestAccess::simulation(session));
    nw::PlantId plant_id{};
    const std::uint32_t anchor = static_cast<std::uint32_t>(
        world.index_of(12, 8));
    CHECK(session.spawn_plant(0, anchor, plant_id).ok());

    int eat_ticks = 0;
    while (session.simulation().plant(plant_id) != nullptr && eat_ticks < 100) {
        CHECK(session.tick().ok());
        ++eat_ticks;
        const nw::Organism* organism = session.simulation().organism(id);
        CHECK(organism != nullptr);
        if (organism == nullptr) {
            return;
        }
        CHECK_EQ(organism->uniform_attempt_counter,
                 static_cast<std::uint32_t>(eat_ticks));
        const nw::ActionExecutionDiagnostics action =
            session.simulation().last_action_diagnostics(id);
        CHECK(action.valid);
        CHECK(action.command.action == nw::ActionKind::Eat);
        CHECK(action.command.move == nw::MoveDir::NE);
        CHECK(!action.moved);
        CHECK(action.ate);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
    }
    CHECK_EQ(eat_ticks, 47);
    CHECK(session.simulation().plant(plant_id) == nullptr);
    CHECK_EQ(world.flora_ref(12, 8), std::uint16_t{0xFFFFU});
    CHECK_EQ(world.flora_ref(11, 7), std::uint16_t{0xFFFFU});
    CHECK_EQ(world.flora_ref(10, 6), std::uint16_t{0xFFFFU});
    b1_expect_phys(session, id, 99990, 0, 100000, 47, 47,
                   nw::MoveDir::None);

    // Once the Plant is gone, the next Sense selects exploration Move E.
    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 99960, 100, 100000, 48, 47,
                   nw::MoveDir::E);
}

TEST(b1_plant_root_only_probe_is_not_edible) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 123);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(
        nw::SimulationSessionTestAccess::simulation(session));
    nw::PlantId plant_id{};
    const std::uint32_t anchor = static_cast<std::uint32_t>(
        world.index_of(9, 7));
    CHECK(session.spawn_plant(0, anchor, plant_id).ok());

    const nw::Plant* plant = session.simulation().plant(plant_id);
    CHECK(plant != nullptr);
    if (plant == nullptr) {
        return;
    }
    CHECK_EQ(plant->segment_count, std::uint8_t{3});
    int root_x = 0;
    int root_y = 0;
    world.coords_of(plant->segments[0].cell_index, root_x, root_y);
    CHECK_EQ(root_x, 9);
    CHECK_EQ(root_y, 7);
    CHECK(plant->segments[0].kind == nw::PlantSegmentKind::Root);
    CHECK_EQ(plant->biomass_milli, 12000);

    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    nw::Sensors sensors{};
    CHECK(nw::gather_sensors(session.simulation(), *organism, sensors,
                             session.simulation().physiology_tuning()));
    CHECK_EQ(sensors.plant_present[0], std::uint8_t{1}); // N probe is Root
    CHECK_EQ(sensors.plant_edible[0], std::uint8_t{0});

    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kRootOnlyNorthOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::E);
    const nw::Plant* after = session.simulation().plant(plant_id);
    CHECK(after != nullptr);
    if (after != nullptr) {
        CHECK_EQ(after->biomass_milli, 12000);
        CHECK_EQ(after->segments[1].remaining_tissue_milli,
                 std::uint16_t{6000});
        CHECK_EQ(after->segments[2].remaining_tissue_milli,
                 std::uint16_t{6000});
    }
    CHECK(world.flora_ref(9, 7) != 0xFFFFU);
}

TEST(b1_gravity_supported_floor_explores_east_over_three_ticks) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 131);
    const nw::OrganismId id = b1_spawn_organism(session);
    const std::array<nw::Milli, 3> expected_energy{{79970, 79940, 79910}};
    const std::array<nw::Milli, 3> expected_fatigue{{100, 200, 300}};
    for (int tick = 0; tick < 3; ++tick) {
        CHECK(b1_supported(session, id));
        CHECK(session.tick().ok());
        b1_expect_outputs(session, id, kExploreEastOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E,
                         true, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 9 + tick, 8);
        b1_expect_phys(
            session, id, expected_energy[static_cast<std::size_t>(tick)],
            expected_fatigue[static_cast<std::size_t>(tick)], 100000,
            static_cast<std::uint64_t>(tick) + 1, 0, nw::MoveDir::E);
        CHECK(b1_supported(session, id));
    }
}

TEST(b1_gravity_horizontal_move_loses_support_and_partial_soil_blocks_fall) {
    nw::SimulationSession session;
    b1_prepare_platform_scene(session, 132, 8, 3);
    const nw::OrganismId id = b1_spawn_organism(session);
    CHECK(b1_supported(session, id));

    CHECK(session.tick().ok());
    const B1Outputs platform_east{{6, 4, 8, 5, 0, 2, 7, 1, 0, 0, 0, 0, 0, 0}};
    b1_expect_outputs(session, id, platform_east);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::E);
    CHECK(!b1_supported(session, id));

    // Supported became 0 after the horizontal Move, but the remaining Soil
    // under the shared columns blocks the Gravity candidate; the network now
    // emits no exploration action and stays at the overhang.
    for (int tick = 2; tick <= 3; ++tick) {
        CHECK(session.tick().ok());
        const B1Outputs blocked_below{{0, 0, 0, 0, -3, -2, 0, 0, 0, 0, 0, 0,
                                       0, 0}};
        b1_expect_outputs(session, id, blocked_below);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::None,
                         false, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 9, 8);
        b1_expect_phys(session, id, tick == 2 ? 79960 : 79950,
                       tick == 2 ? 90 : 80, 100000,
                       static_cast<std::uint64_t>(tick), 0, nw::MoveDir::None);
        CHECK(!b1_supported(session, id));
    }
}

TEST(b1_gravity_north_move_is_cancelled_by_fall_for_three_ticks) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 133);
    b1_set_soil(session, 11, 9);
    b1_set_soil(session, 11, 10);
    b1_set_soil(session, 7, 9);
    b1_set_soil(session, 7, 10);
    const nw::OrganismId id = b1_spawn_organism(session);
    const std::array<nw::Milli, 3> expected_energy{{79970, 79940, 79910}};
    const std::array<nw::Milli, 3> expected_fatigue{{100, 200, 300}};
    for (int tick = 0; tick < 3; ++tick) {
        b1_expect_body(session, id, 8, 8);
        CHECK(session.tick().ok());
        b1_expect_outputs(session, id, kExploreNorthOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::N,
                         true, false);
        b1_expect_gravity(session, id, true);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(
            session, id, expected_energy[static_cast<std::size_t>(tick)],
            expected_fatigue[static_cast<std::size_t>(tick)], 100000,
            static_cast<std::uint64_t>(tick) + 1, 0, nw::MoveDir::N);
    }
}

TEST(b1_gravity_free_fall_then_landing_restores_supported_and_exploration) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 134);
    const nw::OrganismId id = b1_spawn_organism(session, 8, 4);
    CHECK(!b1_supported(session, id));

    for (int tick = 0; tick < 4; ++tick) {
        CHECK(session.tick().ok());
        b1_expect_outputs(session, id, kAllZeroOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::None,
                         false, false);
        b1_expect_gravity(session, id, true);
        b1_expect_body(session, id, 8, 5 + tick);
        b1_expect_phys(session, id,
                       static_cast<nw::Milli>(79990 - 10 * tick), 0, 100000,
                       static_cast<std::uint64_t>(tick) + 1, 0,
                       nw::MoveDir::None);
        if (tick < 3) {
            CHECK(!b1_supported(session, id));
        }
    }
    CHECK(b1_supported(session, id));

    // Landing on Soil is visible to the next Sense: exploration resumes Move E.
    CHECK(session.tick().ok());
    b1_expect_outputs(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 79930, 100, 100000, 5, 0, nw::MoveDir::E);
    CHECK(b1_supported(session, id));
}

TEST(b1_deterministic_continuation_north_gravity_loop) {
    nw::SimulationSession first;
    nw::SimulationSession second;
    b1_prepare_floor_scene(first, 141);
    b1_prepare_floor_scene(second, 141);
    for (nw::SimulationSession* session : {&first, &second}) {
        b1_set_soil(*session, 11, 9);
        b1_set_soil(*session, 11, 10);
        b1_set_soil(*session, 7, 9);
        b1_set_soil(*session, 7, 10);
    }
    const nw::OrganismId first_id = b1_spawn_organism(first);
    const nw::OrganismId second_id = b1_spawn_organism(second);
    CHECK_EQ(first_id.slot, second_id.slot);
    CHECK_EQ(first_id.generation, second_id.generation);
    const std::array<nw::Milli, 3> expected_energy{{79970, 79940, 79910}};
    const std::array<nw::Milli, 3> expected_fatigue{{100, 200, 300}};
    for (int tick = 0; tick < 3; ++tick) {
        CHECK(first.tick().ok());
        CHECK(second.tick().ok());
        b1_check_same_observable_state(first, second, first_id);
        for (nw::SimulationSession* session : {&first, &second}) {
            b1_expect_outputs(*session, first_id, kExploreNorthOutputs);
            b1_expect_body(*session, first_id, 8, 8);
            b1_expect_phys(
                *session, first_id,
                expected_energy[static_cast<std::size_t>(tick)],
                expected_fatigue[static_cast<std::size_t>(tick)], 100000,
                static_cast<std::uint64_t>(tick) + 1, 0, nw::MoveDir::N);
        }
    }
}

TEST(b1_deterministic_continuation_food_eat_and_exploration) {
    nw::SimulationSession first;
    nw::SimulationSession second;
    b1_prepare_floor_scene(first, 142);
    b1_prepare_floor_scene(second, 142);
    const nw::OrganismId first_id = b1_spawn_organism(first);
    const nw::OrganismId second_id = b1_spawn_organism(second);
    CHECK_EQ(first_id.slot, second_id.slot);
    CHECK_EQ(first_id.generation, second_id.generation);
    nw::ItemId first_food{};
    nw::ItemId second_food{};
    CHECK(first.spawn_item(b1_food(3), 9, 7, first_food).ok());
    CHECK(second.spawn_item(b1_food(3), 9, 7, second_food).ok());
    CHECK_EQ(first.simulation_hash(), second.simulation_hash());
    CHECK_EQ(first.simulation().world().item_count(),
             second.simulation().world().item_count());

    const std::array<nw::Milli, 4> expected_energy{{80990, 81980, 82970, 82940}};
    const std::array<nw::Milli, 4> expected_fatigue{{0, 0, 0, 100}};
    const std::array<std::uint32_t, 4> expected_counter{{1, 2, 3, 3}};
    for (int tick = 0; tick < 4; ++tick) {
        CHECK(first.tick().ok());
        CHECK(second.tick().ok());
        b1_check_same_observable_state(first, second, first_id);
        for (nw::SimulationSession* session : {&first, &second}) {
            b1_expect_body(*session, first_id,
                           tick < 3 ? 8 : 9, 8);
            b1_expect_phys(
                *session, first_id,
                expected_energy[static_cast<std::size_t>(tick)],
                expected_fatigue[static_cast<std::size_t>(tick)], 100000,
                static_cast<std::uint64_t>(tick) + 1,
                expected_counter[static_cast<std::size_t>(tick)],
                tick < 3 ? nw::MoveDir::None : nw::MoveDir::E);
            if (tick < 3) {
                b1_expect_outputs(*session, first_id, kFoodNorthOutputs);
                b1_expect_action(*session, first_id, nw::ActionKind::Eat,
                                 nw::MoveDir::N, false, true);
                b1_expect_gravity(*session, first_id, false);
            } else {
                b1_expect_outputs(*session, first_id, kExploreEastOutputs);
                b1_expect_action(*session, first_id, nw::ActionKind::Move,
                                 nw::MoveDir::E, true, false);
                b1_expect_gravity(*session, first_id, false);
            }
        }
        CHECK_EQ(first.simulation().item(first_food) == nullptr,
                 second.simulation().item(second_food) == nullptr);
        if (tick < 2) {
            const nw::Item* fa = first.simulation().item(first_food);
            const nw::Item* fb = second.simulation().item(second_food);
            CHECK(fa != nullptr);
            CHECK(fb != nullptr);
            if (fa != nullptr && fb != nullptr) {
                CHECK_EQ(fa->value.quantity, fb->value.quantity);
            }
        } else {
            CHECK(first.simulation().item(first_food) == nullptr);
            CHECK(second.simulation().item(second_food) == nullptr);
        }
    }
}

TEST(b1_snapshot_v3_restore_continues_production_food_exploration_behavior) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    nw::SimulationSession source;
    b1_prepare_floor_scene(source, 151);
    const nw::OrganismId id = b1_spawn_organism(source);
    nw::ItemId food{};
    CHECK(source.spawn_item(b1_food(1), 9, 7, food).ok());

    // Tick 1 eats the single Food; tick 2 resumes exploration Move E.
    CHECK(source.tick().ok());
    b1_expect_action(source, id, nw::ActionKind::Eat, nw::MoveDir::N, false,
                     true);
    CHECK(source.simulation().item(food) == nullptr);
    CHECK(source.tick().ok());
    b1_expect_outputs(source, id, kExploreEastOutputs);
    b1_expect_action(source, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_body(source, id, 9, 8);
    b1_expect_phys(source, id, 80960, 100, 100000, 2, 1, nw::MoveDir::E);

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(restored.simulation_hash(), source.simulation_hash());
    CHECK_EQ(restored.controller_hash(), source.controller_hash());
    CHECK_EQ(restored.state_hash(), source.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(restored),
             nw::snapshot_v3_internal::session_state_hash_v3(source));
    const nw::Network* restored_network = restored.network(id);
    CHECK(restored_network != nullptr);
    if (restored_network != nullptr) {
        CHECK_EQ(restored_network->active_neuron_count(), 94u);
        CHECK_EQ(restored_network->active_synapse_count(), 80u);
    }
    b1_check_same_observable_state(source, restored, id, false);

    // Continue both Factory ID0 sessions for two more exploration ticks.
    const std::array<nw::Milli, 2> expected_energy{{80930, 80900}};
    const std::array<nw::Milli, 2> expected_fatigue{{200, 300}};
    for (int tick = 0; tick < 2; ++tick) {
        CHECK(source.tick().ok());
        CHECK(restored.tick().ok());
        b1_check_same_observable_state(source, restored, id);
        for (nw::SimulationSession* session : {&source, &restored}) {
            b1_expect_outputs(*session, id, kExploreEastOutputs);
            b1_expect_action(*session, id, nw::ActionKind::Move,
                             nw::MoveDir::E, true, false);
            b1_expect_gravity(*session, id, false);
            b1_expect_body(*session, id, 10 + tick, 8);
            b1_expect_phys(
                *session, id, expected_energy[static_cast<std::size_t>(tick)],
                expected_fatigue[static_cast<std::size_t>(tick)], 100000,
                static_cast<std::uint64_t>(tick) + 3, 1, nw::MoveDir::E);
        }
    }
}

namespace {

bool b2_create_session(nw::SimulationSession& session, std::uint64_t seed,
                       std::uint32_t width = 32, std::uint32_t height = 16) {
    return nw::SimulationSession::create(make_setup_config(width, height, seed),
                                         session)
        .ok();
}

nw::ItemValue b2_material() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Material;
    value.kind = nw::ItemKind::TestMaterial;
    value.quantity = 1;
    value.unit_mass = 1;
    value.unit_nutrition = 0;
    value.freshness = 1000;
    value.decay_per_tick = 0;
    return value;
}

nw::PlantId b2_spawn_plant_fixture(nw::SimulationSession& session,
                                   int root_x, int root_y, int stem_x,
                                   int stem_y, int leaf_x, int leaf_y,
                                   std::uint16_t stem_tissue = 6000,
                                   std::uint16_t leaf_tissue = 6000) {
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    auto cell_free = [&world](int x, int y) {
        return world.in_bounds(x, y) &&
               world.cell(x, y) == nw::CellType::Empty &&
               !world.body_at(x, y, nullptr) &&
               !world.item_at(x, y, nullptr) &&
               world.flora_ref(x, y) == 0xFFFFU;
    };
    CHECK(cell_free(root_x, root_y));
    CHECK(cell_free(stem_x, stem_y));
    CHECK(cell_free(leaf_x, leaf_y));
    CHECK(!(root_x == stem_x && root_y == stem_y));
    CHECK(!(root_x == leaf_x && root_y == leaf_y));
    CHECK(!(stem_x == leaf_x && stem_y == leaf_y));

    const std::uint32_t root_cell = static_cast<std::uint32_t>(
        world.index_of(root_x, root_y));
    nw::PlantId plant_id{};
    CHECK(session.spawn_plant(0, root_cell, plant_id).ok());
    nw::Plant& plant =
        nw::SimulationTestAccess::plant_slot(simulation, plant_id.slot);
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        nw::WorldTestAccess::set_overlay_ref(
            world, plant.segments[i].cell_index, 0xFFFFU);
    }
    plant.segment_count = 3;
    plant.segments[0] = nw::PlantSegment{
        root_cell, nw::PlantSegmentKind::Root, 0, 0};
    plant.segments[1] = nw::PlantSegment{
        static_cast<std::uint32_t>(world.index_of(stem_x, stem_y)),
        nw::PlantSegmentKind::Stem, 0, stem_tissue};
    plant.segments[2] = nw::PlantSegment{
        static_cast<std::uint32_t>(world.index_of(leaf_x, leaf_y)),
        nw::PlantSegmentKind::Leaf, 0, leaf_tissue};
    plant.biomass_milli = static_cast<nw::Milli>(stem_tissue) +
                          static_cast<nw::Milli>(leaf_tissue);
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        nw::WorldTestAccess::set_overlay_ref(
            world, plant.segments[i].cell_index,
            static_cast<std::uint16_t>(
                plant_id.slot * nw::kMaxPlantSegments + i));
    }
    return plant_id;
}

void b2_expect_output_array(const nw::SimulationSession& session,
                            nw::OrganismId id, const B1Outputs& expected) {
    b1_expect_outputs(session, id, expected);
}

void b2_add_carried_food(nw::SimulationSession& session, nw::OrganismId id,
                         const nw::ItemValue& value, nw::ItemId& out) {
    CHECK(session.spawn_item(value, 20, 1, out).ok());
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(world.set_item_carried(out).ok());
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK(organism->inventory.add(out));
    }
}

void b2_check_plant_equal(const nw::SimulationSession& a,
                          const nw::SimulationSession& b,
                          nw::PlantId plant_id) {
    const nw::Plant* pa = a.simulation().plant(plant_id);
    const nw::Plant* pb = b.simulation().plant(plant_id);
    CHECK_EQ(pa == nullptr, pb == nullptr);
    if (pa == nullptr || pb == nullptr) {
        return;
    }
    CHECK_EQ(pa->state, pb->state);
    CHECK_EQ(pa->generation, pb->generation);
    CHECK_EQ(pa->species, pb->species);
    CHECK_EQ(pa->flags, pb->flags);
    CHECK_EQ(pa->age_ticks, pb->age_ticks);
    CHECK_EQ(pa->biomass_milli, pb->biomass_milli);
    CHECK_EQ(pa->max_biomass_milli, pb->max_biomass_milli);
    CHECK_EQ(pa->segment_count, pb->segment_count);
    for (std::uint8_t i = 0; i < pa->segment_count; ++i) {
        CHECK_EQ(pa->segments[i].cell_index, pb->segments[i].cell_index);
        CHECK(pa->segments[i].kind == pb->segments[i].kind);
        CHECK_EQ(pa->segments[i].flags, pb->segments[i].flags);
        CHECK_EQ(pa->segments[i].remaining_tissue_milli,
                 pb->segments[i].remaining_tissue_milli);
    }
}

bool world_flora_present(const nw::SimulationSession& session, int x, int y) {
    return session.simulation().world().flora_ref(x, y) != 0xFFFFU;
}

void b2_check_full_state_equal(const nw::SimulationSession& a,
                               const nw::SimulationSession& b,
                               nw::OrganismId id,
                               bool compare_diagnostics = true) {
    CHECK_EQ(a.simulation().tick_count(), b.simulation().tick_count());
    CHECK_EQ(a.simulation_hash(), b.simulation_hash());
    CHECK_EQ(a.controller_hash(), b.controller_hash());
    CHECK_EQ(a.state_hash(), b.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(a),
             nw::snapshot_v3_internal::session_state_hash_v3(b));

    const nw::Simulation& sa = a.simulation();
    const nw::Simulation& sb = b.simulation();
    const nw::World& wa = sa.world();
    const nw::World& wb = sb.world();
    CHECK_EQ(wa.width(), wb.width());
    CHECK_EQ(wa.height(), wb.height());
    CHECK_EQ(wa.state_hash(), wb.state_hash());
    for (std::uint32_t y = 0; y < wa.height(); ++y) {
        for (std::uint32_t x = 0; x < wa.width(); ++x) {
            const int ix = static_cast<int>(x);
            const int iy = static_cast<int>(y);
            CHECK_EQ(wa.cell(ix, iy), wb.cell(ix, iy));
            nw::BodyId ba{};
            nw::BodyId bb{};
            const bool bha = wa.body_at(ix, iy, &ba);
            const bool bhb = wb.body_at(ix, iy, &bb);
            CHECK_EQ(bha, bhb);
            if (bha && bhb) {
                CHECK_EQ(ba.slot, bb.slot);
                CHECK_EQ(ba.generation, bb.generation);
            }
            nw::ItemId ia{};
            nw::ItemId ib{};
            const bool iha = wa.item_at(ix, iy, &ia);
            const bool ihb = wb.item_at(ix, iy, &ib);
            CHECK_EQ(iha, ihb);
            if (iha && ihb) {
                CHECK_EQ(ia.slot, ib.slot);
                CHECK_EQ(ia.generation, ib.generation);
            }
            CHECK_EQ(wa.flora_ref(ix, iy), wb.flora_ref(ix, iy));
        }
    }

    const nw::Organism* oa = sa.organism(id);
    const nw::Organism* ob = sb.organism(id);
    CHECK(oa != nullptr);
    CHECK(ob != nullptr);
    if (oa == nullptr || ob == nullptr) {
        return;
    }
    CHECK_EQ(oa->phys.energy, ob->phys.energy);
    CHECK_EQ(oa->phys.max_energy, ob->phys.max_energy);
    CHECK_EQ(oa->phys.health, ob->phys.health);
    CHECK_EQ(oa->phys.max_health, ob->phys.max_health);
    CHECK_EQ(oa->phys.fatigue, ob->phys.fatigue);
    CHECK_EQ(oa->phys.max_fatigue, ob->phys.max_fatigue);
    CHECK_EQ(oa->phys.age_ticks, ob->phys.age_ticks);
    CHECK_EQ(oa->phys.alive, ob->phys.alive);
    CHECK_EQ(oa->uniform_attempt_counter, ob->uniform_attempt_counter);
    CHECK(oa->intent == ob->intent);
    CHECK_EQ(oa->inventory.size(), ob->inventory.size());
    const auto& slots_a = oa->inventory.slots();
    const auto& slots_b = ob->inventory.slots();
    for (std::size_t i = 0; i < slots_a.size(); ++i) {
        CHECK_EQ(slots_a[i].is_valid(), slots_b[i].is_valid());
        if (slots_a[i].is_valid() && slots_b[i].is_valid()) {
            CHECK_EQ(slots_a[i].slot, slots_b[i].slot);
            CHECK_EQ(slots_a[i].generation, slots_b[i].generation);
        }
    }
    const nw::Body* ba = wa.body(oa->body);
    const nw::Body* bb = wb.body(ob->body);
    CHECK(ba != nullptr);
    CHECK(bb != nullptr);
    if (ba != nullptr && bb != nullptr) {
        CHECK_EQ(ba->x, bb->x);
        CHECK_EQ(ba->y, bb->y);
        CHECK_EQ(ba->width, bb->width);
        CHECK_EQ(ba->height, bb->height);
    }

    if (!compare_diagnostics) {
        return;
    }
    const nw::ActionExecutionDiagnostics da =
        sa.last_action_diagnostics(id);
    const nw::ActionExecutionDiagnostics db =
        sb.last_action_diagnostics(id);
    CHECK_EQ(da.valid, db.valid);
    CHECK_EQ(da.command.action, db.command.action);
    CHECK_EQ(da.command.move, db.command.move);
    CHECK_EQ(da.moved, db.moved);
    CHECK_EQ(da.ate, db.ate);
    CHECK_EQ(da.picked, db.picked);
    CHECK_EQ(da.dropped, db.dropped);
    CHECK_EQ(da.rested, db.rested);
    const nw::GravityExecutionDiagnostics ga =
        sa.last_gravity_diagnostics(id);
    const nw::GravityExecutionDiagnostics gb =
        sb.last_gravity_diagnostics(id);
    CHECK_EQ(ga.valid, gb.valid);
    CHECK_EQ(ga.fell, gb.fell);
}

} // namespace

TEST(b2_1_plant_depletion_tick_sequence_audit) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 201);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(
        nw::SimulationSessionTestAccess::simulation(session));
    nw::PlantId plant_id{};
    const std::uint32_t anchor = static_cast<std::uint32_t>(
        world.index_of(12, 8));
    CHECK(session.spawn_plant(0, anchor, plant_id).ok());
    const nw::Plant* initial = session.simulation().plant(plant_id);
    CHECK(initial != nullptr);
    if (initial == nullptr) {
        return;
    }
    CHECK_EQ(initial->segment_count, std::uint8_t{3});
    CHECK(initial->segments[0].kind == nw::PlantSegmentKind::Root);
    CHECK(initial->segments[1].kind == nw::PlantSegmentKind::Stem);
    CHECK(initial->segments[2].kind == nw::PlantSegmentKind::Leaf);
    CHECK_EQ(initial->segments[0].remaining_tissue_milli,
             std::uint16_t{0});
    CHECK_EQ(initial->segments[1].remaining_tissue_milli,
             std::uint16_t{6000});
    CHECK_EQ(initial->segments[2].remaining_tissue_milli,
             std::uint16_t{6000});
    CHECK_EQ(initial->biomass_milli, 12000);
    const std::uint16_t root_ref = static_cast<std::uint16_t>(
        plant_id.slot * nw::kMaxPlantSegments + 0);
    const std::uint16_t stem_ref = static_cast<std::uint16_t>(
        plant_id.slot * nw::kMaxPlantSegments + 1);
    const std::uint16_t leaf_ref = static_cast<std::uint16_t>(
        plant_id.slot * nw::kMaxPlantSegments + 2);
    CHECK_EQ(world.flora_ref(12, 8), root_ref);
    CHECK_EQ(world.flora_ref(11, 7), stem_ref);
    CHECK_EQ(world.flora_ref(10, 6), leaf_ref);

    uint16_t previous_stem = 6000;
    uint16_t previous_leaf = 6000;
    for (int tick = 1; tick <= 47; ++tick) {
        CHECK(session.tick().ok());
        const nw::Plant* plant = session.simulation().plant(plant_id);
        b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::NE,
                         false, true);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        const nw::Organism* organism = session.simulation().organism(id);
        CHECK(organism != nullptr);
        if (organism != nullptr) {
            CHECK_EQ(organism->uniform_attempt_counter,
                     static_cast<std::uint32_t>(tick));
        }
        if (tick < 47) {
            CHECK(plant != nullptr);
            if (plant != nullptr) {
                const std::uint16_t expected_stem = static_cast<std::uint16_t>(
                    6000 - ((tick + 1) / 2) * 250);
                const std::uint16_t expected_leaf = static_cast<std::uint16_t>(
                    6000 - (tick / 2) * 250);
                CHECK_EQ(plant->segment_count, std::uint8_t{3});
                CHECK_EQ(plant->segments[0].remaining_tissue_milli,
                         std::uint16_t{0});
                CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                         expected_stem);
                CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                         expected_leaf);
                CHECK_EQ(plant->biomass_milli,
                         static_cast<nw::Milli>(12000 - tick * 250));
                CHECK_EQ(plant->max_biomass_milli, 24000);
                CHECK_EQ(static_cast<int>(previous_stem) -
                             static_cast<int>(expected_stem),
                         (tick % 2 == 1) ? 250 : 0);
                CHECK_EQ(static_cast<int>(previous_leaf) -
                             static_cast<int>(expected_leaf),
                         (tick % 2 == 0) ? 250 : 0);
                previous_stem = expected_stem;
                previous_leaf = expected_leaf;
            }
            CHECK_EQ(world.flora_ref(12, 8), root_ref);
            CHECK_EQ(world.flora_ref(11, 7), stem_ref);
            CHECK_EQ(world.flora_ref(10, 6), leaf_ref);
        } else {
            CHECK(plant == nullptr);
            CHECK_EQ(world.flora_ref(12, 8), std::uint16_t{0xFFFFU});
            CHECK_EQ(world.flora_ref(11, 7), std::uint16_t{0xFFFFU});
            CHECK_EQ(world.flora_ref(10, 6), std::uint16_t{0xFFFFU});
        }
    }
    CHECK_EQ(previous_stem, std::uint16_t{250});
    CHECK_EQ(previous_leaf, std::uint16_t{250});
}

TEST(b2_2_1_food_and_weak_plant_selects_food_then_plant) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 211);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId food{};
    CHECK(session.spawn_item(b1_food(1), 11, 9, food).ok());
    const nw::PlantId plant_id = b2_spawn_plant_fixture(
        session, 6, 8, 7, 9, 6, 9, 100, 100);

    CHECK(session.tick().ok());
    const B1Outputs tick1_outputs{{6, 4, 160, 0, 0, 0, 16, 1, 0, 0, 130, 0, 0, 0}};
    b2_expect_output_array(session, id, tick1_outputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::E, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK(session.simulation().item(food) == nullptr);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
    const nw::Plant* plant_after_one = session.simulation().plant(plant_id);
    CHECK(plant_after_one != nullptr);
    if (plant_after_one != nullptr) {
        CHECK_EQ(plant_after_one->biomass_milli, 200);
        CHECK_EQ(plant_after_one->segments[1].remaining_tissue_milli,
                 std::uint16_t{100});
        CHECK_EQ(plant_after_one->segments[2].remaining_tissue_milli,
                 std::uint16_t{100});
    }

    CHECK(session.tick().ok());
    const B1Outputs tick2_outputs{{6, 4, 8, 0, 0, 0, 16, 1, 0, 0, 2, 0, 0, 0}};
    b2_expect_output_array(session, id, tick2_outputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::W, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 81230, 0, 100000, 2, 2, nw::MoveDir::None);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
    const nw::Plant* plant_after_two = session.simulation().plant(plant_id);
    CHECK(plant_after_two != nullptr);
    if (plant_after_two != nullptr) {
        CHECK_EQ(plant_after_two->segment_count, std::uint8_t{2});
        CHECK_EQ(plant_after_two->biomass_milli, 100);
        CHECK_EQ(plant_after_two->segments[0].remaining_tissue_milli,
                 std::uint16_t{0});
        CHECK_EQ(plant_after_two->segments[1].remaining_tissue_milli,
                 std::uint16_t{100});
        CHECK(plant_after_two->segments[1].kind == nw::PlantSegmentKind::Stem);
    }
    CHECK(world_flora_present(session, 6, 8));
    CHECK(world_flora_present(session, 7, 9));
    CHECK_EQ(session.simulation().world().flora_ref(6, 9),
             std::uint16_t{0xFFFFU});
}

TEST(b2_2_1_food_and_full_plant_full_plant_selected_first) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 212);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId food{};
    CHECK(session.spawn_item(b1_food(1), 11, 9, food).ok());
    const nw::PlantId plant_id =
        b2_spawn_plant_fixture(session, 6, 8, 7, 9, 6, 9);

    CHECK(session.tick().ok());
    const B1Outputs expected{{6, 4, 160, 0, 0, 0, 256, 1, 0, 0, 256, 0, 0, 0}};
    b2_expect_output_array(session, id, expected);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::W, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80615, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK(session.simulation().item(food) != nullptr);
    const nw::Item* remaining = session.simulation().item(food);
    CHECK(remaining != nullptr);
    if (remaining != nullptr) {
        CHECK_EQ(remaining->value.quantity, std::uint16_t{1});
        CHECK_EQ(remaining->x, 11);
        CHECK_EQ(remaining->y, 9);
    }
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
    const nw::Plant* plant = session.simulation().plant(plant_id);
    CHECK(plant != nullptr);
    if (plant != nullptr) {
        CHECK_EQ(plant->biomass_milli, 11750);
        CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                 std::uint16_t{5750});
        CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                 std::uint16_t{6000});
    }
    CHECK(world_flora_present(session, 6, 8));
    CHECK(world_flora_present(session, 7, 9));
    CHECK(world_flora_present(session, 6, 9));
}

TEST(b2_2_2_multiple_food_nutrition_does_not_change_network_choice) {
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 221);
        const nw::OrganismId id = b1_spawn_organism(session);
        nw::ItemId east{};
        nw::ItemId west{};
        CHECK(session.spawn_item(b1_food(1, 1000, 1000), 11, 9, east).ok());
        CHECK(session.spawn_item(b1_food(1, 1000, 1000), 7, 9, west).ok());

        CHECK(session.tick().ok());
        const B1Outputs expected{{6, 4, 160, 0, 0, 0, 156, 1, 0, 0, 256, 0, 0, 0}};
        b2_expect_output_array(session, id, expected);
        b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::E,
                         false, true);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
        CHECK(session.simulation().item(east) == nullptr);
        const nw::Item* west_item = session.simulation().item(west);
        CHECK(west_item != nullptr);
        if (west_item != nullptr) {
            CHECK_EQ(west_item->value.quantity, std::uint16_t{1});
            CHECK_EQ(west_item->x, 7);
            CHECK_EQ(west_item->y, 9);
        }
        CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});

        CHECK(session.tick().ok());
        const B1Outputs tick2{{6, 4, 8, 0, 0, 0, 156, 1, 0, 0, 128, 0, 0, 0}};
        b2_expect_output_array(session, id, tick2);
        b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::W,
                         false, true);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(session, id, 81980, 0, 100000, 2, 2, nw::MoveDir::None);
        CHECK(session.simulation().item(west) == nullptr);
        CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
    }
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 222);
        const nw::OrganismId id = b1_spawn_organism(session);
        nw::ItemId east{};
        nw::ItemId west{};
        CHECK(session.spawn_item(b1_food(1, 1000, 1000), 11, 9, east).ok());
        CHECK(session.spawn_item(b1_food(3, 4000, 1000), 7, 9, west).ok());

        CHECK(session.tick().ok());
        const B1Outputs expected{{6, 4, 160, 0, 0, 0, 156, 1, 0, 0, 256, 0, 0, 0}};
        b2_expect_output_array(session, id, expected);
        b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::E,
                         false, true);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
        CHECK(session.simulation().item(east) == nullptr);
        const nw::Item* west_item = session.simulation().item(west);
        CHECK(west_item != nullptr);
        if (west_item != nullptr) {
            CHECK_EQ(west_item->value.quantity, std::uint16_t{3});
            CHECK_EQ(west_item->x, 7);
            CHECK_EQ(west_item->y, 9);
        }
        CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});

        CHECK(session.tick().ok());
        const B1Outputs tick2{{6, 4, 8, 0, 0, 0, 156, 1, 0, 0, 128, 0, 0, 0}};
        b2_expect_output_array(session, id, tick2);
        b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::W,
                         false, true);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(session, id, 84980, 0, 100000, 2, 2, nw::MoveDir::None);
        const nw::Item* remainder = session.simulation().item(west);
        CHECK(remainder != nullptr);
        if (remainder != nullptr) {
            CHECK_EQ(remainder->value.quantity, std::uint16_t{2});
            CHECK_EQ(remainder->x, 7);
            CHECK_EQ(remainder->y, 9);
        }
        CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
    }
}

TEST(b2_2_2_multiple_food_all_direction_pairs_follow_priority) {
    constexpr std::array<std::pair<int, int>, 8> probes{{
        {9, 7}, {11, 7}, {11, 9}, {11, 11},
        {9, 11}, {7, 11}, {7, 9}, {7, 7},
    }};
    constexpr std::array<nw::NeuralValue, 8> weights{{
        152, 144, 160, 148, 140, 136, 156, 132}};
    constexpr std::array<std::size_t, 8> priority{{
        2, 6, 0, 3, 1, 4, 5, 7}}; // E,W,N,SE,NE,S,SW,NW
    constexpr std::array<nw::MoveDir, 8> move_dirs{{
        nw::MoveDir::N, nw::MoveDir::NE, nw::MoveDir::E, nw::MoveDir::SE,
        nw::MoveDir::S, nw::MoveDir::SW, nw::MoveDir::W, nw::MoveDir::NW}};
    auto rank_of = [&priority](int direction) {
        for (std::size_t rank = 0; rank < priority.size(); ++rank) {
            if (priority[rank] == static_cast<std::size_t>(direction)) {
                return rank;
            }
        }
        return priority.size();
    };

    int pair_index = 0;
    for (int i = 0; i < 8; ++i) {
        for (int j = i + 1; j < 8; ++j) {
            const std::size_t rank_i = rank_of(i);
            const std::size_t rank_j = rank_of(j);
            const int winner = rank_i < rank_j ? i : j;
            const int other = winner == i ? j : i;
            CHECK(weights[static_cast<std::size_t>(winner)] >
                  weights[static_cast<std::size_t>(other)]);

            nw::SimulationSession session;
            CHECK(b2_create_session(session,
                                    static_cast<std::uint64_t>(240 + pair_index)));
            clear_setup_world(session);
            const nw::OrganismId id = b1_spawn_organism(session);
            nw::ItemId winner_item{};
            nw::ItemId other_item{};
            CHECK(session
                      .spawn_item(b1_food(1, 1000, 1000),
                                  probes[static_cast<std::size_t>(winner)].first,
                                  probes[static_cast<std::size_t>(winner)].second,
                                  winner_item)
                      .ok());
            CHECK(session
                      .spawn_item(b1_food(1, 1000, 1000),
                                  probes[static_cast<std::size_t>(other)].first,
                                  probes[static_cast<std::size_t>(other)].second,
                                  other_item)
                      .ok());

            CHECK(session.tick().ok());
            constexpr std::array<nw::NeuralValue, 8> exploration_weights{{
                6, 4, 8, 5, 3, 2, 7, 1}};
            auto food_output = [&weights, &exploration_weights](int direction) {
                return static_cast<nw::NeuralValue>(
                    weights[static_cast<std::size_t>(direction)] -
                    exploration_weights[static_cast<std::size_t>(direction)]);
            };
            B1Outputs expected{};
            expected[static_cast<std::size_t>(winner)] = food_output(winner);
            expected[static_cast<std::size_t>(other)] = food_output(other);
            expected[10] = 256;
            b2_expect_output_array(session, id, expected);
            b1_expect_action(
                session, id, nw::ActionKind::Eat,
                move_dirs[static_cast<std::size_t>(winner)], false, true);
            const bool fell = winner == 4 || (i != 4 && j != 4);
            b1_expect_gravity(session, id, fell);
            b1_expect_body(session, id, 8, fell ? 9 : 8);
            b1_expect_phys(session, id, 80990, 0, 100000, 1, 1,
                           nw::MoveDir::None);
            CHECK(session.simulation().item(winner_item) == nullptr);
            const nw::Item* remaining =
                session.simulation().item(other_item);
            CHECK(remaining != nullptr);
            if (remaining != nullptr) {
                CHECK_EQ(remaining->value.quantity, std::uint16_t{1});
            }
            CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
            CHECK(!session.simulation().world().item_at(
                probes[static_cast<std::size_t>(winner)].first,
                probes[static_cast<std::size_t>(winner)].second, nullptr));
            CHECK(session.simulation().world().item_at(
                probes[static_cast<std::size_t>(other)].first,
                probes[static_cast<std::size_t>(other)].second, nullptr));
            ++pair_index;
        }
    }
    CHECK_EQ(pair_index, 28);
}

TEST(b2_2_3_multiple_plants_equal_signals_tie_moves_none_and_eats_nothing) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 231);
    const nw::OrganismId id = b1_spawn_organism(session);
    const nw::PlantId east =
        b2_spawn_plant_fixture(session, 12, 8, 11, 9, 12, 9);
    const nw::PlantId west =
        b2_spawn_plant_fixture(session, 6, 8, 7, 9, 6, 9);

    for (int tick = 0; tick < 2; ++tick) {
        CHECK(session.tick().ok());
        const B1Outputs expected{{6, 4, 256, 0, 0, 0, 256, 1, 0, 0, 256, 0, 0, 0}};
        b2_expect_output_array(session, id, expected);
        b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::None,
                         false, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(session, id,
                       static_cast<nw::Milli>(79990 - tick * 10), 0, 100000,
                       static_cast<std::uint64_t>(tick) + 1,
                       static_cast<std::uint32_t>(tick) + 1,
                       nw::MoveDir::None);
        for (const nw::PlantId plant_id : {east, west}) {
            const nw::Plant* plant = session.simulation().plant(plant_id);
            CHECK(plant != nullptr);
            if (plant != nullptr) {
                CHECK_EQ(plant->biomass_milli, 12000);
                CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                         std::uint16_t{6000});
                CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                         std::uint16_t{6000});
            }
        }
    }
    CHECK(world_flora_present(session, 12, 8));
    CHECK(world_flora_present(session, 11, 9));
    CHECK(world_flora_present(session, 12, 9));
    CHECK(world_flora_present(session, 6, 8));
    CHECK(world_flora_present(session, 7, 9));
    CHECK(world_flora_present(session, 6, 9));
}

TEST(b2_2_3_multiple_plants_unequal_signals_selects_stronger_west_plant) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 232);
    const nw::OrganismId id = b1_spawn_organism(session);
    const nw::PlantId weak_east =
        b2_spawn_plant_fixture(session, 12, 8, 11, 9, 12, 9, 600, 600);
    const nw::PlantId strong_west =
        b2_spawn_plant_fixture(session, 6, 8, 7, 9, 6, 9, 6000, 6000);

    CHECK(session.tick().ok());
    const B1Outputs expected{{6, 4, 104, 0, 0, 0, 256, 1, 0, 0, 141, 0, 0, 0}};
    b2_expect_output_array(session, id, expected);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::W, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80615, 0, 100000, 1, 1, nw::MoveDir::None);
    const nw::Plant* weak = session.simulation().plant(weak_east);
    CHECK(weak != nullptr);
    if (weak != nullptr) {
        CHECK_EQ(weak->biomass_milli, 1200);
        CHECK_EQ(weak->segments[1].remaining_tissue_milli,
                 std::uint16_t{600});
        CHECK_EQ(weak->segments[2].remaining_tissue_milli,
                 std::uint16_t{600});
    }
    const nw::Plant* strong = session.simulation().plant(strong_west);
    CHECK(strong != nullptr);
    if (strong != nullptr) {
        CHECK_EQ(strong->biomass_milli, 11750);
        CHECK_EQ(strong->segments[1].remaining_tissue_milli,
                 std::uint16_t{5750});
        CHECK_EQ(strong->segments[2].remaining_tissue_milli,
                 std::uint16_t{6000});
    }
    CHECK(world_flora_present(session, 12, 8));
    CHECK(world_flora_present(session, 11, 9));
    CHECK(world_flora_present(session, 12, 9));
    CHECK(world_flora_present(session, 6, 8));
    CHECK(world_flora_present(session, 7, 9));
    CHECK(world_flora_present(session, 6, 9));
}

TEST(b2_3_carried_only_food_is_not_sensed_or_eaten) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 301);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId carried{};
    b2_add_carried_food(session, id, b1_food(1, 1000, 1000), carried);
    const nw::Item* item = session.simulation().item(carried);
    CHECK(item != nullptr);
    if (item != nullptr) {
        CHECK_EQ(item->value.quantity, std::uint16_t{1});
    }
    CHECK(session.simulation().world().item_is_carried(carried));

    CHECK(session.tick().ok());
    b2_expect_output_array(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::E);
    CHECK(session.simulation().item(carried) != nullptr);
    CHECK(session.simulation().world().item_is_carried(carried));
    CHECK(!session.simulation().world().item_at(20, 1, nullptr));
}

TEST(b2_3_ground_food_has_priority_over_carried_food) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 302);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId ground{};
    CHECK(session.spawn_item(b1_food(1, 1000, 1000), 11, 9, ground).ok());
    nw::ItemId carried{};
    b2_add_carried_food(session, id, b1_food(2, 1000, 1000), carried);

    CHECK(session.tick().ok());
    b2_expect_output_array(session, id, kFoodEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::E, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK(session.simulation().item(ground) == nullptr);
    const nw::Item* carried_item = session.simulation().item(carried);
    CHECK(carried_item != nullptr);
    if (carried_item != nullptr) {
        CHECK_EQ(carried_item->value.quantity, std::uint16_t{2});
    }
    CHECK(session.simulation().world().item_is_carried(carried));
    CHECK(session.simulation().world().item_at(11, 9, nullptr) == false);

    CHECK(session.tick().ok());
    b2_expect_output_array(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, true,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 9, 8);
    b1_expect_phys(session, id, 80960, 100, 100000, 2, 1, nw::MoveDir::E);
    CHECK(session.simulation().item(carried) != nullptr);
    CHECK(session.simulation().world().item_is_carried(carried));
}

TEST(b2_3_carried_food_repeated_eat_via_plant_tie_then_after_disappearance) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 303);
    const nw::OrganismId id = b1_spawn_organism(session);
    const nw::PlantId east =
        b2_spawn_plant_fixture(session, 12, 8, 11, 9, 12, 9);
    const nw::PlantId west =
        b2_spawn_plant_fixture(session, 6, 8, 7, 9, 6, 9);
    nw::ItemId carried{};
    b2_add_carried_food(session, id, b1_food(2, 1000, 1000), carried);
    const B1Outputs tie_outputs{{6, 4, 256, 0, 0, 0, 256, 1, 0, 0, 256, 0, 0, 0}};

    CHECK(session.tick().ok());
    b2_expect_output_array(session, id, tie_outputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::None, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
    const nw::Item* after_one = session.simulation().item(carried);
    CHECK(after_one != nullptr);
    if (after_one != nullptr) {
        CHECK_EQ(after_one->value.quantity, std::uint16_t{1});
    }
    CHECK(session.simulation().world().item_is_carried(carried));
    for (const nw::PlantId plant_id : {east, west}) {
        const nw::Plant* plant = session.simulation().plant(plant_id);
        CHECK(plant != nullptr);
        if (plant != nullptr) {
            CHECK_EQ(plant->biomass_milli, 12000);
        }
    }

    CHECK(session.tick().ok());
    b2_expect_output_array(session, id, tie_outputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::None, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 81980, 0, 100000, 2, 2, nw::MoveDir::None);
    CHECK(session.simulation().item(carried) == nullptr);
    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->inventory.size(), std::size_t{0});
    }

    CHECK(session.tick().ok());
    b2_expect_output_array(session, id, tie_outputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::None, false,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 81970, 0, 100000, 3, 3, nw::MoveDir::None);
    CHECK(session.simulation().item(carried) == nullptr);
    for (const nw::PlantId plant_id : {east, west}) {
        const nw::Plant* plant = session.simulation().plant(plant_id);
        CHECK(plant != nullptr);
        if (plant != nullptr) {
            CHECK_EQ(plant->biomass_milli, 12000);
            CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                     std::uint16_t{6000});
            CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                     std::uint16_t{6000});
        }
    }
}

TEST(b2_3_carried_food_zero_nutrition_boundary) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 304);
    const nw::OrganismId id = b1_spawn_organism(session);
    const nw::PlantId east =
        b2_spawn_plant_fixture(session, 12, 8, 11, 9, 12, 9);
    const nw::PlantId west =
        b2_spawn_plant_fixture(session, 6, 8, 7, 9, 6, 9);
    nw::ItemId carried{};
    b2_add_carried_food(session, id, b1_food(1, 1000, 0), carried);

    CHECK(session.tick().ok());
    const B1Outputs tie_outputs{{6, 4, 256, 0, 0, 0, 256, 1, 0, 0, 256, 0, 0, 0}};
    b2_expect_output_array(session, id, tie_outputs);
    b1_expect_action(session, id, nw::ActionKind::Eat, nw::MoveDir::None, false,
                     true);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 79990, 0, 100000, 1, 1, nw::MoveDir::None);
    CHECK(session.simulation().item(carried) == nullptr);
    const nw::Organism* organism = session.simulation().organism(id);
    CHECK(organism != nullptr);
    if (organism != nullptr) {
        CHECK_EQ(organism->inventory.size(), std::size_t{0});
    }
    for (const nw::PlantId plant_id : {east, west}) {
        const nw::Plant* plant = session.simulation().plant(plant_id);
        CHECK(plant != nullptr);
        if (plant != nullptr) {
            CHECK_EQ(plant->biomass_milli, 12000);
        }
    }
}

TEST(b2_4_additional_directions_food_eat_and_gravity) {
    constexpr std::array<int, 8> dx{{0, 1, 1, 1, 0, -1, -1, -1}};
    constexpr std::array<int, 8> dy{{-1, -1, 0, 1, 1, 1, 0, -1}};
    constexpr std::array<nw::MoveDir, 8> dirs{{
        nw::MoveDir::N, nw::MoveDir::NE, nw::MoveDir::E, nw::MoveDir::SE,
        nw::MoveDir::S, nw::MoveDir::SW, nw::MoveDir::W, nw::MoveDir::NW}};
    constexpr std::array<nw::NeuralValue, 8> weights{{
        152, 144, 160, 148, 140, 136, 156, 132}};
    constexpr std::array<int, 4> extra{{3, 4, 5, 7}};

    for (const int direction : extra) {
        nw::SimulationSession session;
        CHECK(b2_create_session(session,
                                static_cast<std::uint64_t>(310 + direction)));
        clear_setup_world(session);
        const nw::OrganismId id = b1_spawn_organism(session);
        const int px = 9 + 2 * dx[static_cast<std::size_t>(direction)];
        const int py = 9 + 2 * dy[static_cast<std::size_t>(direction)];
        nw::ItemId food{};
        CHECK(session.spawn_item(b1_food(1, 1000, 1000), px, py, food).ok());
        CHECK(!b1_supported(session, id));

        CHECK(session.tick().ok());
        constexpr std::array<nw::NeuralValue, 8> exploration_weights{{
            6, 4, 8, 5, 3, 2, 7, 1}};
        B1Outputs expected{};
        expected[static_cast<std::size_t>(direction)] =
            static_cast<nw::NeuralValue>(
                weights[static_cast<std::size_t>(direction)] -
                exploration_weights[static_cast<std::size_t>(direction)]);
        expected[10] = 128;
        b2_expect_output_array(session, id, expected);
        b1_expect_action(session, id, nw::ActionKind::Eat,
                         dirs[static_cast<std::size_t>(direction)], false,
                         true);
        b1_expect_gravity(session, id, true);
        b1_expect_body(session, id, 8, 9);
        b1_expect_phys(session, id, 80990, 0, 100000, 1, 1, nw::MoveDir::None);
        CHECK(session.simulation().item(food) == nullptr);
        CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
        CHECK(!session.simulation().world().item_at(px, py, nullptr));
        CHECK(!b1_supported(session, id));
    }
}

TEST(b2_4_additional_directions_plant_eat_and_gravity) {
    struct Case {
        int direction;
        int root_x;
        int root_y;
        int stem_x;
        int stem_y;
        int leaf_x;
        int leaf_y;
        bool expected_fall;
    };
    constexpr std::array<Case, 4> cases{{
        {3, 12, 10, 11, 11, 12, 11, true},  // SE probe
        {4, 10, 12, 9, 11, 8, 11, false},   // S probe (Plant remains in Gravity footprint)
        {5, 6, 10, 7, 11, 6, 11, true},     // SW probe
        {7, 6, 8, 7, 7, 6, 7, true},        // NW probe
    }};
    constexpr std::array<nw::MoveDir, 8> dirs{{
        nw::MoveDir::N, nw::MoveDir::NE, nw::MoveDir::E, nw::MoveDir::SE,
        nw::MoveDir::S, nw::MoveDir::SW, nw::MoveDir::W, nw::MoveDir::NW}};

    for (const Case& c : cases) {
        nw::SimulationSession session;
        CHECK(b2_create_session(session,
                                static_cast<std::uint64_t>(320 + c.direction)));
        clear_setup_world(session);
        const nw::OrganismId id = b1_spawn_organism(session);
        const nw::PlantId plant_id = b2_spawn_plant_fixture(
            session, c.root_x, c.root_y, c.stem_x, c.stem_y, c.leaf_x,
            c.leaf_y, 6000, 6000);
        CHECK(!b1_supported(session, id));

        CHECK(session.tick().ok());
        B1Outputs expected{};
        expected[static_cast<std::size_t>(c.direction)] = 256;
        expected[10] = 128;
        b2_expect_output_array(session, id, expected);
        b1_expect_action(session, id, nw::ActionKind::Eat,
                         dirs[static_cast<std::size_t>(c.direction)], false,
                         true);
        b1_expect_gravity(session, id, c.expected_fall);
        b1_expect_body(session, id, 8, c.expected_fall ? 9 : 8);
        b1_expect_phys(session, id, 80615, 0, 100000, 1, 1, nw::MoveDir::None);
        CHECK(!b1_supported(session, id));
        const nw::Plant* plant = session.simulation().plant(plant_id);
        CHECK(plant != nullptr);
        if (plant != nullptr) {
            CHECK_EQ(plant->biomass_milli, 11750);
            CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                     std::uint16_t{5750});
            CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                     std::uint16_t{6000});
        }
        CHECK(world_flora_present(session, c.root_x, c.root_y));
        CHECK(world_flora_present(session, c.stem_x, c.stem_y));
        CHECK(world_flora_present(session, c.leaf_x, c.leaf_y));
    }
}

TEST(b2_4_additional_directions_no_false_eat_with_material) {
    constexpr std::array<int, 8> dx{{0, 1, 1, 1, 0, -1, -1, -1}};
    constexpr std::array<int, 8> dy{{-1, -1, 0, 1, 1, 1, 0, -1}};
    constexpr std::array<int, 4> extra{{3, 4, 5, 7}};

    for (const int direction : extra) {
        nw::SimulationSession session;
        CHECK(b2_create_session(session,
                                static_cast<std::uint64_t>(330 + direction)));
        clear_setup_world(session);
        const nw::OrganismId id = b1_spawn_organism(session);
        const int px = 9 + 2 * dx[static_cast<std::size_t>(direction)];
        const int py = 9 + 2 * dy[static_cast<std::size_t>(direction)];
        nw::ItemId material{};
        CHECK(session.spawn_item(b2_material(), px, py, material).ok());

        constexpr std::array<nw::NeuralValue, 8> exploration_weights{{
            6, 4, 8, 5, 3, 2, 7, 1}};
        CHECK(session.tick().ok());
        B1Outputs expected{};
        expected[static_cast<std::size_t>(direction)] =
            static_cast<nw::NeuralValue>(
                -exploration_weights[static_cast<std::size_t>(direction)]);
        b2_expect_output_array(session, id, expected);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::None,
                         false, false);
        const bool fell = direction != 4; // S probe Material sits in Gravity footprint
        b1_expect_gravity(session, id, fell);
        b1_expect_body(session, id, 8, fell ? 9 : 8);
        b1_expect_phys(session, id, 79990, 0, 100000, 1, 0, nw::MoveDir::None);
        CHECK(session.simulation().item(material) != nullptr);
        CHECK(session.simulation().world().item_at(px, py, nullptr));
        CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
    }
}

TEST(b2_4_blocker_sensors_full_path) {
    // E probe OOB blocker.
    {
        nw::SimulationSession session;
        CHECK(b2_create_session(session, 341, 16, 16));
        clear_setup_world(session);
        for (int y = 11; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                set_setup_cell(session, x, y, nw::CellType::Soil);
            }
        }
        const nw::OrganismId id = b1_spawn_organism(session, 13, 8);
        CHECK(session.tick().ok());
        const B1Outputs oob_west{{6, 0, 0, 0, 0, 0, 7, 1, 0, 0, 0, 0, 0, 0}};
        b2_expect_output_array(session, id, oob_west);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::W,
                         true, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 12, 8);
        b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::W);
        CHECK(b1_supported(session, id));
    }
    // E probe neighbour Body blocker (second production organism).
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 342);
        const nw::OrganismId main_id = b1_spawn_organism(session, 8, 8);
        nw::OrganismId blocker_id{};
        CHECK(session.spawn_organism_at(make_physiology(), 11, 8, blocker_id)
                  .ok());
        CHECK_EQ(blocker_id.slot, 1u);
        CHECK_EQ(blocker_id.generation, 1u);
        CHECK(session.tick().ok());
        b2_expect_output_array(session, main_id, kExploreWestOutputs);
        b1_expect_action(session, main_id, nw::ActionKind::Move,
                         nw::MoveDir::W, true, false);
        b1_expect_gravity(session, main_id, false);
        b1_expect_body(session, main_id, 7, 8);
        b1_expect_phys(session, main_id, 79970, 100, 100000, 1, 0,
                       nw::MoveDir::W);
        b1_expect_body(session, blocker_id, 12, 8);
        b1_expect_action(session, blocker_id, nw::ActionKind::Move,
                         nw::MoveDir::E, true, false);
        b1_expect_phys(session, blocker_id, 79970, 100, 100000, 1, 0,
                       nw::MoveDir::E);
        CHECK(b1_supported(session, main_id));
        CHECK(b1_supported(session, blocker_id));
    }
    // E probe Item blocker (Material, non-food).
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 343);
        const nw::OrganismId id = b1_spawn_organism(session);
        nw::ItemId material{};
        CHECK(session.spawn_item(b2_material(), 11, 9, material).ok());
        CHECK(session.tick().ok());
        b2_expect_output_array(session, id, kExploreWestOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::W,
                         true, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 7, 8);
        b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::W);
        CHECK(session.simulation().item(material) != nullptr);
        CHECK(session.simulation().world().item_at(11, 9, nullptr));
        CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
    }
    // E probe Plant blocker (Root segment, non-edible).
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 344);
        const nw::OrganismId id = b1_spawn_organism(session);
        const nw::PlantId plant_id =
            b2_spawn_plant_fixture(session, 11, 9, 12, 8, 12, 7);
        CHECK(session.tick().ok());
        b2_expect_output_array(session, id, kExploreWestOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::W,
                         true, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 7, 8);
        b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::W);
        const nw::Plant* plant = session.simulation().plant(plant_id);
        CHECK(plant != nullptr);
        if (plant != nullptr) {
            CHECK_EQ(plant->biomass_milli, 12000);
            CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                     std::uint16_t{6000});
            CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                     std::uint16_t{6000});
        }
        CHECK(world_flora_present(session, 11, 9));
    }
    // E probe Soil blocker.
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 345);
        const nw::OrganismId id = b1_spawn_organism(session);
        b1_set_soil(session, 11, 9);
        b1_set_soil(session, 11, 10);
        CHECK(session.tick().ok());
        b2_expect_output_array(session, id, kExploreWestOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::W,
                         true, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 7, 8);
        b1_expect_phys(session, id, 79970, 100, 100000, 1, 0, nw::MoveDir::W);
        CHECK(session.simulation().world().cell(11, 9) == nw::CellType::Soil);
        CHECK(session.simulation().world().cell(11, 10) == nw::CellType::Soil);
        CHECK(b1_supported(session, id));
    }
}

TEST(b2_4_probe_clear_full_footprint_blocked_by_material) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 346);
    const nw::OrganismId id = b1_spawn_organism(session);
    nw::ItemId material{};
    CHECK(session.spawn_item(b2_material(), 11, 8, material).ok());
    CHECK(session.tick().ok());
    b2_expect_output_array(session, id, kExploreEastOutputs);
    b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::E, false,
                     false);
    b1_expect_gravity(session, id, false);
    b1_expect_body(session, id, 8, 8);
    b1_expect_phys(session, id, 79990, 0, 100000, 1, 0, nw::MoveDir::E);
    CHECK(session.simulation().item(material) != nullptr);
    CHECK(session.simulation().world().item_at(11, 8, nullptr));
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{1});
}

TEST(b2_4_supported_zero_vs_gravity_obstacle_difference) {
    {
        nw::SimulationSession session;
        CHECK(b2_create_session(session, 347));
        clear_setup_world(session);
        const nw::OrganismId id = b1_spawn_organism(session, 8, 4);
        CHECK(!b1_supported(session, id));
        CHECK(session.tick().ok());
        b2_expect_output_array(session, id, kAllZeroOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::None,
                         false, false);
        b1_expect_gravity(session, id, true);
        b1_expect_body(session, id, 8, 5);
        b1_expect_phys(session, id, 79990, 0, 100000, 1, 0, nw::MoveDir::None);
        CHECK(!b1_supported(session, id));
    }
    {
        nw::SimulationSession session;
        CHECK(b2_create_session(session, 348));
        clear_setup_world(session);
        const nw::OrganismId id = b1_spawn_organism(session, 8, 4);
        nw::ItemId material{};
        CHECK(session.spawn_item(b2_material(), 8, 7, material).ok());
        CHECK(!b1_supported(session, id));
        CHECK(session.tick().ok());
        b2_expect_output_array(session, id, kAllZeroOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::None,
                         false, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 4);
        b1_expect_phys(session, id, 79990, 0, 100000, 1, 0, nw::MoveDir::None);
        CHECK(session.simulation().item(material) != nullptr);
        CHECK(session.simulation().world().item_at(8, 7, nullptr));
    }
}

TEST(b2_5_stale_target_lost_between_sense_and_interaction) {
    nw::SimulationSession session;
    b1_prepare_floor_scene(session, 351);
    const nw::OrganismId first = b1_spawn_organism(session, 8, 8);
    nw::OrganismId second{};
    CHECK(session.spawn_organism_at(make_physiology(), 8, 4, second).ok());
    CHECK_EQ(second.slot, 1u);
    CHECK_EQ(second.generation, 1u);
    nw::ItemId food{};
    CHECK(session.spawn_item(b1_food(1, 1000, 1000), 9, 7, food).ok());

    CHECK(session.tick().ok());
    b2_expect_output_array(session, first, kFoodNorthOutputs);
    b2_expect_output_array(session, second, kFoodSouthNoSupportOutputs);
    b1_expect_action(session, first, nw::ActionKind::Eat, nw::MoveDir::N,
                     false, true);
    b1_expect_gravity(session, first, false);
    b1_expect_body(session, first, 8, 8);
    b1_expect_phys(session, first, 80990, 0, 100000, 1, 1,
                   nw::MoveDir::None);
    b1_expect_action(session, second, nw::ActionKind::Eat, nw::MoveDir::S,
                     false, false);
    b1_expect_gravity(session, second, true);
    b1_expect_body(session, second, 8, 5);
    b1_expect_phys(session, second, 79990, 0, 100000, 1, 1,
                   nw::MoveDir::None);
    CHECK(session.simulation().item(food) == nullptr);
    CHECK_EQ(session.simulation().world().item_count(), std::size_t{0});
}

TEST(b2_6_factory_id0_and_id1_topology_production_behavior) {
    nw::SimulationSession id0;
    b1_prepare_floor_scene(id0, 361);
    const nw::OrganismId id0_organism = b1_spawn_organism(id0);
    nw::ItemId id0_food{};
    CHECK(id0.spawn_item(b1_food(1, 1000, 1000), 9, 7, id0_food).ok());

    nw::SimulationSessionConfig id1_config = make_setup_config(32, 16, 361);
    id1_config.factory = nw::NetworkFactory{
        &nw::build_default_network_schema2, 0};
    nw::SimulationSession id1;
    CHECK(nw::SimulationSession::create(id1_config, id1).ok());
    clear_setup_world(id1);
    for (int y = 11; y < 16; ++y) {
        for (int x = 0; x < 32; ++x) {
            b1_set_soil(id1, x, y);
        }
    }
    const nw::OrganismId id1_organism = b1_spawn_organism(id1);
    nw::ItemId id1_food{};
    CHECK(id1.spawn_item(b1_food(1, 1000, 1000), 9, 7, id1_food).ok());
    CHECK_EQ(id0.simulation_hash(), id1.simulation_hash());

    CHECK(id0.tick().ok());
    b2_expect_output_array(id0, id0_organism, kFoodNorthOutputs);
    b1_expect_action(id0, id0_organism, nw::ActionKind::Eat, nw::MoveDir::N,
                     false, true);
    b1_expect_gravity(id0, id0_organism, false);
    b1_expect_body(id0, id0_organism, 8, 8);
    b1_expect_phys(id0, id0_organism, 80990, 0, 100000, 1, 1,
                   nw::MoveDir::None);
    CHECK(id0.simulation().item(id0_food) == nullptr);
    const nw::Network* id0_network = id0.network(id0_organism);
    CHECK(id0_network != nullptr);
    if (id0_network != nullptr) {
        CHECK_EQ(id0_network->input_schema_version(), 3U);
        CHECK_EQ(id0_network->output_schema_version(), 3U);
        CHECK_EQ(id0_network->active_neuron_count(), 94u);
        CHECK_EQ(id0_network->active_synapse_count(), 80u);
        CHECK_EQ(id0_network->input_channel_count(), 80u);
        CHECK_EQ(id0_network->output_channel_count(), 14u);
    }

    CHECK(id1.tick().ok());
    b2_expect_output_array(id1, id1_organism, kAllZeroOutputs);
    b1_expect_action(id1, id1_organism, nw::ActionKind::Move,
                     nw::MoveDir::None, false, false);
    b1_expect_gravity(id1, id1_organism, false);
    b1_expect_body(id1, id1_organism, 8, 8);
    b1_expect_phys(id1, id1_organism, 79990, 0, 100000, 1, 0,
                   nw::MoveDir::None);
    CHECK(id1.simulation().item(id1_food) != nullptr);
    CHECK_EQ(id1.simulation().world().item_count(), std::size_t{1});
    const nw::Network* id1_network = id1.network(id1_organism);
    CHECK(id1_network != nullptr);
    if (id1_network != nullptr) {
        CHECK_EQ(id1_network->input_schema_version(), 2U);
        CHECK_EQ(id1_network->output_schema_version(), 2U);
        CHECK_EQ(id1_network->active_neuron_count(), 78u);
        CHECK_EQ(id1_network->active_synapse_count(), 0u);
        CHECK_EQ(id1_network->input_channel_count(), 64u);
        CHECK_EQ(id1_network->output_channel_count(), 14u);
    }

    namespace cs = nw::test::snapshot_v3_controller_support;
    std::vector<std::uint8_t> id1_bytes;
    CHECK(cs::write_full(id1, id1_bytes) == nw::SnapshotError::None);
    nw::SimulationSession id1_restored;
    CHECK(cs::parse_full(id1_bytes, id1_restored) == nw::SnapshotError::None);
    CHECK_EQ(id1_restored.simulation_hash(), id1.simulation_hash());
    CHECK_EQ(id1_restored.controller_hash(), id1.controller_hash());
    CHECK_EQ(id1_restored.state_hash(), id1.state_hash());
    const nw::Network* restored_id1_network = id1_restored.network(id1_organism);
    CHECK(restored_id1_network != nullptr);
    if (restored_id1_network != nullptr) {
        CHECK_EQ(restored_id1_network->input_schema_version(), 2U);
        CHECK_EQ(restored_id1_network->output_schema_version(), 2U);
        CHECK_EQ(restored_id1_network->active_neuron_count(), 78u);
        CHECK_EQ(restored_id1_network->active_synapse_count(), 0u);
    }
}

TEST(b2_6_old_saved_schema3_empty_network_restores_without_migration_behavior) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    nw::SimulationSession source;
    b1_prepare_floor_scene(source, 371);
    const nw::OrganismId id = b1_spawn_organism(source);
    nw::ItemId food{};
    CHECK(source.spawn_item(b1_food(1, 1000, 1000), 9, 7, food).ok());

    nw::Network old_network;
    old_network.clear();
    old_network.set_schema_versions(3, 3);
    for (std::uint8_t channel = 0; channel < nw::kNeuralInputChannels;
         ++channel) {
        nw::NeuronId neuron{};
        CHECK(old_network
                  .add_neuron(nw::NeuronKind::Input, nw::Activation::Identity,
                              channel, 0, neuron)
                  .ok());
    }
    for (std::uint8_t channel = 0; channel < nw::kNeuralOutputChannels;
         ++channel) {
        nw::NeuronId neuron{};
        CHECK(old_network
                  .add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                              channel, 0, neuron)
                  .ok());
    }
    CHECK_EQ(old_network.active_neuron_count(), 94u);
    CHECK_EQ(old_network.active_synapse_count(), 0u);
    CHECK(old_network.validate().ok());
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(source), 0,
        nw::OrganismId{0, 1}, old_network);

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK(cs::controller_equal(
        nw::SimulationSessionTestAccess::controller(source),
        nw::SimulationSessionTestAccess::controller(restored)));
    CHECK_EQ(restored.simulation_hash(), source.simulation_hash());
    CHECK_EQ(restored.controller_hash(), source.controller_hash());
    CHECK_EQ(restored.state_hash(), source.state_hash());
    const nw::Network* restored_network = restored.network(id);
    CHECK(restored_network != nullptr);
    if (restored_network != nullptr) {
        CHECK_EQ(restored_network->input_schema_version(), 3U);
        CHECK_EQ(restored_network->output_schema_version(), 3U);
        CHECK_EQ(restored_network->active_neuron_count(), 94u);
        CHECK_EQ(restored_network->active_synapse_count(), 0u);
        CHECK(restored_network->validate().ok());
    }

    for (int tick = 0; tick < 2; ++tick) {
        CHECK(source.tick().ok());
        CHECK(restored.tick().ok());
        b2_check_full_state_equal(source, restored, id, true);
        for (nw::SimulationSession* session : {&source, &restored}) {
            b2_expect_output_array(*session, id, kAllZeroOutputs);
            b1_expect_action(*session, id, nw::ActionKind::Move,
                             nw::MoveDir::None, false, false);
            b1_expect_gravity(*session, id, false);
            b1_expect_body(*session, id, 8, 8);
            b1_expect_phys(
                *session, id,
                static_cast<nw::Milli>(79990 - tick * 10), 0, 100000,
                static_cast<std::uint64_t>(tick) + 1, 0,
                nw::MoveDir::None);
            CHECK(session->simulation().item(food) != nullptr);
        }
    }
    const nw::Network* after_network = source.network(id);
    CHECK(after_network != nullptr);
    if (after_network != nullptr) {
        CHECK_EQ(after_network->active_neuron_count(), 94u);
        CHECK_EQ(after_network->active_synapse_count(), 0u);
    }
}

TEST(b2_7_snapshot_continuation_north_gravity_loop) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    nw::SimulationSession source;
    b1_prepare_floor_scene(source, 401);
    b1_set_soil(source, 11, 9);
    b1_set_soil(source, 11, 10);
    b1_set_soil(source, 7, 9);
    b1_set_soil(source, 7, 10);
    const nw::OrganismId id = b1_spawn_organism(source);

    const std::array<nw::Milli, 2> pre_energy{{79970, 79940}};
    const std::array<nw::Milli, 2> pre_fatigue{{100, 200}};
    for (int tick = 0; tick < 2; ++tick) {
        CHECK(source.tick().ok());
        b2_expect_output_array(source, id, kExploreNorthOutputs);
        b1_expect_action(source, id, nw::ActionKind::Move, nw::MoveDir::N,
                         true, false);
        b1_expect_gravity(source, id, true);
        b1_expect_body(source, id, 8, 8);
        b1_expect_phys(
            source, id, pre_energy[static_cast<std::size_t>(tick)],
            pre_fatigue[static_cast<std::size_t>(tick)], 100000,
            static_cast<std::uint64_t>(tick) + 1, 0, nw::MoveDir::N);
    }

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(restored.simulation_hash(), source.simulation_hash());
    CHECK_EQ(restored.controller_hash(), source.controller_hash());
    CHECK_EQ(restored.state_hash(), source.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(restored),
             nw::snapshot_v3_internal::session_state_hash_v3(source));
    b2_check_full_state_equal(source, restored, id, false);
    const nw::Network* restored_network = restored.network(id);
    CHECK(restored_network != nullptr);
    if (restored_network != nullptr) {
        CHECK_EQ(restored_network->active_neuron_count(), 94u);
        CHECK_EQ(restored_network->active_synapse_count(), 80u);
    }

    const std::array<nw::Milli, 3> post_energy{{79910, 79880, 79850}};
    const std::array<nw::Milli, 3> post_fatigue{{300, 400, 500}};
    for (int tick = 0; tick < 3; ++tick) {
        CHECK(source.tick().ok());
        CHECK(restored.tick().ok());
        b2_check_full_state_equal(source, restored, id, true);
        for (nw::SimulationSession* session : {&source, &restored}) {
            b2_expect_output_array(*session, id, kExploreNorthOutputs);
            b1_expect_action(*session, id, nw::ActionKind::Move,
                             nw::MoveDir::N, true, false);
            b1_expect_gravity(*session, id, true);
            b1_expect_body(*session, id, 8, 8);
            b1_expect_phys(
                *session, id,
                post_energy[static_cast<std::size_t>(tick)],
                post_fatigue[static_cast<std::size_t>(tick)], 100000,
                static_cast<std::uint64_t>(tick) + 3, 0, nw::MoveDir::N);
        }
    }
}

TEST(b2_7_snapshot_continuation_plant_eat) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    nw::SimulationSession source;
    b1_prepare_floor_scene(source, 402);
    const nw::OrganismId id = b1_spawn_organism(source);
    const nw::PlantId plant_id =
        b2_spawn_plant_fixture(source, 12, 8, 11, 7, 10, 6);

    CHECK(source.tick().ok());
    b2_expect_output_array(source, id, kPlantNeFullOutputs);
    b1_expect_action(source, id, nw::ActionKind::Eat, nw::MoveDir::NE, false,
                     true);
    b1_expect_gravity(source, id, false);
    b1_expect_body(source, id, 8, 8);
    b1_expect_phys(source, id, 80615, 0, 100000, 1, 1, nw::MoveDir::None);
    const nw::Plant* first_plant = source.simulation().plant(plant_id);
    CHECK(first_plant != nullptr);
    if (first_plant != nullptr) {
        CHECK_EQ(first_plant->biomass_milli, 11750);
        CHECK_EQ(first_plant->segments[1].remaining_tissue_milli,
                 std::uint16_t{5750});
        CHECK_EQ(first_plant->segments[2].remaining_tissue_milli,
                 std::uint16_t{6000});
    }

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(restored.simulation_hash(), source.simulation_hash());
    CHECK_EQ(restored.controller_hash(), source.controller_hash());
    CHECK_EQ(restored.state_hash(), source.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(restored),
             nw::snapshot_v3_internal::session_state_hash_v3(source));
    b2_check_full_state_equal(source, restored, id, false);
    b2_check_plant_equal(source, restored, plant_id);
    const nw::Network* restored_network = restored.network(id);
    CHECK(restored_network != nullptr);
    if (restored_network != nullptr) {
        CHECK_EQ(restored_network->active_neuron_count(), 94u);
        CHECK_EQ(restored_network->active_synapse_count(), 80u);
    }

    for (int tick = 0; tick < 2; ++tick) {
        CHECK(source.tick().ok());
        CHECK(restored.tick().ok());
        b2_check_full_state_equal(source, restored, id, true);
        b2_check_plant_equal(source, restored, plant_id);
        for (nw::SimulationSession* session : {&source, &restored}) {
            b2_expect_output_array(*session, id, kPlantNeSecondBiteOutputs);
            b1_expect_action(*session, id, nw::ActionKind::Eat, nw::MoveDir::NE,
                             false, true);
            b1_expect_gravity(*session, id, false);
            b1_expect_body(*session, id, 8, 8);
            b1_expect_phys(
                *session, id, tick == 0 ? 81230 : 81845, 0, 100000,
                static_cast<std::uint64_t>(tick) + 2,
                static_cast<std::uint32_t>(tick) + 2, nw::MoveDir::None);
            const nw::Plant* plant = session->simulation().plant(plant_id);
            CHECK(plant != nullptr);
            if (plant != nullptr) {
                if (tick == 0) {
                    CHECK_EQ(plant->biomass_milli, 11500);
                    CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                             std::uint16_t{5750});
                    CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                             std::uint16_t{5750});
                } else {
                    CHECK_EQ(plant->biomass_milli, 11250);
                    CHECK_EQ(plant->segments[1].remaining_tissue_milli,
                             std::uint16_t{5500});
                    CHECK_EQ(plant->segments[2].remaining_tissue_milli,
                             std::uint16_t{5750});
                }
            }
            CHECK(world_flora_present(*session, 12, 8));
            CHECK(world_flora_present(*session, 11, 7));
            CHECK(world_flora_present(*session, 10, 6));
        }
    }
}

TEST(b2_7_snapshot_continuation_plant_depletion) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    nw::SimulationSession source;
    b1_prepare_floor_scene(source, 403);
    const nw::OrganismId id = b1_spawn_organism(source);
    const nw::PlantId plant_id =
        b2_spawn_plant_fixture(source, 12, 8, 11, 7, 10, 6);
    const B1Outputs depletion_tick_outputs{{
        6, 44, 8, 0, 0, 0, 7, 1, 0, 0, 6, 0, 0, 0}};

    for (int tick = 0; tick < 46; ++tick) {
        CHECK(source.tick().ok());
    }
    CHECK_EQ(source.simulation().tick_count(), 46u);
    const nw::Plant* before_plant = source.simulation().plant(plant_id);
    CHECK(before_plant != nullptr);
    if (before_plant != nullptr) {
        CHECK_EQ(before_plant->biomass_milli, 500);
        CHECK_EQ(before_plant->segments[1].remaining_tissue_milli,
                 std::uint16_t{250});
        CHECK_EQ(before_plant->segments[2].remaining_tissue_milli,
                 std::uint16_t{250});
    }
    b1_expect_body(source, id, 8, 8);
    b1_expect_phys(source, id, 99990, 0, 100000, 46, 46, nw::MoveDir::None);
    CHECK(world_flora_present(source, 12, 8));
    CHECK(world_flora_present(source, 11, 7));
    CHECK(world_flora_present(source, 10, 6));

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(restored.simulation_hash(), source.simulation_hash());
    CHECK_EQ(restored.controller_hash(), source.controller_hash());
    CHECK_EQ(restored.state_hash(), source.state_hash());
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(restored),
             nw::snapshot_v3_internal::session_state_hash_v3(source));
    b2_check_full_state_equal(source, restored, id, false);
    b2_check_plant_equal(source, restored, plant_id);
    const nw::Network* restored_network = restored.network(id);
    CHECK(restored_network != nullptr);
    if (restored_network != nullptr) {
        CHECK_EQ(restored_network->active_neuron_count(), 94u);
        CHECK_EQ(restored_network->active_synapse_count(), 80u);
    }

    // Tick 47 depletes the Stem and kills/clears the Plant in Flora Update.
    CHECK(source.tick().ok());
    CHECK(restored.tick().ok());
    b2_check_full_state_equal(source, restored, id, true);
    b2_check_plant_equal(source, restored, plant_id);
    for (nw::SimulationSession* session : {&source, &restored}) {
        b2_expect_output_array(*session, id, depletion_tick_outputs);
        b1_expect_action(*session, id, nw::ActionKind::Eat, nw::MoveDir::NE,
                         false, true);
        b1_expect_gravity(*session, id, false);
        b1_expect_body(*session, id, 8, 8);
        b1_expect_phys(*session, id, 99990, 0, 100000, 47, 47,
                       nw::MoveDir::None);
        CHECK(session->simulation().plant(plant_id) == nullptr);
        CHECK_EQ(session->simulation().world().flora_ref(12, 8),
                 std::uint16_t{0xFFFFU});
        CHECK_EQ(session->simulation().world().flora_ref(11, 7),
                 std::uint16_t{0xFFFFU});
        CHECK_EQ(session->simulation().world().flora_ref(10, 6),
                 std::uint16_t{0xFFFFU});
    }

    // Tick 48 resumes exploration on the now-empty probe field.
    CHECK(source.tick().ok());
    CHECK(restored.tick().ok());
    b2_check_full_state_equal(source, restored, id, true);
    b2_check_plant_equal(source, restored, plant_id);
    for (nw::SimulationSession* session : {&source, &restored}) {
        b2_expect_output_array(*session, id, kExploreEastOutputs);
        b1_expect_action(*session, id, nw::ActionKind::Move, nw::MoveDir::E,
                         true, false);
        b1_expect_gravity(*session, id, false);
        b1_expect_body(*session, id, 9, 8);
        b1_expect_phys(*session, id, 99960, 100, 100000, 48, 47,
                       nw::MoveDir::E);
        CHECK(session->simulation().plant(plant_id) == nullptr);
    }
}

TEST(stage064a_supported_exploration_16_ticks_is_continuous_and_deterministic) {
    nw::SimulationSession first;
    nw::SimulationSession second;
    b1_prepare_floor_scene(first, 501);
    b1_prepare_floor_scene(second, 501);
    const nw::OrganismId first_id = b1_spawn_organism(first);
    const nw::OrganismId second_id = b1_spawn_organism(second);
    CHECK(first_id.slot == second_id.slot);
    CHECK(first_id.generation == second_id.generation);

    for (int tick = 0; tick < 16; ++tick) {
        CHECK(first.tick().ok());
        CHECK(second.tick().ok());
        b1_check_same_observable_state(first, second, first_id);
        b1_expect_outputs(first, first_id, kExploreEastOutputs);
        b1_expect_outputs(second, second_id, kExploreEastOutputs);
        b1_expect_action(first, first_id, nw::ActionKind::Move,
                         nw::MoveDir::E, true, false);
        b1_expect_action(second, second_id, nw::ActionKind::Move,
                         nw::MoveDir::E, true, false);
        b1_expect_gravity(first, first_id, false);
        b1_expect_body(first, first_id, 9 + tick, 8);
        b1_expect_body(second, second_id, 9 + tick, 8);
        CHECK(b1_supported(first, first_id));
    }
    CHECK_EQ(first.simulation().tick_count(), std::uint64_t{16});
    CHECK_EQ(first.state_hash(), second.state_hash());
}

TEST(stage064a_unsupported_has_no_tonic_horizontal_exploration) {
    nw::SimulationSession session;
    CHECK(b1_create_session(session, 502));
    clear_setup_world(session);
    const nw::OrganismId id = b1_spawn_organism(session, 8, 4);
    CHECK(!b1_supported(session, id));

    for (int tick = 0; tick < 4; ++tick) {
        CHECK(session.tick().ok());
        b1_expect_outputs(session, id, kAllZeroOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move,
                         nw::MoveDir::None, false, false);
        b1_expect_gravity(session, id, true);
        b1_expect_body(session, id, 8, 5 + tick);
        b1_expect_phys(session, id,
                       static_cast<nw::Milli>(79990 - 10 * tick), 0, 100000,
                       static_cast<std::uint64_t>(tick) + 1, 0,
                       nw::MoveDir::None);
        CHECK(!b1_supported(session, id));
    }
}

TEST(stage064a_probe_visible_blockers_select_next_priority_or_none) {
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 503);
        const nw::OrganismId id = b1_spawn_organism(session);
        b1_set_soil(session, 11, 9);
        CHECK(session.tick().ok());
        b1_expect_outputs(session, id, kExploreWestOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move, nw::MoveDir::W,
                         true, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 7, 8);
        b1_expect_phys(session, id, 79970, 100, 100000, 1, 0,
                       nw::MoveDir::W);
    }
    {
        nw::SimulationSession session;
        b1_prepare_floor_scene(session, 504);
        const nw::OrganismId id = b1_spawn_organism(session);
        b1_set_soil(session, 11, 9);
        b1_set_soil(session, 7, 9);
        b1_set_soil(session, 9, 7);
        b1_set_soil(session, 11, 7);
        b1_set_soil(session, 7, 7);
        CHECK(session.tick().ok());
        b1_expect_outputs(session, id, kAllZeroOutputs);
        b1_expect_action(session, id, nw::ActionKind::Move,
                         nw::MoveDir::None, false, false);
        b1_expect_gravity(session, id, false);
        b1_expect_body(session, id, 8, 8);
        b1_expect_phys(session, id, 79990, 0, 100000, 1, 0,
                       nw::MoveDir::None);
        CHECK(b1_supported(session, id));
    }
}

TEST(stage064a_snapshot_restores_saved_controller_parameters) {
    namespace cs = nw::test::snapshot_v3_controller_support;
    nw::SimulationSession source;
    b1_prepare_floor_scene(source, 507);
    const nw::OrganismId id = b1_spawn_organism(source);
    CHECK(source.tick().ok());

    nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(source);
    nw::Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    std::uint16_t supported_e_slot = 0;
    bool found = false;
    for (std::uint16_t slot = 0; slot < network.active_synapse_count();
         ++slot) {
        nw::Synapse& synapse = nw::NetworkTestAccess::synapse(network, slot);
        if (synapse.id.slot == slot && synapse.from.slot == 24 &&
            synapse.to.slot ==
                static_cast<std::uint16_t>(nw::kNeuralInputChannels + 2)) {
            supported_e_slot = slot;
            found = true;
            break;
        }
    }
    CHECK(found);
    CHECK_EQ(nw::NetworkTestAccess::synapse(network, supported_e_slot)
                 .weight_q8_8,
             8);
    nw::NetworkTestAccess::synapse(network, supported_e_slot)
        .weight_q8_8 = 3;
    const std::uint64_t saved_hash = source.state_hash();

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(source, bytes) == nw::SnapshotError::None);
    nw::SimulationSession restored;
    CHECK(cs::parse_full(bytes, restored) == nw::SnapshotError::None);
    CHECK_EQ(restored.state_hash(), saved_hash);
    const nw::Network* restored_network = restored.network(id);
    CHECK(restored_network != nullptr);
    if (restored_network != nullptr) {
        CHECK_EQ(restored_network->active_synapse_count(), 80u);
        const nw::Synapse* restored_e =
            restored_network->synapse_at_slot(supported_e_slot);
        CHECK(restored_e != nullptr);
        if (restored_e != nullptr) {
            CHECK_EQ(restored_e->weight_q8_8, 3);
        }
    }

    nw::SimulationSession fresh;
    b1_prepare_floor_scene(fresh, 508);
    const nw::OrganismId fresh_id = b1_spawn_organism(fresh);
    CHECK(fresh.tick().ok());
    const nw::Network* fresh_network = fresh.network(fresh_id);
    CHECK(fresh_network != nullptr);
    if (fresh_network != nullptr) {
        const nw::Synapse* fresh_e = find_synapse(*fresh_network, 24, 82);
        CHECK(fresh_e != nullptr);
        if (fresh_e != nullptr) {
            CHECK_EQ(fresh_e->weight_q8_8, 8);
        }
    }
}
