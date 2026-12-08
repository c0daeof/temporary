#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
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
using nw::SnapshotInfo;
using nw::SnapshotReadResult;
using nw::SnapshotSource;
using nw::World;

constexpr std::size_t kHeaderSize = 108;
constexpr std::size_t kWorldFixedSize = 1364;
constexpr std::size_t kSimulationSize = 1548;
constexpr std::size_t kBodySlotSize = 21;
constexpr std::size_t kOrganismSlotSize = 47;
constexpr std::size_t kControllerSlotSize = 3869;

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
        const std::size_t remaining =
            sink->accept_limit - sink->bytes.size();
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

struct VectorSource {
    std::vector<std::uint8_t> bytes;
    std::vector<std::uint8_t> changed;
    std::size_t pos = 0;
    std::size_t rewind_count = 0;
    std::size_t change_on_rewind = 0;
    std::uint64_t reported_size = 0;
    bool fail_rewind = false;
    bool fail_size = false;
    bool io_error = false;
    std::size_t io_error_at = std::numeric_limits<std::size_t>::max();
    std::size_t io_error_rewind = 0;
    bool unknown_read_result = false;

    static SnapshotReadResult read(void* context, void* data,
                                   std::size_t size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        if (source->unknown_read_result) {
            return static_cast<SnapshotReadResult>(3);
        }
        if (source->io_error && source->pos >= source->io_error_at &&
            (source->io_error_rewind == 0 ||
             source->rewind_count >= source->io_error_rewind)) {
            return SnapshotReadResult::IoError;
        }
        if (size > source->bytes.size() - source->pos) {
            return SnapshotReadResult::EndOfStream;
        }
        std::memcpy(data, source->bytes.data() + source->pos, size);
        source->pos += size;
        return SnapshotReadResult::Ok;
    }

    static bool rewind(void* context) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        if (source->fail_rewind) {
            return false;
        }
        ++source->rewind_count;
        source->pos = 0;
        if (source->change_on_rewind != 0 &&
            source->rewind_count == source->change_on_rewind) {
            source->bytes = source->changed;
        }
        return true;
    }

    static bool size(void* context, std::uint64_t& out_size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        if (source->fail_size) {
            return false;
        }
        out_size = source->reported_size != 0
                       ? source->reported_size
                       : static_cast<std::uint64_t>(source->bytes.size());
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

std::uint32_t u32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(
        bytes[offset] | (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
        (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
        (static_cast<std::uint32_t>(bytes[offset + 3]) << 24));
}

std::uint64_t u64(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    std::uint64_t value = 0;
    for (int shift = 0; shift < 64; shift += 8) {
        value |= static_cast<std::uint64_t>(
                     bytes[offset + static_cast<std::size_t>(shift / 8)])
                 << shift;
    }
    return value;
}

void put16(std::vector<std::uint8_t>& bytes, std::size_t offset,
           std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}

void put32(std::vector<std::uint8_t>& bytes, std::size_t offset,
           std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

void put64(std::vector<std::uint8_t>& bytes, std::size_t offset,
           std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

void fix_header_crc(std::vector<std::uint8_t>& bytes) {
    nw::Crc32IsoHdlc crc;
    crc.update_bytes(bytes.data(), kHeaderSize - 4);
    put32(bytes, kHeaderSize - 4, crc.value());
}

void fix_footer_crc(std::vector<std::uint8_t>& bytes) {
    nw::Crc32IsoHdlc crc;
    crc.update_bytes(bytes.data(), bytes.size() - 4);
    put32(bytes, bytes.size() - 4, crc.value());
}

std::vector<std::uint8_t> snapshot_bytes(const SimulationSession& session) {
    CaptureSink sink;
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write(session, out) == SnapshotError::None);
    return sink.bytes;
}

VectorSource make_source(std::vector<std::uint8_t> bytes) {
    VectorSource source;
    source.bytes = std::move(bytes);
    return source;
}

SnapshotSource source_of(VectorSource& source) {
    SnapshotSource out{};
    out.context = &source;
    out.read = &VectorSource::read;
    out.rewind = &VectorSource::rewind;
    out.size = &VectorSource::size;
    return out;
}

NetworkResult custom_factory(Network& out,
                             const NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    return NetworkResult{};
}

std::size_t simulation_start(std::size_t cell_count) {
    return kHeaderSize + kWorldFixedSize + cell_count;
}

std::size_t controller_start(std::size_t cell_count) {
    return simulation_start(cell_count) + kSimulationSize;
}

std::size_t body_offset(std::size_t cell_count, std::size_t slot) {
    return kHeaderSize + 16 + cell_count + slot * kBodySlotSize;
}

std::size_t organism_offset(std::size_t cell_count, std::size_t slot) {
    return simulation_start(cell_count) + 44 + slot * kOrganismSlotSize;
}

std::size_t controller_offset(std::size_t cell_count, std::size_t slot) {
    return controller_start(cell_count) + slot * kControllerSlotSize;
}

std::size_t neuron_offset(std::size_t cell_count, std::size_t slot,
                          std::size_t neuron) {
    return controller_offset(cell_count, slot) + 29 + neuron * 12;
}

std::size_t synapse_offset(std::size_t cell_count, std::size_t slot,
                           std::size_t synapse) {
    return controller_offset(cell_count, slot) + 29 + 64 * 12 + synapse * 16;
}

struct FreshTarget {
    std::unique_ptr<SimulationSession> session =
        std::make_unique<SimulationSession>();
    bool ok = false;
};

FreshTarget make_target(std::uint32_t width = 256, std::uint32_t height = 128,
                        std::uint64_t seed = 77) {
    FreshTarget target;
    target.ok =
        SimulationSession::create(make_session_config(width, height, seed),
                                  *target.session)
            .ok();
    return target;
}

} // namespace

TEST(snapshot_validate_round_trip_empty) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    VectorSource source = make_source(snapshot_bytes(session));
    SnapshotSource input = source_of(source);
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::None);
    CHECK_EQ(info.cell_count, 32768U);
    CHECK_EQ(info.world_width, 256U);
    CHECK_EQ(info.world_height, 128U);
    CHECK_EQ(info.tick_count, 0U);
    CHECK_EQ(info.simulation_hash, session.simulation_hash());
    CHECK_EQ(info.controller_hash, session.controller_hash());
    CHECK_EQ(info.state_hash, session.state_hash());
    CHECK_EQ(source.pos, 0U);
}

