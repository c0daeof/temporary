#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "neural_controller_test_access.h"
#include "neural_network_test_access.h"
#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "legacy_snapshot_controller.h"
#include "world_test_access.h"
#include "neuralworld/crc32.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/snapshot.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/world.h"

namespace {

using nw::CellType;
using nw::Config;
using nw::Network;
using nw::NetworkBuildContext;
using nw::NetworkFactory;
using nw::NetworkResult;
using nw::NeuralController;
using nw::OrganismId;
using nw::Physiology;
using nw::Simulation;
using nw::SimulationSession;
using nw::SimulationSessionConfig;
using nw::SnapshotError;
using nw::World;

constexpr std::size_t kHeaderSize = 108;
constexpr std::size_t kWorldFixedSize = 1364;
constexpr std::size_t kSimulationSize = 1548;
constexpr std::size_t kControllerSize = 123808;
constexpr std::size_t kFooterSize = 4;
constexpr std::size_t kOrganismSlotSize = 47;

struct CaptureSink {
    std::vector<std::uint8_t> bytes;
    std::size_t accept_limit = std::numeric_limits<std::size_t>::max();
    bool failed = false;
    std::size_t calls = 0;

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<CaptureSink*>(context);
        ++sink->calls;
        if (sink->failed) {
            return false;
        }
        const auto remaining = sink->accept_limit - sink->bytes.size();
        const std::size_t accepted = size < remaining ? size : remaining;
        const auto* source = static_cast<const std::uint8_t*>(data);
        sink->bytes.insert(sink->bytes.end(), source, source + accepted);
        if (accepted != size) {
            sink->failed = true;
            return false;
        }
        return true;
    }
};

Config make_config(std::uint32_t width, std::uint32_t height,
                   std::uint64_t seed) {
    Config config{};
    config.world_width = width;
    config.world_height = height;
    config.seed = seed;
    return config;
}

SimulationSessionConfig make_session_config(std::uint32_t width = 256,
                                             std::uint32_t height = 128,
                                             std::uint64_t seed = 1) {
    SimulationSessionConfig config{};
    config.config = make_config(width, height, seed);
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

std::uint16_t read_u16(const std::vector<std::uint8_t>& bytes,
                       std::size_t offset) {
    return static_cast<std::uint16_t>(
        bytes[offset] | (static_cast<std::uint16_t>(bytes[offset + 1]) << 8));
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes,
                       std::size_t offset) {
    std::uint32_t value = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const std::size_t index =
            offset + static_cast<std::size_t>(shift / 8);
        value |= static_cast<std::uint32_t>(bytes[index]) << shift;
    }
    return value;
}

std::uint64_t read_u64(const std::vector<std::uint8_t>& bytes,
                       std::size_t offset) {
    std::uint64_t value = 0;
    for (int shift = 0; shift < 64; shift += 8) {
        const std::size_t index =
            offset + static_cast<std::size_t>(shift / 8);
        value |= static_cast<std::uint64_t>(bytes[index]) << shift;
    }
    return value;
}

std::int16_t read_i16(const std::vector<std::uint8_t>& bytes,
                      std::size_t offset) {
    return static_cast<std::int16_t>(read_u16(bytes, offset));
}

std::int32_t read_i32(const std::vector<std::uint8_t>& bytes,
                      std::size_t offset) {
    return static_cast<std::int32_t>(read_u32(bytes, offset));
}

std::size_t world_start() { return kHeaderSize; }

std::size_t simulation_start(std::size_t cell_count) {
    return kHeaderSize + kWorldFixedSize + cell_count;
}

std::size_t controller_start(std::size_t cell_count) {
    return simulation_start(cell_count) + kSimulationSize;
}

std::size_t organism_slot_offset(std::size_t cell_count, std::size_t slot) {
    return simulation_start(cell_count) + 8 + 32 + 4 +
           slot * kOrganismSlotSize;
}

std::size_t body_slot_offset(std::size_t cell_count, std::size_t slot) {
    return world_start() + 16 + cell_count + slot * 21;
}

