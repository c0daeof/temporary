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
#include "neuralworld/hash.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/physiology_tuning.h"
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
             78u);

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
            CHECK_EQ(body->y, cave.y);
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
            // The default network has no synapses, so it emits no movement.
            CHECK_EQ(after_body->x, before_x);
            CHECK_EQ(after_body->y, before_y);
        }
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
    CHECK_EQ(network->input_schema_version(), 2u);
    CHECK_EQ(network->output_schema_version(), 2u);
    CHECK_EQ(network->active_neuron_count(), nw::kNeuralInputChannels +
                                                nw::kNeuralOutputChannels);
    CHECK_EQ(network->active_synapse_count(), 0u);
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
    CHECK_EQ(active_synapses, 0u);

    const std::uint64_t hash_before = session.state_hash();
    (void)session.network(id);
    (void)network->active_neuron_count();
    (void)network->active_synapse_count();
    (void)network->neuron_at_slot(0);
    (void)network->synapse_at_slot(0);
    CHECK_EQ(session.state_hash(), hash_before);
}
