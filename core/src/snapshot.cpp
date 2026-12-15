#include "neuralworld/snapshot.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <utility>
#include <vector>

#include "neuralworld/config.h"
#include "neuralworld/crc32.h"
#include "neuralworld/hash.h"
#include "neuralworld/limits.h"
#include "neuralworld/neural_controller.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/organism.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/world.h"

namespace nw {

// Snapshot v2 historical capacities; intentionally independent from current
// Stage 05 runtime limits.
constexpr std::size_t kMaxItemsV2 = 128;
constexpr std::size_t kMaxNeuronsV2 = 96;

struct SnapshotAccess {
    // ---- session ----
    static bool initialized(const SimulationSession& session) {
        return session.initialized_;
    }
    static const Config& config(const SimulationSession& session) {
        return session.config_;
    }
    static const PhysiologyTuning& session_tuning(
        const SimulationSession& session) {
        return session.tuning_;
    }
    static const Simulation& simulation(const SimulationSession& session) {
        return session.simulation_;
    }
    static const NeuralController& controller(const SimulationSession& session) {
        return session.controller_;
    }

    // ---- world ----
    static const World& world(const Simulation& simulation) {
        return simulation.world_;
    }
    static World& world_mut(Simulation& simulation) { return simulation.world_; }
    static const World::CellRect& start_cave(const World& world) {
        return world.start_cave_;
    }
    static World::CellRect& start_cave_mut(World& world) {
        return world.start_cave_;
    }
    static const std::vector<CellType>& cells(const World& world) {
        return world.cells_;
    }
    static std::vector<CellType>& cells_mut(World& world) {
        return world.cells_;
    }
    static void set_world_dims(World& world, std::uint32_t width,
                               std::uint32_t height) {
        world.width_ = width;
        world.height_ = height;
        const std::size_t cell_count =
            static_cast<std::size_t>(width) * height;
        world.overlay_.assign(cell_count, 0xFFFFU);
        world.overlay_scratch_.assign(cell_count, 0xFFFFU);
    }
    static std::uint8_t body_state(const World& world, std::size_t slot) {
        return static_cast<std::uint8_t>(world.body_slots_[slot].state);
    }
    static std::uint32_t body_generation(const World& world,
                                          std::size_t slot) {
        return world.body_slots_[slot].generation;
    }
    static Body body(const World& world, std::size_t slot) {
        return world.body_slots_[slot].body;
    }
    static std::uint32_t active_bodies(const World& world) {
        return world.active_bodies_;
    }
    static std::uint32_t& active_bodies_mut(World& world) {
        return world.active_bodies_;
    }
    static void set_body_slot(World& world, std::size_t slot,
                              std::uint8_t state, std::uint32_t generation,
                              const Body& body) {
        World::BodySlot& target = world.body_slots_[slot];
        target.state = static_cast<World::SlotState>(state);
        target.generation = generation;
        target.body = body;
    }

    // ---- items ----
    static std::uint8_t item_state(const World& world, std::size_t slot) {
        return static_cast<std::uint8_t>(world.item_slots_[slot].state);
    }
    static std::uint32_t item_generation(const World& world,
                                         std::size_t slot) {
        return world.item_slots_[slot].generation;
    }
    static Item item(const World& world, std::size_t slot) {
        return world.item_slots_[slot].item;
    }
    static bool item_carried(const World& world, std::size_t slot) {
        return world.item_slots_[slot].carried;
    }
    static std::uint32_t active_items(const World& world) {
        return world.active_items_;
    }
    static std::uint32_t& active_items_mut(World& world) {
        return world.active_items_;
    }
    static void set_item_slot(World& world, std::size_t slot,
                              std::uint8_t state, std::uint32_t generation,
                              const Item& item, bool carried) {
        World::ItemSlot& target = world.item_slots_[slot];
        target.state = static_cast<World::SlotState>(state);
        target.generation = generation;
        target.item = item;
        target.carried = carried;
    }

    // ---- simulation ----
    static std::uint8_t organism_state(const Simulation& simulation,
                                        std::size_t slot) {
        return static_cast<std::uint8_t>(
            simulation.organism_slots_[slot].state);
    }
    static std::uint32_t organism_generation(const Simulation& simulation,
                                              std::size_t slot) {
        return simulation.organism_slots_[slot].generation;
    }
    static Organism organism(const Simulation& simulation, std::size_t slot) {
        return simulation.organism_slots_[slot].organism;
    }
    static std::uint32_t active_organisms(const Simulation& simulation) {
        return simulation.active_organisms_;
    }
    static std::uint32_t& active_organisms_mut(Simulation& simulation) {
        return simulation.active_organisms_;
    }
    static bool plant_state_is_pristine(const Simulation& simulation) {
        if (simulation.active_plants_ != 0) {
            return false;
        }
        for (const Plant& plant : simulation.plant_slots_) {
            if (plant.state != PlantState::Free || plant.generation != 0 ||
                !plant_inactive_payload_is_canonical(plant)) {
                return false;
            }
        }
        return true;
    }
    static bool overlay_is_empty(const World& world) {
        return world.plant_overlay_is_empty();
    }

    // ---- plant registry / derived overlay staging ----
    static const FloraTuning& flora_tuning(const Simulation& simulation) {
        return simulation.flora_tuning_;
    }
    static const std::array<Plant, nw::kMaxPlants>& plant_slots(
        const Simulation& simulation) {
        return simulation.plant_slots_;
    }
    static std::uint32_t active_plants(const Simulation& simulation) {
        return simulation.active_plants_;
    }
    static std::uint32_t& active_plants_mut(Simulation& simulation) {
        return simulation.active_plants_;
    }
    static Plant& plant_slot_mut(Simulation& simulation, std::size_t slot) {
        return simulation.plant_slots_[slot];
    }
    static bool plant_registry_is_valid(const Simulation& simulation) {
        return simulation.plant_registry_is_valid();
    }
    static bool rebuild_plant_overlay_scratch(Simulation& simulation) {
        return simulation.rebuild_plant_overlay_scratch();
    }
    static bool plant_overlay_matches(const Simulation& simulation) {
        return simulation.plant_overlay_matches();
    }
    static const std::vector<std::uint16_t>& overlay(const World& world) {
        return world.overlay_;
    }
    static std::vector<std::uint16_t>& overlay_mut(World& world) {
        return world.overlay_;
    }
    static std::vector<std::uint16_t>& overlay_scratch_mut(World& world) {
        return world.overlay_scratch_;
    }

    // ---- simulation configuration / registry staging ----
    static std::uint64_t seed(const Simulation& simulation) {
        return simulation.seed_;
    }
    static std::uint64_t& seed_mut(Simulation& simulation) {
        return simulation.seed_;
    }
    static FloraTuning& flora_tuning_mut(Simulation& simulation) {
        return simulation.flora_tuning_;
    }
    static const EnvironmentTuning& environment_tuning(
        const Simulation& simulation) {
        return simulation.environment_tuning_;
    }
    static EnvironmentTuning& environment_tuning_mut(Simulation& simulation) {
        return simulation.environment_tuning_;
    }
    static bool inventory_ownership_is_consistent(
        const Simulation& simulation) {
        return simulation.inventory_ownership_is_consistent();
    }
    static const PhysiologyTuning& simulation_tuning(
        const Simulation& simulation) {
        return simulation.tuning_;
    }
    static PhysiologyTuning& simulation_tuning_mut(Simulation& simulation) {
        return simulation.tuning_;
    }
    static std::uint64_t tick_count(const Simulation& simulation) {
        return simulation.tick_count_;
    }
    static std::uint64_t& tick_count_mut(Simulation& simulation) {
        return simulation.tick_count_;
    }
    static void set_organism_slot(Simulation& simulation, std::size_t slot,
                                  std::uint8_t state,
                                  std::uint32_t generation,
                                  const Organism& organism) {
        Simulation::OrganismSlot& target = simulation.organism_slots_[slot];
        target.state = static_cast<Simulation::SlotState>(state);
        target.generation = generation;
        target.organism = organism;
    }

    // ---- controller / network ----
    static bool default_factory(const NeuralController& controller) {
        return controller.factory_.build == &build_default_network ||
               controller.factory_.build == &build_default_network_schema2;
    }
    static std::uint64_t factory_seed(const NeuralController& controller) {
        return controller.factory_.seed;
    }
    static NetworkFactoryFn factory_build(
        const NeuralController& controller) {
        return controller.factory_.build;
    }
    static NetworkFactory& factory_mut(NeuralController& controller) {
        return controller.factory_;
    }
    static std::uint8_t controller_state(const NeuralController& controller,
                                         std::size_t slot) {
        return static_cast<std::uint8_t>(controller.slots_[slot].state);
    }
    static OrganismId controller_organism(const NeuralController& controller,
                                           std::size_t slot) {
        return controller.slots_[slot].organism;
    }
    static const Network& controller_network(const NeuralController& controller,
                                              std::size_t slot) {
        return controller.slots_[slot].network;
    }
    static NeuralController::NetworkSlot& controller_slot_mut(
        NeuralController& controller, std::size_t slot) {
        return controller.slots_[slot];
    }
    static void set_controller_slot(NeuralController& controller,
                                    std::size_t slot, std::uint8_t state,
                                    OrganismId organism) {
        NeuralController::NetworkSlot& target = controller.slots_[slot];
        target.state = static_cast<NeuralController::SlotState>(state);
        target.organism = organism;
    }
    static const std::array<Neuron, kMaxNeuronsPerNetwork>& neurons(
        const Network& network) {
        return network.neurons_;
    }
    static const std::array<Synapse, kMaxSynapsesPerNetwork>& synapses(
        const Network& network) {
        return network.synapses_;
    }
    static std::uint16_t active_neurons(const Network& network) {
        return network.active_neurons_;
    }
    static std::uint16_t active_synapses(const Network& network) {
        return network.active_synapses_;
    }
    static std::uint64_t topology_revision(const Network& network) {
        return network.topology_revision_;
    }
    static std::uint32_t input_schema(const Network& network) {
        return network.input_schema_version_;
    }
    static std::uint32_t output_schema(const Network& network) {
        return network.output_schema_version_;
    }
    static void set_network_fields(
        Network& network,
        const std::array<Neuron, kMaxNeuronsV2>& neurons,
        const std::array<Synapse, kMaxSynapsesPerNetwork>& synapses,
        std::uint16_t active_neurons, std::uint16_t active_synapses,
        std::uint64_t topology_revision, std::uint32_t input_schema,
        std::uint32_t output_schema) {
        for (std::size_t i = 0; i < network.neurons_.size(); ++i) {
            network.neurons_[i] =
                i < neurons.size() ? neurons[i] : Neuron{};
        }
        network.synapses_ = synapses;
        network.active_neurons_ = active_neurons;
        network.active_synapses_ = active_synapses;
        network.topology_revision_ = topology_revision;
        network.input_schema_version_ = input_schema;
        network.output_schema_version_ = output_schema;
    }
    static void set_network_for_slot(
        NeuralController& controller, std::size_t slot,
        const std::array<Neuron, kMaxNeuronsV2>& neurons,
        const std::array<Synapse, kMaxSynapsesPerNetwork>& synapses,
        std::uint16_t active_neurons, std::uint16_t active_synapses,
        std::uint64_t topology_revision, std::uint32_t input_schema,
        std::uint32_t output_schema) {
        set_network_fields(controller.slots_[slot].network, neurons, synapses,
                           active_neurons, active_synapses, topology_revision,
                           input_schema, output_schema);
    }

    // ---- v3 controller network staging (128 neurons / 192 synapses) ----
    static Network& controller_network_mut(NeuralController& controller,
                                           std::size_t slot) {
        return controller.slots_[slot].network;
    }
    static void set_network_fields_v3(
        Network& network,
        const std::array<Neuron, kMaxNeuronsPerNetwork>& neurons,
        const std::array<Synapse, kMaxSynapsesPerNetwork>& synapses,
        std::uint16_t active_neurons, std::uint16_t active_synapses,
        std::uint64_t topology_revision, std::uint32_t input_schema,
        std::uint32_t output_schema) {
        network.neurons_ = neurons;
        network.synapses_ = synapses;
        network.active_neurons_ = active_neurons;
        network.active_synapses_ = active_synapses;
        network.topology_revision_ = topology_revision;
        network.input_schema_version_ = input_schema;
        network.output_schema_version_ = output_schema;
    }
    static void set_factory(NeuralController& controller,
                            NetworkFactoryFn build,
                            std::uint64_t seed) {
        controller.factory_.build = build;
        controller.factory_.seed = seed;
    }

    // ---- session mutation / atomic swap ----
    static Config& config_mut(SimulationSession& session) {
        return session.config_;
    }
    static PhysiologyTuning& session_tuning_mut(SimulationSession& session) {
        return session.tuning_;
    }
    static Simulation& simulation_mut(SimulationSession& session) {
        return session.simulation_;
    }
    static NeuralController& controller_mut(SimulationSession& session) {
        return session.controller_;
    }
    static void set_inventory_slot(Inventory& inventory, std::size_t index,
                                   ItemId id) {
        if (index < inventory.slots_.size()) {
            inventory.slots_[index] = id;
        }
    }
    static void set_initialized(SimulationSession& session, bool value) {
        session.initialized_ = value;
    }
    static void swap_sessions(SimulationSession& a,
                              SimulationSession& b) noexcept {
        using std::swap;
        swap(a.config_, b.config_);
        swap(a.tuning_, b.tuning_);
        swap(a.simulation_, b.simulation_);
        swap(a.controller_, b.controller_);
        swap(a.initialized_, b.initialized_);
        swap(a.scene_setup_allowed_, b.scene_setup_allowed_);
    }