TEST(snapshot_restore_round_trip_empty_and_tick) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    const auto bytes = snapshot_bytes(session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::None);
    CHECK_EQ(target.session->simulation_hash(), session.simulation_hash());
    CHECK_EQ(target.session->controller_hash(), session.controller_hash());
    CHECK_EQ(target.session->state_hash(), session.state_hash());
    CHECK(snapshot_bytes(*target.session) == bytes);

    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    CHECK(nw::test::legacy_snapshot_tick(*target.session).ok());
    CHECK_EQ(session.state_hash(), target.session->state_hash());
    CHECK_EQ(session.simulation().world().cell(0, 0),
             target.session->simulation().world().cell(0, 0));
}

TEST(snapshot_restore_preserves_free_generations_and_synapse_state) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.remove_organism(id).ok());
    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 1);
    nw::NetworkTestAccess::neuron(network, 0).id.generation = 17;
    nw::NetworkTestAccess::synapse(network, 1).id.generation = 29;
    const auto bytes = snapshot_bytes(session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::None);
    CHECK(snapshot_bytes(*target.session) == bytes);
}

TEST(snapshot_restore_target_generation_history_allowed) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto bytes = snapshot_bytes(session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    OrganismId id{};
    CHECK(target.session->spawn_in_cave(make_physiology(), id).ok());
    CHECK(target.session->remove_organism(id).ok());
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::None);
}

TEST(snapshot_validate_source_callbacks) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    VectorSource source = make_source(snapshot_bytes(session));
    SnapshotSource input = source_of(source);
    SnapshotInfo info{};

    SnapshotSource no_read = input;
    no_read.read = nullptr;
    CHECK(nw::snapshot_validate(no_read, info) == SnapshotError::InvalidSource);
    SnapshotSource no_size = input;
    no_size.size = nullptr;
    CHECK(nw::snapshot_validate(no_size, info) == SnapshotError::InvalidSource);
    SnapshotSource no_rewind = input;
    no_rewind.rewind = nullptr;
    CHECK(nw::snapshot_validate(no_rewind, info) ==
          SnapshotError::SourceNotSeekable);

    VectorSource fail_size_source = make_source(snapshot_bytes(session));
    fail_size_source.fail_size = true;
    SnapshotSource fail_size = source_of(fail_size_source);
    CHECK(nw::snapshot_validate(fail_size, info) ==
          SnapshotError::InvalidSource);

    VectorSource fail_rewind_source = make_source(snapshot_bytes(session));
    fail_rewind_source.fail_rewind = true;
    SnapshotSource fail_rewind = source_of(fail_rewind_source);
    CHECK(nw::snapshot_validate(fail_rewind, info) ==
          SnapshotError::SourceNotSeekable);
}

TEST(snapshot_validate_source_size_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto bytes = snapshot_bytes(session);
    SnapshotInfo info{};

    VectorSource short_source = make_source(bytes);
    short_source.reported_size = bytes.size() - 1;
    SnapshotSource short_input = source_of(short_source);
    CHECK(nw::snapshot_validate(short_input, info) ==
          SnapshotError::SourceSizeMismatch);

    VectorSource long_source = make_source(bytes);
    long_source.reported_size = bytes.size() + 1;
    SnapshotSource long_input = source_of(long_source);
    CHECK(nw::snapshot_validate(long_input, info) ==
          SnapshotError::SourceSizeMismatch);

    VectorSource eof_source = make_source(bytes);
    eof_source.reported_size = bytes.size();
    eof_source.bytes.resize(bytes.size() - 1);
    SnapshotSource eof_input = source_of(eof_source);
    CHECK(nw::snapshot_validate(eof_input, info) == SnapshotError::Truncated);

    VectorSource io_source = make_source(bytes);
    io_source.io_error = true;
    io_source.io_error_at = 0;
    SnapshotSource io_input = source_of(io_source);
    CHECK(nw::snapshot_validate(io_input, info) == SnapshotError::IoError);
}