std::size_t controller_slot_offset(std::size_t cell_count, std::size_t slot) {
    return controller_start(cell_count) + slot * 3869;
}

std::size_t neuron_slot_offset(std::size_t cell_count,
                               std::size_t controller_slot,
                               std::size_t neuron_slot) {
    return controller_slot_offset(cell_count, controller_slot) + 29 +
           neuron_slot * 12;
}

std::size_t synapse_slot_offset(std::size_t cell_count,
                                 std::size_t controller_slot,
                                 std::size_t synapse_slot) {
    return controller_slot_offset(cell_count, controller_slot) + 29 +
           64 * 12 + synapse_slot * 16;
}

bool snapshot_ok(const SimulationSession& session, CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_write(session, out) == SnapshotError::None;
}

nw::ItemValue make_test_food() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = 1;
    value.unit_mass = 100;
    value.unit_nutrition = 50;
    value.freshness = 1000;
    value.decay_per_tick = 1;
    return value;
}

bool find_empty_cell(const World& world, int& x, int& y) {
    for (int yy = 0; yy < static_cast<int>(world.height()); ++yy) {
        for (int xx = 0; xx < static_cast<int>(world.width()); ++xx) {
            if (world.cell(xx, yy) == CellType::Empty &&
                !world.item_at(xx, yy, nullptr)) {
                x = xx;
                y = yy;
                return true;
            }
        }
    }
    return false;
}

struct BytesSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;

    static nw::SnapshotReadResult read(void* context, void* data,
                                       std::size_t size) noexcept {
        auto* source = static_cast<BytesSource*>(context);
        if (size > source->bytes.size() - source->pos) {
            return nw::SnapshotReadResult::EndOfStream;
        }
        const auto* from = source->bytes.data() + source->pos;
        auto* to = static_cast<std::uint8_t*>(data);
        for (std::size_t i = 0; i < size; ++i) {
            to[i] = from[i];
        }
        source->pos += size;
        return nw::SnapshotReadResult::Ok;
    }

    static bool rewind(void* context) noexcept {
        static_cast<BytesSource*>(context)->pos = 0;
        return true;
    }

    static bool size(void* context, std::uint64_t& out_size) noexcept {
        out_size = static_cast<std::uint64_t>(
            static_cast<BytesSource*>(context)->bytes.size());
        return true;
    }
};

} // namespace

TEST(snapshot_crc32_known_vector_and_incremental) {
    const std::array<std::uint8_t, 9> input{{
        '1', '2', '3', '4', '5', '6', '7', '8', '9',
    }};
    nw::Crc32IsoHdlc single;
    single.update_bytes(input.data(), input.size());
    CHECK_EQ(single.value(), 0xCBF43926U);

    nw::Crc32IsoHdlc chunks;
    chunks.update_bytes(input.data(), 3);
    chunks.update_bytes(input.data() + 3, 3);
    chunks.update_bytes(input.data() + 6, 3);
    CHECK_EQ(chunks.value(), single.value());
}

TEST(snapshot_measure_sizes_and_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    std::uint64_t size = 0;
    CHECK(nw::snapshot_measure(session, size) == SnapshotError::None);
    CHECK_EQ(size, 126832ULL + 32768ULL);

    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::snapshot_measure(session, size) == SnapshotError::None);
    CHECK_EQ(size, 126832ULL + 32768ULL);

    SimulationSession uninitialized;
    std::uint64_t untouched = 17;
    CHECK(nw::snapshot_measure(uninitialized, untouched) ==
          SnapshotError::InvalidSession);
    CHECK_EQ(untouched, 17ULL);

    SimulationSession tuning_mismatch;
    CHECK(SimulationSession::create(make_session_config(), tuning_mismatch)
              .ok());
    nw::SimulationSessionTestAccess::tuning(tuning_mismatch)
        .move_cost_per_tick += 1;
    CHECK(nw::snapshot_measure(tuning_mismatch, untouched) ==
          SnapshotError::InvalidSession);

    SimulationSession custom;
    CHECK(SimulationSession::create(make_session_config(), custom).ok());
    nw::NeuralControllerTestAccess::set_factory(
        nw::SimulationSessionTestAccess::controller(custom),
        NetworkFactory{&custom_factory, 0});
    CHECK(nw::snapshot_measure(custom, untouched) ==
          SnapshotError::UnsupportedFactory);

    SimulationSession large;
    CHECK(SimulationSession::create(make_session_config(1024, 1024, 1), large)
              .ok());
    CHECK(nw::snapshot_measure(large, size) == SnapshotError::None);
    CHECK_EQ(size, 1175408ULL);
}