    // ---- v3 hash composition (owner-approved contract) ----
    static std::uint64_t simulation_hash_v3(const Simulation& simulation) {
        return simulation.state_hash_v3();
    }
    static std::uint64_t controller_hash_v3(
        const NeuralController& controller) {
        return controller.state_hash_v3();
    }
    static std::uint64_t session_hash_v3(
        const SimulationSession& session) {
        constexpr std::uint8_t kSimuDomain[4] = {'S', 'I', 'M', 'U'};
        constexpr std::uint8_t kNeurDomain[4] = {'N', 'E', 'U', 'R'};
        Fnv1a64 hash;
        hash.update_u16(3);
        hash.update_u8(session.initialized_ ? 1U : 0U);
        hash.update_u64(session.config_.seed);
        hash.update_bytes(kSimuDomain, 4);
        hash.update_u64(session.simulation_.state_hash_v3());
        hash.update_bytes(kNeurDomain, 4);
        hash.update_u64(session.controller_.state_hash_v3());
        return hash.value();
    }
};

namespace {

// ---------------------------------------------------------------------------
// Format constants (Stage 04.6 Snapshot v2).
// ---------------------------------------------------------------------------

constexpr std::size_t kHeaderSize = 128;
constexpr std::uint32_t kFormatVersion = 2;
constexpr std::uint32_t kMagicV2 = 0x3253574EU; // bytes 'N','W','S','2'
constexpr std::uint32_t kMagicV3 = 0x3353574EU; // bytes 'N','W','S','3'
constexpr std::uint32_t kMagicV1 = 0x3553574EU; // bytes 'N','W','S','5'
constexpr std::uint32_t kFooterMagicV3 = 0x3346574EU; // bytes 'N','W','F','3'

constexpr std::uint16_t kV3FormatVersion = 3;
constexpr std::uint16_t kV3HeaderSize = 128;
constexpr std::uint16_t kV3DirectoryEntrySize = 28;
constexpr std::uint32_t kV3FooterSize = 8;
constexpr std::uint32_t kV3WorldFixedSize = 1364;
constexpr std::uint32_t kV3BodySlotSize = 21;
constexpr std::size_t kV3BodySlotCount = kMaxBodies;
static_assert(kV3WorldFixedSize ==
                  16 + kV3BodySlotCount * kV3BodySlotSize + 4,
              "v3 WORLD fixed size");
constexpr std::uint32_t kV3ItemSlotSize = 38;
constexpr std::size_t kV3ItemSlotCount = kMaxItems;
constexpr std::uint32_t kV3ItemSectionSize = 9732;
static_assert(kV3ItemSectionSize ==
                  4 + kV3ItemSlotCount * kV3ItemSlotSize,
              "v3 ITEMS section size");
constexpr std::uint32_t kV3PlantSectionSize = 2692;
constexpr std::uint32_t kV3SimulationSectionSize = 3104;
constexpr std::uint32_t kV3OrganismSlotSize = 91;
constexpr std::uint32_t kV3ControllerSlotSize = 4637;
static_assert(kV3ControllerSlotSize ==
                  29 + kMaxNeuronsPerNetwork * 12 +
                      kMaxSynapsesPerNetwork * 16,
              "v3 controller slot size");
constexpr std::uint32_t kV3ControllerSectionSize = 148384;
static_assert(kV3ControllerSectionSize == 32 * kV3ControllerSlotSize,
              "v3 controller section size");
constexpr std::uint32_t kV3FungiSectionSize = 4612;
constexpr std::uint64_t kV3NoFungiFixedSize = 165552;
constexpr std::uint64_t kV3WithFungiFixedSize = 170192;
constexpr std::uint16_t kV3WorldId = 0x4F57;
constexpr std::uint16_t kV3ItemsId = 0x5449;
constexpr std::uint16_t kV3PlantsId = 0x4C50;
constexpr std::uint16_t kV3SimulationId = 0x4953;
constexpr std::uint16_t kV3ControllerId = 0x4F43;
constexpr std::uint16_t kV3FungiId = 0x5546;

constexpr std::uint32_t kWorldFixedSize = 1364;
constexpr std::uint32_t kItemSlotSize = 38;
constexpr std::uint32_t kItemSectionSize = 4868; // 128*38 + 4
constexpr std::uint32_t kOrganismSlotSize = 87;
constexpr std::uint32_t kSimulationSectionSize = 2880;
constexpr std::uint32_t kNeuronSize = 12;
constexpr std::uint32_t kSynapseSize = 16;
constexpr std::uint32_t kControllerSlotSize = 4253; // 29 + 96*12 + 192*16
constexpr std::uint32_t kControllerSectionSize = 136096;
constexpr std::uint32_t kFooterSize = 4;
constexpr std::uint32_t kFixedSize = 145340; // without cells

constexpr std::size_t kBodySlotCount = kMaxBodies;
constexpr std::size_t kOrganismSlotCount = kMaxOrganisms;
constexpr std::size_t kControllerSlotCount = kMaxOrganisms;
constexpr std::size_t kItemSlotCount = kMaxItemsV2;
constexpr std::size_t kTuningFieldCount = 21;

constexpr std::uint8_t kWorldFree = 0;
constexpr std::uint8_t kWorldActive = 1;
constexpr std::uint8_t kWorldRetired = 2;

constexpr std::uint8_t kItemFree = 0;
constexpr std::uint8_t kItemActive = 1;
constexpr std::uint8_t kItemRetired = 2;

constexpr std::uint8_t kOrganismFree = 0;
constexpr std::uint8_t kOrganismActive = 1;
constexpr std::uint8_t kOrganismRetired = 2;

constexpr std::uint8_t kControllerEmpty = 0;
constexpr std::uint8_t kControllerBound = 1;
constexpr std::uint8_t kControllerFailed = 2;

static_assert(kHeaderSize == 128, "v2 header size");
static_assert(kWorldFixedSize == 16 + kMaxBodies * 21 + 4, "world size");
static_assert(kItemSlotSize * kMaxItemsV2 + 4 == kItemSectionSize, "item size");
static_assert(kSimulationSectionSize == 8 + kTuningFieldCount * 4 + 4 +
                                          kMaxOrganisms * kOrganismSlotSize,
              "simulation size");
static_assert(kV3SimulationSectionSize ==
                  8 + 8 + kTuningFieldCount * 4 + 60 + 28 + 4 +
                      kMaxOrganisms * kV3OrganismSlotSize,
              "v3 simulation size");
static_assert(kControllerSlotSize ==
                  1 + 4 + 4 + 2 + 2 + 8 + 4 + 4 +
                      kMaxNeuronsV2 * kNeuronSize +
                      kMaxSynapsesPerNetwork * kSynapseSize,
              "controller slot size");
static_assert(kControllerSlotSize * kMaxOrganisms == kControllerSectionSize,
              "controller size");
static_assert(kFixedSize == kHeaderSize + kWorldFixedSize + kItemSectionSize +
                                 kSimulationSectionSize +
                                 kControllerSectionSize + kFooterSize,
              "total fixed size");

static_assert(noexcept(std::swap(std::declval<Config&>(),
                                 std::declval<Config&>())),
              "Config swap must be noexcept");
static_assert(noexcept(std::swap(std::declval<PhysiologyTuning&>(),
                                 std::declval<PhysiologyTuning&>())),
              "tuning swap must be noexcept");
static_assert(noexcept(std::swap(std::declval<Simulation&>(),
                                 std::declval<Simulation&>())),
              "Simulation swap must be noexcept");
static_assert(noexcept(std::swap(std::declval<NeuralController&>(),
                                 std::declval<NeuralController&>())),
              "NeuralController swap must be noexcept");

bool same_tuning(const PhysiologyTuning& a, const PhysiologyTuning& b) {
    return a.default_max_energy == b.default_max_energy &&
           a.default_max_health == b.default_max_health &&
           a.initial_energy == b.initial_energy &&
           a.initial_health == b.initial_health &&
           a.basal_cost_per_tick == b.basal_cost_per_tick &&
           a.starvation_damage_per_tick == b.starvation_damage_per_tick &&
           a.regeneration_per_tick == b.regeneration_per_tick &&
           a.move_cost_per_tick == b.move_cost_per_tick &&
           a.max_fatigue == b.max_fatigue &&
           a.initial_fatigue == b.initial_fatigue &&
           a.fatigue_per_move == b.fatigue_per_move &&
           a.fatigue_per_carried_mass == b.fatigue_per_carried_mass &&
           a.fatigue_recovery_per_tick == b.fatigue_recovery_per_tick &&
           a.carry_cost_per_mass == b.carry_cost_per_mass &&
           a.eat_action_cost == b.eat_action_cost &&
           a.base_carry_mass == b.base_carry_mass &&
           a.pickup_action_cost == b.pickup_action_cost &&
           a.drop_action_cost == b.drop_action_cost &&
           a.fatigue_cost_at_max == b.fatigue_cost_at_max &&
           a.rest_energy_cost_per_tick == b.rest_energy_cost_per_tick &&
           a.rest_recovery_per_tick == b.rest_recovery_per_tick;
}

// ---------------------------------------------------------------------------
// Header.
// ---------------------------------------------------------------------------

struct HeaderFields {
    std::uint32_t magic = 0;
    std::uint16_t format_version = 0;
    std::uint16_t header_size = 0;
    std::uint32_t flags = 0;
    std::uint64_t total_size = 0;
    std::uint32_t world_section_size = 0;
    std::uint32_t item_section_size = 0;
    std::uint32_t simulation_section_size = 0;
    std::uint32_t controller_section_size = 0;
    std::uint32_t world_width = 0;
    std::uint32_t world_height = 0;
    std::uint32_t cell_count = 0;
    std::uint32_t input_schema_version = 0;
    std::uint32_t output_schema_version = 0;
    std::uint16_t factory_kind = 0;
    std::uint8_t log_level = 0;
    std::uint8_t reserved0 = 0;
    std::uint64_t factory_seed = 0;
    std::uint64_t config_seed = 0;
    std::uint64_t tick_count = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
    std::array<std::uint8_t, 16> reserved1{};
    std::uint32_t header_crc32 = 0;
};

void put_u8(std::uint8_t* bytes, std::size_t offset, std::uint8_t value) {
    bytes[offset] = value;
}

void put_u16(std::uint8_t* bytes, std::size_t offset, std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}

void put_u32(std::uint8_t* bytes, std::size_t offset, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

void put_u64(std::uint8_t* bytes, std::size_t offset, std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

std::uint16_t get_u16(const std::uint8_t* data) noexcept {
    return static_cast<std::uint16_t>(
        data[0] | (static_cast<std::uint16_t>(data[1]) << 8));
}

std::uint32_t get_u32(const std::uint8_t* data) noexcept {
    std::uint32_t value = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        value |= static_cast<std::uint32_t>(data[shift / 8]) << shift;
    }
    return value;
}

std::uint64_t get_u64(const std::uint8_t* data) noexcept {
    std::uint64_t value = 0;
    for (int shift = 0; shift < 64; shift += 8) {
        value |= static_cast<std::uint64_t>(data[shift / 8]) << shift;
    }
    return value;
}

HeaderFields parse_header(const std::uint8_t* raw) noexcept {
    HeaderFields h{};
    h.magic = get_u32(raw + 0);
    h.format_version = get_u16(raw + 4);
    h.header_size = get_u16(raw + 6);
    h.flags = get_u32(raw + 8);
    h.total_size = get_u64(raw + 12);
    h.world_section_size = get_u32(raw + 20);
    h.item_section_size = get_u32(raw + 24);
    h.simulation_section_size = get_u32(raw + 28);
    h.controller_section_size = get_u32(raw + 32);
    h.world_width = get_u32(raw + 36);
    h.world_height = get_u32(raw + 40);
    h.cell_count = get_u32(raw + 44);
    h.input_schema_version = get_u32(raw + 48);
    h.output_schema_version = get_u32(raw + 52);
    h.factory_kind = get_u16(raw + 56);
    h.log_level = raw[58];
    h.reserved0 = raw[59];
    h.factory_seed = get_u64(raw + 60);
    h.config_seed = get_u64(raw + 68);
    h.tick_count = get_u64(raw + 76);
    h.simulation_hash = get_u64(raw + 84);
    h.controller_hash = get_u64(raw + 92);
    h.state_hash = get_u64(raw + 100);
    for (std::size_t i = 0; i < h.reserved1.size(); ++i) {
        h.reserved1[i] = raw[108 + i];
    }
    h.header_crc32 = get_u32(raw + 124);
    return h;
}

SnapshotError validate_header_fields(const HeaderFields& h,
                                     std::uint64_t source_size) noexcept {
    if (h.magic == kMagicV1) {
        return SnapshotError::UnsupportedVersion;
    }
    if (h.magic != kMagicV2) {
        return SnapshotError::InvalidMagic;
    }
    if (h.format_version != kFormatVersion || h.header_size != kHeaderSize) {
        return SnapshotError::UnsupportedVersion;
    }
    if (h.flags != 0 || h.reserved0 != 0) {
        return SnapshotError::SchemaMismatch;
    }
    for (std::uint8_t byte : h.reserved1) {
        if (byte != 0) {
            return SnapshotError::SchemaMismatch;
        }
    }
    if (h.factory_kind != 0) {
        return SnapshotError::UnsupportedFactory;
    }
    if (h.log_level > static_cast<std::uint8_t>(LogLevel::Off)) {
        return SnapshotError::SchemaMismatch;
    }
    if (h.input_schema_version != 2 || h.output_schema_version != 2) {
        return SnapshotError::SchemaMismatch;
    }
    if (h.world_width == 0 || h.world_height == 0) {
        return SnapshotError::InvalidWorld;
    }
    const std::uint64_t cells =
        static_cast<std::uint64_t>(h.world_width) * h.world_height;
    if (cells == 0 || cells != h.cell_count || cells > kMaxWorldCells) {
        return SnapshotError::InvalidWorld;
    }
    const std::uint64_t world_size =
        static_cast<std::uint64_t>(kWorldFixedSize) + h.cell_count;
    if (world_size > std::numeric_limits<std::uint32_t>::max()) {
        return SnapshotError::InvalidWorld;
    }
    if (h.world_section_size != world_size ||
        h.item_section_size != kItemSectionSize ||
        h.simulation_section_size != kSimulationSectionSize ||
        h.controller_section_size != kControllerSectionSize) {
        return SnapshotError::SchemaMismatch;
    }
    const std::uint64_t total = static_cast<std::uint64_t>(kFixedSize) +
                                h.cell_count;
    if (h.total_size != total) {
        return SnapshotError::SchemaMismatch;
    }
    if (source_size != h.total_size) {
        return SnapshotError::SourceSizeMismatch;
    }
    return SnapshotError::None;
}

bool total_size_for_world(std::uint64_t cell_count, std::uint64_t& out) {
    if (cell_count > static_cast<std::uint64_t>(kMaxWorldCells)) {
        return false;
    }
    out = static_cast<std::uint64_t>(kFixedSize) + cell_count;
    return true;
}

// ---------------------------------------------------------------------------
// Reader / Writer.
// ---------------------------------------------------------------------------

class SourceReader {
public:
    SourceReader(SnapshotSource& source, std::uint64_t total) noexcept
        : source_(source), total_(total) {}

    SnapshotError read_raw(void* data, std::size_t size) noexcept {
        if (offset_ > total_ || size > total_ - offset_) {
            return SnapshotError::Truncated;
        }
        const SnapshotReadResult result =
            source_.read(source_.context, data, size);
        switch (result) {
        case SnapshotReadResult::Ok:
            offset_ += size;
            return SnapshotError::None;
        case SnapshotReadResult::EndOfStream:
            return SnapshotError::Truncated;
        case SnapshotReadResult::IoError:
            return SnapshotError::IoError;
        default:
            return SnapshotError::IoError;
        }
    }

    SnapshotError read_bytes(void* data, std::size_t size) noexcept {
        const SnapshotError error = read_raw(data, size);
        if (error == SnapshotError::None) {
            crc_.update_bytes(static_cast<const std::uint8_t*>(data), size);
        }
        return error;
    }

    SnapshotError read_u8(std::uint8_t& value) noexcept {
        return read_bytes(&value, 1);
    }
    SnapshotError read_u16(std::uint16_t& value) noexcept {
        std::uint8_t bytes[2]{};
        const SnapshotError error = read_bytes(bytes, sizeof(bytes));
        if (error == SnapshotError::None) {
            value = get_u16(bytes);
        }
        return error;
    }
    SnapshotError read_u32(std::uint32_t& value) noexcept {
        std::uint8_t bytes[4]{};
        const SnapshotError error = read_bytes(bytes, sizeof(bytes));
        if (error == SnapshotError::None) {
            value = get_u32(bytes);
        }
        return error;
    }
    SnapshotError read_u64(std::uint64_t& value) noexcept {
        std::uint8_t bytes[8]{};
        const SnapshotError error = read_bytes(bytes, sizeof(bytes));
        if (error == SnapshotError::None) {
            value = get_u64(bytes);
        }
        return error;
    }
    SnapshotError read_i16(std::int16_t& value) noexcept {
        std::uint16_t raw = 0;
        const SnapshotError error = read_u16(raw);
        if (error == SnapshotError::None) {
            const std::int32_t signed_value =
                raw <= 0x7FFFU ? static_cast<std::int32_t>(raw)
                               : static_cast<std::int32_t>(raw) - 0x10000;
            value = static_cast<std::int16_t>(signed_value);
        }
        return error;
    }
    SnapshotError read_i32(std::int32_t& value) noexcept {
        std::uint32_t raw = 0;
        const SnapshotError error = read_u32(raw);
        if (error == SnapshotError::None) {
            const std::int64_t signed_value =
                raw <= 0x7FFFFFFFU
                    ? static_cast<std::int64_t>(raw)
                    : static_cast<std::int64_t>(raw) - 0x100000000LL;
            value = static_cast<std::int32_t>(signed_value);
        }
        return error;
    }

    SnapshotError read_footer(std::uint32_t& value) noexcept {
        std::uint8_t bytes[4]{};
        const SnapshotError error = read_raw(bytes, sizeof(bytes));
        if (error == SnapshotError::None) {
            value = get_u32(bytes);
        }
        return error;
    }

    std::uint64_t offset() const noexcept { return offset_; }
    std::uint32_t crc() const noexcept { return crc_.value(); }

private:
    SnapshotSource& source_;
    std::uint64_t total_ = 0;
    std::uint64_t offset_ = 0;
    Crc32IsoHdlc crc_{};
};

class SnapshotWriter {
public:
    explicit SnapshotWriter(SnapshotSink& sink) noexcept : sink_(sink) {}

    bool write_u8(std::uint8_t value) noexcept {
        return write_bytes(&value, 1);
    }
    bool write_u16(std::uint16_t value) noexcept {
        const std::array<std::uint8_t, 2> bytes{{
            static_cast<std::uint8_t>(value & 0xFFU),
            static_cast<std::uint8_t>((value >> 8) & 0xFFU),
        }};
        return write_bytes(bytes.data(), bytes.size());
    }
    bool write_u32(std::uint32_t value) noexcept {
        const std::array<std::uint8_t, 4> bytes{{
            static_cast<std::uint8_t>(value & 0xFFU),
            static_cast<std::uint8_t>((value >> 8) & 0xFFU),
            static_cast<std::uint8_t>((value >> 16) & 0xFFU),
            static_cast<std::uint8_t>((value >> 24) & 0xFFU),
        }};
        return write_bytes(bytes.data(), bytes.size());
    }
    bool write_u64(std::uint64_t value) noexcept {
        const std::array<std::uint8_t, 8> bytes{{
            static_cast<std::uint8_t>(value & 0xFFU),
            static_cast<std::uint8_t>((value >> 8) & 0xFFU),
            static_cast<std::uint8_t>((value >> 16) & 0xFFU),
            static_cast<std::uint8_t>((value >> 24) & 0xFFU),
            static_cast<std::uint8_t>((value >> 32) & 0xFFU),
            static_cast<std::uint8_t>((value >> 40) & 0xFFU),
            static_cast<std::uint8_t>((value >> 48) & 0xFFU),
            static_cast<std::uint8_t>((value >> 56) & 0xFFU),
        }};
        return write_bytes(bytes.data(), bytes.size());
    }
    bool write_i16(std::int16_t value) noexcept {
        return write_u16(static_cast<std::uint16_t>(value));
    }
    bool write_i32(std::int32_t value) noexcept {
        return write_u32(static_cast<std::uint32_t>(value));
    }
    bool write_bytes(const void* data, std::size_t size) noexcept {
        if (failed_) {
            return false;
        }
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        footer_crc_.update_bytes(bytes, size);
        for (std::size_t i = 0; i < size; ++i) {
            if (used_ == buffer_.size()) {
                if (!flush()) {
                    return false;
                }
            }
            buffer_[used_] = bytes[i];
            ++used_;
        }
        return true;
    }
    bool flush() noexcept {
        if (failed_) {
            return false;
        }
        if (used_ != 0 && !sink_.write(sink_.context, buffer_.data(), used_)) {
            failed_ = true;
            used_ = 0;
            return false;
        }
        used_ = 0;
        return true;
    }
    bool write_footer(std::uint32_t value) noexcept {
        if (!flush()) {
            return false;
        }
        const std::array<std::uint8_t, 4> bytes{{
            static_cast<std::uint8_t>(value & 0xFFU),
            static_cast<std::uint8_t>((value >> 8) & 0xFFU),
            static_cast<std::uint8_t>((value >> 16) & 0xFFU),
            static_cast<std::uint8_t>((value >> 24) & 0xFFU),
        }};
        return sink_.write(sink_.context, bytes.data(), bytes.size());
    }
    std::uint32_t footer_crc() const noexcept { return footer_crc_.value(); }

private:
    SnapshotSink& sink_;
    std::array<std::uint8_t, 256> buffer_{};
    std::size_t used_ = 0;
    bool failed_ = false;
    Crc32IsoHdlc footer_crc_{};
};

// ---------------------------------------------------------------------------
// Canonical / geometry helpers.
// ---------------------------------------------------------------------------

bool body_is_canonical(const Body& body) noexcept {
    return body.x == 0 && body.y == 0 && body.width == 1 &&
           body.height == 1;
}

bool body_in_bounds(const Body& body, std::uint32_t width,
                    std::uint32_t height) noexcept {
    if (body.width <= 0 || body.height <= 0) {
        return false;
    }
    const std::int64_t x0 = body.x;
    const std::int64_t y0 = body.y;
    const std::int64_t x1 = x0 + body.width;
    const std::int64_t y1 = y0 + body.height;
    return x0 >= 0 && y0 >= 0 &&
           x1 <= static_cast<std::int64_t>(width) &&
           y1 <= static_cast<std::int64_t>(height);
}

bool bodies_overlap(const Body& a, const Body& b) noexcept {
    const std::int64_t ax0 = a.x;
    const std::int64_t ay0 = a.y;
    const std::int64_t ax1 = ax0 + a.width;
    const std::int64_t ay1 = ay0 + a.height;
    const std::int64_t bx0 = b.x;
    const std::int64_t by0 = b.y;
    const std::int64_t bx1 = bx0 + b.width;
    const std::int64_t by1 = by0 + b.height;
    return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
}

bool valid_move_dir(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(MoveDir::NW);
}

bool item_is_canonical(const Item& item) noexcept {
    return item.id.slot == ItemId::kInvalidSlot &&
           item.id.generation == 0 &&
           item.value.category == ItemCategory::Food &&
           item.value.kind == ItemKind::TestFood &&
           item.value.quantity == 0 && item.value.unit_mass == 0 &&
           item.value.unit_nutrition == 0 && item.value.freshness == 0 &&
           item.value.decay_per_tick == 0 && item.x == 0 && item.y == 0;
}

bool item_id_canonical_empty(const ItemId& id) noexcept {
    return id.slot == ItemId::kInvalidSlot && id.generation == 0;
}

bool organism_is_canonical(const Organism& organism) noexcept {
    if (organism.id.slot != 0 || organism.id.generation != 0) {
        return false;
    }
    if (organism.body.slot != BodyId::kInvalidSlot ||
        organism.body.generation != 0) {
        return false;
    }
    const Physiology& phys = organism.phys;
    if (phys.energy != 0 || phys.max_energy != 0 || phys.health != 0 ||
        phys.max_health != 0 || phys.fatigue != 0 ||
        phys.max_fatigue != 100000 || phys.age_ticks != 0 || phys.alive) {
        return false;
    }
    if (organism.intent != MoveDir::None ||
        organism.uniform_attempt_counter != 0) {
        return false;
    }
    for (const ItemId& id : organism.inventory.slots()) {
        if (!item_id_canonical_empty(id)) {
            return false;
        }
    }
    return true;
}

bool empty_neuron_is_canonical(const Neuron& neuron) noexcept {
    return neuron.id.slot == kInvalidNetworkSlot &&
           neuron.bias_q8_8 == 0 && neuron.output_q8_8 == 0 &&
           neuron.kind == NeuronKind::Hidden &&
           neuron.activation == Activation::Identity &&
           neuron.channel == 0 && neuron.flags == 0;
}

bool empty_synapse_is_canonical(const Synapse& synapse) noexcept {
    return synapse.id.slot == kInvalidNetworkSlot &&
           synapse.from.slot == kInvalidNetworkSlot &&
           synapse.from.generation == 0 &&
           synapse.to.slot == kInvalidNetworkSlot &&
           synapse.to.generation == 0 && synapse.weight_q8_8 == 0 &&
           synapse.flags == 0 && synapse.reserved == 0;
}

bool cell_is_empty(const World& world, int x, int y) {
    const std::vector<CellType>& cells = SnapshotAccess::cells(world);
    const std::size_t index =
        static_cast<std::size_t>(y) * world.width() +
        static_cast<std::size_t>(x);
    return index < cells.size() && cells[index] == CellType::Empty;
}

bool any_body_covers(const World& world, int x, int y) {
    for (std::size_t slot = 0; slot < kBodySlotCount; ++slot) {
        if (SnapshotAccess::body_state(world, slot) != kWorldActive) {
            continue;
        }
        const Body body = SnapshotAccess::body(world, slot);
        const std::int64_t px = x;
        const std::int64_t py = y;
        if (px >= body.x && px < static_cast<std::int64_t>(body.x) + body.width &&
            py >= body.y && py < static_cast<std::int64_t>(body.y) + body.height) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Section parsers (write directly into staging and validate).
// ---------------------------------------------------------------------------

SnapshotError parse_world(SourceReader& reader, const HeaderFields& h,
                          World& world) noexcept {
    std::int32_t cave_x = 0;
    std::int32_t cave_y = 0;
    std::int32_t cave_w = 0;
    std::int32_t cave_h = 0;
    SnapshotError error = reader.read_i32(cave_x);
    if (error == SnapshotError::None) error = reader.read_i32(cave_y);
    if (error == SnapshotError::None) error = reader.read_i32(cave_w);
    if (error == SnapshotError::None) error = reader.read_i32(cave_h);
    if (error != SnapshotError::None) {
        return error;
    }
    const std::int64_t cave_x1 = static_cast<std::int64_t>(cave_x) + cave_w;
    const std::int64_t cave_y1 = static_cast<std::int64_t>(cave_y) + cave_h;
    if (cave_x < 0 || cave_y < 0 || cave_w < 0 || cave_h < 0 ||
        cave_x1 > static_cast<std::int64_t>(h.world_width) ||
        cave_y1 > static_cast<std::int64_t>(h.world_height)) {
        return SnapshotError::InvalidWorld;
    }
    World::CellRect& cave = SnapshotAccess::start_cave_mut(world);
    cave.x = cave_x;
    cave.y = cave_y;
    cave.width = cave_w;
    cave.height = cave_h;

    std::vector<CellType>& target_cells = SnapshotAccess::cells_mut(world);
    if (target_cells.size() != h.cell_count) {
        return SnapshotError::InvalidWorld;
    }
    for (std::uint32_t index = 0; index < h.cell_count; ++index) {
        std::uint8_t cell = 0;
        error = reader.read_u8(cell);
        if (error != SnapshotError::None) {
            return error;
        }
        if (cell != static_cast<std::uint8_t>(CellType::Empty) &&
            cell != static_cast<std::uint8_t>(CellType::Soil)) {
            return SnapshotError::InvalidWorld;
        }
        target_cells[index] = static_cast<CellType>(cell);
    }

    std::array<Body, kMaxBodies> active_bodies{};
    std::uint32_t active_count = 0;
    for (std::size_t slot = 0; slot < kBodySlotCount; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t generation = 0;
        Body body{};
        error = reader.read_u8(state);
        if (error == SnapshotError::None) error = reader.read_u32(generation);
        if (error == SnapshotError::None) error = reader.read_i32(body.x);
        if (error == SnapshotError::None) error = reader.read_i32(body.y);
        if (error == SnapshotError::None) error = reader.read_i32(body.width);
        if (error == SnapshotError::None) error = reader.read_i32(body.height);
        if (error != SnapshotError::None) {
            return error;
        }
        if (state > kWorldRetired) {
            return SnapshotError::InvalidWorld;
        }
        if (state == kWorldActive) {
            if (generation == 0 ||
                generation == std::numeric_limits<std::uint32_t>::max() ||
                !body_in_bounds(body, h.world_width, h.world_height)) {
                return SnapshotError::InvalidWorld;
            }
            for (std::uint32_t i = 0; i < active_count; ++i) {
                if (bodies_overlap(active_bodies[i], body)) {
                    return SnapshotError::InvalidWorld;
                }
            }
            for (int y = body.y; y < body.y + body.height; ++y) {
                for (int x = body.x; x < body.x + body.width; ++x) {
                    if (!cell_is_empty(world, x, y)) {
                        return SnapshotError::InvalidWorld;
                    }
                }
            }
            active_bodies[active_count] = body;
            ++active_count;
        } else {
            if (!body_is_canonical(body)) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kWorldRetired &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kWorldFree &&
                generation == std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
        }
        SnapshotAccess::set_body_slot(world, slot, state, generation, body);
    }

    std::uint32_t active = 0;
    error = reader.read_u32(active);
    if (error != SnapshotError::None) {
        return error;
    }
    if (active != active_count || active > kMaxBodies) {
        return SnapshotError::InvalidWorld;
    }
    SnapshotAccess::active_bodies_mut(world) = active;
    return SnapshotError::None;
}

SnapshotError parse_items(SourceReader& reader, const HeaderFields& h,
                          World& world) noexcept {
    std::array<std::array<int, 2>, kMaxItemsV2> ground_cells{};
    std::array<std::uint8_t, kMaxItemsV2> ground_count{};
    std::uint32_t active_count = 0;
    for (std::size_t slot = 0; slot < kItemSlotCount; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t generation = 0;
        Item item{};
        std::uint8_t category = 0;
        std::uint8_t kind = 0;
        std::uint16_t quantity = 0;
        std::int32_t unit_mass = 0;
        std::int32_t unit_nutrition = 0;
        std::uint16_t freshness = 0;
        std::uint16_t decay = 0;
        std::uint8_t carried = 0;
        SnapshotError error = reader.read_u8(state);
        if (error == SnapshotError::None) error = reader.read_u32(generation);
        if (error == SnapshotError::None) error = reader.read_u32(item.id.slot);
        if (error == SnapshotError::None) {
            error = reader.read_u32(item.id.generation);
        }
        if (error == SnapshotError::None) error = reader.read_u8(category);
        if (error == SnapshotError::None) error = reader.read_u8(kind);
        if (error == SnapshotError::None) error = reader.read_u16(quantity);
        if (error == SnapshotError::None) error = reader.read_i32(unit_mass);
        if (error == SnapshotError::None) {
            error = reader.read_i32(unit_nutrition);
        }
        if (error == SnapshotError::None) error = reader.read_u16(freshness);
        if (error == SnapshotError::None) error = reader.read_u16(decay);
        if (error == SnapshotError::None) error = reader.read_i32(item.x);
        if (error == SnapshotError::None) error = reader.read_i32(item.y);
        if (error == SnapshotError::None) error = reader.read_u8(carried);
        if (error != SnapshotError::None) {
            return error;
        }
        if (state > kItemRetired || carried > 1) {
            return SnapshotError::InvalidWorld;
        }
        item.value.category = static_cast<ItemCategory>(category);
        item.value.kind = static_cast<ItemKind>(kind);
        item.value.quantity = quantity;
        item.value.unit_mass = unit_mass;
        item.value.unit_nutrition = unit_nutrition;
        item.value.freshness = freshness;
        item.value.decay_per_tick = decay;
        const bool is_carried = carried != 0;

        if (state == kItemActive) {
            if (generation == 0 ||
                generation == std::numeric_limits<std::uint32_t>::max() ||
                item.id.slot != slot || item.id.generation != generation ||
                !item_value_is_valid(item.value)) {
                return SnapshotError::InvalidWorld;
            }
            if (item.x < 0 || item.y < 0 ||
                item.x >= static_cast<int>(h.world_width) ||
                item.y >= static_cast<int>(h.world_height)) {
                return SnapshotError::InvalidWorld;
            }
            if (!is_carried) {
                if (!cell_is_empty(world, item.x, item.y) ||
                    any_body_covers(world, item.x, item.y)) {
                    return SnapshotError::InvalidWorld;
                }
                for (std::size_t previous = 0; previous < slot; ++previous) {
                    if (ground_count[previous] != 0 &&
                        ground_cells[previous][0] == item.x &&
                        ground_cells[previous][1] == item.y) {
                        return SnapshotError::InvalidWorld;
                    }
                }
                ground_cells[slot][0] = item.x;
                ground_cells[slot][1] = item.y;
                ground_count[slot] = 1;
            }
            ++active_count;
        } else {
            if (!item_is_canonical(item) || is_carried) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kItemRetired &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kItemFree &&
                generation == std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
        }
        SnapshotAccess::set_item_slot(world, slot, state, generation, item,
                                      is_carried);
    }
    std::uint32_t active = 0;
    const SnapshotError error = reader.read_u32(active);
    if (error != SnapshotError::None) {
        return error;
    }
    if (active != active_count || active > kMaxItemsV2) {
        return SnapshotError::InvalidWorld;
    }
    SnapshotAccess::active_items_mut(world) = active;
    return SnapshotError::None;
}

SnapshotError parse_simulation(SourceReader& reader, const HeaderFields& h,
                               const World& world, Simulation& simulation) noexcept {
    std::uint64_t tick = 0;
    SnapshotError error = reader.read_u64(tick);
    if (error != SnapshotError::None) {
        return error;
    }
    if (tick != h.tick_count) {
        return SnapshotError::SchemaMismatch;
    }

    PhysiologyTuning tuning{};
    std::array<std::int32_t, kTuningFieldCount> raw_tuning{};
    for (std::int32_t& value : raw_tuning) {
        error = reader.read_i32(value);
        if (error != SnapshotError::None) {
            return error;
        }
    }
    tuning.default_max_energy = raw_tuning[0];
    tuning.default_max_health = raw_tuning[1];
    tuning.initial_energy = raw_tuning[2];
    tuning.initial_health = raw_tuning[3];
    tuning.basal_cost_per_tick = raw_tuning[4];
    tuning.starvation_damage_per_tick = raw_tuning[5];
    tuning.regeneration_per_tick = raw_tuning[6];
    tuning.move_cost_per_tick = raw_tuning[7];
    tuning.max_fatigue = raw_tuning[8];
    tuning.initial_fatigue = raw_tuning[9];
    tuning.fatigue_per_move = raw_tuning[10];
    tuning.fatigue_per_carried_mass = raw_tuning[11];
    tuning.fatigue_recovery_per_tick = raw_tuning[12];
    tuning.carry_cost_per_mass = raw_tuning[13];
    tuning.eat_action_cost = raw_tuning[14];
    tuning.base_carry_mass = raw_tuning[15];
    tuning.pickup_action_cost = raw_tuning[16];
    tuning.drop_action_cost = raw_tuning[17];
    tuning.fatigue_cost_at_max = raw_tuning[18];
    tuning.rest_energy_cost_per_tick = raw_tuning[19];
    tuning.rest_recovery_per_tick = raw_tuning[20];
    if (!physiology_tuning_is_valid(tuning)) {
        return SnapshotError::InvalidOrganism;
    }
    SnapshotAccess::simulation_tuning_mut(simulation) = tuning;

    std::uint32_t active = 0;
    error = reader.read_u32(active);
    if (error != SnapshotError::None) {
        return error;
    }

    std::array<std::uint8_t, kMaxOrganisms> states{};
    std::array<std::uint32_t, kMaxOrganisms> generations{};
    std::uint32_t active_count = 0;
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t generation = 0;
        Organism organism{};
        error = reader.read_u8(state);
        if (error == SnapshotError::None) error = reader.read_u32(generation);
        if (error == SnapshotError::None) error = reader.read_u32(organism.id.slot);
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.id.generation);
        }
        if (error == SnapshotError::None) error = reader.read_u32(organism.body.slot);
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.body.generation);
        }
        if (error == SnapshotError::None) error = reader.read_i32(organism.phys.energy);
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.max_energy);
        }
        if (error == SnapshotError::None) error = reader.read_i32(organism.phys.health);
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.max_health);
        }
        if (error == SnapshotError::None) error = reader.read_i32(organism.phys.fatigue);
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.max_fatigue);
        }
        if (error == SnapshotError::None) error = reader.read_u64(organism.phys.age_ticks);
        std::uint8_t alive = 0;
        if (error == SnapshotError::None) error = reader.read_u8(alive);
        std::uint8_t intent = 0;
        if (error == SnapshotError::None) error = reader.read_u8(intent);
        if (error != SnapshotError::None) {
            return error;
        }
        if (alive > 1 || !valid_move_dir(intent)) {
            return SnapshotError::InvalidOrganism;
        }
        organism.phys.alive = alive != 0;
        organism.intent = static_cast<MoveDir>(intent);
        for (std::size_t index = 0; index < organism.inventory.capacity();
             ++index) {
            ItemId id{};
            error = reader.read_u32(id.slot);
            if (error == SnapshotError::None) {
                error = reader.read_u32(id.generation);
            }
            if (error != SnapshotError::None) {
                return error;
            }
            SnapshotAccess::set_inventory_slot(organism.inventory, index, id);
        }

        if (state > kOrganismRetired) {
            return SnapshotError::InvalidOrganism;
        }
        states[slot] = state;
        generations[slot] = generation;
        if (state == kOrganismActive) {
            if (generation == 0 ||
                generation == std::numeric_limits<std::uint32_t>::max() ||
                organism.id.slot != slot ||
                organism.id.generation != generation ||
                organism.body.slot >= kMaxBodies ||
                organism.body.generation == 0 || !organism.phys.alive ||
                !physiology_is_valid(organism.phys)) {
                return SnapshotError::InvalidOrganism;
            }
            if (SnapshotAccess::body_state(world, organism.body.slot) !=
                    kWorldActive ||
                SnapshotAccess::body_generation(world, organism.body.slot) !=
                    organism.body.generation) {
                return SnapshotError::InvalidOrganism;
            }
            const Body body =
                SnapshotAccess::body(world, organism.body.slot);
            if (body.width != 3 || body.height != 3) {
                return SnapshotError::InvalidOrganism;
            }
            ++active_count;
        } else {
            if (!organism_is_canonical(organism)) {
                return SnapshotError::InvalidOrganism;
            }
            if (state == kOrganismRetired &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidOrganism;
            }
            if (state == kOrganismFree &&
                generation == std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidOrganism;
            }
        }
        SnapshotAccess::set_organism_slot(simulation, slot, state, generation,
                                          organism);
    }
    if (active != active_count || active > kMaxOrganisms) {
        return SnapshotError::InvalidOrganism;
    }
    SnapshotAccess::active_organisms_mut(simulation) = active;
    SnapshotAccess::tick_count_mut(simulation) = tick;
    return SnapshotError::None;
}

