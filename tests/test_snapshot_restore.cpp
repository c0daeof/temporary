#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include "neural_controller_test_access.h"
#include "neural_network_test_access.h"
#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "snapshot_v2_layout.h"
#include "world_test_access.h"
#include "neuralworld/crc32.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/snapshot.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/world.h"

namespace {

using nw::Config;
using nw::Network;
using nw::NetworkFactory;
using nw::NeuralController;
using nw::Simulation;
using nw::World;
using nw::OrganismId;
using nw::Physiology;
using nw::SimulationSession;
using nw::SimulationSessionConfig;
using nw::SnapshotError;
using nw::SnapshotInfo;
using nw::SnapshotReadResult;
using nw::SnapshotSource;

namespace v2 = nw::test::snapshot_v2;

constexpr std::size_t kCells = 256 * 128;
const std::size_t kFooterOffset = v2::footer_offset(kCells);

struct CaptureSink {
    std::vector<std::uint8_t> bytes;

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<CaptureSink*>(context);
        const auto* source = static_cast<const std::uint8_t*>(data);
        try {
            sink->bytes.insert(sink->bytes.end(), source, source + size);
        } catch (...) {
            return false;
        }
        return true;
    }
};

struct VectorSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;
    std::uint64_t reported_size = 0;
    std::size_t fail_after = std::numeric_limits<std::size_t>::max();
    bool fail_rewind = false;
    bool fail_size = false;

    static SnapshotReadResult read(void* context, void* data,
                                   std::size_t size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        if (source->pos >= source->fail_after ||
            size > source->fail_after - source->pos) {
            return SnapshotReadResult::IoError;
        }
        if (source->pos > source->bytes.size() ||
            size > source->bytes.size() - source->pos) {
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
        source->pos = 0;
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
    config.factory.build = &nw::build_default_network_schema2;
    return config;
}

Physiology make_physiology() {
    Physiology physiology{};
    physiology.energy = nw::kDefaultPhysiologyTuning.initial_energy;
    physiology.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    physiology.health = nw::kDefaultPhysiologyTuning.initial_health;
    physiology.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    physiology.max_fatigue = nw::kDefaultPhysiologyTuning.max_fatigue;
    physiology.age_ticks = 0;
    physiology.alive = true;
    return physiology;
}

nw::ItemValue make_food() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = 3;
    value.unit_mass = 120;
    value.unit_nutrition = 4000;
    value.freshness = 900;
    value.decay_per_tick = 5;
    return value;
}