TEST(snapshot_validate_header_and_crc_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    put32(bytes, 0, 0x12345678U);
    check(bytes, SnapshotError::InvalidMagic);

    bytes = base;
    put16(bytes, 4, 2);
    check(bytes, SnapshotError::UnsupportedVersion);

    bytes = base;
    put16(bytes, 6, 100);
    check(bytes, SnapshotError::UnsupportedVersion);

    bytes = base;
    put32(bytes, 8, 1);
    check(bytes, SnapshotError::UnsupportedVersion);

    bytes = base;
    put16(bytes, 54, 1);
    check(bytes, SnapshotError::SchemaMismatch);

    bytes = base;
    put16(bytes, 52, 1);
    check(bytes, SnapshotError::UnsupportedFactory);

    bytes = base;
    put32(bytes, 44, 2);
    check(bytes, SnapshotError::SchemaMismatch);

    bytes = base;
    put32(bytes, 20, 0);
    check(bytes, SnapshotError::SchemaMismatch);

    bytes = base;
    put64(bytes, 12, 1);
    check(bytes, SnapshotError::SchemaMismatch);

    bytes = base;
    bytes[56] ^= 0x5AU;
    check(bytes, SnapshotError::BadChecksum);

    bytes = base;
    bytes.back() ^= 0x5AU;
    check(bytes, SnapshotError::BadChecksum);
}

TEST(snapshot_validate_structural_world_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    bytes[kHeaderSize + 16] = 2;
    check(bytes, SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, body_offset(cells, 0) + 5, 2);
    check(bytes, SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, body_offset(cells, 0) + 1, 0xFFFFFFFFU);
    bytes[body_offset(cells, 0)] = 2;
    bytes[body_offset(cells, 0) + 5] = 0;
    bytes[body_offset(cells, 0) + 6] = 0;
    bytes[body_offset(cells, 0) + 7] = 0;
    bytes[body_offset(cells, 0) + 8] = 0;
    bytes[body_offset(cells, 0) + 9] = 0;
    bytes[body_offset(cells, 0) + 10] = 0;
    bytes[body_offset(cells, 0) + 11] = 0;
    bytes[body_offset(cells, 0) + 12] = 0;
    bytes[body_offset(cells, 0) + 13] = 0;
    bytes[body_offset(cells, 0) + 14] = 0;
    bytes[body_offset(cells, 0) + 15] = 0;
    bytes[body_offset(cells, 0) + 16] = 1;
    bytes[body_offset(cells, 0) + 17] = 0;
    bytes[body_offset(cells, 0) + 18] = 0;
    bytes[body_offset(cells, 0) + 19] = 0;
    check(bytes, SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, body_offset(cells, 64), 2);
    check(bytes, SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_structural_organism_and_network_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    bytes[organism_offset(cells, 0) + 46] = 9;
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, simulation_start(cells) + 40, 1);
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    put16(bytes, neuron_offset(cells, 0, 0) + 4, 1);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    put16(bytes, synapse_offset(cells, 0, 0) + 12, 1);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    put32(bytes, controller_offset(cells, 0) + 21, 3);
    check(bytes, SnapshotError::InvalidNetwork);
}


TEST(snapshot_validate_bound_stale_and_empty_controller_states) {
    SimulationSession bound_session;
    CHECK(SimulationSession::create(make_session_config(), bound_session).ok());
    OrganismId id{};
    CHECK(bound_session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(bound_session).ok());
    auto bytes = snapshot_bytes(bound_session);
    VectorSource bound_source = make_source(bytes);
    SnapshotSource bound_input = source_of(bound_source);
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate(bound_input, info) == SnapshotError::None);

    CHECK(bound_session.remove_organism(id).ok());
    auto stale = snapshot_bytes(bound_session);
    VectorSource stale_source = make_source(stale);
    SnapshotSource stale_input = source_of(stale_source);
    CHECK(nw::snapshot_validate(stale_input, info) == SnapshotError::None);

    SimulationSession empty_controller_session;
    CHECK(SimulationSession::create(make_session_config(),
                                    empty_controller_session)
              .ok());
    CHECK(empty_controller_session.spawn_in_cave(make_physiology(), id).ok());
    auto empty = snapshot_bytes(empty_controller_session);
    VectorSource empty_source = make_source(empty);
    SnapshotSource empty_input = source_of(empty_source);
    CHECK(nw::snapshot_validate(empty_input, info) == SnapshotError::None);
}

TEST(snapshot_validate_failed_controller_state) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    network.clear();
    nw::NeuralControllerTestAccess::set_state(controller, 0, 2);
    const auto bytes = snapshot_bytes(session);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::None);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource restore_source = make_source(bytes);
    SnapshotSource restore_input = source_of(restore_source);
    CHECK(nw::snapshot_restore(restore_input, *target.session) ==
          SnapshotError::None);
    CHECK(snapshot_bytes(*target.session) == bytes);

    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    CHECK(nw::test::legacy_snapshot_tick(*target.session).ok());
    CHECK_EQ(session.state_hash(), target.session->state_hash());
}

