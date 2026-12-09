#include "neuralworld/snapshot.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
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

struct SnapshotAccess {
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

    static const World& world(const Simulation& simulation) {
        return simulation.world_;
    }
    static const World::CellRect& start_cave(const World& world) {
        return world.start_cave_;
    }
    static const std::vector<CellType>& cells(const World& world) {
        return world.cells_;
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

    static std::uint8_t organism_state(const Simulation& simulation,
                                        std::size_t slot) {
        return static_cast<std::uint8_t>(
            simulation.organism_slots_[slot].state);
    }
    static std::uint32_t organism_generation(const Simulation& simulation,
                                              std::size_t slot) {
        return simulation.organism_slots_[slot].generation;
    }
    static Organism organism(const Simulation& simulation,
                             std::size_t slot) {
        return simulation.organism_slots_[slot].organism;
    }
    static std::uint32_t active_organisms(const Simulation& simulation) {
        return simulation.active_organisms_;
    }
    static const PhysiologyTuning& simulation_tuning(
        const Simulation& simulation) {
        return simulation.tuning_;
    }
    static std::uint64_t tick_count(const Simulation& simulation) {
        return simulation.tick_count_;
    }

    static bool default_factory(const NeuralController& controller) {
        return controller.factory_.build == &build_default_network;
    }
    static std::uint64_t factory_seed(const NeuralController& controller) {
        return controller.factory_.seed;
    }
    static std::uint8_t controller_state(const NeuralController& controller,
                                         std::size_t slot) {
        return static_cast<std::uint8_t>(
            controller.slots_[slot].state);
    }
    static OrganismId controller_organism(const NeuralController& controller,
                                           std::size_t slot) {
        return controller.slots_[slot].organism;
    }
    static const Network& controller_network(const NeuralController& controller,
                                              std::size_t slot) {
        return controller.slots_[slot].network;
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
    static void set_initialized(SimulationSession& session, bool value) {
        session.initialized_ = value;
    }

    static World& world_mut(Simulation& simulation) {
        return simulation.world_;
    }
    static World::CellRect& start_cave_mut(World& world) {
        return world.start_cave_;
    }
    static std::vector<CellType>& cells_mut(World& world) {
        return world.cells_;
    }
    static World::BodySlot& body_slot_mut(World& world, std::size_t slot) {
        return world.body_slots_[slot];
    }
    static std::uint32_t& active_bodies_mut(World& world) {
        return world.active_bodies_;
    }

    static Simulation::OrganismSlot& organism_slot_mut(
        Simulation& simulation, std::size_t slot) {
        return simulation.organism_slots_[slot];
    }
    static std::uint32_t& active_organisms_mut(Simulation& simulation) {
        return simulation.active_organisms_;
    }
    static PhysiologyTuning& simulation_tuning_mut(Simulation& simulation) {
        return simulation.tuning_;
    }
    static std::uint64_t& tick_count_mut(Simulation& simulation) {
        return simulation.tick_count_;
    }

    static NetworkFactory& factory_mut(NeuralController& controller) {
        return controller.factory_;
    }
    static NeuralController::NetworkSlot& controller_slot_mut(
        NeuralController& controller, std::size_t slot) {
        return controller.slots_[slot];
    }

    static std::array<Neuron, kMaxNeuronsPerNetwork>& neurons_mut(
        Network& network) {
        return network.neurons_;
    }
    static std::array<Synapse, kMaxSynapsesPerNetwork>& synapses_mut(
        Network& network) {
        return network.synapses_;
    }
    static std::uint16_t& active_neurons_mut(Network& network) {
        return network.active_neurons_;
    }
    static std::uint16_t& active_synapses_mut(Network& network) {
        return network.active_synapses_;
    }
    static std::uint64_t& topology_revision_mut(Network& network) {
        return network.topology_revision_;
    }
    static std::uint32_t& input_schema_mut(Network& network) {
        return network.input_schema_version_;
    }
    static std::uint32_t& output_schema_mut(Network& network) {
        return network.output_schema_version_;
    }

    static void set_body_slot(World& world, std::size_t slot, std::uint8_t state,
                              std::uint32_t generation, const Body& body) {
        World::BodySlot& target = world.body_slots_[slot];
        target.state = static_cast<World::SlotState>(state);
        target.generation = generation;
        target.body = body;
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

    static void set_controller_slot(NeuralController& controller,
                                    std::size_t slot, std::uint8_t state,
                                    OrganismId organism) {
        NeuralController::NetworkSlot& target = controller.slots_[slot];
        target.state = static_cast<NeuralController::SlotState>(state);
        target.organism = organism;
    }

    static void set_network_fields(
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

    static void set_network_for_slot(
        NeuralController& controller, std::size_t slot,
        const std::array<Neuron, kMaxNeuronsPerNetwork>& neurons,
        const std::array<Synapse, kMaxSynapsesPerNetwork>& synapses,
        std::uint16_t active_neurons, std::uint16_t active_synapses,
        std::uint64_t topology_revision, std::uint32_t input_schema,
        std::uint32_t output_schema) {
        set_network_fields(controller.slots_[slot].network, neurons, synapses,
                           active_neurons, active_synapses, topology_revision,
                           input_schema, output_schema);
    }
};

namespace {

constexpr std::size_t kHeaderSize = 108;
constexpr std::uint32_t kFormatVersion = 1;
constexpr std::uint32_t kWorldFixedSize = 1364;
constexpr std::uint32_t kSimulationSectionSize = 1548;
constexpr std::uint32_t kControllerSectionSize = 123808;
constexpr std::size_t kWorldBodySlotCount = kMaxBodies;
constexpr std::size_t kOrganismSlotCount = kMaxOrganisms;
constexpr std::size_t kControllerSlotCount = kMaxOrganisms;

constexpr std::uint32_t kMagic = 0x3553574EU; // "NWS5" little-endian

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

bool stage04_2_snapshot_compatible(const SimulationSession& session) {
    const PhysiologyTuning& tuning =
        SnapshotAccess::session_tuning(session);
    const PhysiologyTuning& defaults = kDefaultPhysiologyTuning;
    if (tuning.max_fatigue != defaults.max_fatigue ||
        tuning.initial_fatigue != defaults.initial_fatigue ||
        tuning.fatigue_per_move != defaults.fatigue_per_move ||
        tuning.fatigue_per_carried_mass !=
            defaults.fatigue_per_carried_mass ||
        tuning.fatigue_recovery_per_tick !=
            defaults.fatigue_recovery_per_tick ||
        tuning.carry_cost_per_mass != defaults.carry_cost_per_mass ||
        tuning.eat_action_cost != defaults.eat_action_cost ||
        tuning.base_carry_mass != defaults.base_carry_mass ||
        tuning.pickup_action_cost != defaults.pickup_action_cost ||
        tuning.drop_action_cost != defaults.drop_action_cost ||
        tuning.fatigue_cost_at_max != defaults.fatigue_cost_at_max ||
        tuning.rest_energy_cost_per_tick !=
            defaults.rest_energy_cost_per_tick ||
        tuning.rest_recovery_per_tick != defaults.rest_recovery_per_tick) {
        return false;
    }
    const NeuralController& controller = SnapshotAccess::controller(session);
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        const Network& network =
            SnapshotAccess::controller_network(controller, slot);
        if (SnapshotAccess::input_schema(network) != 1 ||
            SnapshotAccess::output_schema(network) != 1) {
            return false;
        }
        const auto& neurons = SnapshotAccess::neurons(network);
        for (std::size_t neuron_slot = 64; neuron_slot < neurons.size();
             ++neuron_slot) {
            if (neurons[neuron_slot].id.slot != kInvalidNetworkSlot) {
                return false;
            }
        }
    }
    const Simulation& simulation = SnapshotAccess::simulation(session);
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        if (SnapshotAccess::organism_state(simulation, slot) != 1U) {
            continue;
        }
        const Organism organism =
            SnapshotAccess::organism(simulation, slot);
        if (!organism.inventory.empty() ||
            organism.phys.fatigue != tuning.initial_fatigue ||
            organism.phys.max_fatigue != tuning.max_fatigue) {
            return false;
        }
    }
    return true;
}

void put_u16(std::array<std::uint8_t, kHeaderSize>& bytes, std::size_t offset,
             std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}

void put_u32(std::array<std::uint8_t, kHeaderSize>& bytes, std::size_t offset,
             std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

void put_u64(std::array<std::uint8_t, kHeaderSize>& bytes, std::size_t offset,
             std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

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

    std::uint32_t footer_crc() const noexcept {
        return footer_crc_.value();
    }

private:
    SnapshotSink& sink_;
    std::array<std::uint8_t, 256> buffer_{};
    std::size_t used_ = 0;
    bool failed_ = false;
    Crc32IsoHdlc footer_crc_{};
};

bool preconditions(const SimulationSession& session, SnapshotError& error) {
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
    const World& world = SnapshotAccess::world(
        SnapshotAccess::simulation(session));
    const std::uint64_t expected_cells =
        static_cast<std::uint64_t>(world.width()) * world.height();
    if (world.width() == 0 || world.height() == 0 ||
        world.cell_count() != expected_cells ||
        world.cell_count() > kMaxWorldCells ||
        world.cell_count() > std::numeric_limits<std::uint32_t>::max()) {
        error = SnapshotError::InvalidWorld;
        return false;
    }
    return true;
}

bool snapshot_size(const SimulationSession& session, std::uint64_t& out) {
    const World& world =
        SnapshotAccess::world(SnapshotAccess::simulation(session));
    const std::uint64_t cell_count = world.cell_count();
    const std::uint64_t world_size = kWorldFixedSize + cell_count;
    const std::uint64_t total = kHeaderSize + world_size +
                                kSimulationSectionSize +
                                kControllerSectionSize + 4;
    if (world_size > std::numeric_limits<std::uint32_t>::max() ||
        total > std::numeric_limits<std::uint64_t>::max()) {
        return false;
    }
    out = total;
    return true;
}

bool write_world(SnapshotWriter& writer, const World& world) {
    const World::CellRect& cave = SnapshotAccess::start_cave(world);
    if (!writer.write_i32(cave.x) || !writer.write_i32(cave.y) ||
        !writer.write_i32(cave.width) || !writer.write_i32(cave.height)) {
        return false;
    }
    const auto& cells = SnapshotAccess::cells(world);
    for (const CellType cell : cells) {
        if (!writer.write_u8(static_cast<std::uint8_t>(cell))) {
            return false;
        }
    }
    for (std::size_t slot = 0; slot < kWorldBodySlotCount; ++slot) {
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

bool write_simulation(SnapshotWriter& writer,
                      const Simulation& simulation) {
    if (!writer.write_u64(SnapshotAccess::tick_count(simulation))) {
        return false;
    }
    const PhysiologyTuning& tuning =
        SnapshotAccess::simulation_tuning(simulation);
    if (!writer.write_i32(tuning.default_max_energy) ||
        !writer.write_i32(tuning.default_max_health) ||
        !writer.write_i32(tuning.initial_energy) ||
        !writer.write_i32(tuning.initial_health) ||
        !writer.write_i32(tuning.basal_cost_per_tick) ||
        !writer.write_i32(tuning.starvation_damage_per_tick) ||
        !writer.write_i32(tuning.regeneration_per_tick) ||
        !writer.write_i32(tuning.move_cost_per_tick) ||
        !writer.write_u32(
            SnapshotAccess::active_organisms(simulation))) {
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
            !writer.write_u64(organism.phys.age_ticks) ||
            !writer.write_u8(organism.phys.alive ? 1U : 0U) ||
            !writer.write_u8(static_cast<std::uint8_t>(organism.intent))) {
            return false;
        }
    }
    return true;
}

bool write_controller(SnapshotWriter& writer,
                      const NeuralController& controller) {
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        const Network& network =
            SnapshotAccess::controller_network(controller, slot);
        if (!writer.write_u8(
                SnapshotAccess::controller_state(controller, slot))) {
            return false;
        }
        const OrganismId id =
            SnapshotAccess::controller_organism(controller, slot);
        if (!writer.write_u32(id.slot) || !writer.write_u32(id.generation) ||
            !writer.write_u16(SnapshotAccess::active_neurons(network)) ||
            !writer.write_u16(SnapshotAccess::active_synapses(network)) ||
            !writer.write_u64(SnapshotAccess::topology_revision(network)) ||
            !writer.write_u32(SnapshotAccess::input_schema(network)) ||
            !writer.write_u32(SnapshotAccess::output_schema(network))) {
            return false;
        }
        const auto& snapshot_neurons = SnapshotAccess::neurons(network);
        for (std::size_t neuron_slot = 0; neuron_slot < 64; ++neuron_slot) {
            const Neuron& neuron = snapshot_neurons[neuron_slot];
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


constexpr std::uint8_t kWorldFree = 0;
constexpr std::uint8_t kWorldActive = 1;
constexpr std::uint8_t kWorldRetired = 2;

constexpr std::uint8_t kOrganismFree = 0;
constexpr std::uint8_t kOrganismActive = 1;
constexpr std::uint8_t kOrganismRetired = 2;

constexpr std::uint8_t kControllerEmpty = 0;
constexpr std::uint8_t kControllerBound = 1;
constexpr std::uint8_t kControllerFailed = 2;

struct HeaderFields {
    std::uint32_t magic = 0;
    std::uint16_t format_version = 0;
    std::uint16_t header_size = 0;
    std::uint32_t flags = 0;
    std::uint64_t total_size = 0;
    std::uint32_t world_section_size = 0;
    std::uint32_t simulation_section_size = 0;
    std::uint32_t controller_section_size = 0;
    std::uint32_t world_width = 0;
    std::uint32_t world_height = 0;
    std::uint32_t cell_count = 0;
    std::uint32_t input_schema_version = 0;
    std::uint32_t output_schema_version = 0;
    std::uint16_t factory_kind = 0;
    std::uint16_t reserved = 0;
    std::uint64_t factory_seed = 0;
    std::uint64_t config_seed = 0;
    std::uint64_t tick_count = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
    std::uint32_t header_crc32 = 0;
};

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
    h.simulation_section_size = get_u32(raw + 24);
    h.controller_section_size = get_u32(raw + 28);
    h.world_width = get_u32(raw + 32);
    h.world_height = get_u32(raw + 36);
    h.cell_count = get_u32(raw + 40);
    h.input_schema_version = get_u32(raw + 44);
    h.output_schema_version = get_u32(raw + 48);
    h.factory_kind = get_u16(raw + 52);
    h.reserved = get_u16(raw + 54);
    h.factory_seed = get_u64(raw + 56);
    h.config_seed = get_u64(raw + 64);
    h.tick_count = get_u64(raw + 72);
    h.simulation_hash = get_u64(raw + 80);
    h.controller_hash = get_u64(raw + 88);
    h.state_hash = get_u64(raw + 96);
    h.header_crc32 = get_u32(raw + 104);
    return h;
}

SnapshotError validate_header_fields(const HeaderFields& h,
                                     std::uint64_t source_size) noexcept {
    if (h.magic != kMagic) {
        return SnapshotError::InvalidMagic;
    }
    if (h.format_version != kFormatVersion || h.header_size != kHeaderSize ||
        h.flags != 0) {
        return SnapshotError::UnsupportedVersion;
    }
    if (h.reserved != 0) {
        return SnapshotError::SchemaMismatch;
    }
    if (h.factory_kind != 0) {
        return SnapshotError::UnsupportedFactory;
    }
    if (h.input_schema_version != 1 || h.output_schema_version != 1) {
        return SnapshotError::SchemaMismatch;
    }
    if (h.world_width == 0 || h.world_height == 0) {
        return SnapshotError::InvalidWorld;
    }
    const std::uint64_t cells =
        static_cast<std::uint64_t>(h.world_width) * h.world_height;
    if (cells != h.cell_count || cells > kMaxWorldCells) {
        return SnapshotError::InvalidWorld;
    }
    const std::uint64_t world_size =
        static_cast<std::uint64_t>(kWorldFixedSize) + h.cell_count;
    if (world_size > std::numeric_limits<std::uint32_t>::max() ||
        h.world_section_size != world_size ||
        h.simulation_section_size != kSimulationSectionSize ||
        h.controller_section_size != kControllerSectionSize) {
        return SnapshotError::SchemaMismatch;
    }
    const std::uint64_t total =
        static_cast<std::uint64_t>(kHeaderSize) + world_size +
        kSimulationSectionSize + kControllerSectionSize + 4;
    if (h.total_size != total) {
        return SnapshotError::SchemaMismatch;
    }
    if (source_size != h.total_size) {
        return SnapshotError::SourceSizeMismatch;
    }
    // Header CRC covers all header bytes except the checksum itself; the
    // caller checks it against the raw 108-byte header.
    return SnapshotError::None;
}

class SourceReader {
public:
    SourceReader(SnapshotSource& source, std::uint64_t total,
                 bool track_crc) noexcept
        : source_(source), total_(total), track_crc_(track_crc) {}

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
            // Unknown callback results are treated as an I/O failure rather
            // than as successful reads.
            return SnapshotError::IoError;
        }
    }

    SnapshotError read_bytes(void* data, std::size_t size) noexcept {
        const SnapshotError error = read_raw(data, size);
        if (error == SnapshotError::None && track_crc_) {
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
                raw <= 0x7FFFU
                    ? static_cast<std::int32_t>(raw)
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
    std::uint64_t total() const noexcept { return total_; }
    std::uint32_t crc() const noexcept { return crc_.value(); }

private:
    SnapshotSource& source_;
    std::uint64_t total_ = 0;
    std::uint64_t offset_ = 0;
    bool track_crc_ = true;
    Crc32IsoHdlc crc_{};
};

struct BodySnapshot {
    std::uint8_t state = 0;
    std::uint32_t generation = 0;
    Body body{};
};

struct ParsedWorld {
    std::array<BodySnapshot, kMaxBodies> slots{};
    std::uint32_t active_count = 0;
    std::array<Body, kMaxBodies> active_bodies{};
};

bool body_is_canonical(const Body& body) noexcept {
    return body.x == 0 && body.y == 0 && body.width == 1 &&
           body.height == 1;
}

bool organism_is_canonical(const Organism& organism) noexcept {
    return organism.id.slot == 0 && organism.id.generation == 0 &&
           organism.body.slot == BodyId::kInvalidSlot &&
           organism.body.generation == 0 &&
           organism.phys.energy == 0 && organism.phys.max_energy == 0 &&
           organism.phys.health == 0 && organism.phys.max_health == 0 &&
           organism.phys.age_ticks == 0 && !organism.phys.alive &&
           organism.intent == MoveDir::None;
}

bool valid_move_dir(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(MoveDir::NW);
}

bool body_covers(const Body& body, int x, int y) noexcept {
    const std::int64_t x0 = body.x;
    const std::int64_t y0 = body.y;
    const std::int64_t x1 = x0 + body.width;
    const std::int64_t y1 = y0 + body.height;
    return static_cast<std::int64_t>(x) >= x0 &&
           static_cast<std::int64_t>(x) < x1 &&
           static_cast<std::int64_t>(y) >= y0 &&
           static_cast<std::int64_t>(y) < y1;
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

SnapshotError check_source_body_cells(SnapshotSource& source,
                                      std::uint64_t source_size,
                                      const HeaderFields& h,
                                      const ParsedWorld& world) noexcept {
    if (world.active_count == 0) {
        return SnapshotError::None;
    }
    if (source.rewind == nullptr || !source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }
    SourceReader aux(source, source_size, false);
    std::uint8_t header_ignored[kHeaderSize]{};
    std::uint8_t cave_ignored[16]{};
    SnapshotError error = aux.read_bytes(header_ignored, sizeof(header_ignored));
    if (error != SnapshotError::None) {
        return error;
    }
    error = aux.read_bytes(cave_ignored, sizeof(cave_ignored));
    if (error != SnapshotError::None) {
        return error;
    }
    for (std::uint32_t index = 0; index < h.cell_count; ++index) {
        std::uint8_t cell = 0;
        error = aux.read_u8(cell);
        if (error != SnapshotError::None) {
            return error;
        }
        if (cell == static_cast<std::uint8_t>(CellType::Empty)) {
            continue;
        }
        const int x = static_cast<int>(index % h.world_width);
        const int y = static_cast<int>(index / h.world_width);
        for (std::uint32_t i = 0; i < world.active_count; ++i) {
            if (body_covers(world.active_bodies[i], x, y)) {
                return SnapshotError::InvalidWorld;
            }
        }
    }
    return SnapshotError::None;
}

SnapshotError check_target_body_cells(const World& world,
                                      const ParsedWorld& parsed) noexcept {
    const auto& cells = SnapshotAccess::cells(world);
    for (std::uint32_t i = 0; i < parsed.active_count; ++i) {
        const Body& body = parsed.active_bodies[i];
        for (int y = body.y; y < body.y + body.height; ++y) {
            for (int x = body.x; x < body.x + body.width; ++x) {
                const std::size_t index =
                    static_cast<std::size_t>(y) * world.width() +
                    static_cast<std::size_t>(x);
                if (index >= cells.size() ||
                    cells[index] != CellType::Empty) {
                    return SnapshotError::InvalidWorld;
                }
            }
        }
    }
    return SnapshotError::None;
}

SnapshotError parse_world(SourceReader& reader, const HeaderFields& h,
                          ParsedWorld& out, std::uint64_t& world_hash,
                          World* target, bool& target_written) noexcept {
    Fnv1a64 hash;
    hash.update_u32(h.world_width);
    hash.update_u32(h.world_height);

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
    const std::int64_t cave_x1 =
        static_cast<std::int64_t>(cave_x) + cave_w;
    const std::int64_t cave_y1 =
        static_cast<std::int64_t>(cave_y) + cave_h;
    if (cave_x < 0 || cave_y < 0 || cave_w < 0 || cave_h < 0 ||
        cave_x1 > static_cast<std::int64_t>(h.world_width) ||
        cave_y1 > static_cast<std::int64_t>(h.world_height)) {
        return SnapshotError::InvalidWorld;
    }
    hash.update_u32(static_cast<std::uint32_t>(cave_x));
    hash.update_u32(static_cast<std::uint32_t>(cave_y));
    hash.update_u32(static_cast<std::uint32_t>(cave_w));
    hash.update_u32(static_cast<std::uint32_t>(cave_h));
    if (target != nullptr) {
        World::CellRect& cave =
            SnapshotAccess::start_cave_mut(*target);
        cave.x = cave_x;
        cave.y = cave_y;
        cave.width = cave_w;
        cave.height = cave_h;
        target_written = true;
    }

    std::vector<CellType>* target_cells =
        target == nullptr ? nullptr : &SnapshotAccess::cells_mut(*target);
    if (target_cells != nullptr && target_cells->size() != h.cell_count) {
        return SnapshotError::TargetMismatch;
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
        hash.update_u8(cell);
        if (target_cells != nullptr) {
            (*target_cells)[index] = static_cast<CellType>(cell);
            target_written = true;
        }
    }

    out.active_count = 0;
    for (std::size_t slot = 0; slot < kWorldBodySlotCount; ++slot) {
        BodySnapshot entry{};
        error = reader.read_u8(entry.state);
        if (error == SnapshotError::None) {
            error = reader.read_u32(entry.generation);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(entry.body.x);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(entry.body.y);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(entry.body.width);
        }
        if (error == SnapshotError::None) {
            error = reader.read_i32(entry.body.height);
        }
        if (error != SnapshotError::None) {
            return error;
        }
        if (entry.state > static_cast<std::uint8_t>(kWorldRetired)) {
            return SnapshotError::InvalidWorld;
        }
        hash.update_u8(entry.state);
        hash.update_u32(entry.generation);
        if (entry.state == static_cast<std::uint8_t>(kWorldActive)) {
            if (entry.generation == 0 ||
                !body_in_bounds(entry.body, h.world_width, h.world_height)) {
                return SnapshotError::InvalidWorld;
            }
            for (std::uint32_t i = 0; i < out.active_count; ++i) {
                if (bodies_overlap(out.active_bodies[i], entry.body)) {
                    return SnapshotError::InvalidWorld;
                }
            }
            out.active_bodies[out.active_count] = entry.body;
            ++out.active_count;
            hash.update_u32(static_cast<std::uint32_t>(entry.body.x));
            hash.update_u32(static_cast<std::uint32_t>(entry.body.y));
            hash.update_u32(static_cast<std::uint32_t>(entry.body.width));
            hash.update_u32(static_cast<std::uint32_t>(entry.body.height));
        } else {
            if (!body_is_canonical(entry.body)) {
                return SnapshotError::InvalidWorld;
            }
            if (entry.state ==
                    static_cast<std::uint8_t>(kWorldRetired) &&
                entry.generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidWorld;
            }
        }
        out.slots[slot] = entry;
        if (target != nullptr) {
            SnapshotAccess::set_body_slot(*target, slot, entry.state,
                                           entry.generation, entry.body);
            target_written = true;
        }
    }

    std::uint32_t active = 0;
    error = reader.read_u32(active);
    if (error != SnapshotError::None) {
        return error;
    }
    if (active != out.active_count ||
        active > static_cast<std::uint32_t>(kMaxBodies)) {
        return SnapshotError::InvalidWorld;
    }
    if (target != nullptr) {
        SnapshotAccess::active_bodies_mut(*target) = active;
        target_written = true;
    }
    world_hash = hash.value();
    return SnapshotError::None;
}

SnapshotError parse_simulation(SourceReader& reader, const HeaderFields& h,
                               const ParsedWorld& world,
                               std::uint64_t world_hash,
                               std::uint64_t& simulation_hash,
                               Simulation* target,
                               bool& target_written) noexcept {
    std::uint64_t tick = 0;
    SnapshotError error = reader.read_u64(tick);
    if (error != SnapshotError::None) {
        return error;
    }
    if (tick != h.tick_count) {
        return SnapshotError::SchemaMismatch;
    }

    std::array<std::int32_t, 8> tuning{};
    for (std::int32_t& value : tuning) {
        error = reader.read_i32(value);
        if (error != SnapshotError::None) {
            return error;
        }
    }
    PhysiologyTuning parsed_tuning{};
    parsed_tuning.default_max_energy = tuning[0];
    parsed_tuning.default_max_health = tuning[1];
    parsed_tuning.initial_energy = tuning[2];
    parsed_tuning.initial_health = tuning[3];
    parsed_tuning.basal_cost_per_tick = tuning[4];
    parsed_tuning.starvation_damage_per_tick = tuning[5];
    parsed_tuning.regeneration_per_tick = tuning[6];
    parsed_tuning.move_cost_per_tick = tuning[7];
    if (!physiology_tuning_is_valid(parsed_tuning)) {
        return SnapshotError::InvalidOrganism;
    }

    std::uint32_t active = 0;
    error = reader.read_u32(active);
    if (error != SnapshotError::None) {
        return error;
    }

    std::array<std::uint8_t, kMaxBodies> owned{};
    std::uint32_t active_count = 0;
    std::array<Organism, kMaxOrganisms> parsed_organisms{};
    std::array<std::uint8_t, kMaxOrganisms> states{};
    std::array<std::uint32_t, kMaxOrganisms> generations{};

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

        if (state > static_cast<std::uint8_t>(kOrganismRetired)) {
            return SnapshotError::InvalidOrganism;
        }
        states[slot] = state;
        generations[slot] = generation;
        parsed_organisms[slot] = organism;

        if (state == static_cast<std::uint8_t>(kOrganismActive)) {
            if (generation == 0 || organism.id.slot != slot ||
                organism.id.generation != generation ||
                organism.body.slot >= kMaxBodies ||
                organism.body.generation == 0 ||
                !organism.phys.alive ||
                !physiology_is_valid(organism.phys)) {
                return SnapshotError::InvalidOrganism;
            }
            const BodySnapshot& body_slot = world.slots[organism.body.slot];
            if (body_slot.state !=
                    static_cast<std::uint8_t>(kWorldActive) ||
                body_slot.generation != organism.body.generation ||
                body_slot.body.width != 3 || body_slot.body.height != 3) {
                return SnapshotError::InvalidOrganism;
            }
            if (owned[organism.body.slot] != 0) {
                return SnapshotError::InvalidOrganism;
            }
            owned[organism.body.slot] = 1;
            ++active_count;
        } else {
            if (!organism_is_canonical(organism)) {
                return SnapshotError::InvalidOrganism;
            }
            if (state == static_cast<std::uint8_t>(
                             kOrganismRetired) &&
                generation != std::numeric_limits<std::uint32_t>::max()) {
                return SnapshotError::InvalidOrganism;
            }
        }
    }

    if (active != active_count || active > kMaxOrganisms) {
        return SnapshotError::InvalidOrganism;
    }
    if (active_count != world.active_count) {
        return SnapshotError::InvalidOrganism;
    }
    for (std::size_t slot = 0; slot < kWorldBodySlotCount; ++slot) {
        if (world.slots[slot].state ==
                static_cast<std::uint8_t>(kWorldActive) &&
            owned[slot] == 0) {
            return SnapshotError::InvalidOrganism;
        }
    }

    if (target != nullptr) {
        SnapshotAccess::tick_count_mut(*target) = tick;
        SnapshotAccess::simulation_tuning_mut(*target) = parsed_tuning;
        for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
            SnapshotAccess::set_organism_slot(
                *target, slot, states[slot], generations[slot],
                parsed_organisms[slot]);
        }
        SnapshotAccess::active_organisms_mut(*target) = active;
        target_written = true;
    }

    Fnv1a64 hash;
    hash.update_u64(world_hash);
    hash.update_u64(tick);
    for (std::int32_t value : tuning) {
        hash.update_u32(static_cast<std::uint32_t>(value));
    }
    hash.update_u32(static_cast<std::uint32_t>(parsed_tuning.max_fatigue));
    hash.update_u32(static_cast<std::uint32_t>(parsed_tuning.initial_fatigue));
    hash.update_u32(static_cast<std::uint32_t>(parsed_tuning.fatigue_per_move));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.fatigue_per_carried_mass));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.fatigue_recovery_per_tick));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.carry_cost_per_mass));
    hash.update_u32(static_cast<std::uint32_t>(parsed_tuning.eat_action_cost));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.base_carry_mass));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.pickup_action_cost));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.drop_action_cost));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.fatigue_cost_at_max));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.rest_energy_cost_per_tick));
    hash.update_u32(
        static_cast<std::uint32_t>(parsed_tuning.rest_recovery_per_tick));
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        hash.update_u8(states[slot]);
        hash.update_u32(generations[slot]);
        if (states[slot] ==
            static_cast<std::uint8_t>(kOrganismActive)) {
            const Organism& organism = parsed_organisms[slot];
            hash.update_u32(organism.id.slot);
            hash.update_u32(organism.id.generation);
            hash.update_u32(organism.body.slot);
            hash.update_u32(organism.body.generation);
            hash.update_u32(static_cast<std::uint32_t>(organism.phys.energy));
            hash.update_u32(
                static_cast<std::uint32_t>(organism.phys.max_energy));
            hash.update_u32(static_cast<std::uint32_t>(organism.phys.health));
            hash.update_u32(
                static_cast<std::uint32_t>(organism.phys.max_health));
            hash.update_u32(
                static_cast<std::uint32_t>(organism.phys.fatigue));
            hash.update_u32(
                static_cast<std::uint32_t>(organism.phys.max_fatigue));
            hash.update_u64(organism.phys.age_ticks);
            hash.update_u8(organism.phys.alive ? 1U : 0U);
            hash.update_u8(static_cast<std::uint8_t>(organism.intent));
            for (const ItemId& item : organism.inventory.slots()) {
                hash.update_u32(item.slot);
                hash.update_u32(item.generation);
            }
        }
    }
    simulation_hash = hash.value();
    return SnapshotError::None;
}