std::uint16_t u16(const std::vector<std::uint8_t>& bytes, std::size_t off) {
    return static_cast<std::uint16_t>(
        bytes[off] | (static_cast<std::uint16_t>(bytes[off + 1]) << 8));
}
std::uint32_t u32(const std::vector<std::uint8_t>& bytes, std::size_t off) {
    std::uint32_t value = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        value |= static_cast<std::uint32_t>(
                     bytes[off + static_cast<std::size_t>(shift / 8)])
                 << shift;
    }
    return value;
}
void put16(std::vector<std::uint8_t>& bytes, std::size_t off,
           std::uint16_t value) {
    bytes[off] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[off + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}
void put32(std::vector<std::uint8_t>& bytes, std::size_t off,
           std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[off + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}
void put64(std::vector<std::uint8_t>& bytes, std::size_t off,
           std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) {
        bytes[off + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

void fix_footer_crc(std::vector<std::uint8_t>& bytes) {
    const std::size_t footer = v2::footer_offset(kCells);
    nw::Crc32IsoHdlc crc;
    crc.update_bytes(bytes.data(), footer);
    put32(bytes, footer, crc.value());
}

std::vector<std::uint8_t> snapshot_bytes(const SimulationSession& session) {
    CaptureSink sink;
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write_v2(session, out) == SnapshotError::None);
    return sink.bytes;
}

SnapshotError validate_bytes(std::vector<std::uint8_t> bytes,
                             SnapshotInfo* info = nullptr) {
    VectorSource source;
    source.bytes = std::move(bytes);
    SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    SnapshotInfo local{};
    return nw::snapshot_validate_v2(input, info != nullptr ? *info : local);
}

SnapshotError restore_bytes(std::vector<std::uint8_t> bytes,
                            SimulationSession& target) {
    VectorSource source;
    source.bytes = std::move(bytes);
    SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_restore_v2(input, target);
}

void create_session(SimulationSession& session, std::uint32_t w = 256,
                    std::uint32_t h = 128, std::uint64_t seed = 1) {
    CHECK(SimulationSession::create(make_session_config(w, h, seed), session)
              .ok());
}

nw::ItemId spawn_item(SimulationSession& session) {
    nw::Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    nw::World& world = nw::SimulationTestAccess::world_mut(simulation);
    int x = 0;
    int y = 0;
    for (int yy = 0; yy < static_cast<int>(world.height()); ++yy) {
        for (int xx = 0; xx < static_cast<int>(world.width()); ++xx) {
            if (world.cell(xx, yy) == nw::CellType::Empty &&
                !world.body_at(xx, yy, nullptr) &&
                !world.item_at(xx, yy, nullptr)) {
                x = xx;
                y = yy;
                goto found;
            }
        }
    }
    found:
    nw::ItemId id{};
    CHECK(session.spawn_item(make_food(), x, y, id).ok());
    return id;
}

std::size_t body_offset(std::size_t slot) {
    return v2::body_slot_offset(kCells, slot);
}

std::size_t item_offset(std::size_t slot) {
    return v2::item_slot_offset(kCells, slot);
}

std::size_t organism_offset(std::size_t slot) {
    return v2::organism_slot_offset(kCells, slot);
}

std::size_t controller_offset(std::size_t slot) {
    return v2::controller_slot_offset(kCells, slot);
}

std::size_t neuron_offset(std::size_t cslot, std::size_t nslot) {
    return v2::neuron_offset(kCells, cslot, nslot);
}

std::size_t synapse_offset(std::size_t cslot, std::size_t sslot) {
    return v2::synapse_offset(kCells, cslot, sslot);
}

} // namespace

TEST(snapshot_validate_round_trip_empty) {
    SimulationSession session;
    create_session(session);
    const auto bytes = snapshot_bytes(session);
    SnapshotInfo info{};
    CHECK(validate_bytes(bytes, &info) == SnapshotError::None);
    CHECK_EQ(info.format_version, std::uint16_t{2});
    CHECK_EQ(info.input_schema_version, 2U);
    CHECK_EQ(info.output_schema_version, 2U);
    CHECK_EQ(info.world_width, 256U);
    CHECK_EQ(info.world_height, 128U);
    CHECK_EQ(info.cell_count, static_cast<std::uint32_t>(kCells));
    CHECK_EQ(info.config_seed, 1ULL);
    CHECK_EQ(info.tick_count, 0ULL);
    CHECK_EQ(info.state_hash, session.state_hash());
}

TEST(snapshot_restore_round_trip_empty_and_tick) {
    SimulationSession source;
    create_session(source);
    CHECK(source.tick().ok());
    CHECK(source.tick().ok());
    const auto bytes = snapshot_bytes(source);

    SimulationSession target; // default-constructed, not initialized
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.state_hash(), source.state_hash());
    CHECK(snapshot_bytes(target) == bytes);
    CHECK(target.tick().ok());
    CHECK(source.tick().ok());
    CHECK_EQ(target.state_hash(), source.state_hash());
}

TEST(snapshot_restore_into_initialized_empty) {
    SimulationSession source;
    create_session(source, 64, 32, 4);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    const auto bytes = snapshot_bytes(source);

    SimulationSession target;
    create_session(target, 64, 32, 5);
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.state_hash(), source.state_hash());
    CHECK(snapshot_bytes(target) == bytes);
    CHECK(target.simulation().organism(id) != nullptr);
}

TEST(snapshot_restore_over_populated_replaces_state) {
    SimulationSession source;
    create_session(source, 256, 128, 5);
    OrganismId source_id{};
    CHECK(source.spawn_in_cave(make_physiology(), source_id).ok());
    CHECK(source.tick().ok());
    const nw::ItemId source_item = spawn_item(source);
    CHECK(source_item.is_valid());
    const auto bytes = snapshot_bytes(source);

    SimulationSession target;
    create_session(target, 256, 128, 900);
    OrganismId old_id{};
    CHECK(target.spawn_in_cave(make_physiology(), old_id).ok());
    CHECK(target.tick().ok());

    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.state_hash(), source.state_hash());
    CHECK(snapshot_bytes(target) == bytes);
    CHECK(target.simulation().organism(source_id) != nullptr);
}

TEST(snapshot_restore_different_world_dimensions) {
    SimulationSession source;
    create_session(source, 64, 32, 11);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    const auto bytes = snapshot_bytes(source);

    SimulationSession target;
    create_session(target, 32, 32, 12);
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.simulation().world().width(), 64U);
    CHECK_EQ(target.simulation().world().height(), 32U);
    CHECK_EQ(target.state_hash(), source.state_hash());
    CHECK(snapshot_bytes(target) == bytes);
}

