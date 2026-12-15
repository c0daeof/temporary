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
        CHECK_EQ(network->active_synapse_count(), 50u);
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
    CHECK_EQ(network->active_synapse_count(), 50u);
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
    CHECK_EQ(active_synapses, 50u);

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
        CHECK_EQ(network->active_synapse_count(), 50u);
        const nw::Synapse* supported_e = find_synapse(*network, 24, 82);
        CHECK(supported_e != nullptr);
        if (supported_e != nullptr) {
            CHECK_EQ(supported_e->weight_q8_8, 3);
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
        CHECK_EQ(network->active_synapse_count(), 50u);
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
        CHECK_EQ(first_network->active_synapse_count(), 50u);
        CHECK_EQ(second_network->active_synapse_count(), 50u);
        const nw::Synapse* first_weight = find_synapse(*first_network, 24, 82);
        const nw::Synapse* second_weight =
            find_synapse(*second_network, 24, 82);
        CHECK(first_weight != nullptr);
        CHECK(second_weight != nullptr);
        if (first_weight != nullptr && second_weight != nullptr) {
            CHECK_EQ(first_weight->weight_q8_8, 3);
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