SnapshotError parse_controller(SourceReader& reader, const HeaderFields& h,
                               NeuralController& controller) noexcept {
    NetworkFactory& factory = SnapshotAccess::factory_mut(controller);
    factory.seed = h.factory_seed;
    // Snapshot v2 only supports its historical schema 2 default network.
    factory.build = &build_default_network_schema2;

    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t organism_slot = 0;
        std::uint32_t organism_generation = 0;
        std::uint16_t active_neurons = 0;
        std::uint16_t active_synapses = 0;
        std::uint64_t revision = 0;
        std::uint32_t input_schema = 0;
        std::uint32_t output_schema = 0;
        SnapshotError error = reader.read_u8(state);
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism_slot);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism_generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u16(active_neurons);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u16(active_synapses);
        }
        if (error == SnapshotError::None) error = reader.read_u64(revision);
        if (error == SnapshotError::None) error = reader.read_u32(input_schema);
        if (error == SnapshotError::None) error = reader.read_u32(output_schema);
        if (error != SnapshotError::None) {
            return error;
        }

        std::array<Neuron, kMaxNeuronsV2> neurons{};
        for (Neuron& neuron : neurons) {
            std::uint16_t id_slot = 0;
            std::uint16_t id_generation = 0;
            error = reader.read_u16(id_slot);
            if (error == SnapshotError::None) {
                error = reader.read_u16(id_generation);
            }
            if (error == SnapshotError::None) error = reader.read_i16(neuron.bias_q8_8);
            if (error == SnapshotError::None) {
                error = reader.read_i16(neuron.output_q8_8);
            }
            std::uint8_t kind = 0;
            if (error == SnapshotError::None) error = reader.read_u8(kind);
            std::uint8_t activation = 0;
            if (error == SnapshotError::None) {
                error = reader.read_u8(activation);
            }
            std::uint8_t channel = 0;
            if (error == SnapshotError::None) error = reader.read_u8(channel);
            std::uint8_t flags = 0;
            if (error == SnapshotError::None) error = reader.read_u8(flags);
            if (error != SnapshotError::None) {
                return error;
            }
            neuron.id.slot = id_slot;
            neuron.id.generation = id_generation;
            neuron.kind = static_cast<NeuronKind>(kind);
            neuron.activation = static_cast<Activation>(activation);
            neuron.channel = channel;
            neuron.flags = flags;
        }

        std::array<Synapse, kMaxSynapsesPerNetwork> synapses{};
        for (Synapse& synapse : synapses) {
            std::uint16_t id_slot = 0;
            std::uint16_t id_generation = 0;
            std::uint16_t from_slot = 0;
            std::uint16_t from_generation = 0;
            std::uint16_t to_slot = 0;
            std::uint16_t to_generation = 0;
            error = reader.read_u16(id_slot);
            if (error == SnapshotError::None) {
                error = reader.read_u16(id_generation);
            }
            if (error == SnapshotError::None) error = reader.read_u16(from_slot);
            if (error == SnapshotError::None) {
                error = reader.read_u16(from_generation);
            }
            if (error == SnapshotError::None) error = reader.read_u16(to_slot);
            if (error == SnapshotError::None) {
                error = reader.read_u16(to_generation);
            }
            if (error == SnapshotError::None) {
                error = reader.read_i16(synapse.weight_q8_8);
            }
            std::uint8_t flags = 0;
            if (error == SnapshotError::None) error = reader.read_u8(flags);
            if (error == SnapshotError::None) {
                error = reader.read_u8(synapse.reserved);
            }
            if (error != SnapshotError::None) {
                return error;
            }
            synapse.id.slot = id_slot;
            synapse.id.generation = id_generation;
            synapse.from.slot = from_slot;
            synapse.from.generation = from_generation;
            synapse.to.slot = to_slot;
            synapse.to.generation = to_generation;
            synapse.flags = flags;
        }

        if (state > kControllerFailed) {
            return SnapshotError::InvalidBinding;
        }
        if (state == kControllerEmpty) {
            if (organism_slot != 0 || organism_generation != 0) {
                return SnapshotError::InvalidBinding;
            }
        } else {
            if (organism_slot != slot || organism_generation == 0) {
                return SnapshotError::InvalidBinding;
            }
        }
        if (state != kControllerBound &&
            (active_neurons != 0 || active_synapses != 0 || revision != 0)) {
            return SnapshotError::InvalidNetwork;
        }
        if (state == kControllerBound) {
            if (input_schema != 2 || output_schema != 2) {
                return SnapshotError::InvalidNetwork;
            }
        } else {
            if (input_schema != 1 || output_schema != 1) {
                return SnapshotError::InvalidNetwork;
            }
        }
        Network network{};
        SnapshotAccess::set_network_fields(network, neurons, synapses,
                                           active_neurons, active_synapses,
                                           revision, input_schema,
                                           output_schema);
        if (!network.validate().ok()) {
            return SnapshotError::InvalidNetwork;
        }
        for (const Neuron& neuron : neurons) {
            if (neuron.id.slot == kInvalidNetworkSlot &&
                !empty_neuron_is_canonical(neuron)) {
                return SnapshotError::InvalidNetwork;
            }
        }
        for (const Synapse& synapse : synapses) {
            if (synapse.id.slot == kInvalidNetworkSlot &&
                !empty_synapse_is_canonical(synapse)) {
                return SnapshotError::InvalidNetwork;
            }
        }

        const OrganismId organism{organism_slot, organism_generation};
        SnapshotAccess::set_controller_slot(controller, slot, state, organism);
        SnapshotAccess::set_network_for_slot(
            controller, slot, neurons, synapses, active_neurons,
            active_synapses, revision, input_schema, output_schema);
    }
    return SnapshotError::None;
}

SnapshotError validate_ownership(const World& world,
                                 const Simulation& simulation) noexcept {
    std::array<std::uint8_t, kMaxBodies> owned_bodies{};
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        if (SnapshotAccess::organism_state(simulation, slot) != kOrganismActive) {
            continue;
        }
        const Organism organism =
            SnapshotAccess::organism(simulation, slot);
        if (owned_bodies[organism.body.slot] != 0) {
            return SnapshotError::InvalidOrganism;
        }
        owned_bodies[organism.body.slot] = 1;
    }
    for (std::size_t slot = 0; slot < kBodySlotCount; ++slot) {
        if (SnapshotAccess::body_state(world, slot) == kWorldActive &&
            owned_bodies[slot] == 0) {
            return SnapshotError::InvalidOrganism;
        }
    }

    std::array<std::uint8_t, kMaxItemsV2> claimed{};
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        if (SnapshotAccess::organism_state(simulation, slot) != kOrganismActive) {
            continue;
        }
        const Organism organism =
            SnapshotAccess::organism(simulation, slot);
        for (const ItemId& id : organism.inventory.slots()) {
            if (item_id_canonical_empty(id)) {
                continue;
            }
            if (!id.is_valid() || id.slot >= kMaxItemsV2 ||
                id.generation == 0) {
                return SnapshotError::InvalidOrganism;
            }
            if (SnapshotAccess::item_state(world, id.slot) != kItemActive ||
                !SnapshotAccess::item_carried(world, id.slot)) {
                return SnapshotError::InvalidOrganism;
            }
            const Item item = SnapshotAccess::item(world, id.slot);
            if (item.id.slot != id.slot ||
                item.id.generation != id.generation) {
                return SnapshotError::InvalidOrganism;
            }
            if (claimed[id.slot] != 0) {
                return SnapshotError::InvalidOrganism;
            }
            claimed[id.slot] = 1;
        }
    }
    for (std::size_t slot = 0; slot < kItemSlotCount; ++slot) {
        if (SnapshotAccess::item_state(world, slot) != kItemActive) {
            continue;
        }
        const bool carried = SnapshotAccess::item_carried(world, slot);
        const bool is_claimed = claimed[slot] != 0;
        if (carried != is_claimed) {
            return SnapshotError::InvalidOrganism;
        }
    }
    return SnapshotError::None;
}

// ---------------------------------------------------------------------------
// Write helpers.
// ---------------------------------------------------------------------------

bool write_world(SnapshotWriter& writer, const World& world) {
    const World::CellRect& cave = SnapshotAccess::start_cave(world);
    if (!writer.write_i32(cave.x) || !writer.write_i32(cave.y) ||
        !writer.write_i32(cave.width) || !writer.write_i32(cave.height)) {
        return false;
    }
    for (const CellType cell : SnapshotAccess::cells(world)) {
        if (!writer.write_u8(static_cast<std::uint8_t>(cell))) {
            return false;
        }
    }
    for (std::size_t slot = 0; slot < kBodySlotCount; ++slot) {
        const Body body = SnapshotAccess::body(world, slot);
        if (!writer.write_u8(SnapshotAccess::body_state(world, slot)) ||
            !writer.write_u32(SnapshotAccess::body_generation(world, slot)) ||
            !writer.write_i32(body.x) || !writer.write_i32(body.y) ||
            !writer.write_i32(body.width) ||
            !writer.write_i32(body.height)) {
            return false;
        }
    }
    return writer.write_u32(SnapshotAccess::active_bodies(world));
}