struct ValidationMeta {
    std::uint8_t header[kHeaderSize]{};
    HeaderFields fields{};
    std::uint64_t source_size = 0;
    std::uint32_t footer_crc = 0;
    std::uint64_t world_hash = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
    SnapshotInfo info{};
};

SnapshotError validate_network_slot(std::uint8_t state, std::size_t slot,
                                    OrganismId organism,
                                    std::uint16_t active_neurons,
                                    std::uint16_t active_synapses,
                                    std::uint64_t revision,
                                    std::uint32_t input_schema,
                                    std::uint32_t output_schema,
                                    const std::array<Neuron,
                                                     kMaxNeuronsPerNetwork>&
                                        neurons,
                                    const std::array<Synapse,
                                                     kMaxSynapsesPerNetwork>&
                                        synapses) noexcept {
    if (state > kControllerFailed) {
        return SnapshotError::InvalidBinding;
    }
    if (state == kControllerEmpty) {
        if (organism.slot != 0 || organism.generation != 0) {
            return SnapshotError::InvalidBinding;
        }
    } else {
        if (organism.slot != slot || organism.generation == 0) {
            return SnapshotError::InvalidBinding;
        }
    }
    if (state != kControllerBound &&
        (active_neurons != 0 || active_synapses != 0 || revision != 0)) {
        return SnapshotError::InvalidNetwork;
    }

    Network network;
    SnapshotAccess::set_network_fields(network, neurons, synapses,
                                       active_neurons, active_synapses,
                                       revision, input_schema, output_schema);
    if (!network.validate().ok()) {
        return SnapshotError::InvalidNetwork;
    }

    for (const Neuron& neuron : neurons) {
        if (neuron.id.slot == kInvalidNetworkSlot) {
            if (neuron.bias_q8_8 != 0 || neuron.output_q8_8 != 0 ||
                neuron.kind != NeuronKind::Hidden ||
                neuron.activation != Activation::Identity ||
                neuron.channel != 0 || neuron.flags != 0) {
                return SnapshotError::InvalidNetwork;
            }
            continue;
        }
        if (neuron.kind == NeuronKind::Input && neuron.output_q8_8 != 0) {
            return SnapshotError::InvalidNetwork;
        }
        if (neuron.kind != NeuronKind::Input) {
            if (neuron.activation == Activation::Identity &&
                (neuron.output_q8_8 < -256 || neuron.output_q8_8 > 256)) {
                return SnapshotError::InvalidNetwork;
            }
            if (neuron.activation == Activation::Relu &&
                (neuron.output_q8_8 < 0 || neuron.output_q8_8 > 256)) {
                return SnapshotError::InvalidNetwork;
            }
        }
    }
    for (const Synapse& synapse : synapses) {
        if (synapse.id.slot == kInvalidNetworkSlot) {
            if (synapse.from.slot != kInvalidNetworkSlot ||
                synapse.from.generation != 0 ||
                synapse.to.slot != kInvalidNetworkSlot ||
                synapse.to.generation != 0 ||
                synapse.weight_q8_8 != 0 || synapse.flags != 0 ||
                synapse.reserved != 0) {
                return SnapshotError::InvalidNetwork;
            }
        }
    }
    return SnapshotError::None;
}