TEST(snapshot_restore_error_leaves_populated_target_unchanged) {
    SimulationSession source;
    create_session(source);
    const auto bytes = snapshot_bytes(source);

    SimulationSession target;
    create_session(target, 256, 128, 77);
    OrganismId id{};
    CHECK(target.spawn_in_cave(make_physiology(), id).ok());
    CHECK(target.tick().ok());
    const std::uint64_t before_hash = target.state_hash();
    const auto before_bytes = snapshot_bytes(target);

    auto broken = bytes;
    broken[v2::world_offset() + 16] ^= 0x01U;
    CHECK(restore_bytes(broken, target) != SnapshotError::None);
    CHECK_EQ(target.state_hash(), before_hash);
    CHECK(snapshot_bytes(target) == before_bytes);
    CHECK(target.tick().ok());

    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.state_hash(), source.state_hash());
}

TEST(snapshot_restore_retired_slots_round_trip) {
    SimulationSession session;
    create_session(session);
    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_state(world, 0, 2);
    nw::WorldTestAccess::set_generation(world, 0, 0xFFFFFFFFU);
    nw::WorldTestAccess::set_item_state(world, 0, 2);
    nw::WorldTestAccess::set_item_generation(world, 0, 0xFFFFFFFFU);
    nw::SimulationTestAccess::set_state(simulation, 0, 2);
    nw::SimulationTestAccess::set_generation(simulation, 0, 0xFFFFFFFFU);
    const auto bytes = snapshot_bytes(session);
    SimulationSession target;
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK(snapshot_bytes(target) == bytes);
}

TEST(snapshot_restore_free_generations_preserved) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    const nw::ItemId item = spawn_item(session);
    CHECK(session.remove_organism(id).ok());
    CHECK(session.remove_item(item).ok());
    const auto bytes = snapshot_bytes(session);
    const std::size_t body = body_offset(id.slot);
    CHECK_EQ(static_cast<std::uint8_t>(bytes[body]), 0U);
    CHECK_EQ(u32(bytes, body + 1), 1U);
    const std::size_t item_off = item_offset(item.slot);
    CHECK_EQ(static_cast<std::uint8_t>(bytes[item_off]), 0U);
    CHECK_EQ(u32(bytes, item_off + 1), 1U);
    SimulationSession target;
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK(snapshot_bytes(target) == bytes);
}

TEST(snapshot_restore_empty_controller_generations_preserved) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    nw::NeuralControllerTestAccess::network(
        nw::SimulationSessionTestAccess::controller(session), 0);
    nw::SimulationSessionTestAccess::controller(session).reset();
    const auto bytes = snapshot_bytes(session);
    const std::size_t neuron = neuron_offset(0, 0);
    CHECK_EQ(u16(bytes, neuron + 2), 1U);
    SimulationSession target;
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK(snapshot_bytes(target) == bytes);
}

TEST(snapshot_restore_stale_controller_binding) {
    SimulationSession source;
    create_session(source);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    CHECK(source.remove_organism(id).ok());
    const auto bytes = snapshot_bytes(source);
    SimulationSession target;
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.state_hash(), source.state_hash());
    CHECK(target.network(id) != nullptr);
}

TEST(snapshot_restore_signed_network_values) {
    SimulationSession source;
    create_session(source);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(source);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    nw::NetworkTestAccess::neuron(network, 64).bias_q8_8 = -17;
    nw::NetworkTestAccess::neuron(network, 64).output_q8_8 = -5;
    const nw::NeuronId from = network.neuron_at_slot(0)->id;
    const nw::NeuronId to = network.neuron_at_slot(64)->id;
    nw::SynapseId synapse_id{};
    CHECK(network.add_synapse(from, to, -257, synapse_id).ok());
    const auto bytes = snapshot_bytes(source);

    SimulationSession target;
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.state_hash(), source.state_hash());
    const Network* restored = target.network(id);
    CHECK(restored != nullptr);
    if (restored != nullptr) {
        const nw::Neuron* neuron = restored->neuron_at_slot(64);
        CHECK(neuron != nullptr);
        if (neuron != nullptr) {
            CHECK_EQ(neuron->bias_q8_8, -17);
            CHECK_EQ(neuron->output_q8_8, -5);
        }
        CHECK(restored->synapse_at_slot(synapse_id.slot) != nullptr);
    }
}

TEST(snapshot_restore_repeated_fresh_targets) {
    SimulationSession source;
    create_session(source);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    const auto bytes = snapshot_bytes(source);

    SimulationSession first;
    SimulationSession second;
    CHECK(restore_bytes(bytes, first) == SnapshotError::None);
    CHECK(restore_bytes(bytes, second) == SnapshotError::None);
    CHECK(snapshot_bytes(first) == bytes);
    CHECK(snapshot_bytes(second) == bytes);
    CHECK_EQ(first.state_hash(), second.state_hash());
}

