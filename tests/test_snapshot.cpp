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

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<CaptureSink*>(context);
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

std::size_t controller_slot_offset(std::size_t cell_count, std::size_t slot) {
    return controller_start(cell_count) + slot * 3869;
}

bool snapshot_ok(const SimulationSession& session, CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_write(session, out) == SnapshotError::None;
}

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
    CHECK(session.tick().ok());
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
    CHECK(session.tick().ok());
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
    nw::NetworkTestAccess::synapse(network, 191).weight_q8_8 = 123;
    nw::NetworkTestAccess::neuron(network, 63).id.generation = 9;

    CaptureSink after;
    CHECK(snapshot_ok(session, after));
    CHECK(before.bytes != after.bytes);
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