SnapshotError parse_controller(SourceReader& reader, const HeaderFields& h,
                               std::uint64_t& controller_hash,
                               NeuralController* target,
                               bool& target_written) noexcept {
    Fnv1a64 hash;
    hash.update_bytes(reinterpret_cast<const std::uint8_t*>("NCTR"), 4);
    hash.update_u16(2);
    hash.update_u8(0);
    hash.update_u64(h.factory_seed);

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
        if (error == SnapshotError::None) error = reader.read_u32(organism_slot);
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

        hash.update_u8(static_cast<std::uint8_t>(slot));
        hash.update_u8(state);
        hash.update_u32(organism_slot);
        hash.update_u32(organism_generation);
        hash.update_u16(active_neurons);
        hash.update_u16(active_synapses);
        hash.update_u64(revision);
        hash.update_u32(input_schema);
        hash.update_u32(output_schema);

        std::array<Neuron, kMaxNeuronsPerNetwork> neurons{};
        for (std::size_t neuron_slot = 0; neuron_slot < 64; ++neuron_slot) {
            Neuron& neuron = neurons[neuron_slot];
            std::uint16_t id_slot = 0;
            std::uint16_t id_generation = 0;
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
            hash.update_u16(id_slot);
            hash.update_u16(id_generation);
            hash.update_u16(static_cast<std::uint16_t>(neuron.bias_q8_8));
            hash.update_u16(static_cast<std::uint16_t>(neuron.output_q8_8));
            hash.update_u8(kind);
            hash.update_u8(activation);
            hash.update_u8(channel);
            hash.update_u8(flags);
        }
        for (std::size_t neuron_slot = 64;
             neuron_slot < kMaxNeuronsPerNetwork; ++neuron_slot) {
            const Neuron default_neuron{};
            hash.update_u16(default_neuron.id.slot);
            hash.update_u16(default_neuron.id.generation);
            hash.update_u16(
                static_cast<std::uint16_t>(default_neuron.bias_q8_8));
            hash.update_u16(
                static_cast<std::uint16_t>(default_neuron.output_q8_8));
            hash.update_u8(
                static_cast<std::uint8_t>(default_neuron.kind));
            hash.update_u8(
                static_cast<std::uint8_t>(default_neuron.activation));
            hash.update_u8(default_neuron.channel);
            hash.update_u8(default_neuron.flags);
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
            hash.update_u16(id_slot);
            hash.update_u16(id_generation);
            hash.update_u16(from_slot);
            hash.update_u16(from_generation);
            hash.update_u16(to_slot);
            hash.update_u16(to_generation);
            hash.update_u16(static_cast<std::uint16_t>(synapse.weight_q8_8));
            hash.update_u8(flags);
            hash.update_u8(synapse.reserved);
        }

        const OrganismId organism{organism_slot, organism_generation};
        error = validate_network_slot(
            state, slot, organism, active_neurons, active_synapses, revision,
            input_schema, output_schema, neurons, synapses);
        if (error != SnapshotError::None) {
            return error;
        }
        if (target != nullptr) {
            SnapshotAccess::factory_mut(*target).seed = h.factory_seed;
            SnapshotAccess::set_controller_slot(*target, slot, state,
                                                organism);
            SnapshotAccess::set_network_for_slot(
                *target, slot, neurons, synapses, active_neurons,
                active_synapses, revision, input_schema, output_schema);
            target_written = true;
        }
    }
    controller_hash = hash.value();
    return SnapshotError::None;
}