TEST(snapshot_validate_header_errors) {
    SimulationSession session;
    create_session(session);
    const auto base = snapshot_bytes(session);

    auto bytes = base;
    put32(bytes, v2::kMagicOffset, 0xDEADBEEFU);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidMagic);

    bytes = base;
    put32(bytes, v2::kMagicOffset, 0x3553574EU);
    CHECK(validate_bytes(bytes) == SnapshotError::UnsupportedVersion);

    bytes = base;
    put16(bytes, v2::kVersionOffset, 1);
    CHECK(validate_bytes(bytes) == SnapshotError::UnsupportedVersion);

    bytes = base;
    put16(bytes, v2::kHeaderSizeOffset, 108);
    CHECK(validate_bytes(bytes) == SnapshotError::UnsupportedVersion);

    bytes = base;
    put32(bytes, v2::kFlagsOffset, 1);
    CHECK(validate_bytes(bytes) == SnapshotError::SchemaMismatch);

    bytes = base;
    put16(bytes, v2::kFactoryKindOffset, 1);
    CHECK(validate_bytes(bytes) == SnapshotError::UnsupportedFactory);

    bytes = base;
    bytes[v2::kLogLevelOffset] = 9;
    CHECK(validate_bytes(bytes) == SnapshotError::SchemaMismatch);

    bytes = base;
    put32(bytes, v2::kInputSchemaOffset, 1);
    CHECK(validate_bytes(bytes) == SnapshotError::SchemaMismatch);

    bytes = base;
    put32(bytes, v2::kInputSchemaOffset, 3);
    put32(bytes, v2::kOutputSchemaOffset, 3);
    CHECK(validate_bytes(bytes) == SnapshotError::SchemaMismatch);

    bytes = base;
    put32(bytes, v2::kWidthOffset, 0);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, v2::kCellCountOffset, static_cast<std::uint32_t>(kCells - 1));
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    put64(bytes, v2::kTotalSizeOffset,
          static_cast<std::uint64_t>(v2::total_size(kCells) + 1));
    CHECK(validate_bytes(bytes) == SnapshotError::SchemaMismatch);

    bytes = base;
    put32(bytes, v2::kSimulationSectionSizeOffset, 1);
    CHECK(validate_bytes(bytes) == SnapshotError::SchemaMismatch);

    bytes = base;
    put32(bytes, v2::kHeaderCrcOffset, 0);
    CHECK(validate_bytes(bytes) == SnapshotError::BadChecksum);
}

TEST(snapshot_validate_source_and_size_errors) {
    SimulationSession session;
    create_session(session);
    const auto bytes = snapshot_bytes(session);

    VectorSource source;
    source.bytes = bytes;
    SnapshotSource input{};
    input.context = &source;
    input.read = nullptr;
    SnapshotInfo info{};
    CHECK(nw::snapshot_validate_v2(input, info) == SnapshotError::InvalidSource);

    input.read = &VectorSource::read;
    input.size = nullptr;
    CHECK(nw::snapshot_validate_v2(input, info) == SnapshotError::InvalidSource);

    input.size = &VectorSource::size;
    input.rewind = nullptr;
    CHECK(nw::snapshot_validate_v2(input, info) ==
          SnapshotError::SourceNotSeekable);

    input.rewind = &VectorSource::rewind;
    source.fail_rewind = true;
    CHECK(nw::snapshot_validate_v2(input, info) ==
          SnapshotError::SourceNotSeekable);
    source.fail_rewind = false;

    source.reported_size = bytes.size() + 1;
    CHECK(nw::snapshot_validate_v2(input, info) ==
          SnapshotError::SourceSizeMismatch);
}

TEST(snapshot_validate_truncation) {
    SimulationSession session;
    create_session(session);
    const auto bytes = snapshot_bytes(session);
    const std::array<std::size_t, 8> cuts{
        1, 8, v2::kHeaderSize, v2::world_offset() + 20,
        v2::items_offset(kCells) + 5,
        v2::simulation_offset(kCells) + 5,
        v2::controller_offset(kCells) + 5, kFooterOffset - 1};
    for (const std::size_t cut : cuts) {
        VectorSource source;
        source.bytes = bytes;
        source.bytes.resize(cut);
        source.reported_size = bytes.size();
        SnapshotSource input{};
        input.context = &source;
        input.read = &VectorSource::read;
        input.rewind = &VectorSource::rewind;
        input.size = &VectorSource::size;
        SnapshotInfo info{};
        CHECK(nw::snapshot_validate_v2(input, info) == SnapshotError::Truncated);
    }
}