bool write_items(SnapshotWriter& writer, const World& world) {
    for (std::size_t slot = 0; slot < kItemSlotCount; ++slot) {
        const Item item = SnapshotAccess::item(world, slot);
        if (!writer.write_u8(SnapshotAccess::item_state(world, slot)) ||
            !writer.write_u32(SnapshotAccess::item_generation(world, slot)) ||
            !writer.write_u32(item.id.slot) ||
            !writer.write_u32(item.id.generation) ||
            !writer.write_u8(
                static_cast<std::uint8_t>(item.value.category)) ||
            !writer.write_u8(static_cast<std::uint8_t>(item.value.kind)) ||
            !writer.write_u16(item.value.quantity) ||
            !writer.write_i32(item.value.unit_mass) ||
            !writer.write_i32(item.value.unit_nutrition) ||
            !writer.write_u16(item.value.freshness) ||
            !writer.write_u16(item.value.decay_per_tick) ||
            !writer.write_i32(item.x) || !writer.write_i32(item.y) ||
            !writer.write_u8(
                SnapshotAccess::item_carried(world, slot) ? 1U : 0U)) {
            return false;
        }
    }
    return writer.write_u32(SnapshotAccess::active_items(world));
}

bool write_simulation(SnapshotWriter& writer,
                      const Simulation& simulation) {
    if (!writer.write_u64(SnapshotAccess::tick_count(simulation))) {
        return false;
    }
    const PhysiologyTuning& tuning =
        SnapshotAccess::simulation_tuning(simulation);
    const std::array<std::int32_t, kTuningFieldCount> raw{{
        tuning.default_max_energy,
        tuning.default_max_health,
        tuning.initial_energy,
        tuning.initial_health,
        tuning.basal_cost_per_tick,
        tuning.starvation_damage_per_tick,
        tuning.regeneration_per_tick,
        tuning.move_cost_per_tick,
        tuning.max_fatigue,
        tuning.initial_fatigue,
        tuning.fatigue_per_move,
        tuning.fatigue_per_carried_mass,
        tuning.fatigue_recovery_per_tick,
        tuning.carry_cost_per_mass,
        tuning.eat_action_cost,
        tuning.base_carry_mass,
        tuning.pickup_action_cost,
        tuning.drop_action_cost,
        tuning.fatigue_cost_at_max,
        tuning.rest_energy_cost_per_tick,
        tuning.rest_recovery_per_tick,
    }};
    for (std::int32_t value : raw) {
        if (!writer.write_i32(value)) {
            return false;
        }
    }
    if (!writer.write_u32(SnapshotAccess::active_organisms(simulation))) {
        return false;
    }
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        const Organism organism =
            SnapshotAccess::organism(simulation, slot);
        if (!writer.write_u8(
                SnapshotAccess::organism_state(simulation, slot)) ||
            !writer.write_u32(
                SnapshotAccess::organism_generation(simulation, slot)) ||
            !writer.write_u32(organism.id.slot) ||
            !writer.write_u32(organism.id.generation) ||
            !writer.write_u32(organism.body.slot) ||
            !writer.write_u32(organism.body.generation) ||
            !writer.write_i32(organism.phys.energy) ||
            !writer.write_i32(organism.phys.max_energy) ||
            !writer.write_i32(organism.phys.health) ||
            !writer.write_i32(organism.phys.max_health) ||
            !writer.write_i32(organism.phys.fatigue) ||
            !writer.write_i32(organism.phys.max_fatigue) ||
            !writer.write_u64(organism.phys.age_ticks) ||
            !writer.write_u8(organism.phys.alive ? 1U : 0U) ||
            !writer.write_u8(static_cast<std::uint8_t>(organism.intent))) {
            return false;
        }
        for (const ItemId& item : organism.inventory.slots()) {
            if (!writer.write_u32(item.slot) ||
                !writer.write_u32(item.generation)) {
                return false;
            }
        }
    }
    return true;
}

bool write_controller(SnapshotWriter& writer,
                      const NeuralController& controller) {
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        const Network& network =
            SnapshotAccess::controller_network(controller, slot);
        const OrganismId id =
            SnapshotAccess::controller_organism(controller, slot);
        if (!writer.write_u8(
                SnapshotAccess::controller_state(controller, slot)) ||
            !writer.write_u32(id.slot) || !writer.write_u32(id.generation) ||
            !writer.write_u16(SnapshotAccess::active_neurons(network)) ||
            !writer.write_u16(SnapshotAccess::active_synapses(network)) ||
            !writer.write_u64(SnapshotAccess::topology_revision(network)) ||
            !writer.write_u32(SnapshotAccess::input_schema(network)) ||
            !writer.write_u32(SnapshotAccess::output_schema(network))) {
            return false;
        }
        const auto& neurons = SnapshotAccess::neurons(network);
        for (std::size_t neuron_index = 0; neuron_index < kMaxNeuronsV2;
             ++neuron_index) {
            const Neuron& neuron = neurons[neuron_index];
            if (!writer.write_u16(neuron.id.slot) ||
                !writer.write_u16(neuron.id.generation) ||
                !writer.write_i16(neuron.bias_q8_8) ||
                !writer.write_i16(neuron.output_q8_8) ||
                !writer.write_u8(static_cast<std::uint8_t>(neuron.kind)) ||
                !writer.write_u8(
                    static_cast<std::uint8_t>(neuron.activation)) ||
                !writer.write_u8(neuron.channel) ||
                !writer.write_u8(neuron.flags)) {
                return false;
            }
        }
        for (const Synapse& synapse : SnapshotAccess::synapses(network)) {
            if (!writer.write_u16(synapse.id.slot) ||
                !writer.write_u16(synapse.id.generation) ||
                !writer.write_u16(synapse.from.slot) ||
                !writer.write_u16(synapse.from.generation) ||
                !writer.write_u16(synapse.to.slot) ||
                !writer.write_u16(synapse.to.generation) ||
                !writer.write_i16(synapse.weight_q8_8) ||
                !writer.write_u8(synapse.flags) ||
                !writer.write_u8(synapse.reserved)) {
                return false;
            }
        }
    }
    return true;
}

bool session_representable_in_v2(const SimulationSession& session,
                                 SnapshotError& error) noexcept {
    // v2 only supports its historical schema 2 default factory. Check this
    // independently of Bound slots: an empty controller must not hide a
    // schema 3 factory that would change future network creation after restore.
    if (SnapshotAccess::factory_build(SnapshotAccess::controller(session)) !=
        &build_default_network_schema2) {
        error = SnapshotError::SchemaMismatch;
        return false;
    }
    if (!SnapshotAccess::plant_state_is_pristine(
            SnapshotAccess::simulation(session)) ||
        !SnapshotAccess::overlay_is_empty(
            SnapshotAccess::world(SnapshotAccess::simulation(session)))) {
        error = SnapshotError::SchemaMismatch;
        return false;
    }

    // Snapshot v2 has no Uniform counter field. A nonzero active counter would
    // be silently lost, so such a state is not representable.
    const Simulation& simulation =
        SnapshotAccess::simulation(session);
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        if (SnapshotAccess::organism_state(simulation, slot) ==
                kOrganismActive &&
            SnapshotAccess::organism(simulation, slot)
                    .uniform_attempt_counter != 0) {
            error = SnapshotError::SchemaMismatch;
            return false;
        }
    }

    // Items beyond the historical 128 slots cannot be serialized by v2.
    const World& world =
        SnapshotAccess::world(SnapshotAccess::simulation(session));
    for (std::size_t slot = kMaxItemsV2; slot < kMaxItems; ++slot) {
        if (SnapshotAccess::item_state(world, slot) != kItemFree ||
            SnapshotAccess::item_generation(world, slot) != 0 ||
            SnapshotAccess::item_carried(world, slot) ||
            !item_is_canonical(SnapshotAccess::item(world, slot))) {
            error = SnapshotError::SchemaMismatch;
            return false;
        }
    }

    // Neurons beyond the historical 96 slots cannot be serialized by v2.
    const NeuralController& controller = SnapshotAccess::controller(session);
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        const Network& network = SnapshotAccess::controller_network(controller,
                                                                    slot);
        const auto& neurons = SnapshotAccess::neurons(network);
        for (std::size_t neuron_slot = kMaxNeuronsV2;
             neuron_slot < neurons.size(); ++neuron_slot) {
            if (neurons[neuron_slot].id.slot != kInvalidNetworkSlot ||
                !empty_neuron_is_canonical(neurons[neuron_slot])) {
                error = SnapshotError::SchemaMismatch;
                return false;
            }
        }
        if (SnapshotAccess::controller_state(controller, slot) ==
                kControllerBound &&
            (SnapshotAccess::input_schema(network) != 2 ||
             SnapshotAccess::output_schema(network) != 2)) {
            error = SnapshotError::SchemaMismatch;
            return false;
        }
    }
    return true;
}

bool session_preconditions(const SimulationSession& session,
                           SnapshotError& error) noexcept {
    if (!SnapshotAccess::initialized(session)) {
        error = SnapshotError::InvalidSession;
        return false;
    }
    const NeuralController& controller = SnapshotAccess::controller(session);
    if (!SnapshotAccess::default_factory(controller)) {
        error = SnapshotError::UnsupportedFactory;
        return false;
    }
    if (!same_tuning(SnapshotAccess::session_tuning(session),
                     SnapshotAccess::simulation_tuning(
                         SnapshotAccess::simulation(session)))) {
        error = SnapshotError::InvalidSession;
        return false;
    }
    const World& world =
        SnapshotAccess::world(SnapshotAccess::simulation(session));
    const std::uint64_t expected_cells =
        static_cast<std::uint64_t>(world.width()) * world.height();
    if (world.width() == 0 || world.height() == 0 ||
        world.cell_count() != expected_cells ||
        expected_cells > kMaxWorldCells ||
        world.cell_count() > std::numeric_limits<std::uint32_t>::max()) {
        error = SnapshotError::InvalidWorld;
        return false;
    }
    if (!session_representable_in_v2(session, error)) {
        return false;
    }
    return true;
}

bool snapshot_size(const SimulationSession& session, std::uint64_t& out) {
    const World& world =
        SnapshotAccess::world(SnapshotAccess::simulation(session));
    return total_size_for_world(world.cell_count(), out);
}

// ---------------------------------------------------------------------------
// Read + build staging.
// ---------------------------------------------------------------------------

SnapshotError parse_into(SimulationSession& staging, SnapshotSource& source,
                         SnapshotInfo& info) noexcept {
    if (source.read == nullptr || source.size == nullptr) {
        return SnapshotError::InvalidSource;
    }
    if (source.rewind == nullptr) {
        return SnapshotError::SourceNotSeekable;
    }
    std::uint64_t source_size = 0;
    if (!source.size(source.context, source_size)) {
        return SnapshotError::InvalidSource;
    }
    if (!source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }

    SourceReader reader(source, source_size);
    std::array<std::uint8_t, kHeaderSize> raw{};
    SnapshotError error = reader.read_bytes(raw.data(), raw.size());
    if (error != SnapshotError::None) {
        return error;
    }
    const HeaderFields header = parse_header(raw.data());
    error = validate_header_fields(header, source_size);
    if (error != SnapshotError::None) {
        return error;
    }
    Crc32IsoHdlc header_crc;
    header_crc.update_bytes(raw.data(), kHeaderSize - 4);
    if (header_crc.value() != header.header_crc32) {
        return SnapshotError::BadChecksum;
    }

    Simulation& simulation = SnapshotAccess::simulation_mut(staging);
    World& world = SnapshotAccess::world_mut(simulation);
    Config& config = SnapshotAccess::config_mut(staging);
    config.seed = header.config_seed;
    config.log_level = static_cast<LogLevel>(header.log_level);
    config.world_width = header.world_width;
    config.world_height = header.world_height;
    SnapshotAccess::set_world_dims(world, header.world_width,
                                    header.world_height);
    try {
        SnapshotAccess::cells_mut(world).resize(header.cell_count);
    } catch (...) {
        return SnapshotError::IoError;
    }
    SnapshotAccess::set_initialized(staging, true);

    error = parse_world(reader, header, world);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_items(reader, header, world);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_simulation(reader, header, world, simulation);
    if (error != SnapshotError::None) {
        return error;
    }
    error = validate_ownership(world, simulation);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_controller(reader, header,
                             SnapshotAccess::controller_mut(staging));
    if (error != SnapshotError::None) {
        return error;
    }
    SnapshotAccess::session_tuning_mut(staging) =
        SnapshotAccess::simulation_tuning(simulation);

    std::uint32_t footer = 0;
    error = reader.read_footer(footer);
    if (error != SnapshotError::None) {
        return error;
    }
    if (reader.offset() != header.total_size || reader.crc() != footer) {
        return SnapshotError::BadChecksum;
    }

    if (simulation.state_hash() != header.simulation_hash ||
        SnapshotAccess::controller(staging).state_hash() !=
            header.controller_hash ||
        staging.state_hash() != header.state_hash) {
        return SnapshotError::HashMismatch;
    }

    info.format_version = header.format_version;
    info.factory_kind = header.factory_kind;
    info.reserved = header.reserved0;
    info.input_schema_version = header.input_schema_version;
    info.output_schema_version = header.output_schema_version;
    info.world_width = header.world_width;
    info.world_height = header.world_height;
    info.cell_count = header.cell_count;
    info.factory_seed = header.factory_seed;
    info.config_seed = header.config_seed;
    info.tick_count = header.tick_count;
    info.simulation_hash = header.simulation_hash;
    info.controller_hash = header.controller_hash;
    info.state_hash = header.state_hash;
    return SnapshotError::None;
}

// ---------------------------------------------------------------------------
// Header writing.
// ---------------------------------------------------------------------------

std::uint32_t write_header(const SimulationSession& session,
                           std::uint64_t total_size,
                           std::uint32_t cell_count,
                           std::array<std::uint8_t, kHeaderSize>& header) {
    const World& world =
        SnapshotAccess::world(SnapshotAccess::simulation(session));
    const Config& config = SnapshotAccess::config(session);
    const NeuralController& controller = SnapshotAccess::controller(session);
    const std::uint32_t world_size = kWorldFixedSize + cell_count;
    put_u32(header.data(), 0, kMagicV2);
    put_u16(header.data(), 4, static_cast<std::uint16_t>(kFormatVersion));
    put_u16(header.data(), 6, static_cast<std::uint16_t>(kHeaderSize));
    put_u32(header.data(), 8, 0);
    put_u64(header.data(), 12, total_size);
    put_u32(header.data(), 20, world_size);
    put_u32(header.data(), 24, kItemSectionSize);
    put_u32(header.data(), 28, kSimulationSectionSize);
    put_u32(header.data(), 32, kControllerSectionSize);
    put_u32(header.data(), 36, world.width());
    put_u32(header.data(), 40, world.height());
    put_u32(header.data(), 44, cell_count);
    put_u32(header.data(), 48, 2);
    put_u32(header.data(), 52, 2);
    put_u16(header.data(), 56, 0);
    put_u8(header.data(), 58,
           static_cast<std::uint8_t>(config.log_level));
    put_u8(header.data(), 59, 0);
    put_u64(header.data(), 60, SnapshotAccess::factory_seed(controller));
    put_u64(header.data(), 68, config.seed);
    put_u64(header.data(), 76,
            SnapshotAccess::tick_count(SnapshotAccess::simulation(session)));
    put_u64(header.data(), 84, session.simulation_hash());
    put_u64(header.data(), 92, session.controller_hash());
    put_u64(header.data(), 100, session.state_hash());
    for (std::size_t i = 0; i < 16; ++i) {
        header[108 + i] = 0;
    }
    Crc32IsoHdlc header_crc;
    header_crc.update_bytes(header.data(), kHeaderSize - 4);
    put_u32(header.data(), 124, header_crc.value());
    return header_crc.value();
}

// ---------------------------------------------------------------------------
// Snapshot v3 container (Phase 1.2.4.1). Payload sections are bounds/CRC
// checked only; WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER parsing is deferred.
// ---------------------------------------------------------------------------

struct V3HeaderFields {
    std::uint32_t magic = 0;
    std::uint16_t format_version = 0;
    std::uint16_t header_size = 0;
    std::uint32_t flags = 0;
    std::uint64_t total_size = 0;
    std::uint16_t section_count = 0;
    std::uint16_t reserved0 = 0;
    std::uint64_t directory_offset = 0;
    std::uint64_t directory_size = 0;
    std::uint32_t input_schema_version = 0;
    std::uint32_t output_schema_version = 0;
    std::uint16_t factory_kind = 0;
    std::uint8_t log_level = 0;
    std::uint8_t reserved1 = 0;
    std::uint64_t factory_seed = 0;
    std::uint64_t config_seed = 0;
    std::uint64_t tick_count = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
    std::uint32_t world_width = 0;
    std::uint32_t world_height = 0;
    std::uint32_t cell_count = 0;
    std::array<std::uint8_t, 12> reserved2{};
    std::uint32_t header_crc32 = 0;
};

struct V3DirectoryEntry {
    std::uint16_t section_id = 0;
    std::uint16_t flags = 0;
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
    std::uint32_t crc32 = 0;
    std::uint32_t reserved = 0;
};

V3HeaderFields parse_v3_header(const std::uint8_t* raw) noexcept {
    V3HeaderFields h{};
    h.magic = get_u32(raw + 0);
    h.format_version = get_u16(raw + 4);
    h.header_size = get_u16(raw + 6);
    h.flags = get_u32(raw + 8);
    h.total_size = get_u64(raw + 12);
    h.section_count = get_u16(raw + 20);
    h.reserved0 = get_u16(raw + 22);
    h.directory_offset = get_u64(raw + 24);
    h.directory_size = get_u64(raw + 32);
    h.input_schema_version = get_u32(raw + 40);
    h.output_schema_version = get_u32(raw + 44);
    h.factory_kind = get_u16(raw + 48);
    h.log_level = raw[50];
    h.reserved1 = raw[51];
    h.factory_seed = get_u64(raw + 52);
    h.config_seed = get_u64(raw + 60);
    h.tick_count = get_u64(raw + 68);
    h.simulation_hash = get_u64(raw + 76);
    h.controller_hash = get_u64(raw + 84);
    h.state_hash = get_u64(raw + 92);
    h.world_width = get_u32(raw + 100);
    h.world_height = get_u32(raw + 104);
    h.cell_count = get_u32(raw + 108);
    for (std::size_t i = 0; i < h.reserved2.size(); ++i) {
        h.reserved2[i] = raw[112 + i];
    }
    h.header_crc32 = get_u32(raw + 124);
    return h;
}

V3DirectoryEntry parse_v3_directory_entry(const std::uint8_t* raw) noexcept {
    V3DirectoryEntry e{};
    e.section_id = get_u16(raw + 0);
    e.flags = get_u16(raw + 2);
    e.offset = get_u64(raw + 4);
    e.size = get_u64(raw + 12);
    e.crc32 = get_u32(raw + 20);
    e.reserved = get_u32(raw + 24);
    return e;
}

SnapshotError validate_v3_header(const V3HeaderFields& h,
                                 std::uint64_t source_size) noexcept {
    if (h.magic == kMagicV1 || h.magic == kMagicV2) {
        return SnapshotError::UnsupportedVersion;
    }
    if (h.magic != kMagicV3) {
        return SnapshotError::InvalidMagic;
    }
    if (h.format_version != kV3FormatVersion ||
        h.header_size != kV3HeaderSize) {
        return SnapshotError::UnsupportedVersion;
    }
    if (h.flags != 0 || h.reserved0 != 0 || h.reserved1 != 0) {
        return SnapshotError::SchemaMismatch;
    }
    for (std::uint8_t byte : h.reserved2) {
        if (byte != 0) {
            return SnapshotError::SchemaMismatch;
        }
    }
    if (h.factory_kind > 1) {
        return SnapshotError::UnsupportedFactory;
    }
    if (h.log_level > static_cast<std::uint8_t>(LogLevel::Off) ||
        h.input_schema_version != 3 || h.output_schema_version != 3) {
        return SnapshotError::SchemaMismatch;
    }
    if (h.world_width == 0 || h.world_height == 0) {
        return SnapshotError::InvalidWorld;
    }
    const std::uint64_t cells =
        static_cast<std::uint64_t>(h.world_width) * h.world_height;
    if (cells == 0 || cells != h.cell_count || cells > kMaxWorldCells) {
        return SnapshotError::InvalidWorld;
    }
    if (h.section_count != 5 && h.section_count != 6) {
        return SnapshotError::SchemaMismatch;
    }
    const std::uint64_t directory_size =
        static_cast<std::uint64_t>(h.section_count) * kV3DirectoryEntrySize;
    if (h.directory_offset != kV3HeaderSize ||
        h.directory_size != directory_size) {
        return SnapshotError::SchemaMismatch;
    }
    const std::uint64_t fixed =
        h.section_count == 5 ? kV3NoFungiFixedSize : kV3WithFungiFixedSize;
    if (h.total_size != fixed + cells) {
        return SnapshotError::SchemaMismatch;
    }
    if (source_size != h.total_size) {
        return SnapshotError::SourceSizeMismatch;
    }
    return SnapshotError::None;
}