bool target_is_ready(const SimulationSession& session,
                     SnapshotError& error) noexcept {
    if (!SnapshotAccess::initialized(session)) {
        error = SnapshotError::TargetMismatch;
        return false;
    }
    const NeuralController& controller = SnapshotAccess::controller(session);
    if (!SnapshotAccess::default_factory(controller)) {
        error = SnapshotError::TargetMismatch;
        return false;
    }
    const Simulation& simulation = SnapshotAccess::simulation(session);
    if (!SnapshotAccess::world(simulation).item_registry_is_pristine() ||
        !stage04_2_snapshot_compatible(session)) {
        error = SnapshotError::TargetMismatch;
        return false;
    }
    if (simulation.tick_count() != 0 ||
        simulation.organism_count() != 0 ||
        SnapshotAccess::world(simulation).body_count() != 0) {
        error = SnapshotError::TargetMismatch;
        return false;
    }
    if (!same_tuning(SnapshotAccess::session_tuning(session),
                     SnapshotAccess::simulation_tuning(simulation))) {
        error = SnapshotError::TargetMismatch;
        return false;
    }
    for (std::size_t slot = 0; slot < kOrganismSlotCount; ++slot) {
        const std::uint8_t state =
            SnapshotAccess::organism_state(simulation, slot);
        if (state == kOrganismActive) {
            error = SnapshotError::TargetMismatch;
            return false;
        }
        if (state == kOrganismRetired) {
            const std::uint32_t max_generation =
                std::numeric_limits<std::uint32_t>::max();
            if (SnapshotAccess::organism_generation(simulation, slot) !=
                    max_generation ||
                !organism_is_canonical(
                    SnapshotAccess::organism(simulation, slot))) {
                error = SnapshotError::TargetMismatch;
                return false;
            }
            continue;
        }
        if (state != kOrganismFree) {
            error = SnapshotError::TargetMismatch;
            return false;
        }
    }
    for (std::size_t slot = 0; slot < kWorldBodySlotCount; ++slot) {
        const World& world = SnapshotAccess::world(simulation);
        const std::uint8_t state = SnapshotAccess::body_state(world, slot);
        if (state == kWorldActive) {
            error = SnapshotError::TargetMismatch;
            return false;
        }
        if (state == kWorldRetired) {
            const std::uint32_t max_generation =
                std::numeric_limits<std::uint32_t>::max();
            if (SnapshotAccess::body_generation(world, slot) !=
                    max_generation ||
                !body_is_canonical(SnapshotAccess::body(world, slot))) {
                error = SnapshotError::TargetMismatch;
                return false;
            }
            continue;
        }
        if (state != kWorldFree) {
            error = SnapshotError::TargetMismatch;
            return false;
        }
    }
    for (std::size_t slot = 0; slot < kControllerSlotCount; ++slot) {
        const Network& network =
            SnapshotAccess::controller_network(controller, slot);
        if (SnapshotAccess::controller_state(controller, slot) !=
                kControllerEmpty ||
            SnapshotAccess::active_neurons(network) != 0 ||
            SnapshotAccess::active_synapses(network) != 0 ||
            SnapshotAccess::topology_revision(network) != 0) {
            error = SnapshotError::TargetMismatch;
            return false;
        }
    }
    return true;
}