TEST(snapshot_validate_extra_bytes_and_footer_crc) {
    SimulationSession session;
    create_session(session);
    const auto bytes = snapshot_bytes(session);

    auto extra = bytes;
    extra.push_back(0xAAU);
    CHECK(validate_bytes(extra) == SnapshotError::SourceSizeMismatch);

    auto footer_bad = bytes;
    footer_bad[kFooterOffset] ^= 0x5AU;
    CHECK(validate_bytes(footer_bad) == SnapshotError::BadChecksum);

    auto hash_mismatch = bytes;
    hash_mismatch[v2::world_offset() + 16] =
        hash_mismatch[v2::world_offset() + 16] ==
                static_cast<std::uint8_t>(nw::CellType::Empty)
            ? static_cast<std::uint8_t>(nw::CellType::Soil)
            : static_cast<std::uint8_t>(nw::CellType::Empty);
    fix_footer_crc(hash_mismatch);
    CHECK(validate_bytes(hash_mismatch) == SnapshotError::HashMismatch);
}

TEST(snapshot_validate_structural_world_errors) {
    SimulationSession session;
    create_session(session);
    const auto base = snapshot_bytes(session);

    auto bytes = base;
    bytes[v2::world_offset() + 16] = 2; // invalid cell enum
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, v2::world_offset() + 8, 100000); // cave width out of bounds
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    bytes[body_offset(0)] = 3; // invalid body state
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    // Active body with generation 0.
    SimulationSession with_body;
    create_session(with_body);
    OrganismId id{};
    CHECK(with_body.spawn_in_cave(make_physiology(), id).ok());
    const auto body_base = snapshot_bytes(with_body);
    bytes = body_base;
    put32(bytes, body_offset(0) + 1, 0);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    // Active body out of bounds.
    bytes = body_base;
    put32(bytes, body_offset(0) + 5, 100000);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    // Active body on soil.
    bytes = body_base;
    const std::int32_t bx =
        static_cast<std::int32_t>(u32(body_base, body_offset(0) + 5));
    const std::int32_t by =
        static_cast<std::int32_t>(u32(body_base, body_offset(0) + 9));
    const std::size_t cell_index = static_cast<std::size_t>(by) * 256 +
                                   static_cast<std::size_t>(bx);
    bytes[v2::world_offset() + 16 + cell_index] =
        static_cast<std::uint8_t>(nw::CellType::Soil);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_body_overlap) {
    SimulationSession session;
    create_session(session);
    OrganismId first{};
    OrganismId second{};
    CHECK(session.spawn_in_cave(make_physiology(), first).ok());
    CHECK(session.spawn_in_cave(make_physiology(), second).ok());
    const auto base = snapshot_bytes(session);
    auto bytes = base;
    put32(bytes, body_offset(1) + 5, u32(base, body_offset(0) + 5));
    put32(bytes, body_offset(1) + 9, u32(base, body_offset(0) + 9));
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_item_errors) {
    SimulationSession session;
    create_session(session);
    const nw::ItemId item = spawn_item(session);
    const auto base = snapshot_bytes(session);
    const std::size_t off = item_offset(item.slot);
    auto bytes = base;
    bytes[off + 13] = 9; // invalid category
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    put16(bytes, off + 15, 0); // quantity 0
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, off + 5, static_cast<std::uint32_t>(item.slot + 1));
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    put32(bytes, off + 29, 100000); // x out of bounds
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    bytes = base;
    bytes[off] = 0; // canonical free requires canonical payload
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_item_on_body_and_duplicate_ground) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const nw::ItemId item = spawn_item(session);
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
    const auto base = snapshot_bytes(session);
    auto bytes = base;
    put32(bytes, item_offset(item.slot) + 29,
          static_cast<std::uint32_t>(body->x));
    put32(bytes, item_offset(item.slot) + 33,
          static_cast<std::uint32_t>(body->y));
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    SimulationSession two_items;
    create_session(two_items);
    const nw::ItemId a = spawn_item(two_items);
    const nw::ItemId b = spawn_item(two_items);
    const auto two_base = snapshot_bytes(two_items);
    auto duplicate = two_base;
    put32(duplicate, item_offset(b.slot) + 29,
          static_cast<std::uint32_t>(u32(two_base, item_offset(a.slot) + 29)));
    put32(duplicate, item_offset(b.slot) + 33,
          static_cast<std::uint32_t>(u32(two_base, item_offset(a.slot) + 33)));
    CHECK(validate_bytes(duplicate) == SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_organism_and_ownership_errors) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const auto base = snapshot_bytes(session);
    const std::size_t off = organism_offset(id.slot);

    auto bytes = base;
    put32(bytes, off + 5, id.slot + 1);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, off + 17, 999);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidOrganism);

    bytes = base;
    bytes[off + 53] = 0; // Active organism not alive
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidOrganism);

    bytes = base;
    put32(bytes, off + 41, 0); // max_fatigue 0
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidOrganism);
}