TEST(snapshot_write_header_crc_and_footer) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    CHECK_EQ(sink.bytes.size(), std::size_t{159600});

    const std::size_t cell_count = session.simulation().world().cell_count();
    CHECK_EQ(read_u32(sink.bytes, 0), 0x3553574EU);
    CHECK_EQ(read_u16(sink.bytes, 4), 1U);
    CHECK_EQ(read_u16(sink.bytes, 6), kHeaderSize);
    CHECK_EQ(read_u32(sink.bytes, 8), 0U);
    CHECK_EQ(read_u64(sink.bytes, 12), sink.bytes.size());
    CHECK_EQ(read_u32(sink.bytes, 20), 1364U + cell_count);
    CHECK_EQ(read_u32(sink.bytes, 24), kSimulationSize);
    CHECK_EQ(read_u32(sink.bytes, 28), kControllerSize);
    CHECK_EQ(read_u32(sink.bytes, 32), 256U);
    CHECK_EQ(read_u32(sink.bytes, 36), 128U);
    CHECK_EQ(read_u32(sink.bytes, 40), cell_count);
    CHECK_EQ(read_u32(sink.bytes, 44), 1U);
    CHECK_EQ(read_u32(sink.bytes, 48), 1U);
    CHECK_EQ(read_u16(sink.bytes, 52), 0U);
    CHECK_EQ(read_u16(sink.bytes, 54), 0U);
    CHECK_EQ(read_u64(sink.bytes, 56), 0U);
    CHECK_EQ(read_u64(sink.bytes, 64), 1U);
    CHECK_EQ(read_u64(sink.bytes, 72), 0U);
    CHECK_EQ(read_u64(sink.bytes, 80), session.simulation_hash());
    CHECK_EQ(read_u64(sink.bytes, 88), session.controller_hash());
    CHECK_EQ(read_u64(sink.bytes, 96), session.state_hash());

    nw::Crc32IsoHdlc header_crc;
    header_crc.update_bytes(sink.bytes.data(), kHeaderSize - 4);
    CHECK_EQ(read_u32(sink.bytes, kHeaderSize - 4), header_crc.value());

    nw::Crc32IsoHdlc footer_crc;
    footer_crc.update_bytes(sink.bytes.data(), sink.bytes.size() - 4);
    CHECK_EQ(read_u32(sink.bytes, sink.bytes.size() - 4), footer_crc.value());
}

TEST(snapshot_write_deterministic_and_read_only) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    const std::uint64_t simulation_hash = session.simulation_hash();
    const std::uint64_t controller_hash = session.controller_hash();
    const std::uint64_t state_hash = session.state_hash();

    CaptureSink first;
    CaptureSink second;
    CHECK(snapshot_ok(session, first));
    CHECK(snapshot_ok(session, second));
    CHECK(first.bytes == second.bytes);
    CHECK_EQ(session.simulation_hash(), simulation_hash);
    CHECK_EQ(session.controller_hash(), controller_hash);
    CHECK_EQ(session.state_hash(), state_hash);
}

TEST(snapshot_write_sink_errors_and_no_state_change) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const std::uint64_t before = session.state_hash();

    nw::SnapshotSink missing{};
    CHECK(nw::snapshot_write(session, missing) ==
          SnapshotError::InvalidArgument);

    CaptureSink partial;
    partial.accept_limit = 100;
    nw::SnapshotSink sink{};
    sink.context = &partial;
    sink.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(session, sink) == SnapshotError::IoError);
    CHECK(!partial.bytes.empty());
    CHECK_EQ(session.state_hash(), before);
}