SnapshotError validate_source(SnapshotSource& source, SnapshotInfo& out_info,
                              ValidationMeta* out_meta) noexcept {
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

    ValidationMeta meta{};
    meta.source_size = source_size;
    SourceReader reader(source, source_size, true);
    SnapshotError error =
        reader.read_bytes(meta.header, sizeof(meta.header));
    if (error != SnapshotError::None) {
        return error;
    }
    meta.fields = parse_header(meta.header);
    error = validate_header_fields(meta.fields, source_size);
    if (error != SnapshotError::None) {
        return error;
    }
    Crc32IsoHdlc header_crc;
    header_crc.update_bytes(meta.header, kHeaderSize - 4);
    if (header_crc.value() != meta.fields.header_crc32) {
        return SnapshotError::BadChecksum;
    }

    ParsedWorld world{};
    bool ignored_written = false;
    error = parse_world(reader, meta.fields, world, meta.world_hash, nullptr,
                        ignored_written);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_simulation(reader, meta.fields, world, meta.world_hash,
                             meta.simulation_hash, nullptr,
                             ignored_written);
    if (error != SnapshotError::None) {
        return error;
    }
    error = parse_controller(reader, meta.fields, meta.controller_hash, nullptr,
                             ignored_written);
    if (error != SnapshotError::None) {
        return error;
    }

    std::uint32_t footer = 0;
    error = reader.read_footer(footer);
    if (error != SnapshotError::None) {
        return error;
    }
    if (reader.offset() != source_size || reader.crc() != footer) {
        return SnapshotError::BadChecksum;
    }
    meta.footer_crc = footer;
    if (meta.fields.simulation_hash != meta.simulation_hash ||
        meta.fields.controller_hash != meta.controller_hash) {
        return SnapshotError::HashMismatch;
    }

    Fnv1a64 state;
    state.update_u16(1);
    state.update_u8(1);
    state.update_u64(meta.fields.config_seed);
    state.update_bytes(reinterpret_cast<const std::uint8_t*>("SIMU"), 4);
    state.update_u64(meta.simulation_hash);
    state.update_bytes(reinterpret_cast<const std::uint8_t*>("NEUR"), 4);
    state.update_u64(meta.controller_hash);
    meta.state_hash = state.value();
    if (meta.fields.state_hash != meta.state_hash) {
        return SnapshotError::HashMismatch;
    }

    error = check_source_body_cells(source, source_size, meta.fields, world);
    if (error != SnapshotError::None) {
        return error;
    }

    meta.info.format_version = meta.fields.format_version;
    meta.info.factory_kind = meta.fields.factory_kind;
    meta.info.reserved = meta.fields.reserved;
    meta.info.input_schema_version = meta.fields.input_schema_version;
    meta.info.output_schema_version = meta.fields.output_schema_version;
    meta.info.world_width = meta.fields.world_width;
    meta.info.world_height = meta.fields.world_height;
    meta.info.cell_count = meta.fields.cell_count;
    meta.info.factory_seed = meta.fields.factory_seed;
    meta.info.config_seed = meta.fields.config_seed;
    meta.info.tick_count = meta.fields.tick_count;
    meta.info.simulation_hash = meta.simulation_hash;
    meta.info.controller_hash = meta.controller_hash;
    meta.info.state_hash = meta.state_hash;
    out_info = meta.info;
    if (out_meta != nullptr) {
        *out_meta = meta;
    }
    return SnapshotError::None;
}

} // namespace