TEST(snapshot_validate_retired_slots_round_trip) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId first{};
    CHECK(session.spawn_in_cave(make_physiology(), first).ok());
    CHECK(session.remove_organism(first).ok());
    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_generation(world, first.slot,
                                        std::numeric_limits<std::uint32_t>::max());
    nw::SimulationTestAccess::set_generation(
        simulation, first.slot, std::numeric_limits<std::uint32_t>::max());
    OrganismId second{};
    CHECK(session.spawn_in_cave(make_physiology(), second).ok());
    CHECK_EQ(second.slot, 1U);
    const auto bytes = snapshot_bytes(session);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::None);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource restore_source = make_source(bytes);
    SnapshotSource restore_input = source_of(restore_source);
    CHECK(nw::snapshot_restore(restore_input, *target.session) ==
          SnapshotError::None);
    CHECK(snapshot_bytes(*target.session) == bytes);

    const std::size_t cells = 32768;
    auto bad_body = bytes;
    put32(bad_body, body_offset(cells, first.slot) + 1,
          std::numeric_limits<std::uint32_t>::max() - 1);
    fix_footer_crc(bad_body);
    VectorSource bad_body_source = make_source(std::move(bad_body));
    SnapshotSource bad_body_input = source_of(bad_body_source);
    CHECK(nw::snapshot_validate(bad_body_input, info) ==
          SnapshotError::InvalidWorld);

    auto bad_organism = bytes;
    put32(bad_organism, organism_offset(cells, first.slot) + 1,
          std::numeric_limits<std::uint32_t>::max() - 1);
    fix_footer_crc(bad_organism);
    VectorSource bad_org_source = make_source(std::move(bad_organism));
    SnapshotSource bad_org_input = source_of(bad_org_source);
    CHECK(nw::snapshot_validate(bad_org_input, info) ==
          SnapshotError::InvalidOrganism);
}

TEST(snapshot_validate_body_on_soil_rejected) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    const nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);
    const nw::Body* body = world.body(organism->body);
    CHECK(body != nullptr);
    CHECK(nw::WorldTestAccess::set_cell(world, body->x, body->y,
                                        CellType::Soil));
    const auto bytes = snapshot_bytes(session);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_active_body_geometry_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    put32(bytes, body_offset(cells, 0) + 13, 0);
    check(bytes, SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, body_offset(cells, 0) + 5, 0xFFFFFFFFU);
    check(bytes, SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, body_offset(cells, 0) + 5, 1000000);
    check(bytes, SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_organism_active_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    put32(bytes, organism_offset(cells, id.slot) + 5, id.slot + 1);
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, organism_offset(cells, id.slot) + 1, 0);
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, organism_offset(cells, id.slot) + 13, 0xFFFFFFFFU);
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    bytes[organism_offset(cells, id.slot) + 45] = 0;
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    bytes[organism_offset(cells, id.slot) + 46] = 9;
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, simulation_start(cells) + 40, 0);
    check(bytes, SnapshotError::InvalidOrganism);
}

TEST(snapshot_validate_dead_active_organism_rejected) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);
    organism->phys.health = 0;
    organism->phys.alive = false;
    const auto bytes = snapshot_bytes(session);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::InvalidOrganism);
}

TEST(snapshot_validate_negative_scalar_values) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    put32(bytes, simulation_start(cells) + 8, 0xFFFFFFFFU);
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, organism_offset(cells, id.slot) + 21, 0xFFFFFFFFU);
    check(bytes, SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, body_offset(cells, 0) + 5, 0xFFFFFFFFU);
    check(bytes, SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_recurrent_output_ranges) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    put16(bytes, neuron_offset(cells, 0, 0) + 6, 1);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    put16(bytes, neuron_offset(cells, 0, 40) + 6, 300);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    bytes[neuron_offset(cells, 0, 40) + 9] = 1;
    put16(bytes, neuron_offset(cells, 0, 40) + 6,
          static_cast<std::uint16_t>(-1));
    check(bytes, SnapshotError::InvalidNetwork);
}

TEST(snapshot_validate_section_tick_mismatch) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    auto bytes = snapshot_bytes(session);
    const std::size_t cells = 32768;
    put64(bytes, simulation_start(cells), 1);
    fix_footer_crc(bytes);
    VectorSource source = make_source(std::move(bytes));
    SnapshotSource input = source_of(source);
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::SchemaMismatch);
}

TEST(snapshot_validate_and_restore_failed_slot_target_mismatch) {
    SimulationSession source_session;
    CHECK(SimulationSession::create(make_session_config(), source_session).ok());
    const auto bytes = snapshot_bytes(source_session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(*target.session);
    nw::NeuralControllerTestAccess::set_state(controller, 0, 2);
    const auto before = snapshot_bytes(*target.session);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) ==
          SnapshotError::TargetMismatch);
    CHECK(snapshot_bytes(*target.session) == before);
}