TEST(snapshot_validate_duplicate_body_owner) {
    SimulationSession session;
    create_session(session);
    OrganismId first{};
    OrganismId second{};
    CHECK(session.spawn_in_cave(make_physiology(), first).ok());
    CHECK(session.spawn_in_cave(make_physiology(), second).ok());
    const auto base = snapshot_bytes(session);
    auto bytes = base;
    put32(bytes, organism_offset(second.slot) + 13,
          u32(base, organism_offset(first.slot) + 13));
    put32(bytes, organism_offset(second.slot) + 17,
          u32(base, organism_offset(first.slot) + 17));
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidOrganism);
}

TEST(snapshot_validate_item_inventory_ownership_errors) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    const nw::ItemId item = spawn_item(session);
    const auto base = snapshot_bytes(session);
    const std::size_t inventory_off = organism_offset(id.slot) + 55;
    auto bytes = base;
    put32(bytes, inventory_off, item.slot);
    put32(bytes, inventory_off + 4, item.generation);
    // Item is ground (carried=0) but referenced from an inventory.
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidOrganism);

    // Orphan carried item.
    Simulation& simulation =
        nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(world.set_item_carried(item).ok());
    const auto carried_base = snapshot_bytes(session);
    auto orphan = carried_base;
    put32(orphan, inventory_off, nw::ItemId::kInvalidSlot);
    put32(orphan, inventory_off + 4, 0);
    CHECK(validate_bytes(orphan) == SnapshotError::InvalidOrganism);

    // Non-canonical empty inventory id.
    auto bad_empty = base;
    put32(bad_empty, inventory_off, 0);
    put32(bad_empty, inventory_off + 4, 0);
    CHECK(validate_bytes(bad_empty) == SnapshotError::InvalidOrganism);
}

TEST(snapshot_validate_controller_errors) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    const auto base = snapshot_bytes(session);
    const std::size_t slot = controller_offset(id.slot);

    auto bytes = base;
    bytes[slot] = 3;
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidBinding);

    bytes = base;
    put32(bytes, slot + 5, 0); // Bound organism generation 0
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidBinding);

    bytes = base;
    put32(bytes, slot + 21, 1); // Bound schema 1
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidNetwork);

    bytes = base;
    put16(bytes, slot + 9, 0); // neuron counter mismatch
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidNetwork);

    bytes = base;
    bytes[neuron_offset(id.slot, 64) + 11] = 1; // active neuron flags
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidNetwork);

    bytes = base;
    const std::size_t empty_neuron = neuron_offset(id.slot, 95);
    put16(bytes, empty_neuron + 4, 5); // canonical empty payload violated
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidNetwork);

    bytes = base;
    const std::size_t empty_synapse = synapse_offset(id.slot, 0);
    bytes[empty_synapse + 15] = 1; // reserved byte
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidNetwork);
}

TEST(snapshot_validate_out_info_unchanged_on_error) {
    SimulationSession session;
    create_session(session);
    auto bytes = snapshot_bytes(session);
    bytes[v2::kMagicOffset] = 0;
    SnapshotInfo info{};
    info.format_version = 99;
    info.state_hash = 123;
    CHECK(validate_bytes(bytes, &info) == SnapshotError::InvalidMagic);
    CHECK_EQ(info.format_version, std::uint16_t{99});
    CHECK_EQ(info.state_hash, 123ULL);
}

TEST(snapshot_restore_source_io_error_is_atomic) {
    SimulationSession source;
    create_session(source);
    const auto bytes = snapshot_bytes(source);

    SimulationSession target;
    create_session(target);
    OrganismId id{};
    CHECK(target.spawn_in_cave(make_physiology(), id).ok());
    CHECK(target.tick().ok());
    const std::uint64_t before_hash = target.state_hash();
    const auto before_bytes = snapshot_bytes(target);

    VectorSource failing;
    failing.bytes = bytes;
    failing.fail_after = v2::simulation_offset(kCells) + 10;
    SnapshotSource input{};
    input.context = &failing;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    CHECK(nw::snapshot_restore_v2(input, target) == SnapshotError::IoError);
    CHECK_EQ(target.state_hash(), before_hash);
    CHECK(snapshot_bytes(target) == before_bytes);
}

TEST(snapshot_validate_carried_item_out_of_bounds) {
    SimulationSession session;
    create_session(session);
    const nw::ItemId item = spawn_item(session);
    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    CHECK(world.set_item_carried(item).ok());
    auto bytes = snapshot_bytes(session);
    const std::size_t off = item_offset(item.slot);
    put32(bytes, off + 29, 100000);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);
}