SnapshotError validate_v3_directory(
    const V3HeaderFields& h,
    const std::array<V3DirectoryEntry, 6>& entries) noexcept {
    static constexpr std::array<std::uint16_t, 5> kRequiredIds{
        kV3WorldId, kV3ItemsId, kV3PlantsId, kV3SimulationId, kV3ControllerId};
    const std::uint16_t count = h.section_count;
    const std::uint64_t cells = h.cell_count;
    const std::uint64_t header_end =
        kV3HeaderSize + static_cast<std::uint64_t>(count) * 28;
    const std::uint64_t footer_offset = h.total_size - kV3FooterSize;
    std::uint64_t expected_offset = header_end;
    for (std::uint16_t i = 0; i < count; ++i) {
        const V3DirectoryEntry& e = entries[i];
        if (e.flags != 0 || e.reserved != 0) {
            return SnapshotError::SchemaMismatch;
        }
        if (i < kRequiredIds.size()) {
            if (e.section_id != kRequiredIds[i]) {
                return SnapshotError::SchemaMismatch;
            }
        } else if (e.section_id != kV3FungiId || count != 6) {
            return SnapshotError::SchemaMismatch;
        }
        if (e.offset != expected_offset || e.size == 0 ||
            e.size > footer_offset - e.offset) {
            return SnapshotError::SchemaMismatch;
        }
        std::uint64_t expected_size = 0;
        switch (e.section_id) {
        case kV3WorldId:
            expected_size = static_cast<std::uint64_t>(kV3WorldFixedSize) + cells;
            break;
        case kV3ItemsId:
            expected_size = kV3ItemSectionSize;
            break;
        case kV3PlantsId:
            expected_size = kV3PlantSectionSize;
            break;
        case kV3SimulationId:
            expected_size = kV3SimulationSectionSize;
            break;
        case kV3ControllerId:
            expected_size = kV3ControllerSectionSize;
            break;
        case kV3FungiId:
            expected_size = kV3FungiSectionSize;
            break;
        default:
            return SnapshotError::SchemaMismatch;
        }
        if (e.size != expected_size) {
            return SnapshotError::SchemaMismatch;
        }
        expected_offset += e.size;
        if (expected_offset > footer_offset) {
            return SnapshotError::SchemaMismatch;
        }
    }
    if (expected_offset != footer_offset) {
        return SnapshotError::SchemaMismatch;
    }
    return SnapshotError::None;
}

SnapshotError validate_v3_container_layout(
    SnapshotSource& source, V3HeaderFields* out_header,
    std::array<V3DirectoryEntry, 6>* out_entries,
    SnapshotInfo& out_info) noexcept {
    if (source.read == nullptr || source.size == nullptr) {
        return SnapshotError::InvalidSource;
    }
    if (source.rewind == nullptr) {
        return SnapshotError::SourceNotSeekable;
    }
    std::uint64_t source_size = 0;
    if (!source.size(source.context, source_size)) {
        return SnapshotError::InvalidSource;
    }
    if (!source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }

    SourceReader reader(source, source_size);
    std::array<std::uint8_t, kV3HeaderSize> header_raw{};
    SnapshotError error = reader.read_raw(header_raw.data(), header_raw.size());
    if (error != SnapshotError::None) {
        return error;
    }
    Crc32IsoHdlc full_crc;
    full_crc.update_bytes(header_raw.data(), header_raw.size());
    const V3HeaderFields header = parse_v3_header(header_raw.data());
    error = validate_v3_header(header, source_size);
    if (error != SnapshotError::None) {
        return error;
    }
    Crc32IsoHdlc header_crc;
    header_crc.update_bytes(header_raw.data(), header_raw.size() - 4);
    if (header_crc.value() != header.header_crc32) {
        return SnapshotError::BadChecksum;
    }

    std::array<std::uint8_t, 6 * 28> directory_raw{};
    const std::size_t directory_size =
        static_cast<std::size_t>(header.directory_size);
    error = reader.read_raw(directory_raw.data(), directory_size);
    if (error != SnapshotError::None) {
        return error;
    }
    full_crc.update_bytes(directory_raw.data(), directory_size);
    std::array<V3DirectoryEntry, 6> entries{};
    for (std::uint16_t i = 0; i < header.section_count; ++i) {
        entries[i] = parse_v3_directory_entry(
            directory_raw.data() + static_cast<std::size_t>(i) * 28);
    }
    error = validate_v3_directory(header, entries);
    if (error != SnapshotError::None) {
        return error;
    }

    std::array<std::uint8_t, 256> chunk{};
    for (std::uint16_t i = 0; i < header.section_count; ++i) {
        const V3DirectoryEntry& e = entries[i];
        Crc32IsoHdlc section_crc;
        std::uint64_t remaining = e.size;
        while (remaining != 0) {
            const std::size_t amount = remaining < chunk.size()
                                           ? static_cast<std::size_t>(remaining)
                                           : chunk.size();
            error = reader.read_raw(chunk.data(), amount);
            if (error != SnapshotError::None) {
                return error;
            }
            section_crc.update_bytes(chunk.data(), amount);
            full_crc.update_bytes(chunk.data(), amount);
            remaining -= amount;
        }
        if (section_crc.value() != e.crc32) {
            return SnapshotError::BadChecksum;
        }
    }

    std::array<std::uint8_t, kV3FooterSize> footer_raw{};
    error = reader.read_raw(footer_raw.data(), footer_raw.size());
    if (error != SnapshotError::None) {
        return error;
    }
    if (reader.offset() != header.total_size ||
        get_u32(footer_raw.data()) != kFooterMagicV3 ||
        get_u32(footer_raw.data() + 4) != full_crc.value()) {
        return SnapshotError::BadChecksum;
    }

    if (out_header != nullptr) {
        *out_header = header;
    }
    if (out_entries != nullptr) {
        *out_entries = entries;
    }

    out_info = SnapshotInfo{};
    out_info.format_version = header.format_version;
    out_info.factory_kind = header.factory_kind;
    out_info.reserved = header.reserved0;
    out_info.input_schema_version = header.input_schema_version;
    out_info.output_schema_version = header.output_schema_version;
    out_info.world_width = header.world_width;
    out_info.world_height = header.world_height;
    out_info.cell_count = header.cell_count;
    out_info.factory_seed = header.factory_seed;
    out_info.config_seed = header.config_seed;
    out_info.tick_count = header.tick_count;
    out_info.simulation_hash = header.simulation_hash;
    out_info.controller_hash = header.controller_hash;
    out_info.state_hash = header.state_hash;
    return SnapshotError::None;
}

SnapshotError validate_v3_container(SnapshotSource& source,
                                    SnapshotInfo& out_info) noexcept {
    return validate_v3_container_layout(source, nullptr, nullptr, out_info);
}

} // namespace