TEST(snapshot_restore_target_custom_factory_and_tuning_mismatch) {
    SimulationSession source_session;
    CHECK(SimulationSession::create(make_session_config(), source_session).ok());
    const auto bytes = snapshot_bytes(source_session);

    FreshTarget custom_target = make_target();
    CHECK(custom_target.ok);
    nw::NeuralControllerTestAccess::set_factory(
        nw::SimulationSessionTestAccess::controller(*custom_target.session),
        NetworkFactory{&custom_factory, 0});
    VectorSource custom_source = make_source(bytes);
    SnapshotSource custom_input = source_of(custom_source);
    CHECK(nw::snapshot_restore(custom_input, *custom_target.session) ==
          SnapshotError::TargetMismatch);

    FreshTarget tuning_target = make_target();
    CHECK(tuning_target.ok);
    nw::SimulationSessionTestAccess::tuning(*tuning_target.session)
        .move_cost_per_tick += 1;
    const std::uint64_t tuning_before = tuning_target.session->state_hash();
    VectorSource tuning_source = make_source(bytes);
    SnapshotSource tuning_input = source_of(tuning_source);
    CHECK(nw::snapshot_restore(tuning_input, *tuning_target.session) ==
          SnapshotError::TargetMismatch);
    CHECK_EQ(tuning_target.session->state_hash(), tuning_before);
}

TEST(snapshot_validate_truncation_at_boundaries) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    const std::array<std::size_t, 5> cuts = {1, 8, 108, 200, base.size() - 1};
    for (std::size_t cut : cuts) {
        VectorSource source = make_source(base);
        source.reported_size = base.size();
        source.bytes.resize(cut);
        SnapshotSource input = source_of(source);
        SnapshotInfo info{};
        CHECK(nw::snapshot_validate(input, info) == SnapshotError::Truncated);
    }
}

TEST(snapshot_source_footer_change_between_passes_invalidates_target) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    auto changed = base;
    changed.back() ^= 0x5AU;

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(base);
    source.changed = changed;
    source.change_on_rewind = 2;
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) ==
          SnapshotError::BadChecksum);
    CHECK(!target.session->tick().ok());
}

TEST(snapshot_restore_old_session_unchanged_on_failure) {
    SimulationSession old_session;
    CHECK(SimulationSession::create(make_session_config(), old_session).ok());
    OrganismId id{};
    CHECK(old_session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(old_session).ok());
    const std::uint64_t old_hash = old_session.state_hash();
    const auto old_bytes = snapshot_bytes(old_session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    auto broken = old_bytes;
    broken[kHeaderSize + 16] =
        broken[kHeaderSize + 16] == static_cast<std::uint8_t>(CellType::Empty)
            ? static_cast<std::uint8_t>(CellType::Soil)
            : static_cast<std::uint8_t>(CellType::Empty);
    VectorSource source = make_source(broken);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) != SnapshotError::None);
    CHECK_EQ(old_session.state_hash(), old_hash);
    CHECK(snapshot_bytes(old_session) == old_bytes);
}


TEST(snapshot_validate_body_overlap_and_ownership) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    std::array<OrganismId, 2> ids{};
    CHECK(session.spawn_initial_group(make_physiology(), 2, ids.data(),
                                      ids.size())
              .ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    put32(bytes, body_offset(cells, 1) + 5, u32(base, body_offset(cells, 0) + 5));
    put32(bytes, body_offset(cells, 1) + 9, u32(base, body_offset(cells, 0) + 9));
    check(bytes, SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, organism_offset(cells, 1) + 13,
          u32(base, organism_offset(cells, 0) + 13));
    put32(bytes, organism_offset(cells, 1) + 17,
          u32(base, organism_offset(cells, 0) + 17));
    check(bytes, SnapshotError::InvalidOrganism);
}

TEST(snapshot_validate_controller_slot_invariants) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    bytes[controller_offset(cells, 0)] = 3;
    check(bytes, SnapshotError::InvalidBinding);

    bytes = base;
    put32(bytes, controller_offset(cells, 0) + 1, 1);
    check(bytes, SnapshotError::InvalidBinding);

    bytes = base;
    put32(bytes, controller_offset(cells, 0) + 13, 1);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    put32(bytes, controller_offset(cells, 0) + 21, 3);
    check(bytes, SnapshotError::InvalidNetwork);

    SimulationSession bound_session;
    CHECK(SimulationSession::create(make_session_config(), bound_session).ok());
    OrganismId id{};
    CHECK(bound_session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(bound_session).ok());
    const auto bound = snapshot_bytes(bound_session);
    auto failed = bound;
    failed[controller_offset(cells, 0)] = 2;
    check(failed, SnapshotError::InvalidNetwork);

    auto bad_binding = bound;
    put32(bad_binding, controller_offset(cells, 0) + 1, 1);
    check(bad_binding, SnapshotError::InvalidBinding);
}

TEST(snapshot_validate_network_synapse_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    nw::SynapseId synapse{};
    CHECK(network.add_synapse(nw::NeuronId{0, 1}, nw::NeuronId{40, 1}, 10,
                              synapse)
              .ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes, SnapshotError expected) {
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == expected);
    };

    auto bytes = base;
    put16(bytes, synapse_offset(cells, 0, 0) + 12, 2000);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    put16(bytes, synapse_offset(cells, 0, 0) + 2, 0);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    put16(bytes, synapse_offset(cells, 0, 0) + 6, 0);
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    bytes[synapse_offset(cells, 0, 0) + 15] = 1;
    check(bytes, SnapshotError::InvalidNetwork);

    bytes = base;
    const std::size_t second = synapse_offset(cells, 0, 1);
    std::memcpy(bytes.data() + second, bytes.data() + synapse_offset(cells, 0, 0),
                16);
    put16(bytes, second + 2, 2);
    check(bytes, SnapshotError::InvalidNetwork);
}