TEST(snapshot_validate_free_item_carried_rejected) {
    SimulationSession session;
    create_session(session);
    const auto base = snapshot_bytes(session);
    const std::size_t off = item_offset(0);
    CHECK_EQ(static_cast<std::uint8_t>(base[off]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(base[off + 37]), 0U);

    auto bytes = base;
    bytes[off + 37] = 1;
    fix_footer_crc(bytes);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    SimulationSession target;
    create_session(target, 256, 128, 42);
    OrganismId id{};
    CHECK(target.spawn_in_cave(make_physiology(), id).ok());
    CHECK(target.tick().ok());
    const std::uint64_t before_hash = target.state_hash();
    const auto before_bytes = snapshot_bytes(target);
    CHECK(restore_bytes(bytes, target) == SnapshotError::InvalidWorld);
    CHECK_EQ(target.state_hash(), before_hash);
    CHECK(snapshot_bytes(target) == before_bytes);
    CHECK(target.tick().ok());
}

TEST(snapshot_validate_retired_item_carried_rejected) {
    SimulationSession session;
    create_session(session);
    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::WorldTestAccess::set_item_state(world, 0, 2);
    nw::WorldTestAccess::set_item_generation(world, 0, 0xFFFFFFFFU);
    const auto base = snapshot_bytes(session);
    const std::size_t off = item_offset(0);
    CHECK_EQ(static_cast<std::uint8_t>(base[off]), 2U);
    CHECK_EQ(static_cast<std::uint8_t>(base[off + 37]), 0U);

    auto bytes = base;
    bytes[off + 37] = 1;
    fix_footer_crc(bytes);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidWorld);

    SimulationSession target;
    create_session(target, 256, 128, 43);
    OrganismId id{};
    CHECK(target.spawn_in_cave(make_physiology(), id).ok());
    CHECK(target.tick().ok());
    const std::uint64_t before_hash = target.state_hash();
    const auto before_bytes = snapshot_bytes(target);
    CHECK(restore_bytes(bytes, target) == SnapshotError::InvalidWorld);
    CHECK_EQ(target.state_hash(), before_hash);
    CHECK(snapshot_bytes(target) == before_bytes);
    CHECK(target.tick().ok());
}

TEST(snapshot_validate_duplicate_inventory_claim) {
    SimulationSession session;
    create_session(session);
    OrganismId first{};
    OrganismId second{};
    CHECK(session.spawn_in_cave(make_physiology(), first).ok());
    CHECK(session.spawn_in_cave(make_physiology(), second).ok());
    const nw::ItemId item = spawn_item(session);
    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::Organism* first_org =
        nw::SimulationTestAccess::organism_slot(simulation, first.slot);
    nw::Organism* second_org =
        nw::SimulationTestAccess::organism_slot(simulation, second.slot);
    CHECK(first_org != nullptr);
    CHECK(second_org != nullptr);
    if (first_org == nullptr || second_org == nullptr) {
        return;
    }
    CHECK(world.set_item_carried(item).ok());
    CHECK(first_org->inventory.add(item));
    CHECK(second_org->inventory.add(item));
    const auto bytes = snapshot_bytes(session);
    CHECK(validate_bytes(bytes) == SnapshotError::InvalidOrganism);
}

TEST(snapshot_source_mutation_between_validate_and_restore) {
    SimulationSession source;
    create_session(source);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    const auto bytes = snapshot_bytes(source);
    SnapshotInfo info{};
    CHECK(validate_bytes(bytes, &info) == SnapshotError::None);

    auto mutated = bytes;
    put32(mutated, v2::kCellCountOffset,
          static_cast<std::uint32_t>(kCells - 1));
    SimulationSession target;
    CHECK(restore_bytes(mutated, target) != SnapshotError::None);
    CHECK(!target.tick().ok());
}

TEST(snapshot_restore_max_world) {
    SimulationSession source;
    create_session(source, 1024, 1024, 3);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    const auto bytes = snapshot_bytes(source);
    const std::size_t footer = v2::footer_offset(1048576);
    CHECK_EQ(bytes.size(), v2::total_size(1048576));
    nw::Crc32IsoHdlc footer_crc;
    footer_crc.update_bytes(bytes.data(), footer);
    CHECK_EQ(u32(bytes, footer), footer_crc.value());
    SimulationSession target;
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK_EQ(target.state_hash(), source.state_hash());
}

TEST(snapshot_noexcept_restore_contract) {
    static_assert(noexcept(nw::snapshot_validate_v2(
                      std::declval<SnapshotSource&>(),
                      std::declval<SnapshotInfo&>())),
                  "snapshot_validate must be noexcept");
    static_assert(noexcept(nw::snapshot_restore_v2(
                      std::declval<SnapshotSource&>(),
                      std::declval<SimulationSession&>())),
                  "snapshot_restore must be noexcept");
    CHECK(true);
}

namespace {

struct CountingSink {
    std::size_t calls = 0;