TEST(snapshot_write_sections_contain_state) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));

    const std::size_t cell_count = session.simulation().world().cell_count();
    const std::size_t world = world_start();
    CHECK_EQ(read_i32(sink.bytes, world + 0),
             session.simulation().world().start_cave().x);
    CHECK_EQ(static_cast<std::uint8_t>(
                 sink.bytes[world + 16]),
             static_cast<std::uint8_t>(
                 session.simulation().world().cell(0, 0)));

    const std::size_t body_start = world + 16 + cell_count;
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[body_start]), 1U);
    CHECK_EQ(read_u32(sink.bytes, body_start + 1), 1U);
    CHECK_EQ(read_u32(sink.bytes, body_start + 13), 3U);
    CHECK_EQ(read_u32(sink.bytes, body_start + 17), 3U);

    const std::size_t organism = organism_slot_offset(cell_count, id.slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[organism]), 1U);
    CHECK_EQ(read_u32(sink.bytes, organism + 1), id.generation);
    CHECK_EQ(read_u32(sink.bytes, organism + 5), id.slot);
    CHECK_EQ(read_u32(sink.bytes, organism + 9), id.generation);
    CHECK_EQ(read_i32(sink.bytes, organism + 21),
             nw::kDefaultPhysiologyTuning.initial_energy -
                 nw::kDefaultPhysiologyTuning.basal_cost_per_tick);

    const std::size_t controller = controller_slot_offset(cell_count, 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[controller]), 1U);
    CHECK_EQ(read_u32(sink.bytes, controller + 1), id.slot);
    CHECK_EQ(read_u32(sink.bytes, controller + 5), id.generation);
    CHECK_EQ(read_u16(sink.bytes, controller + 9), 49U);
    CHECK_EQ(read_u16(sink.bytes, controller + 11), 0U);

    const std::size_t neuron = controller + 29 + 40 * 12;
    CHECK_EQ(read_u16(sink.bytes, neuron), 40U);
    CHECK_EQ(read_u16(sink.bytes, neuron + 2), 1U);
}

TEST(snapshot_write_body_slots_exact) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_generation(world, 1, 42);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));

    const std::size_t cell_count = world.cell_count();
    const nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);
    const nw::BodyId body_id = organism->body;
    const nw::Body* body = world.body(body_id);
    CHECK(body != nullptr);

    const std::size_t active = body_slot_offset(cell_count, body_id.slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active]), 1U);
    CHECK_EQ(read_u32(sink.bytes, active + 1), body_id.generation);
    CHECK_EQ(read_i32(sink.bytes, active + 5), body->x);
    CHECK_EQ(read_i32(sink.bytes, active + 9), body->y);
    CHECK_EQ(read_i32(sink.bytes, active + 13), body->width);
    CHECK_EQ(read_i32(sink.bytes, active + 17), body->height);

    const std::size_t free = body_slot_offset(cell_count, 1);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free]), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 1), 42U);
    CHECK_EQ(read_i32(sink.bytes, free + 5), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 9), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 13), 1);
    CHECK_EQ(read_i32(sink.bytes, free + 17), 1);

    CHECK_EQ(read_u32(sink.bytes, body_slot_offset(cell_count, 64)), 1U);
}