TEST(snapshot_validate_header_dimension_overflow) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    SnapshotInfo info{};

    auto bytes = snapshot_bytes(session);
    put32(bytes, 32, 0xFFFFFFFFU);
    fix_header_crc(bytes);
    fix_footer_crc(bytes);
    VectorSource source = make_source(std::move(bytes));
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::InvalidWorld);

    bytes = snapshot_bytes(session);
    put32(bytes, 40, 10);
    fix_header_crc(bytes);
    fix_footer_crc(bytes);
    VectorSource source2 = make_source(std::move(bytes));
    SnapshotSource input2 = source_of(source2);
    CHECK(nw::snapshot_validate(input2, info) == SnapshotError::InvalidWorld);
}

TEST(snapshot_restore_repeated_fresh_targets) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(session).ok());
    const auto bytes = snapshot_bytes(session);

    FreshTarget first = make_target();
    FreshTarget second = make_target(256, 128, 999);
    CHECK(first.ok);
    CHECK(second.ok);
    VectorSource first_source = make_source(bytes);
    SnapshotSource first_input = source_of(first_source);
    CHECK(nw::snapshot_restore(first_input, *first.session) ==
          SnapshotError::None);
    VectorSource second_source = make_source(bytes);
    SnapshotSource second_input = source_of(second_source);
    CHECK(nw::snapshot_restore(second_input, *second.session) ==
          SnapshotError::None);
    CHECK_EQ(first.session->state_hash(), second.session->state_hash());
    CHECK(snapshot_bytes(*first.session) == bytes);
    CHECK(snapshot_bytes(*second.session) == bytes);
}

TEST(snapshot_unknown_read_result_rejected) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto bytes = snapshot_bytes(session);
    SnapshotInfo info{};

    VectorSource source = make_source(bytes);
    source.unknown_read_result = true;
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_validate(input, info) == SnapshotError::IoError);
    CHECK_EQ(info.world_width, 0U);

    FreshTarget target = make_target();
    CHECK(target.ok);
    const auto before = snapshot_bytes(*target.session);
    VectorSource restore_source = make_source(bytes);
    restore_source.unknown_read_result = true;
    SnapshotSource restore_input = source_of(restore_source);
    CHECK(nw::snapshot_restore(restore_input, *target.session) ==
          SnapshotError::IoError);
    CHECK(snapshot_bytes(*target.session) == before);
}

TEST(snapshot_restore_signed_weight_bias_output_round_trip) {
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
    nw::SynapseId synapse{};
    CHECK(network.add_synapse(nw::NeuronId{0, 1}, nw::NeuronId{40, 1}, -257,
                              synapse)
              .ok());
    const auto bytes = snapshot_bytes(session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::None);
    CHECK(snapshot_bytes(*target.session) == bytes);

    NeuralController& target_controller =
        nw::SimulationSessionTestAccess::controller(*target.session);
    Network& target_network =
        nw::NeuralControllerTestAccess::network(target_controller, 0);
    const nw::Neuron& target_output =
        nw::NetworkTestAccess::neuron(target_network, 40);
    CHECK_EQ(target_output.bias_q8_8, -17);
    CHECK_EQ(target_output.output_q8_8, -5);
    const nw::Synapse* target_synapse = target_network.synapse(synapse);
    CHECK(target_synapse != nullptr);
    CHECK_EQ(target_synapse->weight_q8_8, -257);
}

TEST(snapshot_restore_target_retired_generation_history_allowed) {
    SimulationSession source_session;
    CHECK(SimulationSession::create(make_session_config(), source_session).ok());
    const auto bytes = snapshot_bytes(source_session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(*target.session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    OrganismId first{};
    CHECK(target.session->spawn_in_cave(make_physiology(), first).ok());
    CHECK_EQ(first.slot, 0U);
    CHECK(target.session->remove_organism(first).ok());
    nw::WorldTestAccess::set_generation(
        world, first.slot, std::numeric_limits<std::uint32_t>::max());
    nw::SimulationTestAccess::set_generation(
        simulation, first.slot, std::numeric_limits<std::uint32_t>::max());
    OrganismId second{};
    CHECK(target.session->spawn_in_cave(make_physiology(), second).ok());
    CHECK_EQ(second.slot, 1U);
    CHECK(target.session->remove_organism(second).ok());
    CHECK_EQ(simulation.organism_count(), 0U);
    CHECK_EQ(world.body_count(), 0U);
    const std::size_t cells = 32768;
    const auto target_before = snapshot_bytes(*target.session);
    CHECK_EQ(static_cast<std::uint8_t>(target_before[body_offset(cells, 0)]),
             2U);
    CHECK_EQ(u32(target_before, body_offset(cells, 0) + 1),
             std::numeric_limits<std::uint32_t>::max());
    CHECK_EQ(static_cast<std::uint8_t>(
                 target_before[organism_offset(cells, 0)]),
             2U);
    CHECK_EQ(u32(target_before, organism_offset(cells, 0) + 1),
             std::numeric_limits<std::uint32_t>::max());

    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::None);
    CHECK_EQ(target.session->state_hash(), source_session.state_hash());
    CHECK(snapshot_bytes(*target.session) == bytes);
}

TEST(snapshot_validate_hash_mismatch) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    SnapshotInfo info{};

    auto check = [&](std::vector<std::uint8_t> bytes) {
        fix_header_crc(bytes);
        fix_footer_crc(bytes);
        VectorSource source = make_source(std::move(bytes));
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_validate(input, info) == SnapshotError::HashMismatch);
    };

    auto bytes = base;
    put64(bytes, 80, u64(bytes, 80) ^ 1U);
    check(bytes);

    bytes = base;
    put64(bytes, 88, u64(bytes, 88) ^ 1U);
    check(bytes);

    bytes = base;
    put64(bytes, 96, u64(bytes, 96) ^ 1U);
    check(bytes);
}