SnapshotError snapshot_validate(SnapshotSource& source,
                                SnapshotInfo& out_info) noexcept {
    SnapshotInfo info{};
    const SnapshotError error = validate_source(source, info, nullptr);
    if (error != SnapshotError::None) {
        return error;
    }
    if (source.rewind == nullptr || !source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }
    out_info = info;
    return SnapshotError::None;
}

SnapshotError snapshot_restore(SnapshotSource& source,
                               SimulationSession& out_session) noexcept {
    SnapshotError target_error = SnapshotError::None;
    if (!target_is_ready(out_session, target_error)) {
        return target_error;
    }

    SnapshotInfo info{};
    ValidationMeta meta{};
    SnapshotError error = validate_source(source, info, &meta);
    if (error != SnapshotError::None) {
        return error;
    }

    const Simulation& target_simulation =
        SnapshotAccess::simulation(out_session);
    const World& target_world = SnapshotAccess::world(target_simulation);
    const Config& target_config = SnapshotAccess::config(out_session);
    if (target_world.width() != meta.info.world_width ||
        target_world.height() != meta.info.world_height ||
        target_world.cell_count() != meta.info.cell_count ||
        target_config.world_width != meta.info.world_width ||
        target_config.world_height != meta.info.world_height) {
        return SnapshotError::TargetMismatch;
    }

    if (source.rewind == nullptr || !source.rewind(source.context)) {
        return SnapshotError::SourceNotSeekable;
    }
    std::uint64_t source_size = 0;
    if (!source.size(source.context, source_size)) {
        return SnapshotError::InvalidSource;
    }
    if (source_size != meta.source_size) {
        return SnapshotError::SourceSizeMismatch;
    }

    SourceReader reader(source, source_size, true);
    std::uint8_t header[kHeaderSize]{};
    error = reader.read_bytes(header, sizeof(header));
    if (error != SnapshotError::None) {
        return error;
    }
    if (std::memcmp(header, meta.header, kHeaderSize) != 0) {
        return SnapshotError::SourceChanged;
    }
    HeaderFields fields = parse_header(header);
    error = validate_header_fields(fields, source_size);
    if (error != SnapshotError::None) {
        return error;
    }
    Crc32IsoHdlc header_crc;
    header_crc.update_bytes(header, kHeaderSize - 4);
    if (header_crc.value() != fields.header_crc32) {
        return SnapshotError::BadChecksum;
    }

    bool written = false;
    ParsedWorld world{};
    std::uint64_t world_hash = 0;
    World& target_world_mut = SnapshotAccess::world_mut(
        SnapshotAccess::simulation_mut(out_session));
    error = parse_world(reader, fields, world, world_hash, &target_world_mut,
                        written);
    if (error != SnapshotError::None) {
        if (written) {
            SnapshotAccess::set_initialized(out_session, false);
        }
        return error;
    }
    error = check_target_body_cells(target_world_mut, world);
    if (error != SnapshotError::None) {
        SnapshotAccess::set_initialized(out_session, false);
        return error;
    }

    std::uint64_t simulation_hash = 0;
    error = parse_simulation(
        reader, fields, world, world_hash, simulation_hash,
        &SnapshotAccess::simulation_mut(out_session), written);
    if (error != SnapshotError::None) {
        SnapshotAccess::set_initialized(out_session, false);
        return error;
    }
    SnapshotAccess::session_tuning_mut(out_session) =
        SnapshotAccess::simulation_tuning(
            SnapshotAccess::simulation(out_session));

    std::uint64_t controller_hash = 0;
    error = parse_controller(reader, fields, controller_hash,
                             &SnapshotAccess::controller_mut(out_session),
                             written);
    if (error != SnapshotError::None) {
        SnapshotAccess::set_initialized(out_session, false);
        return error;
    }
    SnapshotAccess::config_mut(out_session).seed = fields.config_seed;

    std::uint32_t footer = 0;
    error = reader.read_footer(footer);
    if (error != SnapshotError::None) {
        SnapshotAccess::set_initialized(out_session, false);
        return error;
    }
    if (reader.offset() != source_size || reader.crc() != footer) {
        SnapshotAccess::set_initialized(out_session, false);
        return SnapshotError::BadChecksum;
    }
    if (footer != meta.footer_crc) {
        SnapshotAccess::set_initialized(out_session, false);
        return SnapshotError::SourceChanged;
    }

    Fnv1a64 state;
    state.update_u16(1);
    state.update_u8(1);
    state.update_u64(fields.config_seed);
    state.update_bytes(reinterpret_cast<const std::uint8_t*>("SIMU"), 4);
    state.update_u64(simulation_hash);
    state.update_bytes(reinterpret_cast<const std::uint8_t*>("NEUR"), 4);
    state.update_u64(controller_hash);
    const std::uint64_t state_hash = state.value();

    if (world_hash != meta.world_hash ||
        simulation_hash != meta.simulation_hash ||
        controller_hash != meta.controller_hash ||
        state_hash != meta.state_hash) {
        SnapshotAccess::set_initialized(out_session, false);
        return SnapshotError::SourceChanged;
    }
    if (simulation_hash != fields.simulation_hash ||
        controller_hash != fields.controller_hash ||
        state_hash != fields.state_hash) {
        SnapshotAccess::set_initialized(out_session, false);
        return SnapshotError::HashMismatch;
    }

    const std::uint64_t target_simulation_hash =
        out_session.simulation_hash();
    const std::uint64_t target_controller_hash =
        out_session.controller_hash();
    const std::uint64_t target_state_hash = out_session.state_hash();
    if (target_simulation_hash != fields.simulation_hash ||
        target_controller_hash != fields.controller_hash ||
        target_state_hash != fields.state_hash) {
        SnapshotAccess::set_initialized(out_session, false);
        return SnapshotError::HashMismatch;
    }

    SnapshotAccess::set_initialized(out_session, true);
    (void)info;
    return SnapshotError::None;
}