TEST(snapshot_write_organism_slots_exact) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);
    organism->phys.energy = 123;
    organism->phys.max_energy = 1000;
    organism->phys.health = 234;
    organism->phys.max_health = 2000;
    organism->phys.age_ticks = 77;
    organism->phys.alive = true;
    organism->intent = nw::MoveDir::NW;
    const nw::BodyId body_id = organism->body;
    nw::SimulationTestAccess::set_generation(simulation, 1, 42);

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));

    const std::size_t cell_count = session.simulation().world().cell_count();
    const std::size_t active = organism_slot_offset(cell_count, id.slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active]), 1U);
    CHECK_EQ(read_u32(sink.bytes, active + 1), id.generation);
    CHECK_EQ(read_u32(sink.bytes, active + 5), id.slot);
    CHECK_EQ(read_u32(sink.bytes, active + 9), id.generation);
    CHECK_EQ(read_u32(sink.bytes, active + 13), body_id.slot);
    CHECK_EQ(read_u32(sink.bytes, active + 17), body_id.generation);
    CHECK_EQ(read_i32(sink.bytes, active + 21), 123);
    CHECK_EQ(read_i32(sink.bytes, active + 25), 1000);
    CHECK_EQ(read_i32(sink.bytes, active + 29), 234);
    CHECK_EQ(read_i32(sink.bytes, active + 33), 2000);
    CHECK_EQ(read_u64(sink.bytes, active + 37), 77U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 45]), 1U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 46]),
             static_cast<std::uint8_t>(nw::MoveDir::NW));

    const std::size_t free = organism_slot_offset(cell_count, 1);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free]), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 1), 42U);
    CHECK_EQ(read_u32(sink.bytes, free + 5), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 9), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 13), nw::BodyId::kInvalidSlot);
    CHECK_EQ(read_u32(sink.bytes, free + 17), 0U);
    CHECK_EQ(read_i32(sink.bytes, free + 21), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 25), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 29), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 33), 0);
    CHECK_EQ(read_u64(sink.bytes, free + 37), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free + 45]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free + 46]), 0U);

    CHECK_EQ(read_u32(sink.bytes, simulation_start(cell_count) + 40), 1U);
}

TEST(snapshot_write_controller_empty_slot_exact) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());

    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    CHECK(nw::NeuralControllerTestAccess::is_empty(controller, 1));
    Network& network = nw::NeuralControllerTestAccess::network(controller, 1);
    nw::NetworkTestAccess::neuron(network, 0).id.generation = 7;
    nw::NetworkTestAccess::synapse(network, 1).id.generation = 9;

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));

    const std::size_t cell_count = session.simulation().world().cell_count();
    const std::size_t slot = controller_slot_offset(cell_count, 1);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[slot]), 0U);
    CHECK_EQ(read_u32(sink.bytes, slot + 1), 0U);
    CHECK_EQ(read_u32(sink.bytes, slot + 5), 0U);
    CHECK_EQ(read_u16(sink.bytes, slot + 9), 0U);
    CHECK_EQ(read_u16(sink.bytes, slot + 11), 0U);
    CHECK_EQ(read_u64(sink.bytes, slot + 13), 0U);
    CHECK_EQ(read_u32(sink.bytes, slot + 21), 1U);
    CHECK_EQ(read_u32(sink.bytes, slot + 25), 1U);

    const std::size_t neuron = neuron_slot_offset(cell_count, 1, 0);
    CHECK_EQ(read_u16(sink.bytes, neuron), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, neuron + 2), 7U);
    CHECK_EQ(read_i16(sink.bytes, neuron + 4), 0);
    CHECK_EQ(read_i16(sink.bytes, neuron + 6), 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 8]),
             static_cast<std::uint8_t>(nw::NeuronKind::Hidden));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 9]),
             static_cast<std::uint8_t>(nw::Activation::Identity));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 10]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 11]), 0U);

    const std::size_t synapse = synapse_slot_offset(cell_count, 1, 1);
    CHECK_EQ(read_u16(sink.bytes, synapse), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, synapse + 2), 9U);
    CHECK_EQ(read_u16(sink.bytes, synapse + 4), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, synapse + 6), 0U);
    CHECK_EQ(read_u16(sink.bytes, synapse + 8), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, synapse + 10), 0U);
    CHECK_EQ(read_i16(sink.bytes, synapse + 12), 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[synapse + 14]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[synapse + 15]), 0U);
}