TEST(snapshot_restore_validation_error_leaves_target_unchanged) {
    SimulationSession source_session;
    CHECK(SimulationSession::create(make_session_config(), source_session).ok());
    const auto base = snapshot_bytes(source_session);
    auto broken = base;
    broken[kHeaderSize + 16] =
        broken[kHeaderSize + 16] == static_cast<std::uint8_t>(CellType::Empty)
            ? static_cast<std::uint8_t>(CellType::Soil)
            : static_cast<std::uint8_t>(CellType::Empty);

    FreshTarget target = make_target();
    CHECK(target.ok);
    const auto target_before = snapshot_bytes(*target.session);
    const std::uint64_t target_hash = target.session->state_hash();

    VectorSource source = make_source(broken);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::BadChecksum);
    CHECK(snapshot_bytes(*target.session) == target_before);
    CHECK_EQ(target.session->state_hash(), target_hash);

    VectorSource good_source = make_source(base);
    SnapshotSource good_input = source_of(good_source);
    CHECK(nw::snapshot_restore(good_input, *target.session) == SnapshotError::None);
}

TEST(snapshot_restore_target_mismatch_unchanged) {
    SimulationSession source_session;
    CHECK(SimulationSession::create(make_session_config(), source_session).ok());
    const auto base = snapshot_bytes(source_session);

    SimulationSession uninitialized;
    VectorSource source1 = make_source(base);
    SnapshotSource input1 = source_of(source1);
    CHECK(nw::snapshot_restore(input1, uninitialized) ==
          SnapshotError::TargetMismatch);

    FreshTarget wrong_dims = make_target(128, 64);
    CHECK(wrong_dims.ok);
    const auto before = snapshot_bytes(*wrong_dims.session);
    VectorSource source2 = make_source(base);
    SnapshotSource input2 = source_of(source2);
    CHECK(nw::snapshot_restore(input2, *wrong_dims.session) ==
          SnapshotError::TargetMismatch);
    CHECK(snapshot_bytes(*wrong_dims.session) == before);

    FreshTarget active = make_target();
    CHECK(active.ok);
    OrganismId id{};
    CHECK(active.session->spawn_in_cave(make_physiology(), id).ok());
    const auto active_before = snapshot_bytes(*active.session);
    VectorSource source3 = make_source(base);
    SnapshotSource input3 = source_of(source3);
    CHECK(nw::snapshot_restore(input3, *active.session) ==
          SnapshotError::TargetMismatch);
    CHECK(snapshot_bytes(*active.session) == active_before);

    FreshTarget bound = make_target();
    CHECK(bound.ok);
    CHECK(bound.session->spawn_in_cave(make_physiology(), id).ok());
    CHECK(nw::test::legacy_snapshot_tick(*bound.session).ok());
    const auto bound_before = snapshot_bytes(*bound.session);
    VectorSource source4 = make_source(base);
    SnapshotSource input4 = source_of(source4);
    CHECK(nw::snapshot_restore(input4, *bound.session) ==
          SnapshotError::TargetMismatch);
    CHECK(snapshot_bytes(*bound.session) == bound_before);
}

TEST(snapshot_restore_allowed_target_seed_factory_and_tuning) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto bytes = snapshot_bytes(session);

    SimulationSessionConfig target_config = make_session_config(256, 128, 900);
    target_config.tuning.move_cost_per_tick += 1;
    target_config.factory.seed = 555;
    FreshTarget target;
    target.ok = SimulationSession::create(target_config, *target.session).ok();
    CHECK(target.ok);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::None);
    CHECK(snapshot_bytes(*target.session) == bytes);
    CHECK_EQ(nw::SimulationSessionTestAccess::tuning(*target.session)
                 .move_cost_per_tick,
             nw::kDefaultPhysiologyTuning.move_cost_per_tick);
}

