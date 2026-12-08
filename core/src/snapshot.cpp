#include "neuralworld/snapshot.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "neuralworld/config.h"
#include "neuralworld/crc32.h"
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
           a.move_cost_per_tick == b.move_cost_per_tick;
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
        for (const Neuron& neuron : SnapshotAccess::neurons(network)) {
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

} // namespace

SnapshotError snapshot_measure(const SimulationSession& session,
                               std::uint64_t& out_size) noexcept {
    SnapshotError error = SnapshotError::None;
    if (!preconditions(session, error)) {
        return error;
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