namespace snapshot_v3_internal {

namespace {

SnapshotError validate_world_state_v3(const World& world) noexcept {
    const std::uint64_t width = world.width();
    const std::uint64_t height = world.height();
    const std::uint64_t cells64 = width * height;
    if (width == 0 || height == 0 || cells64 == 0 ||
        cells64 > kMaxWorldCells ||
        cells64 > std::numeric_limits<std::uint32_t>::max() ||
        world.cell_count() != cells64) {
        return SnapshotError::InvalidWorld;
    }
    const std::uint32_t cells = static_cast<std::uint32_t>(cells64);
    const std::vector<CellType>& cell_bytes = SnapshotAccess::cells(world);
    if (cell_bytes.size() != cells) {
        return SnapshotError::InvalidWorld;
    }
    for (const CellType cell : cell_bytes) {
        const std::uint8_t value = static_cast<std::uint8_t>(cell);
        if (value != static_cast<std::uint8_t>(CellType::Empty) &&
            value != static_cast<std::uint8_t>(CellType::Soil)) {
            return SnapshotError::InvalidWorld;
        }
    }

    const World::CellRect& cave = SnapshotAccess::start_cave(world);
    const std::int64_t cave_x1 =
        static_cast<std::int64_t>(cave.x) + cave.width;
    const std::int64_t cave_y1 =
        static_cast<std::int64_t>(cave.y) + cave.height;
    if (cave.x < 0 || cave.y < 0 || cave.width < 0 || cave.height < 0 ||
        cave_x1 > static_cast<std::int64_t>(width) ||
        cave_y1 > static_cast<std::int64_t>(height)) {
        return SnapshotError::InvalidWorld;
    }

    std::array<Body, kMaxBodies> active_bodies{};
    std::uint32_t active_count = 0;
    for (std::size_t slot = 0; slot < kV3BodySlotCount; ++slot) {
        const std::uint8_t state = SnapshotAccess::body_state(world, slot);
        const std::uint32_t generation =
            SnapshotAccess::body_generation(world, slot);
        const Body body = SnapshotAccess::body(world, slot);
        if (state > kWorldRetired) {
            return SnapshotError::InvalidWorld;
        }
        if (state == kWorldActive) {
            if (generation == 0 ||
                generation == std::numeric_limits<std::uint32_t>::max() ||
                body.width <= 0 || body.height <= 0 ||
                !body_in_bounds(body, static_cast<std::uint32_t>(width),
                                static_cast<std::uint32_t>(height))) {
                return SnapshotError::InvalidWorld;
            }
            for (std::uint32_t i = 0; i < active_count; ++i) {
                if (bodies_overlap(active_bodies[i], body)) {
                    return SnapshotError::InvalidWorld;
                }
            }
            for (std::int64_t y = body.y;
                 y < static_cast<std::int64_t>(body.y) + body.height; ++y) {
                for (std::int64_t x = body.x;
                     x < static_cast<std::int64_t>(body.x) + body.width;
                     ++x) {
                    if (!cell_is_empty(world, static_cast<int>(x),
                                       static_cast<int>(y))) {
                        return SnapshotError::InvalidWorld;
                    }
                }
            }
            active_bodies[active_count] = body;
            ++active_count;
        } else {
            if (!body_is_canonical(body)) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kWorldRetired &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kWorldFree &&
                generation == std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
        }
    }
    if (SnapshotAccess::active_bodies(world) != active_count) {
        return SnapshotError::InvalidWorld;
    }
    return SnapshotError::None;
}

} // namespace

std::uint64_t world_section_size_v3(std::uint32_t cell_count) noexcept {
    return static_cast<std::uint64_t>(kV3WorldFixedSize) + cell_count;
}

SnapshotError write_world_section_v3(const World& world,
                                     SnapshotSink& sink) noexcept {
    if (sink.write == nullptr) {
        return SnapshotError::InvalidArgument;
    }
    const SnapshotError validation = validate_world_state_v3(world);
    if (validation != SnapshotError::None) {
        return validation;
    }
    const std::vector<CellType>& cell_bytes = SnapshotAccess::cells(world);
    SnapshotWriter writer(sink);
    const World::CellRect& cave = SnapshotAccess::start_cave(world);
    if (!writer.write_i32(cave.x) || !writer.write_i32(cave.y) ||
        !writer.write_i32(cave.width) || !writer.write_i32(cave.height)) {
        return SnapshotError::IoError;
    }
    for (const CellType cell : cell_bytes) {
        if (!writer.write_u8(static_cast<std::uint8_t>(cell))) {
            return SnapshotError::IoError;
        }
    }
    for (std::size_t slot = 0; slot < kV3BodySlotCount; ++slot) {
        const Body body = SnapshotAccess::body(world, slot);
        if (!writer.write_u8(SnapshotAccess::body_state(world, slot)) ||
            !writer.write_u32(
                SnapshotAccess::body_generation(world, slot)) ||
            !writer.write_i32(body.x) || !writer.write_i32(body.y) ||
            !writer.write_i32(body.width) ||
            !writer.write_i32(body.height)) {
            return SnapshotError::IoError;
        }
    }
    if (!writer.write_u32(SnapshotAccess::active_bodies(world)) ||
        !writer.flush()) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

SnapshotError parse_world_section_v3(SnapshotSource& source,
                                     std::uint64_t section_size,
                                     std::uint32_t world_width,
                                     std::uint32_t world_height,
                                     std::uint32_t cell_count,
                                     World& out) noexcept {
    if (source.read == nullptr) {
        return SnapshotError::InvalidSource;
    }
    const std::uint64_t computed_cells =
        static_cast<std::uint64_t>(world_width) * world_height;
    if (world_width == 0 || world_height == 0 || computed_cells == 0 ||
        computed_cells > kMaxWorldCells ||
        computed_cells > std::numeric_limits<std::uint32_t>::max() ||
        computed_cells != cell_count) {
        return SnapshotError::InvalidWorld;
    }
    if (section_size !=
        static_cast<std::uint64_t>(kV3WorldFixedSize) + computed_cells) {
        return SnapshotError::SchemaMismatch;
    }
    try {
        SnapshotAccess::set_world_dims(out, world_width, world_height);
        SnapshotAccess::cells_mut(out).resize(cell_count);
    } catch (...) {
        return SnapshotError::IoError;
    }

    SourceReader reader(source, section_size);
    std::int32_t cave_x = 0;
    std::int32_t cave_y = 0;
    std::int32_t cave_width = 0;
    std::int32_t cave_height = 0;
    SnapshotError error = reader.read_i32(cave_x);
    if (error == SnapshotError::None) error = reader.read_i32(cave_y);
    if (error == SnapshotError::None) {
        error = reader.read_i32(cave_width);
    }
    if (error == SnapshotError::None) {
        error = reader.read_i32(cave_height);
    }
    if (error != SnapshotError::None) {
        return error;
    }
    const std::int64_t cave_x1 =
        static_cast<std::int64_t>(cave_x) + cave_width;
    const std::int64_t cave_y1 =
        static_cast<std::int64_t>(cave_y) + cave_height;
    if (cave_x < 0 || cave_y < 0 || cave_width < 0 || cave_height < 0 ||
        cave_x1 > static_cast<std::int64_t>(world_width) ||
        cave_y1 > static_cast<std::int64_t>(world_height)) {
        return SnapshotError::InvalidWorld;
    }
    World::CellRect& cave = SnapshotAccess::start_cave_mut(out);
    cave.x = cave_x;
    cave.y = cave_y;
    cave.width = cave_width;
    cave.height = cave_height;

    std::vector<CellType>& target_cells = SnapshotAccess::cells_mut(out);
    for (std::uint32_t index = 0; index < cell_count; ++index) {
        std::uint8_t value = 0;
        error = reader.read_u8(value);
        if (error != SnapshotError::None) {
            return error;
        }
        if (value != static_cast<std::uint8_t>(CellType::Empty) &&
            value != static_cast<std::uint8_t>(CellType::Soil)) {
            return SnapshotError::InvalidWorld;
        }
        target_cells[index] = static_cast<CellType>(value);
    }

    std::array<Body, kMaxBodies> active_bodies{};
    std::uint32_t active_count = 0;
    for (std::size_t slot = 0; slot < kV3BodySlotCount; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t generation = 0;
        Body body{};
        error = reader.read_u8(state);
        if (error == SnapshotError::None) {
            error = reader.read_u32(generation);
        }
        if (error == SnapshotError::None) error = reader.read_i32(body.x);
        if (error == SnapshotError::None) error = reader.read_i32(body.y);
        if (error == SnapshotError::None) {
            error = reader.read_i32(body.width);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(body.height);
        }
        if (error != SnapshotError::None) {
            return error;
        }
        if (state > kWorldRetired) {
            return SnapshotError::InvalidWorld;
        }
        if (state == kWorldActive) {
            if (generation == 0 ||
                generation == std::numeric_limits<std::uint32_t>::max() ||
                body.width <= 0 || body.height <= 0 ||
                !body_in_bounds(body, world_width, world_height)) {
                return SnapshotError::InvalidWorld;
            }
            for (std::uint32_t i = 0; i < active_count; ++i) {
                if (bodies_overlap(active_bodies[i], body)) {
                    return SnapshotError::InvalidWorld;
                }
            }
            for (std::int64_t y = body.y;
                 y < static_cast<std::int64_t>(body.y) + body.height; ++y) {
                for (std::int64_t x = body.x;
                     x < static_cast<std::int64_t>(body.x) + body.width;
                     ++x) {
                    if (!cell_is_empty(out, static_cast<int>(x),
                                       static_cast<int>(y))) {
                        return SnapshotError::InvalidWorld;
                    }
                }
            }
            active_bodies[active_count] = body;
            ++active_count;
        } else {
            if (!body_is_canonical(body)) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kWorldRetired &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kWorldFree &&
                generation == std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
        }
        SnapshotAccess::set_body_slot(out, slot, state, generation, body);
    }

    std::uint32_t active = 0;
    error = reader.read_u32(active);
    if (error != SnapshotError::None) {
        return error;
    }
    if (active != active_count || active > kMaxBodies) {
        return SnapshotError::InvalidWorld;
    }
    SnapshotAccess::active_bodies_mut(out) = active;
    if (reader.offset() != section_size) {
        return SnapshotError::SchemaMismatch;
    }
    return SnapshotError::None;
}

namespace {

SnapshotError validate_items_state_v3(const World& world) noexcept {
    const SnapshotError world_error = validate_world_state_v3(world);
    if (world_error != SnapshotError::None) {
        return world_error;
    }
    const std::int64_t width = world.width();
    const std::int64_t height = world.height();
    std::uint32_t active_count = 0;
    for (std::size_t slot = 0; slot < kV3ItemSlotCount; ++slot) {
        const std::uint8_t state = SnapshotAccess::item_state(world, slot);
        const std::uint32_t generation =
            SnapshotAccess::item_generation(world, slot);
        const Item item = SnapshotAccess::item(world, slot);
        const bool carried = SnapshotAccess::item_carried(world, slot);
        if (state > kItemRetired) {
            return SnapshotError::InvalidWorld;
        }
        if (state == kItemActive) {
            if (generation == 0 ||
                generation == std::numeric_limits<std::uint32_t>::max() ||
                item.id.slot != slot || item.id.generation != generation ||
                !item_value_is_valid(item.value)) {
                return SnapshotError::InvalidWorld;
            }
            if (item.x < 0 || item.y < 0 ||
                static_cast<std::int64_t>(item.x) >= width ||
                static_cast<std::int64_t>(item.y) >= height) {
                return SnapshotError::InvalidWorld;
            }
            if (!carried) {
                if (!cell_is_empty(world, item.x, item.y) ||
                    any_body_covers(world, item.x, item.y)) {
                    return SnapshotError::InvalidWorld;
                }
                for (std::size_t prior = 0; prior < slot; ++prior) {
                    if (SnapshotAccess::item_state(world, prior) !=
                            kItemActive ||
                        SnapshotAccess::item_carried(world, prior)) {
                        continue;
                    }
                    const Item other = SnapshotAccess::item(world, prior);
                    if (other.x == item.x && other.y == item.y) {
                        return SnapshotError::InvalidWorld;
                    }
                }
            }
            ++active_count;
        } else {
            if (!item_is_canonical(item) || carried) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kItemRetired &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kItemFree &&
                generation == std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
        }
    }
    if (SnapshotAccess::active_items(world) != active_count) {
        return SnapshotError::InvalidWorld;
    }
    return SnapshotError::None;
}

} // namespace

SnapshotError write_items_section_v3(const World& world,
                                     SnapshotSink& sink) noexcept {
    if (sink.write == nullptr) {
        return SnapshotError::InvalidArgument;
    }
    const SnapshotError validation = validate_items_state_v3(world);
    if (validation != SnapshotError::None) {
        return validation;
    }
    SnapshotWriter writer(sink);
    if (!writer.write_u32(SnapshotAccess::active_items(world))) {
        return SnapshotError::IoError;
    }
    for (std::size_t slot = 0; slot < kV3ItemSlotCount; ++slot) {
        const Item item = SnapshotAccess::item(world, slot);
        if (!writer.write_u8(SnapshotAccess::item_state(world, slot)) ||
            !writer.write_u32(
                SnapshotAccess::item_generation(world, slot)) ||
            !writer.write_u32(item.id.slot) ||
            !writer.write_u32(item.id.generation) ||
            !writer.write_u8(
                static_cast<std::uint8_t>(item.value.category)) ||
            !writer.write_u8(static_cast<std::uint8_t>(item.value.kind)) ||
            !writer.write_u16(item.value.quantity) ||
            !writer.write_i32(item.value.unit_mass) ||
            !writer.write_i32(item.value.unit_nutrition) ||
            !writer.write_u16(item.value.freshness) ||
            !writer.write_u16(item.value.decay_per_tick) ||
            !writer.write_i32(item.x) || !writer.write_i32(item.y) ||
            !writer.write_u8(
                SnapshotAccess::item_carried(world, slot) ? 1U : 0U)) {
            return SnapshotError::IoError;
        }
    }
    if (!writer.flush()) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

SnapshotError parse_items_section_v3(SnapshotSource& source,
                                     std::uint64_t section_size,
                                     World& out) noexcept {
    if (source.read == nullptr) {
        return SnapshotError::InvalidSource;
    }
    if (section_size != kV3ItemSectionSize) {
        return SnapshotError::SchemaMismatch;
    }
    const SnapshotError world_error = validate_world_state_v3(out);
    if (world_error != SnapshotError::None) {
        return world_error;
    }
    SourceReader reader(source, section_size);
    std::uint32_t active_items = 0;
    SnapshotError error = reader.read_u32(active_items);
    if (error != SnapshotError::None) {
        return error;
    }
    if (active_items > kMaxItems) {
        return SnapshotError::InvalidWorld;
    }
    std::uint32_t active_count = 0;
    for (std::size_t slot = 0; slot < kV3ItemSlotCount; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t generation = 0;
        Item item{};
        std::uint8_t category = 0;
        std::uint8_t kind = 0;
        std::uint16_t quantity = 0;
        std::int32_t unit_mass = 0;
        std::int32_t unit_nutrition = 0;
        std::uint16_t freshness = 0;
        std::uint16_t decay = 0;
        std::uint8_t carried = 0;
        error = reader.read_u8(state);
        if (error == SnapshotError::None) {
            error = reader.read_u32(generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(item.id.slot);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(item.id.generation);
        }
        if (error == SnapshotError::None) error = reader.read_u8(category);
        if (error == SnapshotError::None) error = reader.read_u8(kind);
        if (error == SnapshotError::None) error = reader.read_u16(quantity);
        if (error == SnapshotError::None) error = reader.read_i32(unit_mass);
        if (error == SnapshotError::None) {
            error = reader.read_i32(unit_nutrition);
        }
        if (error == SnapshotError::None) error = reader.read_u16(freshness);
        if (error == SnapshotError::None) error = reader.read_u16(decay);
        if (error == SnapshotError::None) error = reader.read_i32(item.x);
        if (error == SnapshotError::None) error = reader.read_i32(item.y);
        if (error == SnapshotError::None) error = reader.read_u8(carried);
        if (error != SnapshotError::None) {
            return error;
        }
        if (state > kItemRetired || carried > 1) {
            return SnapshotError::InvalidWorld;
        }
        item.value.category = static_cast<ItemCategory>(category);
        item.value.kind = static_cast<ItemKind>(kind);
        item.value.quantity = quantity;
        item.value.unit_mass = unit_mass;
        item.value.unit_nutrition = unit_nutrition;
        item.value.freshness = freshness;
        item.value.decay_per_tick = decay;
        const bool is_carried = carried != 0;
        const std::int64_t width = out.width();
        const std::int64_t height = out.height();
        if (state == kItemActive) {
            if (generation == 0 ||
                generation == std::numeric_limits<std::uint32_t>::max() ||
                item.id.slot != slot || item.id.generation != generation ||
                !item_value_is_valid(item.value)) {
                return SnapshotError::InvalidWorld;
            }
            if (item.x < 0 || item.y < 0 ||
                static_cast<std::int64_t>(item.x) >= width ||
                static_cast<std::int64_t>(item.y) >= height) {
                return SnapshotError::InvalidWorld;
            }
            if (!is_carried) {
                if (!cell_is_empty(out, item.x, item.y) ||
                    any_body_covers(out, item.x, item.y)) {
                    return SnapshotError::InvalidWorld;
                }
                for (std::size_t prior = 0; prior < slot; ++prior) {
                    if (SnapshotAccess::item_state(out, prior) !=
                            kItemActive ||
                        SnapshotAccess::item_carried(out, prior)) {
                        continue;
                    }
                    const Item other = SnapshotAccess::item(out, prior);
                    if (other.x == item.x && other.y == item.y) {
                        return SnapshotError::InvalidWorld;
                    }
                }
            }
            ++active_count;
        } else {
            if (!item_is_canonical(item) || is_carried) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kItemRetired &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
            if (state == kItemFree &&
                generation == std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
        }
        SnapshotAccess::set_item_slot(out, slot, state, generation, item,
                                      is_carried);
    }
    if (active_count != active_items) {
        return SnapshotError::InvalidWorld;
    }
    SnapshotAccess::active_items_mut(out) = active_items;
    if (reader.offset() != section_size) {
        return SnapshotError::SchemaMismatch;
    }
    return SnapshotError::None;
}

SnapshotError cross_validate_world_items_v3(const World& world) noexcept {
    std::uint32_t active_bodies = 0;
    for (std::size_t slot = 0; slot < kV3BodySlotCount; ++slot) {
        if (SnapshotAccess::body_state(world, slot) == kWorldActive) {
            ++active_bodies;
        }
    }
    std::uint32_t active_items = 0;
    for (std::size_t slot = 0; slot < kV3ItemSlotCount; ++slot) {
        if (SnapshotAccess::item_state(world, slot) == kItemActive) {
            const Item item = SnapshotAccess::item(world, slot);
            if (item.id.slot != slot ||
                item.id.generation !=
                    SnapshotAccess::item_generation(world, slot)) {
                return SnapshotError::InvalidWorld;
            }
            ++active_items;
        }
    }
    if (active_bodies != SnapshotAccess::active_bodies(world) ||
        active_items != SnapshotAccess::active_items(world)) {
        return SnapshotError::InvalidWorld;
    }
    return SnapshotError::None;
}

SnapshotError parse_world_items_sections_v3(
    SnapshotSource& source,
    std::uint64_t world_section_size,
    std::uint64_t items_section_size,
    std::uint32_t world_width,
    std::uint32_t world_height,
    std::uint32_t cell_count,
    World& out) noexcept {
    World staging;
    SnapshotError error = parse_world_section_v3(
        source, world_section_size, world_width, world_height, cell_count,
        staging);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_items_section_v3(source, items_section_size, staging);
    if (error != SnapshotError::None) {
        return error;
    }
    error = cross_validate_world_items_v3(staging);
    if (error != SnapshotError::None) {
        return error;
    }
    try {
        out = std::move(staging);
    } catch (...) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

namespace {

// Const placement preflight used by the PLANTS writer. Mirrors the placement
// portion of Simulation::rebuild_plant_overlay_scratch (base cell Empty, no
// body, no ground Item, no duplicate segment cell) without mutating the source
// World or its overlay scratch buffer.
bool plants_placement_is_valid_v3(
    const World& world,
    const std::array<Plant, nw::kMaxPlants>& slots) noexcept {
    const std::uint32_t cell_count =
        static_cast<std::uint32_t>(world.cell_count());
    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        const Plant& plant = slots[slot];
        if (plant.state != PlantState::Active) {
            continue;
        }
        for (std::uint8_t index = 0; index < plant.segment_count; ++index) {
            const std::uint32_t cell = plant.segments[index].cell_index;
            if (cell >= cell_count) {
                return false;
            }
            int x = 0;
            int y = 0;
            world.coords_of(cell, x, y);
            if (world.cell(x, y) != CellType::Empty ||
                world.body_at(x, y, nullptr) ||
                world.item_at(x, y, nullptr)) {
                return false;
            }
            for (std::uint32_t prior_slot = 0; prior_slot <= slot;
                 ++prior_slot) {
                const Plant& prior = slots[prior_slot];
                if (prior.state != PlantState::Active) {
                    continue;
                }
                const std::uint8_t limit =
                    prior_slot == slot ? index : prior.segment_count;
                for (std::uint8_t prior_index = 0; prior_index < limit;
                     ++prior_index) {
                    if (prior.segments[prior_index].cell_index == cell) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

} // namespace

SnapshotError validate_plants_state_v3(
    const Simulation& simulation) noexcept {
    if (!SnapshotAccess::plant_registry_is_valid(simulation)) {
        return SnapshotError::InvalidFlora;
    }
    if (!plants_placement_is_valid_v3(
            SnapshotAccess::world(simulation),
            SnapshotAccess::plant_slots(simulation))) {
        return SnapshotError::InvalidFlora;
    }
    return SnapshotError::None;
}

SnapshotError write_plants_section_v3(const Simulation& simulation,
                                      SnapshotSink& sink) noexcept {
    if (sink.write == nullptr) {
        return SnapshotError::InvalidArgument;
    }
    const SnapshotError validation = validate_plants_state_v3(simulation);
    if (validation != SnapshotError::None) {
        return validation;
    }
    SnapshotWriter writer(sink);
    if (!writer.write_u32(SnapshotAccess::active_plants(simulation))) {
        return SnapshotError::IoError;
    }
    const std::array<Plant, nw::kMaxPlants>& slots =
        SnapshotAccess::plant_slots(simulation);
    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        const Plant& plant = slots[slot];
        if (!writer.write_u8(static_cast<std::uint8_t>(plant.state)) ||
            !writer.write_u32(plant.generation) ||
            !writer.write_u8(plant.species) ||
            !writer.write_u8(plant.flags) ||
            !writer.write_u32(plant.age_ticks) ||
            !writer.write_i32(plant.biomass_milli) ||
            !writer.write_i32(plant.max_biomass_milli) ||
            !writer.write_u8(plant.segment_count)) {
            return SnapshotError::IoError;
        }
        for (std::uint32_t index = 0; index < nw::kMaxPlantSegments;
             ++index) {
            const PlantSegment& segment = plant.segments[index];
            if (!writer.write_u32(segment.cell_index) ||
                !writer.write_u8(static_cast<std::uint8_t>(segment.kind)) ||
                !writer.write_u8(segment.flags) ||
                !writer.write_u16(segment.remaining_tissue_milli)) {
                return SnapshotError::IoError;
            }
        }
    }
    if (!writer.flush()) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

namespace {

SnapshotError read_plants_slots_v3(SourceReader& reader,
                                   Simulation& out) noexcept {
    std::uint32_t active_plants = 0;
    SnapshotError error = reader.read_u32(active_plants);
    if (error != SnapshotError::None) {
        return error;
    }
    if (active_plants > nw::kMaxPlants) {
        return SnapshotError::InvalidFlora;
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t generation = 0;
        std::uint8_t species = 0;
        std::uint8_t flags = 0;
        std::uint32_t age_ticks = 0;
        std::int32_t biomass_milli = 0;
        std::int32_t max_biomass_milli = 0;
        std::uint8_t segment_count = 0;
        Plant plant{};
        error = reader.read_u8(state);
        if (error == SnapshotError::None) {
            error = reader.read_u32(generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u8(species);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u8(flags);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(age_ticks);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(biomass_milli);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(max_biomass_milli);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u8(segment_count);
        }
        if (error != SnapshotError::None) {
            return error;
        }
        plant.state = static_cast<PlantState>(state);
        plant.generation = generation;
        plant.species = species;
        plant.flags = flags;
        plant.age_ticks = age_ticks;
        plant.biomass_milli = biomass_milli;
        plant.max_biomass_milli = max_biomass_milli;
        plant.segment_count = segment_count;
        for (std::uint32_t index = 0; index < nw::kMaxPlantSegments;
             ++index) {
            std::uint32_t cell_index = 0;
            std::uint8_t kind = 0;
            std::uint8_t segment_flags = 0;
            std::uint16_t tissue = 0;
            error = reader.read_u32(cell_index);
            if (error == SnapshotError::None) {
                error = reader.read_u8(kind);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u8(segment_flags);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u16(tissue);
            }
            if (error != SnapshotError::None) {
                return error;
            }
            plant.segments[index] = PlantSegment{
                cell_index, static_cast<PlantSegmentKind>(kind),
                segment_flags, tissue};
        }
        SnapshotAccess::plant_slot_mut(out, slot) = plant;
    }
    SnapshotAccess::active_plants_mut(out) = active_plants;
    return SnapshotError::None;
}

} // namespace

SnapshotError parse_plants_section_v3(SnapshotSource& source,
                                      std::uint64_t section_size,
                                      Simulation& out) noexcept {
    if (source.read == nullptr) {
        return SnapshotError::InvalidSource;
    }
    if (section_size != kV3PlantSectionSize) {
        return SnapshotError::SchemaMismatch;
    }
    const SnapshotError world_error =
        validate_world_state_v3(SnapshotAccess::world(out));
    if (world_error != SnapshotError::None) {
        return world_error;
    }
    SourceReader reader(source, section_size);
    const SnapshotError read_error = read_plants_slots_v3(reader, out);
    if (read_error != SnapshotError::None) {
        return read_error;
    }
    if (!SnapshotAccess::plant_registry_is_valid(out)) {
        return SnapshotError::InvalidFlora;
    }
    if (!plants_placement_is_valid_v3(SnapshotAccess::world(out),
                                      SnapshotAccess::plant_slots(out))) {
        return SnapshotError::InvalidFlora;
    }
    if (reader.offset() != section_size) {
        return SnapshotError::SchemaMismatch;
    }
    return SnapshotError::None;
}

// PLANTS parse without tuning-dependent validation. Used by the full-prefix
// pipeline because the FloraTuning arrives later in the stream (SIMULATION),
// while the PLANTS bytes come first. Full plant validation is performed after
// SIMULATION parsing.
SnapshotError parse_plants_section_deferred_v3(SnapshotSource& source,
                                               std::uint64_t section_size,
                                               Simulation& out) noexcept {
    if (source.read == nullptr) {
        return SnapshotError::InvalidSource;
    }
    if (section_size != kV3PlantSectionSize) {
        return SnapshotError::SchemaMismatch;
    }
    const SnapshotError world_error =
        validate_world_state_v3(SnapshotAccess::world(out));
    if (world_error != SnapshotError::None) {
        return world_error;
    }
    SourceReader reader(source, section_size);
    const SnapshotError read_error = read_plants_slots_v3(reader, out);
    if (read_error != SnapshotError::None) {
        return read_error;
    }
    if (reader.offset() != section_size) {
        return SnapshotError::SchemaMismatch;
    }
    return SnapshotError::None;
}

SnapshotError rebuild_plant_overlay_v3(Simulation& simulation) noexcept {
    World& world = SnapshotAccess::world_mut(simulation);
    std::vector<std::uint16_t>& overlay = SnapshotAccess::overlay_mut(world);
    std::vector<std::uint16_t>& scratch =
        SnapshotAccess::overlay_scratch_mut(world);
    if (overlay.size() != world.cell_count() ||
        scratch.size() != world.cell_count()) {
        return SnapshotError::InvalidFlora;
    }
    if (!SnapshotAccess::rebuild_plant_overlay_scratch(simulation)) {
        return SnapshotError::InvalidFlora;
    }
    for (std::size_t i = 0; i < overlay.size(); ++i) {
        overlay[i] = scratch[i];
    }
    const std::array<Plant, nw::kMaxPlants>& slots =
        SnapshotAccess::plant_slots(simulation);
    for (std::size_t cell = 0; cell < overlay.size(); ++cell) {
        const std::uint16_t ref = overlay[cell];
        if (ref == 0xFFFFU) {
            continue;
        }
        if (ref > 0x00FFU) {
            return SnapshotError::InvalidFlora;
        }
        const std::uint32_t slot =
            static_cast<std::uint32_t>(ref) / nw::kMaxPlantSegments;
        const std::uint8_t index = static_cast<std::uint8_t>(
            static_cast<std::uint32_t>(ref) % nw::kMaxPlantSegments);
        if (slot >= nw::kMaxPlants) {
            return SnapshotError::InvalidFlora;
        }
        const Plant& plant = slots[slot];
        if (plant.state != PlantState::Active ||
            index >= plant.segment_count ||
            plant.segments[index].cell_index != cell) {
            return SnapshotError::InvalidFlora;
        }
    }
    return SnapshotError::None;
}

SnapshotError parse_world_items_plants_sections_v3(
    SnapshotSource& source,
    std::uint64_t world_section_size,
    std::uint64_t items_section_size,
    std::uint64_t plants_section_size,
    std::uint32_t world_width,
    std::uint32_t world_height,
    std::uint32_t cell_count,
    Simulation& out) noexcept {
    Simulation staging;
    World& staging_world = SnapshotAccess::world_mut(staging);
    SnapshotError error = parse_world_section_v3(
        source, world_section_size, world_width, world_height, cell_count,
        staging_world);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_items_section_v3(source, items_section_size, staging_world);
    if (error != SnapshotError::None) {
        return error;
    }
    error = cross_validate_world_items_v3(staging_world);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_plants_section_v3(source, plants_section_size, staging);
    if (error != SnapshotError::None) {
        return error;
    }
    error = rebuild_plant_overlay_v3(staging);
    if (error != SnapshotError::None) {
        return error;
    }
    try {
        out = std::move(staging);
    } catch (...) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

namespace {

// v3 cross-section ownership. Body ownership mirrors Snapshot v2; item
// ownership reuses the Core inventory-ownership validator (v3 has 256 item
// slots) and additionally rejects noncanonical empty inventory entries.
SnapshotError validate_ownership_v3(const Simulation& simulation) noexcept {
    const World& world = SnapshotAccess::world(simulation);
    std::array<std::uint8_t, kMaxBodies> owned_bodies{};
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        if (SnapshotAccess::organism_state(simulation, slot) !=
            kOrganismActive) {
            continue;
        }
        const Organism organism =
            SnapshotAccess::organism(simulation, slot);
        if (organism.body.slot >= kMaxBodies ||
            organism.body.generation == 0) {
            return SnapshotError::InvalidOrganism;
        }
        if (SnapshotAccess::body_state(world, organism.body.slot) !=
                kWorldActive ||
            SnapshotAccess::body_generation(world, organism.body.slot) !=
                organism.body.generation) {
            return SnapshotError::InvalidOrganism;
        }
        const Body body =
            SnapshotAccess::body(world, organism.body.slot);
        if (body.width != 3 || body.height != 3) {
            return SnapshotError::InvalidOrganism;
        }
        if (owned_bodies[organism.body.slot] != 0) {
            return SnapshotError::InvalidOrganism;
        }
        owned_bodies[organism.body.slot] = 1;

        for (const ItemId& id : organism.inventory.slots()) {
            if (item_id_canonical_empty(id)) {
                continue;
            }
            if (!id.is_valid() || id.slot >= kMaxItems ||
                id.generation == 0) {
                return SnapshotError::InvalidOrganism;
            }
        }
    }
    for (std::size_t slot = 0; slot < kBodySlotCount; ++slot) {
        if (SnapshotAccess::body_state(world, slot) == kWorldActive &&
            owned_bodies[slot] == 0) {
            return SnapshotError::InvalidOrganism;
        }
    }
    if (!SnapshotAccess::inventory_ownership_is_consistent(simulation)) {
        return SnapshotError::InvalidOrganism;
    }
    return SnapshotError::None;
}

SnapshotError validate_simulation_state_v3(
    const Simulation& simulation) noexcept {
    if (!physiology_tuning_is_valid(
            SnapshotAccess::simulation_tuning(simulation))) {
        return SnapshotError::InvalidOrganism;
    }
    if (!flora_tuning_is_valid(SnapshotAccess::flora_tuning(simulation))) {
        return SnapshotError::InvalidFlora;
    }
    if (!environment_tuning_is_valid(
            SnapshotAccess::environment_tuning(simulation))) {
        return SnapshotError::SchemaMismatch;
    }
    std::uint32_t active = 0;
    const std::uint32_t max_generation =
        std::numeric_limits<std::uint32_t>::max();
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        const std::uint8_t state =
            SnapshotAccess::organism_state(simulation, slot);
        const std::uint32_t generation =
            SnapshotAccess::organism_generation(simulation, slot);
        const Organism organism =
            SnapshotAccess::organism(simulation, slot);
        if (state > kOrganismRetired) {
            return SnapshotError::InvalidOrganism;
        }
        if (state == kOrganismActive) {
            if (generation == 0 || generation == max_generation ||
                organism.id.slot != slot ||
                organism.id.generation != generation ||
                organism.body.slot >= kMaxBodies ||
                organism.body.generation == 0 ||
                !organism.phys.alive ||
                !physiology_is_valid(organism.phys) ||
                !valid_move_dir(
                    static_cast<std::uint8_t>(organism.intent))) {
                return SnapshotError::InvalidOrganism;
            }
            ++active;
        } else {
            if (!organism_is_canonical(organism)) {
                return SnapshotError::InvalidOrganism;
            }
            if (state == kOrganismRetired &&
                generation != max_generation) {
                return SnapshotError::InvalidOrganism;
            }
            if (state == kOrganismFree &&
                generation == max_generation) {
                return SnapshotError::InvalidOrganism;
            }
        }
    }
    if (active != SnapshotAccess::active_organisms(simulation)) {
        return SnapshotError::InvalidOrganism;
    }
    return validate_ownership_v3(simulation);
}

} // namespace

SnapshotError write_simulation_section_v3(const Simulation& simulation,
                                          SnapshotSink& sink) noexcept {
    if (sink.write == nullptr) {
        return SnapshotError::InvalidArgument;
    }
    const SnapshotError validation =
        validate_simulation_state_v3(simulation);
    if (validation != SnapshotError::None) {
        return validation;
    }
    SnapshotWriter writer(sink);
    if (!writer.write_u64(SnapshotAccess::tick_count(simulation)) ||
        !writer.write_u64(SnapshotAccess::seed(simulation))) {
        return SnapshotError::IoError;
    }
    const PhysiologyTuning& tuning =
        SnapshotAccess::simulation_tuning(simulation);
    const std::array<std::int32_t, kTuningFieldCount> raw{{
        tuning.default_max_energy,
        tuning.default_max_health,
        tuning.initial_energy,
        tuning.initial_health,
        tuning.basal_cost_per_tick,
        tuning.starvation_damage_per_tick,
        tuning.regeneration_per_tick,
        tuning.move_cost_per_tick,
        tuning.max_fatigue,
        tuning.initial_fatigue,
        tuning.fatigue_per_move,
        tuning.fatigue_per_carried_mass,
        tuning.fatigue_recovery_per_tick,
        tuning.carry_cost_per_mass,
        tuning.eat_action_cost,
        tuning.base_carry_mass,
        tuning.pickup_action_cost,
        tuning.drop_action_cost,
        tuning.fatigue_cost_at_max,
        tuning.rest_energy_cost_per_tick,
        tuning.rest_recovery_per_tick,
    }};
    for (const std::int32_t value : raw) {
        if (!writer.write_i32(value)) {
            return SnapshotError::IoError;
        }
    }
    const FloraTuning& flora =
        SnapshotAccess::flora_tuning(simulation);
    if (!writer.write_i32(flora.bite_biomass_milli) ||
        !writer.write_i32(flora.seed_viability_loss_per_tick_milli) ||
        !writer.write_u16(flora.seed_germination_rate_q8) ||
        !writer.write_u8(flora.species_count) ||
        !writer.write_u8(flora.reserved)) {
        return SnapshotError::IoError;
    }
    for (const FloraSpeciesTuning& species : flora.species) {
        if (!writer.write_i32(species.max_biomass_milli) ||
            !writer.write_i32(species.max_segment_tissue_milli) ||
            !writer.write_i32(species.growth_rate_milli) ||
            !writer.write_i32(species.regen_rate_milli) ||
            !writer.write_i32(
                species.nutrition_per_1000_biomass_milli) ||
            !writer.write_u32(species.flags)) {
            return SnapshotError::IoError;
        }
    }
    const EnvironmentTuning& environment =
        SnapshotAccess::environment_tuning(simulation);
    if (!writer.write_u32(environment.day_cycle_ticks) ||
        !writer.write_i32(environment.temperature_base_milli) ||
        !writer.write_i32(environment.temperature_amplitude_milli) ||
        !writer.write_i32(environment.humidity_base_milli) ||
        !writer.write_i32(environment.humidity_amplitude_milli) ||
        !writer.write_u32(environment.precipitation_period_ticks) ||
        !writer.write_u16(environment.precipitation_intensity_milli) ||
        !writer.write_u16(environment.reserved)) {
        return SnapshotError::IoError;
    }
    if (!writer.write_u32(
            SnapshotAccess::active_organisms(simulation))) {
        return SnapshotError::IoError;
    }
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        const std::uint8_t state =
            SnapshotAccess::organism_state(simulation, slot);
        const Organism organism =
            SnapshotAccess::organism(simulation, slot);
        const std::uint32_t counter =
            state == kOrganismActive ? organism.uniform_attempt_counter : 0U;
        if (!writer.write_u8(state) ||
            !writer.write_u32(
                SnapshotAccess::organism_generation(simulation, slot)) ||
            !writer.write_u32(organism.id.slot) ||
            !writer.write_u32(organism.id.generation) ||
            !writer.write_u32(organism.body.slot) ||
            !writer.write_u32(organism.body.generation) ||
            !writer.write_i32(organism.phys.energy) ||
            !writer.write_i32(organism.phys.max_energy) ||
            !writer.write_i32(organism.phys.health) ||
            !writer.write_i32(organism.phys.max_health) ||
            !writer.write_i32(organism.phys.fatigue) ||
            !writer.write_i32(organism.phys.max_fatigue) ||
            !writer.write_u64(organism.phys.age_ticks) ||
            !writer.write_u8(organism.phys.alive ? 1U : 0U) ||
            !writer.write_u8(
                static_cast<std::uint8_t>(organism.intent))) {
            return SnapshotError::IoError;
        }
        for (const ItemId& item : organism.inventory.slots()) {
            if (!writer.write_u32(item.slot) ||
                !writer.write_u32(item.generation)) {
                return SnapshotError::IoError;
            }
        }
        if (!writer.write_u32(counter)) {
            return SnapshotError::IoError;
        }
    }
    if (!writer.flush()) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

SnapshotError parse_simulation_section_v3(SnapshotSource& source,
                                          std::uint64_t section_size,
                                          Simulation& out) noexcept {
    if (source.read == nullptr) {
        return SnapshotError::InvalidSource;
    }
    if (section_size != kV3SimulationSectionSize) {
        return SnapshotError::SchemaMismatch;
    }
    SourceReader reader(source, section_size);
    std::uint64_t tick = 0;
    std::uint64_t seed = 0;
    SnapshotError error = reader.read_u64(tick);
    if (error == SnapshotError::None) {
        error = reader.read_u64(seed);
    }
    if (error != SnapshotError::None) {
        return error;
    }

    PhysiologyTuning tuning{};
    std::array<std::int32_t, kTuningFieldCount> raw{};
    for (std::int32_t& value : raw) {
        error = reader.read_i32(value);
        if (error != SnapshotError::None) {
            return error;
        }
    }
    tuning.default_max_energy = raw[0];
    tuning.default_max_health = raw[1];
    tuning.initial_energy = raw[2];
    tuning.initial_health = raw[3];
    tuning.basal_cost_per_tick = raw[4];
    tuning.starvation_damage_per_tick = raw[5];
    tuning.regeneration_per_tick = raw[6];
    tuning.move_cost_per_tick = raw[7];
    tuning.max_fatigue = raw[8];
    tuning.initial_fatigue = raw[9];
    tuning.fatigue_per_move = raw[10];
    tuning.fatigue_per_carried_mass = raw[11];
    tuning.fatigue_recovery_per_tick = raw[12];
    tuning.carry_cost_per_mass = raw[13];
    tuning.eat_action_cost = raw[14];
    tuning.base_carry_mass = raw[15];
    tuning.pickup_action_cost = raw[16];
    tuning.drop_action_cost = raw[17];
    tuning.fatigue_cost_at_max = raw[18];
    tuning.rest_energy_cost_per_tick = raw[19];
    tuning.rest_recovery_per_tick = raw[20];
    if (!physiology_tuning_is_valid(tuning)) {
        return SnapshotError::InvalidOrganism;
    }

    FloraTuning flora{};
    error = reader.read_i32(flora.bite_biomass_milli);
    if (error == SnapshotError::None) {
        error = reader.read_i32(
            flora.seed_viability_loss_per_tick_milli);
    }
    if (error == SnapshotError::None) {
        error = reader.read_u16(flora.seed_germination_rate_q8);
    }
    if (error == SnapshotError::None) {
        error = reader.read_u8(flora.species_count);
    }
    if (error == SnapshotError::None) {
        error = reader.read_u8(flora.reserved);
    }
    if (error != SnapshotError::None) {
        return error;
    }
    for (FloraSpeciesTuning& species : flora.species) {
        error = reader.read_i32(species.max_biomass_milli);
        if (error == SnapshotError::None) {
            error = reader.read_i32(species.max_segment_tissue_milli);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(species.growth_rate_milli);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(species.regen_rate_milli);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(
                species.nutrition_per_1000_biomass_milli);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(species.flags);
        }
        if (error != SnapshotError::None) {
            return error;
        }
    }
    if (!flora_tuning_is_valid(flora)) {
        return SnapshotError::InvalidFlora;
    }

    EnvironmentTuning environment{};
    error = reader.read_u32(environment.day_cycle_ticks);
    if (error == SnapshotError::None) {
        error = reader.read_i32(environment.temperature_base_milli);
    }
    if (error == SnapshotError::None) {
        error = reader.read_i32(environment.temperature_amplitude_milli);
    }
    if (error == SnapshotError::None) {
        error = reader.read_i32(environment.humidity_base_milli);
    }
    if (error == SnapshotError::None) {
        error = reader.read_i32(environment.humidity_amplitude_milli);
    }
    if (error == SnapshotError::None) {
        error = reader.read_u32(environment.precipitation_period_ticks);
    }
    if (error == SnapshotError::None) {
        error = reader.read_u16(
            environment.precipitation_intensity_milli);
    }
    if (error == SnapshotError::None) {
        error = reader.read_u16(environment.reserved);
    }
    if (error != SnapshotError::None) {
        return error;
    }
    if (!environment_tuning_is_valid(environment)) {
        return SnapshotError::SchemaMismatch;
    }

    std::uint32_t active = 0;
    error = reader.read_u32(active);
    if (error != SnapshotError::None) {
        return error;
    }
    if (active > kMaxOrganisms) {
        return SnapshotError::InvalidOrganism;
    }

    const World& world = SnapshotAccess::world(out);
    std::uint32_t active_count = 0;
    const std::uint32_t max_generation =
        std::numeric_limits<std::uint32_t>::max();
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        std::uint8_t state = 0;
        std::uint32_t generation = 0;
        Organism organism{};
        error = reader.read_u8(state);
        if (error == SnapshotError::None) {
            error = reader.read_u32(generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.id.slot);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.id.generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.body.slot);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.body.generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.energy);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.max_energy);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.health);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.max_health);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.fatigue);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(organism.phys.max_fatigue);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u64(organism.phys.age_ticks);
        }
        std::uint8_t alive = 0;
        if (error == SnapshotError::None) {
            error = reader.read_u8(alive);
        }
        std::uint8_t intent = 0;
        if (error == SnapshotError::None) {
            error = reader.read_u8(intent);
        }
        if (error != SnapshotError::None) {
            return error;
        }
        if (alive > 1 || !valid_move_dir(intent)) {
            return SnapshotError::InvalidOrganism;
        }
        organism.phys.alive = alive != 0;
        organism.intent = static_cast<MoveDir>(intent);
        for (std::size_t index = 0;
             index < organism.inventory.capacity(); ++index) {
            ItemId id{};
            error = reader.read_u32(id.slot);
            if (error == SnapshotError::None) {
                error = reader.read_u32(id.generation);
            }
            if (error != SnapshotError::None) {
                return error;
            }
            SnapshotAccess::set_inventory_slot(organism.inventory,
                                               index, id);
        }
        std::uint32_t counter = 0;
        error = reader.read_u32(counter);
        if (error != SnapshotError::None) {
            return error;
        }
        organism.uniform_attempt_counter = counter;

        if (state > kOrganismRetired) {
            return SnapshotError::InvalidOrganism;
        }
        if (state == kOrganismActive) {
            if (generation == 0 || generation == max_generation ||
                organism.id.slot != slot ||
                organism.id.generation != generation ||
                organism.body.slot >= kMaxBodies ||
                organism.body.generation == 0 ||
                !organism.phys.alive ||
                !physiology_is_valid(organism.phys)) {
                return SnapshotError::InvalidOrganism;
            }
            if (SnapshotAccess::body_state(world, organism.body.slot) !=
                    kWorldActive ||
                SnapshotAccess::body_generation(
                    world, organism.body.slot) !=
                    organism.body.generation) {
                return SnapshotError::InvalidOrganism;
            }
            const Body body =
                SnapshotAccess::body(world, organism.body.slot);
            if (body.width != 3 || body.height != 3) {
                return SnapshotError::InvalidOrganism;
            }
            ++active_count;
        } else {
            if (!organism_is_canonical(organism)) {
                return SnapshotError::InvalidOrganism;
            }
            if (state == kOrganismRetired &&
                generation != max_generation) {
                return SnapshotError::InvalidOrganism;
            }
            if (state == kOrganismFree &&
                generation == max_generation) {
                return SnapshotError::InvalidOrganism;
            }
        }
        SnapshotAccess::set_organism_slot(out, slot, state, generation,
                                          organism);
    }
    if (active != active_count) {
        return SnapshotError::InvalidOrganism;
    }
    if (reader.offset() != section_size) {
        return SnapshotError::SchemaMismatch;
    }

    SnapshotAccess::simulation_tuning_mut(out) = tuning;
    SnapshotAccess::flora_tuning_mut(out) = flora;
    SnapshotAccess::environment_tuning_mut(out) = environment;
    SnapshotAccess::seed_mut(out) = seed;
    SnapshotAccess::tick_count_mut(out) = tick;
    SnapshotAccess::active_organisms_mut(out) = active;
    return SnapshotError::None;
}

namespace {

// Owner-approved stable factory identities: 0 = schema-3 default, 1 =
// schema-2 historical default. Anything else is unsupported.
std::uint8_t controller_factory_kind_v3(NetworkFactoryFn build) noexcept {
    if (build == &build_default_network) {
        return 0U;
    }
    if (build == &build_default_network_schema2) {
        return 1U;
    }
    return 0xFFU;
}

} // namespace

SnapshotError validate_controller_state_v3(
    const NeuralController& controller) noexcept {
    if (controller_factory_kind_v3(
            SnapshotAccess::factory_build(controller)) > 1U) {
        return SnapshotError::UnsupportedFactory;
    }
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        const std::uint8_t state =
            SnapshotAccess::controller_state(controller, slot);
        const OrganismId organism =
            SnapshotAccess::controller_organism(controller, slot);
        const Network& network =
            SnapshotAccess::controller_network(controller, slot);
        if (state > kControllerFailed) {
            return SnapshotError::InvalidBinding;
        }
        if (state == kControllerEmpty) {
            if (organism.slot != 0 || organism.generation != 0) {
                return SnapshotError::InvalidBinding;
            }
            if (SnapshotAccess::active_neurons(network) != 0 ||
                SnapshotAccess::active_synapses(network) != 0 ||
                SnapshotAccess::topology_revision(network) != 0 ||
                SnapshotAccess::input_schema(network) != 1 ||
                SnapshotAccess::output_schema(network) != 1) {
                return SnapshotError::InvalidNetwork;
            }
        } else {
            if (organism.slot != slot || organism.generation == 0) {
                return SnapshotError::InvalidBinding;
            }
            if (state == kControllerFailed) {
                if (SnapshotAccess::active_neurons(network) != 0 ||
                    SnapshotAccess::active_synapses(network) != 0 ||
                    SnapshotAccess::topology_revision(network) != 0 ||
                    SnapshotAccess::input_schema(network) != 1 ||
                    SnapshotAccess::output_schema(network) != 1) {
                    return SnapshotError::InvalidNetwork;
                }
            } else {
                if ((SnapshotAccess::input_schema(network) != 2 ||
                     SnapshotAccess::output_schema(network) != 2) &&
                    (SnapshotAccess::input_schema(network) != 3 ||
                     SnapshotAccess::output_schema(network) != 3)) {
                    return SnapshotError::InvalidNetwork;
                }
            }
        }
        if (!network.validate().ok()) {
            return SnapshotError::InvalidNetwork;
        }
        for (const Neuron& neuron : SnapshotAccess::neurons(network)) {
            if (neuron.id.slot == kInvalidNetworkSlot &&
                !empty_neuron_is_canonical(neuron)) {
                return SnapshotError::InvalidNetwork;
            }
        }
        for (const Synapse& synapse : SnapshotAccess::synapses(network)) {
            if (synapse.id.slot == kInvalidNetworkSlot &&
                !empty_synapse_is_canonical(synapse)) {
                return SnapshotError::InvalidNetwork;
            }
        }
    }
    return SnapshotError::None;
}

SnapshotError write_controller_section_v3(
    const NeuralController& controller, SnapshotSink& sink) noexcept {
    if (sink.write == nullptr) {
        return SnapshotError::InvalidArgument;
    }
    const SnapshotError validation =
        validate_controller_state_v3(controller);
    if (validation != SnapshotError::None) {
        return validation;
    }
    SnapshotWriter writer(sink);
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        const Network& network =
            SnapshotAccess::controller_network(controller, slot);
        const OrganismId organism =
            SnapshotAccess::controller_organism(controller, slot);
        if (!writer.write_u8(
                SnapshotAccess::controller_state(controller, slot)) ||
            !writer.write_u32(organism.slot) ||
            !writer.write_u32(organism.generation) ||
            !writer.write_u16(SnapshotAccess::active_neurons(network)) ||
            !writer.write_u16(SnapshotAccess::active_synapses(network)) ||
            !writer.write_u64(
                SnapshotAccess::topology_revision(network)) ||
            !writer.write_u32(SnapshotAccess::input_schema(network)) ||
            !writer.write_u32(SnapshotAccess::output_schema(network))) {
            return SnapshotError::IoError;
        }
        for (const Neuron& neuron : SnapshotAccess::neurons(network)) {
            if (!writer.write_u16(neuron.id.slot) ||
                !writer.write_u16(neuron.id.generation) ||
                !writer.write_i16(neuron.bias_q8_8) ||
                !writer.write_i16(neuron.output_q8_8) ||
                !writer.write_u8(
                    static_cast<std::uint8_t>(neuron.kind)) ||
                !writer.write_u8(
                    static_cast<std::uint8_t>(neuron.activation)) ||
                !writer.write_u8(neuron.channel) ||
                !writer.write_u8(neuron.flags)) {
                return SnapshotError::IoError;
            }
        }
        for (const Synapse& synapse :
             SnapshotAccess::synapses(network)) {
            if (!writer.write_u16(synapse.id.slot) ||
                !writer.write_u16(synapse.id.generation) ||
                !writer.write_u16(synapse.from.slot) ||
                !writer.write_u16(synapse.from.generation) ||
                !writer.write_u16(synapse.to.slot) ||
                !writer.write_u16(synapse.to.generation) ||
                !writer.write_i16(synapse.weight_q8_8) ||
                !writer.write_u8(synapse.flags) ||
                !writer.write_u8(synapse.reserved)) {
                return SnapshotError::IoError;
            }
        }
    }
    if (!writer.flush()) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

SnapshotError parse_controller_section_v3(
    SnapshotSource& source, std::uint64_t section_size,
    std::uint16_t factory_kind, std::uint64_t factory_seed,
    NeuralController& out) noexcept {
    if (source.read == nullptr) {
        return SnapshotError::InvalidSource;
    }
    if (section_size != kV3ControllerSectionSize) {
        return SnapshotError::SchemaMismatch;
    }
    if (factory_kind > 1U) {
        return SnapshotError::UnsupportedFactory;
    }
    SnapshotAccess::set_factory(
        out,
        factory_kind == 0U ? &build_default_network
                           : &build_default_network_schema2,
        factory_seed);
    SourceReader reader(source, section_size);
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        std::uint8_t state = 0;
        OrganismId organism{};
        std::uint16_t active_neurons = 0;
        std::uint16_t active_synapses = 0;
        std::uint64_t revision = 0;
        std::uint32_t input_schema = 0;
        std::uint32_t output_schema = 0;
        SnapshotError error = reader.read_u8(state);
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.slot);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(organism.generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u16(active_neurons);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u16(active_synapses);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u64(revision);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(input_schema);
        }
        if (error == SnapshotError::None) {
            error = reader.read_u32(output_schema);
        }
        if (error != SnapshotError::None) {
            return error;
        }

        std::array<Neuron, kMaxNeuronsPerNetwork> neurons{};
        for (Neuron& neuron : neurons) {
            std::uint16_t id_slot = 0;
            std::uint16_t id_generation = 0;
            std::uint8_t kind = 0;
            std::uint8_t activation = 0;
            error = reader.read_u16(id_slot);
            if (error == SnapshotError::None) {
                error = reader.read_u16(id_generation);
            }
            if (error == SnapshotError::None) {
                error = reader.read_i16(neuron.bias_q8_8);
            }
            if (error == SnapshotError::None) {
                error = reader.read_i16(neuron.output_q8_8);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u8(kind);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u8(activation);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u8(neuron.channel);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u8(neuron.flags);
            }
            if (error != SnapshotError::None) {
                return error;
            }
            neuron.id.slot = id_slot;
            neuron.id.generation = id_generation;
            neuron.kind = static_cast<NeuronKind>(kind);
            neuron.activation = static_cast<Activation>(activation);
        }

        std::array<Synapse, kMaxSynapsesPerNetwork> synapses{};
        for (Synapse& synapse : synapses) {
            std::uint16_t id_slot = 0;
            std::uint16_t id_generation = 0;
            std::uint8_t flags = 0;
            error = reader.read_u16(id_slot);
            if (error == SnapshotError::None) {
                error = reader.read_u16(id_generation);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u16(synapse.from.slot);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u16(synapse.from.generation);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u16(synapse.to.slot);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u16(synapse.to.generation);
            }
            if (error == SnapshotError::None) {
                error = reader.read_i16(synapse.weight_q8_8);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u8(flags);
            }
            if (error == SnapshotError::None) {
                error = reader.read_u8(synapse.reserved);
            }
            if (error != SnapshotError::None) {
                return error;
            }
            synapse.id.slot = id_slot;
            synapse.id.generation = id_generation;
            synapse.flags = flags;
        }

        Network& network =
            SnapshotAccess::controller_network_mut(out, slot);
        SnapshotAccess::set_network_fields_v3(
            network, neurons, synapses, active_neurons, active_synapses,
            revision, input_schema, output_schema);
        SnapshotAccess::set_controller_slot(out, slot, state, organism);
    }
    if (reader.offset() != section_size) {
        return SnapshotError::SchemaMismatch;
    }
    return validate_controller_state_v3(out);
}