TEST(snapshot_source_change_header_between_passes) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    auto changed = base;
    changed[40] ^= 0x01U;
    fix_header_crc(changed);
    fix_footer_crc(changed);

    FreshTarget target = make_target();
    CHECK(target.ok);
    const auto before = snapshot_bytes(*target.session);
    VectorSource source = make_source(base);
    source.changed = changed;
    source.change_on_rewind = 2;
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) ==
          SnapshotError::SourceChanged);
    CHECK(snapshot_bytes(*target.session) == before);
}

TEST(snapshot_source_change_payload_between_passes_invalidates_target) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    auto changed = base;
    changed[kHeaderSize + 16] =
        changed[kHeaderSize + 16] == static_cast<std::uint8_t>(CellType::Soil)
            ? static_cast<std::uint8_t>(CellType::Empty)
            : static_cast<std::uint8_t>(CellType::Soil);
    fix_footer_crc(changed);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(base);
    source.changed = changed;
    source.change_on_rewind = 2;
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) ==
          SnapshotError::SourceChanged);
    CHECK(!target.session->tick().ok());
    CHECK(!target.session->reset().ok());
    VectorSource retry_source = make_source(base);
    SnapshotSource retry_input = source_of(retry_source);
    CHECK(nw::snapshot_restore(retry_input, *target.session) ==
          SnapshotError::TargetMismatch);
}

TEST(snapshot_source_structural_change_second_pass_invalidates_target) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    auto changed = base;
    changed[kHeaderSize + 16] = 2;
    fix_footer_crc(changed);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(base);
    source.changed = changed;
    source.change_on_rewind = 2;
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) ==
          SnapshotError::InvalidWorld);
    CHECK(!target.session->tick().ok());
}

TEST(snapshot_source_size_change_between_passes) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);
    auto changed = base;
    changed.push_back(0);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(base);
    source.changed = changed;
    source.change_on_rewind = 2;
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) ==
          SnapshotError::SourceSizeMismatch);
}

TEST(snapshot_restore_io_error_during_apply) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    const auto base = snapshot_bytes(session);

    FreshTarget target = make_target();
    CHECK(target.ok);
    VectorSource source = make_source(base);
    source.io_error = true;
    source.io_error_at = kHeaderSize + 100;
    source.io_error_rewind = 2;
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::IoError);
    CHECK(!target.session->tick().ok());
}

TEST(snapshot_validate_out_info_unchanged_on_error) {
    SnapshotInfo info{};
    info.world_width = 12345;
    VectorSource source = make_source({1, 2, 3});
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_validate(input, info) != SnapshotError::None);
    CHECK_EQ(info.world_width, 12345U);
}


TEST(snapshot_restore_first_pass_errors_keep_target_usable) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t cells = 32768;

    std::vector<std::vector<std::uint8_t>> broken;
    auto bytes = base;
    put32(bytes, 0, 0x12345678U);
    broken.push_back(bytes);
    bytes = base;
    bytes.back() ^= 0x5AU;
    broken.push_back(bytes);
    bytes = base;
    bytes[kHeaderSize + 16] = 2;
    fix_footer_crc(bytes);
    broken.push_back(bytes);
    bytes = base;
    put64(bytes, 80, u64(bytes, 80) ^ 1U);
    fix_header_crc(bytes);
    fix_footer_crc(bytes);
    broken.push_back(bytes);
    bytes = base;
    put32(bytes, body_offset(cells, 0) + 5, 0xFFFFFFFFU);
    fix_footer_crc(bytes);
    broken.push_back(bytes);

    for (const auto& payload : broken) {
        FreshTarget target = make_target();
        CHECK(target.ok);
        const auto before = snapshot_bytes(*target.session);
        const std::uint64_t before_hash = target.session->state_hash();
        VectorSource source = make_source(payload);
        SnapshotSource input = source_of(source);
        CHECK(nw::snapshot_restore(input, *target.session) != SnapshotError::None);
        CHECK(snapshot_bytes(*target.session) == before);
        CHECK_EQ(target.session->state_hash(), before_hash);
        VectorSource good_source = make_source(base);
        SnapshotSource good_input = source_of(good_source);
        CHECK(nw::snapshot_restore(good_input, *target.session) ==
              SnapshotError::None);
    }
}

TEST(snapshot_restore_max_world) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(1024, 1024, 3), session)
              .ok());
    const auto bytes = snapshot_bytes(session);
    CHECK_EQ(bytes.size(), std::size_t{1175408});
    FreshTarget target = make_target(1024, 1024);
    CHECK(target.ok);
    VectorSource source = make_source(bytes);
    SnapshotSource input = source_of(source);
    CHECK(nw::snapshot_restore(input, *target.session) == SnapshotError::None);
    CHECK_EQ(target.session->state_hash(), session.state_hash());
    CHECK(snapshot_bytes(*target.session) == bytes);
}

TEST(snapshot_noexcept_restore_contract) {
    static_assert(noexcept(nw::snapshot_validate(
                      std::declval<SnapshotSource&>(),
                      std::declval<SnapshotInfo&>())),
                  "snapshot_validate must be noexcept");
    static_assert(noexcept(nw::snapshot_restore(
                      std::declval<SnapshotSource&>(),
                      std::declval<SimulationSession&>())),
                  "snapshot_restore must be noexcept");
    CHECK(true);
}