TEST(snapshot_write_neuron_slots_exact) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());

    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    nw::Neuron& output = nw::NetworkTestAccess::neuron(network, 40);
    output.bias_q8_8 = -17;
    output.output_q8_8 = -5;
    output.kind = nw::NeuronKind::Output;
    output.activation = nw::Activation::Identity;
    output.channel = 0;
    output.flags = 0;
    const nw::NeuronId output_id = output.id;
    nw::NetworkTestAccess::neuron(network, 63).id.generation = 9;

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));

    const std::size_t cell_count = session.simulation().world().cell_count();
    const std::size_t active = neuron_slot_offset(cell_count, 0, 40);
    CHECK_EQ(read_u16(sink.bytes, active), output_id.slot);
    CHECK_EQ(read_u16(sink.bytes, active + 2), output_id.generation);
    CHECK_EQ(read_i16(sink.bytes, active + 4), -17);
    CHECK_EQ(read_i16(sink.bytes, active + 6), -5);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 8]),
             static_cast<std::uint8_t>(nw::NeuronKind::Output));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 9]),
             static_cast<std::uint8_t>(nw::Activation::Identity));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 10]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 11]), 0U);

    const std::size_t inactive = neuron_slot_offset(cell_count, 0, 63);
    CHECK_EQ(read_u16(sink.bytes, inactive), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, inactive + 2), 9U);
    CHECK_EQ(read_i16(sink.bytes, inactive + 4), 0);
    CHECK_EQ(read_i16(sink.bytes, inactive + 6), 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[inactive + 8]),
             static_cast<std::uint8_t>(nw::NeuronKind::Hidden));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[inactive + 9]),
             static_cast<std::uint8_t>(nw::Activation::Identity));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[inactive + 10]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[inactive + 11]), 0U);
}

TEST(snapshot_write_synapse_slots_exact) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());

    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    const nw::NeuronId from{0, 1};
    const nw::NeuronId to{40, 1};
    nw::SynapseId synapse_id{};
    CHECK(network.add_synapse(from, to, -257, synapse_id).ok());
    CHECK_EQ(synapse_id.slot, 0U);
    nw::NetworkTestAccess::synapse(network, 1).id.generation = 7;

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));

    const std::size_t cell_count = session.simulation().world().cell_count();
    const std::size_t active =
        synapse_slot_offset(cell_count, 0, synapse_id.slot);
    CHECK_EQ(read_u16(sink.bytes, active), synapse_id.slot);
    CHECK_EQ(read_u16(sink.bytes, active + 2), synapse_id.generation);
    CHECK_EQ(read_u16(sink.bytes, active + 4), from.slot);
    CHECK_EQ(read_u16(sink.bytes, active + 6), from.generation);
    CHECK_EQ(read_u16(sink.bytes, active + 8), to.slot);
    CHECK_EQ(read_u16(sink.bytes, active + 10), to.generation);
    CHECK_EQ(read_i16(sink.bytes, active + 12), -257);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 14]),
             nw::kSynapseFlagEnabled);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 15]), 0U);
    CHECK_EQ(read_u16(sink.bytes, controller_slot_offset(cell_count, 0) + 11),
             1U);

    const std::size_t inactive = synapse_slot_offset(cell_count, 0, 1);
    CHECK_EQ(read_u16(sink.bytes, inactive), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, inactive + 2), 7U);
    CHECK_EQ(read_u16(sink.bytes, inactive + 4), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, inactive + 6), 0U);
    CHECK_EQ(read_u16(sink.bytes, inactive + 8), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, inactive + 10), 0U);
    CHECK_EQ(read_i16(sink.bytes, inactive + 12), 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[inactive + 14]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[inactive + 15]), 0U);
}