SnapshotError snapshot_measure(const SimulationSession& session,
                               std::uint64_t& out_size) noexcept {
    SnapshotError error = SnapshotError::None;
    if (!preconditions(session, error)) {
        return error;
    }
    if (!SnapshotAccess::world(
             SnapshotAccess::simulation(session)).item_registry_is_pristine() ||
        !stage04_2_snapshot_compatible(session)) {
        return SnapshotError::UnsupportedVersion;
    }
    std::uint64_t size = 0;
    if (!snapshot_size(session, size)) {
        return SnapshotError::InvalidWorld;
    }
    out_size = size;
    return SnapshotError::None;
}

SnapshotError snapshot_write(const SimulationSession& session,
                             SnapshotSink& sink) noexcept {
    SnapshotError error = SnapshotError::None;
    if (!preconditions(session, error)) {
        return error;
    }
    if (!SnapshotAccess::world(
             SnapshotAccess::simulation(session)).item_registry_is_pristine() ||
        !stage04_2_snapshot_compatible(session)) {
        return SnapshotError::UnsupportedVersion;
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
    const Simulation& simulation = SnapshotAccess::simulation(session);
    const NeuralController& controller =
        SnapshotAccess::controller(session);
    const Config& config = SnapshotAccess::config(session);
    const std::uint32_t cell_count =
        static_cast<std::uint32_t>(world.cell_count());
    const std::uint32_t world_size =
        static_cast<std::uint32_t>(kWorldFixedSize + cell_count);

    std::array<std::uint8_t, kHeaderSize> header{};
    put_u32(header, 0, kMagic);
    put_u16(header, 4, static_cast<std::uint16_t>(kFormatVersion));
    put_u16(header, 6, static_cast<std::uint16_t>(kHeaderSize));
    put_u32(header, 8, 0);
    put_u64(header, 12, total_size);
    put_u32(header, 20, world_size);
    put_u32(header, 24, kSimulationSectionSize);
    put_u32(header, 28, kControllerSectionSize);
    put_u32(header, 32, world.width());
    put_u32(header, 36, world.height());
    put_u32(header, 40, cell_count);
    put_u32(header, 44, 1);
    put_u32(header, 48, 1);
    put_u16(header, 52, 0);
    put_u16(header, 54, 0);
    put_u64(header, 56, SnapshotAccess::factory_seed(controller));
    put_u64(header, 64, config.seed);
    put_u64(header, 72, SnapshotAccess::tick_count(simulation));
    put_u64(header, 80, session.simulation_hash());
    put_u64(header, 88, session.controller_hash());
    put_u64(header, 96, session.state_hash());
    put_u32(header, 104, 0);

    Crc32IsoHdlc header_crc;
    header_crc.update_bytes(header.data(), kHeaderSize - 4);
    put_u32(header, kHeaderSize - 4, header_crc.value());

    SnapshotWriter writer(sink);
    if (!writer.write_bytes(header.data(), header.size()) ||
        !write_world(writer, world) ||
        !write_simulation(writer, simulation) ||
        !write_controller(writer, controller) ||
        !writer.write_footer(writer.footer_crc())) {
        return SnapshotError::IoError;
    }
    return SnapshotError::None;
}

} // namespace nw