    static bool write(void* context, const void*, std::size_t) noexcept {
        auto* sink = static_cast<CountingSink*>(context);
        ++sink->calls;
        return true;
    }
};

SnapshotError measure_session(const SimulationSession& session) {
    std::uint64_t size = 0;
    return nw::snapshot_measure_v2(session, size);
}

SnapshotError write_session(const SimulationSession& session,
                            CountingSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CountingSink::write;
    return nw::snapshot_write_v2(session, out);
}

void reject_nonrepresentable(SimulationSession& session) {
    const std::uint64_t hash_before = session.state_hash();
    CHECK(measure_session(session) == SnapshotError::SchemaMismatch);
    CHECK_EQ(session.state_hash(), hash_before);

    CountingSink sink;
    CHECK(write_session(session, sink) == SnapshotError::SchemaMismatch);
    CHECK_EQ(sink.calls, 0U);
    CHECK_EQ(session.state_hash(), hash_before);
}

} // namespace

TEST(snapshot_v2_rejects_active_item_slot_128) {
    SimulationSession session;
    create_session(session);
    nw::World& world =
        nw::SimulationTestAccess::world_mut(
            nw::SimulationSessionTestAccess::simulation(session));
    nw::WorldTestAccess::set_item_state(world, 128, 1);
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_late_active_item_slot) {
    SimulationSession session;
    create_session(session);
    nw::World& world =
        nw::SimulationTestAccess::world_mut(
            nw::SimulationSessionTestAccess::simulation(session));
    nw::WorldTestAccess::set_item_state(world, nw::kMaxItems - 1, 1);
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_active_neuron_slot_96) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    nw::Network& network =
        nw::NeuralControllerTestAccess::network(controller, 0);
    nw::NetworkTestAccess::neuron(network, 96).id =
        nw::NeuronId{96, 1};
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_late_active_neuron_slot) {
    SimulationSession session;
    create_session(session);
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    nw::Network& network =
        nw::NeuralControllerTestAccess::network(controller, 0);
    nw::NetworkTestAccess::neuron(network,
                                  nw::kMaxNeuronsPerNetwork - 1).id =
        nw::NeuronId{static_cast<std::uint16_t>(
                         nw::kMaxNeuronsPerNetwork - 1),
                     1};
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_default_schema3_session) {
    SimulationSession source;
    SimulationSessionConfig config = make_session_config();
    config.factory = nw::NetworkFactory{};
    CHECK(SimulationSession::create(config, source).ok());
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    reject_nonrepresentable(source);
}

TEST(snapshot_v2_rejects_free_item_history_beyond_128) {
    SimulationSession session;
    create_session(session);
    nw::World& world =
        nw::SimulationTestAccess::world_mut(
            nw::SimulationSessionTestAccess::simulation(session));
    nw::WorldTestAccess::set_item_state(world, 128, 0);
    nw::WorldTestAccess::set_item_generation(world, 128, 1);
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_retired_item_history_beyond_128) {
    SimulationSession session;
    create_session(session);
    nw::World& world =
        nw::SimulationTestAccess::world_mut(
            nw::SimulationSessionTestAccess::simulation(session));
    nw::WorldTestAccess::set_item_state(world, 128, 2);
    nw::WorldTestAccess::set_item_generation(world, 128, 0xFFFFFFFFU);
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_late_item_history) {
    SimulationSession session;
    create_session(session);
    nw::World& world =
        nw::SimulationTestAccess::world_mut(
            nw::SimulationSessionTestAccess::simulation(session));
    nw::WorldTestAccess::set_item_state(world, nw::kMaxItems - 1, 0);
    nw::WorldTestAccess::set_item_generation(world, nw::kMaxItems - 1, 1);
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_empty_schema3_factory) {
    SimulationSession session;
    SimulationSessionConfig config = make_session_config();
    config.factory = nw::NetworkFactory{};
    CHECK(SimulationSession::create(config, session).ok());
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_rejects_schema3_factory_before_binding) {
    SimulationSession session;
    SimulationSessionConfig config = make_session_config();
    config.factory = nw::NetworkFactory{};
    CHECK(SimulationSession::create(config, session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.network(id) == nullptr);
    reject_nonrepresentable(session);
}

TEST(snapshot_v2_schema2_factory_binds_schema2_after_restore) {
    SimulationSession source;
    create_session(source);
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    std::uint64_t size = 0;
    CHECK(nw::snapshot_measure_v2(source, size) == SnapshotError::None);

    const auto bytes = snapshot_bytes(source);
    SimulationSession target;
    CHECK(restore_bytes(bytes, target) == SnapshotError::None);
    CHECK(target.network(id) == nullptr);
    CHECK(target.tick().ok());
    const nw::Network* network = target.network(id);
    CHECK(network != nullptr);
    if (network != nullptr) {
        CHECK_EQ(network->input_schema_version(), 2U);
        CHECK_EQ(network->output_schema_version(), 2U);
    }
}