TEST(snapshot_write_rejects_bad_session_before_sink) {
    SimulationSession uninitialized;
    CaptureSink uninitialized_sink;
    nw::SnapshotSink uninitialized_out{};
    uninitialized_out.context = &uninitialized_sink;
    uninitialized_out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(uninitialized, uninitialized_out) ==
          SnapshotError::InvalidSession);
    CHECK_EQ(uninitialized_sink.calls, 0U);
    CHECK(uninitialized_sink.bytes.empty());

    SimulationSession tuning_mismatch;
    CHECK(SimulationSession::create(make_session_config(), tuning_mismatch)
              .ok());
    nw::SimulationSessionTestAccess::tuning(tuning_mismatch)
        .move_cost_per_tick += 1;
    CaptureSink tuning_sink;
    nw::SnapshotSink tuning_out{};
    tuning_out.context = &tuning_sink;
    tuning_out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(tuning_mismatch, tuning_out) ==
          SnapshotError::InvalidSession);
    CHECK_EQ(tuning_sink.calls, 0U);
    CHECK(tuning_sink.bytes.empty());

    SimulationSession custom_factory_session;
    CHECK(SimulationSession::create(make_session_config(),
                                    custom_factory_session)
              .ok());
    nw::NeuralControllerTestAccess::set_factory(
        nw::SimulationSessionTestAccess::controller(custom_factory_session),
        NetworkFactory{&custom_factory, 0});
    CaptureSink custom_sink;
    nw::SnapshotSink custom_out{};
    custom_out.context = &custom_sink;
    custom_out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(custom_factory_session, custom_out) ==
          SnapshotError::UnsupportedFactory);
    CHECK_EQ(custom_sink.calls, 0U);
    CHECK(custom_sink.bytes.empty());

    std::uint64_t untouched = 17;
    CHECK(nw::snapshot_measure(tuning_mismatch, untouched) ==
          SnapshotError::InvalidSession);
    CHECK_EQ(untouched, 17ULL);
    CHECK(nw::snapshot_measure(custom_factory_session, untouched) ==
          SnapshotError::UnsupportedFactory);
    CHECK_EQ(untouched, 17ULL);
}

TEST(snapshot_write_reflects_world_and_controller_changes) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    CaptureSink before;
    CHECK(snapshot_ok(session, before));

    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    const CellType original = world.cell(0, 0);
    const CellType changed =
        original == CellType::Soil ? CellType::Empty : CellType::Soil;
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, changed));

    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    nw::NetworkTestAccess::synapse(network, 191).id.generation = 9;
    nw::NetworkTestAccess::neuron(network, 63).id.generation = 9;

    CaptureSink after;
    CHECK(snapshot_ok(session, after));
    CHECK(before.bytes != after.bytes);
}