SnapshotError parse_world_items_plants_simulation_sections_v3(
    SnapshotSource& source,
    std::uint64_t world_section_size,
    std::uint64_t items_section_size,
    std::uint64_t plants_section_size,
    std::uint64_t simulation_section_size,
    std::uint32_t world_width,
    std::uint32_t world_height,
    std::uint32_t cell_count,
    Simulation& out) noexcept {
    Simulation staging;
    World& staging_world = SnapshotAccess::world_mut(staging);
    SnapshotError error = parse_world_section_v3(
        source, world_section_size, world_width, world_height, cell_count,
        staging_world);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_items_section_v3(source, items_section_size, staging_world);
    if (error != SnapshotError::None) {
        return error;
    }
    error = cross_validate_world_items_v3(staging_world);
    if (error != SnapshotError::None) {
        return error;
    }
    // PLANTS bytes precede SIMULATION in the stream. Parse them without
    // tuning-dependent validation; the FloraTuning arrives with SIMULATION.
    error = parse_plants_section_deferred_v3(
        source, plants_section_size, staging);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_simulation_section_v3(
        source, simulation_section_size, staging);
    if (error != SnapshotError::None) {
        return error;
    }
    error = validate_ownership_v3(staging);
    if (error != SnapshotError::None) {
        return error;
    }
    // Full Plant validation against the restored tuning.
    error = validate_plants_state_v3(staging);
    if (error != SnapshotError::None) {
        return error;
    }
    error = rebuild_plant_overlay_v3(staging);
    if (error != SnapshotError::None) {
        return error;
    }
    try {
        out = std::move(staging);
    } catch (...) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

namespace {

struct CrcOnlyContext {
    Crc32IsoHdlc crc{};
    std::uint64_t bytes = 0;
};

bool crc_only_write(void* context, const void* data,
                    std::size_t size) noexcept {
    auto* ctx = static_cast<CrcOnlyContext*>(context);
    ctx->crc.update_bytes(static_cast<const std::uint8_t*>(data), size);
    ctx->bytes += size;
    return true;
}

struct ForwardContext {
    SnapshotSink* base = nullptr;
    Crc32IsoHdlc crc{};
    std::uint64_t bytes = 0;
};

bool forward_write(void* context, const void* data,
                   std::size_t size) noexcept {
    auto* ctx = static_cast<ForwardContext*>(context);
    ctx->crc.update_bytes(static_cast<const std::uint8_t*>(data), size);
    ctx->bytes += size;
    return ctx->base->write(ctx->base->context, data, size);
}

} // namespace

SnapshotError write_full_v3_container(const SimulationSession& session,
                                      SnapshotSink& sink) noexcept {
    if (sink.write == nullptr) {
        return SnapshotError::InvalidArgument;
    }
    if (!SnapshotAccess::initialized(session)) {
        return SnapshotError::InvalidSession;
    }
    const Simulation& simulation = SnapshotAccess::simulation(session);
    const World& world = SnapshotAccess::world(simulation);
    const NeuralController& controller =
        SnapshotAccess::controller(session);
    const Config& config = SnapshotAccess::config(session);
    const std::uint64_t cell_count64 = world.cell_count();
    if (world.width() == 0 || world.height() == 0 ||
        cell_count64 !=
            static_cast<std::uint64_t>(world.width()) * world.height() ||
        cell_count64 > kMaxWorldCells) {
        return SnapshotError::InvalidWorld;
    }
    const std::uint32_t cell_count =
        static_cast<std::uint32_t>(cell_count64);
    if (SnapshotAccess::seed(simulation) != config.seed) {
        return SnapshotError::SchemaMismatch;
    }
    if (!same_tuning(
            SnapshotAccess::session_tuning(session),
            SnapshotAccess::simulation_tuning(simulation))) {
        return SnapshotError::SchemaMismatch;
    }
    const std::uint8_t factory_kind =
        controller_factory_kind_v3(
            SnapshotAccess::factory_build(controller));
    if (factory_kind > 1U) {
        return SnapshotError::UnsupportedFactory;
    }
    const std::uint8_t log_level =
        static_cast<std::uint8_t>(config.log_level);
    if (log_level > static_cast<std::uint8_t>(LogLevel::Off)) {
        return SnapshotError::SchemaMismatch;
    }

    const std::uint64_t world_size =
        static_cast<std::uint64_t>(kV3WorldFixedSize) + cell_count;
    const std::uint64_t items_size = kV3ItemSectionSize;
    const std::uint64_t plants_size = kV3PlantSectionSize;
    const std::uint64_t simulation_size = kV3SimulationSectionSize;
    const std::uint64_t controller_size = kV3ControllerSectionSize;
    constexpr std::uint16_t kSectionCount = 5;
    const std::uint64_t directory_size =
        static_cast<std::uint64_t>(kSectionCount) * kV3DirectoryEntrySize;
    const std::uint64_t header_end = kV3HeaderSize + directory_size;
    const std::uint64_t total_size =
        header_end + world_size + items_size + plants_size +
        simulation_size + controller_size + kV3FooterSize;

    auto crc_section = [](auto writer, std::uint64_t expected,
                          std::uint32_t& out_crc) -> SnapshotError {
        CrcOnlyContext context{};
        SnapshotSink sink_api{};
        sink_api.context = &context;
        sink_api.write = &crc_only_write;
        const SnapshotError error = writer(sink_api);
        if (error != SnapshotError::None) {
            return error;
        }
        if (context.bytes != expected) {
            return SnapshotError::SchemaMismatch;
        }
        out_crc = context.crc.value();
        return SnapshotError::None;
    };

    std::uint32_t crc_world = 0;
    std::uint32_t crc_items = 0;
    std::uint32_t crc_plants = 0;
    std::uint32_t crc_simulation = 0;
    std::uint32_t crc_controller = 0;
    SnapshotError error = crc_section(
        [&](SnapshotSink& s) {
            return write_world_section_v3(world, s);
        },
        world_size, crc_world);
    if (error == SnapshotError::None) {
        error = crc_section(
            [&](SnapshotSink& s) {
                return write_items_section_v3(world, s);
            },
            items_size, crc_items);
    }
    if (error == SnapshotError::None) {
        error = crc_section(
            [&](SnapshotSink& s) {
                return write_plants_section_v3(simulation, s);
            },
            plants_size, crc_plants);
    }
    if (error == SnapshotError::None) {
        error = crc_section(
            [&](SnapshotSink& s) {
                return write_simulation_section_v3(simulation, s);
            },
            simulation_size, crc_simulation);
    }
    if (error == SnapshotError::None) {
        error = crc_section(
            [&](SnapshotSink& s) {
                return write_controller_section_v3(controller, s);
            },
            controller_size, crc_controller);
    }
    if (error != SnapshotError::None) {
        return error;
    }

    std::array<std::uint8_t, kV3HeaderSize> header{};
    put_u32(header.data(), 0, kMagicV3);
    put_u16(header.data(), 4,
            static_cast<std::uint16_t>(kV3FormatVersion));
    put_u16(header.data(), 6, static_cast<std::uint16_t>(kV3HeaderSize));
    put_u32(header.data(), 8, 0);
    put_u64(header.data(), 12, total_size);
    put_u16(header.data(), 20, kSectionCount);
    put_u16(header.data(), 22, 0);
    put_u64(header.data(), 24, kV3HeaderSize);
    put_u64(header.data(), 32, directory_size);
    put_u32(header.data(), 40, 3);
    put_u32(header.data(), 44, 3);
    put_u16(header.data(), 48, factory_kind);
    put_u8(header.data(), 50, log_level);
    put_u8(header.data(), 51, 0);
    put_u64(header.data(), 52,
            SnapshotAccess::factory_seed(controller));
    put_u64(header.data(), 60, SnapshotAccess::seed(simulation));
    put_u64(header.data(), 68,
            SnapshotAccess::tick_count(simulation));
    put_u64(header.data(), 76,
            SnapshotAccess::simulation_hash_v3(simulation));
    put_u64(header.data(), 84,
            SnapshotAccess::controller_hash_v3(controller));
    put_u64(header.data(), 92,
            SnapshotAccess::session_hash_v3(session));
    put_u32(header.data(), 100, world.width());
    put_u32(header.data(), 104, world.height());
    put_u32(header.data(), 108, cell_count);
    for (std::size_t i = 112; i < 124; ++i) {
        header[i] = 0;
    }
    Crc32IsoHdlc header_crc;
    header_crc.update_bytes(header.data(), kV3HeaderSize - 4);
    put_u32(header.data(), 124, header_crc.value());

    std::array<std::uint8_t, 6 * kV3DirectoryEntrySize> directory{};
    const std::array<std::uint16_t, kSectionCount> ids{
        kV3WorldId, kV3ItemsId, kV3PlantsId, kV3SimulationId,
        kV3ControllerId};
    const std::array<std::uint64_t, kSectionCount> sizes{
        world_size, items_size, plants_size, simulation_size,
        controller_size};
    const std::array<std::uint32_t, kSectionCount> crcs{
        crc_world, crc_items, crc_plants, crc_simulation, crc_controller};
    std::uint64_t offset = header_end;
    for (std::uint16_t i = 0; i < kSectionCount; ++i) {
        const std::size_t entry =
            static_cast<std::size_t>(i) * kV3DirectoryEntrySize;
        put_u16(directory.data(), entry, ids[i]);
        put_u16(directory.data(), entry + 2, 0);
        put_u64(directory.data(), entry + 4, offset);
        put_u64(directory.data(), entry + 12, sizes[i]);
        put_u32(directory.data(), entry + 20, crcs[i]);
        put_u32(directory.data(), entry + 24, 0);
        offset += sizes[i];
    }

    ForwardContext forward{};
    forward.base = &sink;
    SnapshotSink forward_sink{};
    forward_sink.context = &forward;
    forward_sink.write = &forward_write;
    if (!forward_sink.write(forward_sink.context, header.data(),
                            header.size())) {
        return SnapshotError::IoError;
    }
    if (!forward_sink.write(forward_sink.context, directory.data(),
                            static_cast<std::size_t>(directory_size))) {
        return SnapshotError::IoError;
    }
    error = write_world_section_v3(world, forward_sink);
    if (error == SnapshotError::None) {
        error = write_items_section_v3(world, forward_sink);
    }
    if (error == SnapshotError::None) {
        error = write_plants_section_v3(simulation, forward_sink);
    }
    if (error == SnapshotError::None) {
        error = write_simulation_section_v3(simulation, forward_sink);
    }
    if (error == SnapshotError::None) {
        error = write_controller_section_v3(controller, forward_sink);
    }
    if (error != SnapshotError::None) {
        return error;
    }
    std::array<std::uint8_t, kV3FooterSize> footer{};
    put_u32(footer.data(), 0, kFooterMagicV3);
    put_u32(footer.data(), 4, forward.crc.value());
    if (!sink.write(sink.context, footer.data(), footer.size())) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

SnapshotError restore_full_v3(SnapshotSource& source,
                              SimulationSession& out) noexcept {
    V3HeaderFields header{};
    std::array<V3DirectoryEntry, 6> entries{};
    SnapshotInfo info{};
    SnapshotError error =
        validate_v3_container_layout(source, &header, &entries, info);
    if (error != SnapshotError::None) {
        return error;
    }
    if (header.section_count != 5) {
        // FUNGI payload is not implemented in this phase; reject rather than
        // silently accept and ignore it.
        return SnapshotError::SchemaMismatch;
    }
    std::unique_ptr<SimulationSession> staging(
        new (std::nothrow) SimulationSession());
    if (!staging) {
        return SnapshotError::IoError;
    }
    if (!source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }
    SourceReader reader(source, header.total_size);
    std::array<std::uint8_t, kV3HeaderSize> header_raw{};
    error = reader.read_raw(header_raw.data(), header_raw.size());
    if (error != SnapshotError::None) {
        return error;
    }
    std::array<std::uint8_t, 6 * kV3DirectoryEntrySize> directory_raw{};
    error = reader.read_raw(
        directory_raw.data(),
        static_cast<std::size_t>(header.directory_size));
    if (error != SnapshotError::None) {
        return error;
    }

    Simulation& simulation = SnapshotAccess::simulation_mut(*staging);
    World& world = SnapshotAccess::world_mut(simulation);
    Config& config = SnapshotAccess::config_mut(*staging);
    config.seed = header.config_seed;
    config.log_level = static_cast<LogLevel>(header.log_level);
    config.world_width = header.world_width;
    config.world_height = header.world_height;

    error = parse_world_section_v3(
        source, entries[0].size, header.world_width, header.world_height,
        header.cell_count, world);
    if (error == SnapshotError::None) {
        error = parse_items_section_v3(source, entries[1].size, world);
    }
    if (error == SnapshotError::None) {
        error = cross_validate_world_items_v3(world);
    }
    if (error == SnapshotError::None) {
        error = parse_plants_section_deferred_v3(
            source, entries[2].size, simulation);
    }
    if (error == SnapshotError::None) {
        error = parse_simulation_section_v3(
            source, entries[3].size, simulation);
    }
    NeuralController& controller =
        SnapshotAccess::controller_mut(*staging);
    if (error == SnapshotError::None) {
        error = parse_controller_section_v3(
            source, entries[4].size, header.factory_kind,
            header.factory_seed, controller);
    }
    if (error == SnapshotError::None) {
        error = validate_controller_state_v3(controller);
    }
    if (error == SnapshotError::None) {
        error = validate_ownership_v3(simulation);
    }
    if (error == SnapshotError::None) {
        error = validate_plants_state_v3(simulation);
    }
    if (error == SnapshotError::None) {
        error = rebuild_plant_overlay_v3(simulation);
    }
    if (error != SnapshotError::None) {
        return error;
    }

    std::array<std::uint8_t, kV3FooterSize> footer_raw{};
    SourceReader footer_reader(source, kV3FooterSize);
    error = footer_reader.read_raw(footer_raw.data(), footer_raw.size());
    if (error != SnapshotError::None) {
        return error;
    }
    if (get_u32(footer_raw.data()) != kFooterMagicV3) {
        return SnapshotError::BadChecksum;
    }

    if (header.world_width != world.width() ||
        header.world_height != world.height() ||
        header.cell_count != world.cell_count()) {
        return SnapshotError::SchemaMismatch;
    }
    if (SnapshotAccess::seed(simulation) != header.config_seed ||
        SnapshotAccess::tick_count(simulation) != header.tick_count) {
        return SnapshotError::SchemaMismatch;
    }
    if (SnapshotAccess::factory_seed(controller) != header.factory_seed ||
        controller_factory_kind_v3(
            SnapshotAccess::factory_build(controller)) !=
            header.factory_kind) {
        return SnapshotError::SchemaMismatch;
    }
    SnapshotAccess::session_tuning_mut(*staging) =
        SnapshotAccess::simulation_tuning(simulation);
    SnapshotAccess::set_initialized(*staging, true);

    if (SnapshotAccess::simulation_hash_v3(simulation) !=
        header.simulation_hash) {
        return SnapshotError::HashMismatch;
    }
    if (SnapshotAccess::controller_hash_v3(controller) !=
        header.controller_hash) {
        return SnapshotError::HashMismatch;
    }
    if (SnapshotAccess::session_hash_v3(*staging) != header.state_hash) {
        return SnapshotError::HashMismatch;
    }

    SnapshotAccess::swap_sessions(out, *staging);
    return SnapshotError::None;
}

std::uint64_t simulation_state_hash_v3(
    const Simulation& simulation) noexcept {
    return SnapshotAccess::simulation_hash_v3(simulation);
}

std::uint64_t controller_state_hash_v3(
    const NeuralController& controller) noexcept {
    return SnapshotAccess::controller_hash_v3(controller);
}

std::uint64_t session_state_hash_v3(
    const SimulationSession& session) noexcept {
    return SnapshotAccess::session_hash_v3(session);
}

} // namespace snapshot_v3_internal

SnapshotError snapshot_measure_v2(const SimulationSession& session,
                                  std::uint64_t& out_size) noexcept {
    SnapshotError error = SnapshotError::None;
    if (!session_preconditions(session, error)) {
        return error;
    }
    std::uint64_t size = 0;
    if (!snapshot_size(session, size)) {
        return SnapshotError::InvalidWorld;
    }
    out_size = size;
    return SnapshotError::None;
}

SnapshotError snapshot_measure_v3(const SimulationSession& session,
                                  std::uint64_t& out_size) noexcept {
    if (!SnapshotAccess::initialized(session)) {
        return SnapshotError::InvalidSession;
    }
    const World& world =
        SnapshotAccess::world(SnapshotAccess::simulation(session));
    const std::uint64_t cells =
        static_cast<std::uint64_t>(world.width()) * world.height();
    if (world.width() == 0 || world.height() == 0 ||
        world.cell_count() != cells || cells == 0 ||
        cells > kMaxWorldCells ||
        cells > std::numeric_limits<std::uint32_t>::max()) {
        return SnapshotError::InvalidWorld;
    }
    out_size = kV3NoFungiFixedSize + cells;
    return SnapshotError::None;
}

SnapshotError snapshot_write_v2(const SimulationSession& session,
                                SnapshotSink& sink) noexcept {
    SnapshotError error = SnapshotError::None;
    if (!session_preconditions(session, error)) {
        return error;
    }
    if (sink.write == nullptr) {
        return SnapshotError::InvalidArgument;
    }
    std::uint64_t total_size = 0;
    if (!snapshot_size(session, total_size)) {
        return SnapshotError::InvalidWorld;
    }
    const World& world =
        SnapshotAccess::world(SnapshotAccess::simulation(session));
    const std::uint32_t cell_count =
        static_cast<std::uint32_t>(world.cell_count());

    std::array<std::uint8_t, kHeaderSize> header{};
    (void)write_header(session, total_size, cell_count, header);

    SnapshotWriter writer(sink);
    if (!writer.write_bytes(header.data(), header.size()) ||
        !write_world(writer, world) ||
        !write_items(writer, world) ||
        !write_simulation(writer, SnapshotAccess::simulation(session)) ||
        !write_controller(writer, SnapshotAccess::controller(session)) ||
        !writer.write_footer(writer.footer_crc())) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

SnapshotError snapshot_validate_v2(SnapshotSource& source,
                                   SnapshotInfo& out_info) noexcept {
    std::unique_ptr<SimulationSession> staging(
        new (std::nothrow) SimulationSession());
    if (!staging) {
        return SnapshotError::IoError;
    }
    SnapshotInfo info{};
    const SnapshotError error = parse_into(*staging, source, info);
    if (error != SnapshotError::None) {
        return error;
    }
    if (!source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }
    out_info = info;
    return SnapshotError::None;
}

SnapshotError snapshot_validate_v3(SnapshotSource& source,
                                   SnapshotInfo& out_info) noexcept {
    SnapshotInfo info{};
    const SnapshotError error = validate_v3_container(source, info);
    if (error != SnapshotError::None) {
        return error;
    }
    if (!source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }
    out_info = info;
    return SnapshotError::None;
}

SnapshotError snapshot_restore_v2(SnapshotSource& source,
                                SimulationSession& out_session) noexcept {
    std::unique_ptr<SimulationSession> staging(
        new (std::nothrow) SimulationSession());
    if (!staging) {
        return SnapshotError::IoError;
    }
    SnapshotInfo info{};
    const SnapshotError error = parse_into(*staging, source, info);
    if (error != SnapshotError::None) {
        return error;
    }
    SnapshotAccess::swap_sessions(out_session, *staging);
    return SnapshotError::None;
}


} // namespace nw