TEST(snapshot_v1_rejects_item_state) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    int x = 0;
    int y = 0;
    CHECK(find_empty_cell(simulation.world(), x, y));
    nw::ItemId id{};
    CHECK(simulation.spawn_item(make_test_food(), x, y, id).ok());

    std::uint64_t size = 12345;
    CHECK(nw::snapshot_measure(session, size) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(size, 12345ULL);

    CaptureSink sink;
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(session, out) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(sink.calls, 0U);
    CHECK(sink.bytes.empty());

    CHECK(simulation.remove_item(id).ok());
    CHECK_EQ(simulation.world().item_count(), 0U);
    size = 54321;
    CHECK(nw::snapshot_measure(session, size) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(size, 54321ULL);

    CaptureSink after_removal;
    nw::SnapshotSink out2{};
    out2.context = &after_removal;
    out2.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(session, out2) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(after_removal.calls, 0U);
    CHECK(after_removal.bytes.empty());
}

TEST(snapshot_v1_restore_requires_pristine_item_registry) {
    SimulationSession source_session;
    CHECK(SimulationSession::create(make_session_config(), source_session).ok());
    CaptureSink captured;
    CHECK(snapshot_ok(source_session, captured));

    SimulationSession target_with_item;
    CHECK(SimulationSession::create(make_session_config(), target_with_item)
              .ok());
    Simulation& target_simulation =
        nw::SimulationSessionTestAccess::simulation(target_with_item);
    int x = 0;
    int y = 0;
    CHECK(find_empty_cell(target_simulation.world(), x, y));
    nw::ItemId item{};
    CHECK(target_simulation.spawn_item(make_test_food(), x, y, item).ok());

    BytesSource source;
    source.bytes = captured.bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &BytesSource::read;
    input.rewind = &BytesSource::rewind;
    input.size = &BytesSource::size;
    CHECK(nw::snapshot_restore(input, target_with_item) ==
          SnapshotError::TargetMismatch);

    SimulationSession pristine_target;
    CHECK(SimulationSession::create(make_session_config(), pristine_target)
              .ok());
    BytesSource source2;
    source2.bytes = captured.bytes;
    nw::SnapshotSource input2{};
    input2.context = &source2;
    input2.read = &BytesSource::read;
    input2.rewind = &BytesSource::rewind;
    input2.size = &BytesSource::size;
    CHECK(nw::snapshot_restore(input2, pristine_target) ==
          SnapshotError::None);
    CHECK_EQ(pristine_target.state_hash(), source_session.state_hash());
}

TEST(snapshot_v1_rejects_stage04_2_fatigue_and_inventory) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);

    organism->phys.fatigue = 1;
    std::uint64_t size = 777;
    CHECK(nw::snapshot_measure(session, size) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(size, 777ULL);

    CaptureSink sink;
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(session, out) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(sink.calls, 0U);
    CHECK(sink.bytes.empty());

    organism->phys.fatigue = 0;
    int x = 0;
    int y = 0;
    CHECK(find_empty_cell(simulation.world(), x, y));
    nw::ItemId item{};
    CHECK(simulation.spawn_item(make_test_food(), x, y, item).ok());
    nw::WorldTestAccess::set_item_carried(
        nw::SimulationTestAccess::world_mut(simulation), item, true);
    CHECK(organism->inventory.add(item));
    size = 888;
    CHECK(nw::snapshot_measure(session, size) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(size, 888ULL);

    CaptureSink inventory_sink;
    nw::SnapshotSink inventory_out{};
    inventory_out.context = &inventory_sink;
    inventory_out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(session, inventory_out) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(inventory_sink.calls, 0U);
}

TEST(snapshot_v1_restore_target_rejects_stage04_2_state) {
    SimulationSession source_session;
    CHECK(SimulationSession::create(make_session_config(), source_session).ok());
    CaptureSink captured;
    CHECK(snapshot_ok(source_session, captured));

    SimulationSession target;
    CHECK(SimulationSession::create(make_session_config(), target).ok());
    OrganismId id{};
    CHECK(target.spawn_in_cave(make_physiology(), id).ok());
    nw::Organism* organism = nw::SimulationTestAccess::organism_slot(
        nw::SimulationSessionTestAccess::simulation(target), id.slot);
    CHECK(organism != nullptr);
    organism->phys.fatigue = 1;

    BytesSource source;
    source.bytes = captured.bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &BytesSource::read;
    input.rewind = &BytesSource::rewind;
    input.size = &BytesSource::size;
    CHECK(nw::snapshot_restore(input, target) ==
          SnapshotError::TargetMismatch);
}

TEST(snapshot_v1_rejects_schema2_controller_state) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok()); // default factory builds schema v2

    std::uint64_t size = 444;
    CHECK(nw::snapshot_measure(session, size) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(size, 444ULL);

    CaptureSink sink;
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(session, out) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(sink.calls, 0U);
    CHECK(sink.bytes.empty());
}

TEST(snapshot_noexcept_contract) {
    static_assert(noexcept(nw::snapshot_measure(
                      std::declval<const SimulationSession&>(),
                      std::declval<std::uint64_t&>())),
                  "snapshot_measure must be noexcept");
    static_assert(noexcept(nw::snapshot_write(
                      std::declval<const SimulationSession&>(),
                      std::declval<nw::SnapshotSink&>())),
                  "snapshot_write must be noexcept");
    CHECK(true);
}

TEST(snapshot_v1_rejects_non_default_stage04_5_tuning) {
    const auto rejects = [](const nw::PhysiologyTuning& tuning) {
        SimulationSessionConfig config = make_session_config();
        config.tuning = tuning;
        SimulationSession session;
        CHECK(SimulationSession::create(config, session).ok());
        std::uint64_t size = 4321;
        CHECK(nw::snapshot_measure(session, size) ==
              SnapshotError::UnsupportedVersion);
        CHECK_EQ(size, 4321ULL);
    };

    nw::PhysiologyTuning t = nw::kDefaultPhysiologyTuning;
    t.fatigue_cost_at_max += 1;
    rejects(t);
    t = nw::kDefaultPhysiologyTuning;
    t.rest_energy_cost_per_tick += 1;
    rejects(t);
    t = nw::kDefaultPhysiologyTuning;
    t.rest_recovery_per_tick += 1;
    rejects(t);
}
