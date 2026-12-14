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
#include "snapshot_v2_layout.h"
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

namespace v2 = nw::test::snapshot_v2;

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

struct BytesSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;

    static nw::SnapshotReadResult read(void* context, void* data,
                                       std::size_t size) noexcept {
        auto* source = static_cast<BytesSource*>(context);
        if (source->pos > source->bytes.size() ||
            size > source->bytes.size() - source->pos) {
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

Config make_config(std::uint32_t width, std::uint32_t height,
                   std::uint64_t seed) {
    Config config{};
    config.world_width = width;
    config.world_height = height;
    config.seed = seed;
    return config;
}

SimulationSessionConfig make_session_config(std::uint32_t width = 32,
                                             std::uint32_t height = 32,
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

bool snapshot_ok(const SimulationSession& session, CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_write_v2(session, out) == SnapshotError::None;
}

nw::ItemValue make_test_food() {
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

bool find_empty_cell(const World& world, int& x, int& y) {
    for (int yy = 0; yy < static_cast<int>(world.height()); ++yy) {
        for (int xx = 0; xx < static_cast<int>(world.width()); ++xx) {
            if (world.cell(xx, yy) == CellType::Empty &&
                !world.body_at(xx, yy, nullptr) &&
                !world.item_at(xx, yy, nullptr)) {
                x = xx;
                y = yy;
                return true;
            }
        }
    }
    return false;
}

std::uint32_t footer_crc(const std::vector<std::uint8_t>& bytes,
                         std::size_t footer_offset) {
    nw::Crc32IsoHdlc crc;
    crc.update_bytes(bytes.data(), footer_offset);
    return crc.value();
}

std::uint32_t header_crc(const std::vector<std::uint8_t>& bytes) {
    nw::Crc32IsoHdlc crc;
    crc.update_bytes(bytes.data(), v2::kHeaderSize - 4);
    return crc.value();
}

} // namespace

TEST(snapshot_crc32_known_vector_and_incremental) {
    nw::Crc32IsoHdlc crc;
    const std::array<std::uint8_t, 9> data{{'1', '2', '3', '4', '5', '6',
                                            '7', '8', '9'}};
    crc.update_bytes(data.data(), data.size());
    CHECK_EQ(crc.value(), 0xCBF43926U);

    nw::Crc32IsoHdlc split;
    split.update_bytes(data.data(), 4);
    split.update_bytes(data.data() + 4, 5);
    CHECK_EQ(split.value(), crc.value());
}

TEST(snapshot_measure_sizes_and_errors) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    std::uint64_t size = 0;
    CHECK(nw::snapshot_measure_v2(session, size) == SnapshotError::None);
    CHECK_EQ(size, static_cast<std::uint64_t>(v2::total_size(32 * 32)));

    SimulationSession small;
    CHECK(SimulationSession::create(make_session_config(16, 16, 2), small).ok());
    CHECK(nw::snapshot_measure_v2(small, size) == SnapshotError::None);
    CHECK_EQ(size, static_cast<std::uint64_t>(v2::total_size(256)));

    SimulationSession large;
    CHECK(SimulationSession::create(make_session_config(1024, 1024, 3), large)
              .ok());
    CHECK(nw::snapshot_measure_v2(large, size) == SnapshotError::None);
    CHECK_EQ(size, static_cast<std::uint64_t>(v2::total_size(1048576)));

    SimulationSession uninitialized;
    std::uint64_t untouched = 77;
    CHECK(nw::snapshot_measure_v2(uninitialized, untouched) ==
          SnapshotError::InvalidSession);
    CHECK_EQ(untouched, 77ULL);

    SimulationSessionConfig mismatch = make_session_config();
    SimulationSession mismatched;
    CHECK(SimulationSession::create(mismatch, mismatched).ok());
    nw::SimulationSessionTestAccess::tuning(mismatched).move_cost_per_tick += 1;
    untouched = 88;
    CHECK(nw::snapshot_measure_v2(mismatched, untouched) ==
          SnapshotError::InvalidSession);
    CHECK_EQ(untouched, 88ULL);

    SimulationSession custom_session;
    CHECK(SimulationSession::create(make_session_config(), custom_session).ok());
    NetworkFactory custom;
    custom.build = &custom_factory;
    nw::NeuralControllerTestAccess::set_factory(
        nw::SimulationSessionTestAccess::controller(custom_session), custom);
    CHECK(nw::snapshot_measure_v2(custom_session, untouched) ==
          SnapshotError::UnsupportedFactory);

    // v2 supports items, inventory, fatigue and schema-2 networks.
    SimulationSession populated;
    CHECK(SimulationSession::create(make_session_config(), populated).ok());
    OrganismId id{};
    CHECK(populated.spawn_in_cave(make_physiology(), id).ok());
    CHECK(populated.tick().ok());
    int x = 0;
    int y = 0;
    CHECK(find_empty_cell(populated.simulation().world(), x, y));
    nw::ItemId item{};
    CHECK(populated.spawn_item(make_test_food(), x, y, item).ok());
    CHECK(nw::snapshot_measure_v2(populated, size) == SnapshotError::None);
    CHECK_EQ(size, static_cast<std::uint64_t>(v2::total_size(32 * 32)));
}

TEST(snapshot_write_header_crc_and_footer) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    const std::size_t cells = 32 * 32;
    CHECK_EQ(sink.bytes.size(), v2::total_size(cells));
    CHECK_EQ(read_u32(sink.bytes, v2::kMagicOffset), v2::kMagic);
    CHECK_EQ(read_u16(sink.bytes, v2::kVersionOffset), v2::kFormatVersion);
    CHECK_EQ(read_u16(sink.bytes, v2::kHeaderSizeOffset), v2::kHeaderSize);
    CHECK_EQ(read_u32(sink.bytes, v2::kFlagsOffset), 0U);
    CHECK_EQ(read_u64(sink.bytes, v2::kTotalSizeOffset),
             static_cast<std::uint64_t>(v2::total_size(cells)));
    CHECK_EQ(read_u32(sink.bytes, v2::kWorldSectionSizeOffset),
             static_cast<std::uint32_t>(v2::kWorldFixedSize + cells));
    CHECK_EQ(read_u32(sink.bytes, v2::kItemSectionSizeOffset),
             static_cast<std::uint32_t>(v2::kItemSectionSize));
    CHECK_EQ(read_u32(sink.bytes, v2::kSimulationSectionSizeOffset),
             static_cast<std::uint32_t>(v2::kSimulationSectionSize));
    CHECK_EQ(read_u32(sink.bytes, v2::kControllerSectionSizeOffset),
             static_cast<std::uint32_t>(v2::kControllerSectionSize));
    CHECK_EQ(read_u32(sink.bytes, v2::kWidthOffset), 32U);
    CHECK_EQ(read_u32(sink.bytes, v2::kHeightOffset), 32U);
    CHECK_EQ(read_u32(sink.bytes, v2::kCellCountOffset),
             static_cast<std::uint32_t>(cells));
    CHECK_EQ(read_u32(sink.bytes, v2::kInputSchemaOffset), 2U);
    CHECK_EQ(read_u32(sink.bytes, v2::kOutputSchemaOffset), 2U);
    CHECK_EQ(read_u16(sink.bytes, v2::kFactoryKindOffset), 0U);
    CHECK_EQ(read_u64(sink.bytes, v2::kFactorySeedOffset), 0ULL);
    CHECK_EQ(read_u64(sink.bytes, v2::kConfigSeedOffset), 1ULL);
    CHECK_EQ(read_u64(sink.bytes, v2::kTickOffset),
             session.simulation().tick_count());
    CHECK_EQ(read_u64(sink.bytes, v2::kSimulationHashOffset),
             session.simulation_hash());
    CHECK_EQ(read_u64(sink.bytes, v2::kControllerHashOffset),
             session.controller_hash());
    CHECK_EQ(read_u64(sink.bytes, v2::kStateHashOffset), session.state_hash());
    CHECK_EQ(read_u32(sink.bytes, v2::kHeaderCrcOffset),
             header_crc(sink.bytes));
    const std::size_t footer = v2::footer_offset(cells);
    CHECK_EQ(read_u32(sink.bytes, footer), footer_crc(sink.bytes, footer));
}

TEST(snapshot_write_is_deterministic_and_read_only) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    const std::uint64_t hash = session.state_hash();

    CaptureSink first;
    CaptureSink second;
    CHECK(snapshot_ok(session, first));
    CHECK(snapshot_ok(session, second));
    CHECK(first.bytes == second.bytes);
    CHECK_EQ(session.state_hash(), hash);
}

TEST(snapshot_write_sink_errors_and_no_state_change) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    const std::uint64_t hash = session.state_hash();

    nw::SnapshotSink missing{};
    CHECK(nw::snapshot_write_v2(session, missing) == SnapshotError::InvalidArgument);

    CaptureSink sink;
    sink.accept_limit = 100;
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write_v2(session, out) == SnapshotError::IoError);
    CHECK_EQ(session.state_hash(), hash);
}

TEST(snapshot_write_sections_contain_state) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());
    int x = 0;
    int y = 0;
    CHECK(find_empty_cell(session.simulation().world(), x, y));
    nw::ItemId item{};
    CHECK(session.spawn_item(make_test_food(), x, y, item).ok());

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

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    const std::size_t cells = session.simulation().world().cell_count();

    const std::size_t world = v2::world_offset();
    CHECK_EQ(read_i32(sink.bytes, world + 0),
             session.simulation().world().start_cave().x);
    CHECK_EQ(read_i32(sink.bytes, world + 4),
             session.simulation().world().start_cave().y);
    CHECK_EQ(read_i32(sink.bytes, world + 8),
             session.simulation().world().start_cave().width);
    CHECK_EQ(read_i32(sink.bytes, world + 12),
             session.simulation().world().start_cave().height);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[world + 16]),
             static_cast<std::uint8_t>(
                 session.simulation().world().cell(0, 0)));

    const std::size_t body_offset = v2::body_slot_offset(cells, 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[body_offset]), 1U);
    CHECK_EQ(read_u32(sink.bytes, body_offset + 1), organism->body.generation);
    CHECK_EQ(read_i32(sink.bytes, body_offset + 5), body->x);
    CHECK_EQ(read_i32(sink.bytes, body_offset + 9), body->y);
    CHECK_EQ(read_i32(sink.bytes, body_offset + 13), body->width);
    CHECK_EQ(read_i32(sink.bytes, body_offset + 17), body->height);

    const std::size_t item_offset = v2::item_slot_offset(cells, item.slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[item_offset]), 1U);
    CHECK_EQ(read_u32(sink.bytes, item_offset + 1), item.generation);
    CHECK_EQ(read_u32(sink.bytes, item_offset + 5), item.slot);
    CHECK_EQ(read_u32(sink.bytes, item_offset + 9), item.generation);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[item_offset + 13]),
             static_cast<std::uint8_t>(nw::ItemCategory::Food));
    CHECK_EQ(read_u16(sink.bytes, item_offset + 15), 3U);
    CHECK_EQ(read_i32(sink.bytes, item_offset + 17), 120);
    CHECK_EQ(read_i32(sink.bytes, item_offset + 21), 4000);
    CHECK_EQ(read_u16(sink.bytes, item_offset + 25), 900U);
    CHECK_EQ(read_u16(sink.bytes, item_offset + 27), 5U);
    CHECK_EQ(read_i32(sink.bytes, item_offset + 29), x);
    CHECK_EQ(read_i32(sink.bytes, item_offset + 33), y);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[item_offset + 37]), 0U);

    const std::size_t organism_offset =
        v2::organism_slot_offset(cells, id.slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[organism_offset]), 1U);
    CHECK_EQ(read_u32(sink.bytes, organism_offset + 1), id.generation);
    CHECK_EQ(read_u32(sink.bytes, organism_offset + 5), id.slot);
    CHECK_EQ(read_u32(sink.bytes, organism_offset + 9), id.generation);
    CHECK_EQ(read_u32(sink.bytes, organism_offset + 13), organism->body.slot);
    CHECK_EQ(read_u32(sink.bytes, organism_offset + 17),
             organism->body.generation);
    CHECK_EQ(read_i32(sink.bytes, organism_offset + 21),
             organism->phys.energy);
    CHECK_EQ(read_i32(sink.bytes, organism_offset + 25),
             organism->phys.max_energy);
    CHECK_EQ(read_i32(sink.bytes, organism_offset + 29),
             organism->phys.health);
    CHECK_EQ(read_i32(sink.bytes, organism_offset + 33),
             organism->phys.max_health);
    CHECK_EQ(read_i32(sink.bytes, organism_offset + 37),
             organism->phys.fatigue);
    CHECK_EQ(read_i32(sink.bytes, organism_offset + 41),
             organism->phys.max_fatigue);
    CHECK_EQ(read_u64(sink.bytes, organism_offset + 45),
             organism->phys.age_ticks);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[organism_offset + 53]), 1U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[organism_offset + 54]),
             static_cast<std::uint8_t>(organism->intent));

    const std::size_t controller_offset =
        v2::controller_slot_offset(cells, id.slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[controller_offset]), 1U);
    CHECK_EQ(read_u32(sink.bytes, controller_offset + 1), id.slot);
    CHECK_EQ(read_u32(sink.bytes, controller_offset + 5), id.generation);
    CHECK_EQ(read_u32(sink.bytes, controller_offset + 21), 2U);
    CHECK_EQ(read_u32(sink.bytes, controller_offset + 25), 2U);
}

TEST(snapshot_write_item_slots_exact_and_free_canonical) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    int x = 0;
    int y = 0;
    CHECK(find_empty_cell(session.simulation().world(), x, y));
    nw::ItemId item{};
    CHECK(session.spawn_item(make_test_food(), x, y, item).ok());

    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    World& world = nw::SimulationTestAccess::world_mut(simulation);
    nw::Organism* organism =
        nw::SimulationTestAccess::organism_slot(simulation, id.slot);
    CHECK(organism != nullptr);
    if (organism == nullptr) {
        return;
    }
    CHECK(world.set_item_carried(item).ok());
    CHECK(organism->inventory.add(item));

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    const std::size_t cells = simulation.world().cell_count();
    const std::size_t offset = v2::item_slot_offset(cells, item.slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[offset]), 1U);
    CHECK_EQ(read_u32(sink.bytes, offset + 1), item.generation);
    CHECK_EQ(read_u32(sink.bytes, offset + 5), item.slot);
    CHECK_EQ(read_u32(sink.bytes, offset + 9), item.generation);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[offset + 37]), 1U);
    CHECK_EQ(read_u32(sink.bytes, v2::active_items_offset(cells)), 1U);

    const std::size_t free_slot =
        item.slot == 0 ? 1 : 0;
    const std::size_t free_offset = v2::item_slot_offset(cells, free_slot);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free_offset]), 0U);
    CHECK_EQ(read_u32(sink.bytes, free_offset + 1), 0U);
    CHECK_EQ(read_u32(sink.bytes, free_offset + 5), nw::ItemId::kInvalidSlot);
    CHECK_EQ(read_u32(sink.bytes, free_offset + 9), 0U);
    CHECK_EQ(read_u16(sink.bytes, free_offset + 15), 0U);
    CHECK_EQ(read_i32(sink.bytes, free_offset + 17), 0);
    CHECK_EQ(read_i32(sink.bytes, free_offset + 29), 0);
    CHECK_EQ(read_i32(sink.bytes, free_offset + 33), 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free_offset + 37]), 0U);
}

TEST(snapshot_write_organism_slots_exact_and_free_canonical) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    Physiology physiology = make_physiology();
    physiology.energy = 123;
    physiology.max_energy = 1000;
    physiology.health = 234;
    physiology.max_health = 2000;
    physiology.fatigue = 56;
    physiology.max_fatigue = 3000;
    physiology.age_ticks = 77;
    CHECK(nw::SimulationTestAccess::install_organism(
        nw::SimulationSessionTestAccess::simulation(session), 0, 4, 4,
        physiology, nw::MoveDir::NW));

    Simulation& simulation = nw::SimulationSessionTestAccess::simulation(session);
    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    const std::size_t cells = simulation.world().cell_count();
    const std::size_t active = v2::organism_slot_offset(cells, 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active]), 1U);
    CHECK_EQ(read_u32(sink.bytes, active + 1), 1U);
    CHECK_EQ(read_u32(sink.bytes, active + 5), 0U);
    CHECK_EQ(read_u32(sink.bytes, active + 9), 1U);
    CHECK_EQ(read_i32(sink.bytes, active + 21), 123);
    CHECK_EQ(read_i32(sink.bytes, active + 25), 1000);
    CHECK_EQ(read_i32(sink.bytes, active + 29), 234);
    CHECK_EQ(read_i32(sink.bytes, active + 33), 2000);
    CHECK_EQ(read_i32(sink.bytes, active + 37), 56);
    CHECK_EQ(read_i32(sink.bytes, active + 41), 3000);
    CHECK_EQ(read_u64(sink.bytes, active + 45), 77ULL);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 53]), 1U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 54]),
             static_cast<std::uint8_t>(nw::MoveDir::NW));
    CHECK_EQ(read_u32(sink.bytes, active + 55), nw::ItemId::kInvalidSlot);
    CHECK_EQ(read_u32(sink.bytes, active + 59), 0U);

    const std::size_t free = v2::organism_slot_offset(cells, 1);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free]), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 1), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 5), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 9), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 13), nw::BodyId::kInvalidSlot);
    CHECK_EQ(read_u32(sink.bytes, free + 17), 0U);
    CHECK_EQ(read_i32(sink.bytes, free + 21), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 25), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 29), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 33), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 37), 0);
    CHECK_EQ(read_i32(sink.bytes, free + 41), 100000);
    CHECK_EQ(read_u64(sink.bytes, free + 45), 0ULL);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[free + 53]), 0U);
    CHECK_EQ(read_u32(sink.bytes, free + 55), nw::ItemId::kInvalidSlot);
    CHECK_EQ(read_u32(sink.bytes, v2::simulation_offset(cells) + 92), 1U);
}

TEST(snapshot_write_controller_empty_slot_canonical) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    const std::size_t cells = session.simulation().world().cell_count();
    const std::size_t slot = v2::controller_slot_offset(cells, 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[slot]), 0U);
    CHECK_EQ(read_u32(sink.bytes, slot + 1), 0U);
    CHECK_EQ(read_u32(sink.bytes, slot + 5), 0U);
    CHECK_EQ(read_u16(sink.bytes, slot + 9), 0U);
    CHECK_EQ(read_u16(sink.bytes, slot + 11), 0U);
    CHECK_EQ(read_u64(sink.bytes, slot + 13), 0U);
    CHECK_EQ(read_u32(sink.bytes, slot + 21), 1U);
    CHECK_EQ(read_u32(sink.bytes, slot + 25), 1U);
    const std::size_t neuron = v2::neuron_offset(cells, 0, 0);
    CHECK_EQ(read_u16(sink.bytes, neuron), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, neuron + 2), 0U);
    CHECK_EQ(read_i16(sink.bytes, neuron + 4), 0);
    CHECK_EQ(read_i16(sink.bytes, neuron + 6), 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 8]),
             static_cast<std::uint8_t>(nw::NeuronKind::Hidden));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 9]),
             static_cast<std::uint8_t>(nw::Activation::Identity));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 10]), 0U);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[neuron + 11]), 0U);
    const std::size_t synapse = v2::synapse_offset(cells, 0, 0);
    CHECK_EQ(read_u16(sink.bytes, synapse), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, synapse + 2), 0U);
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
    CHECK(session.tick().ok());

    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    const nw::Neuron& output = *network.neuron_at_slot(64);
    nw::NetworkTestAccess::neuron(network, 95).id.generation = 9;

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    const std::size_t cells = session.simulation().world().cell_count();
    const std::size_t active = v2::neuron_offset(cells, 0, 64);
    CHECK_EQ(read_u16(sink.bytes, active), output.id.slot);
    CHECK_EQ(read_u16(sink.bytes, active + 2), output.id.generation);
    CHECK_EQ(read_i16(sink.bytes, active + 4), output.bias_q8_8);
    CHECK_EQ(read_i16(sink.bytes, active + 6), output.output_q8_8);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 8]),
             static_cast<std::uint8_t>(output.kind));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 9]),
             static_cast<std::uint8_t>(output.activation));
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 10]),
             output.channel);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[active + 11]),
             output.flags);

    const std::size_t inactive = v2::neuron_offset(cells, 0, 95);
    CHECK_EQ(read_u16(sink.bytes, inactive), nw::kInvalidNetworkSlot);
    CHECK_EQ(read_u16(sink.bytes, inactive + 2), 9U);
    CHECK_EQ(read_i16(sink.bytes, inactive + 4), 0);
    CHECK_EQ(static_cast<std::uint8_t>(sink.bytes[inactive + 8]),
             static_cast<std::uint8_t>(nw::NeuronKind::Hidden));
}

TEST(snapshot_write_synapse_slots_exact) {
    SimulationSession session;
    CHECK(SimulationSession::create(make_session_config(), session).ok());
    OrganismId id{};
    CHECK(session.spawn_in_cave(make_physiology(), id).ok());
    CHECK(session.tick().ok());

    NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    Network& network = nw::NeuralControllerTestAccess::network(controller, 0);
    const nw::NeuronId from = network.neuron_at_slot(0)->id;
    const nw::NeuronId to = network.neuron_at_slot(64)->id;
    nw::SynapseId synapse_id{};
    CHECK(network.add_synapse(from, to, -257, synapse_id).ok());
    nw::NetworkTestAccess::synapse(network, 1).id.generation = 7;

    CaptureSink sink;
    CHECK(snapshot_ok(session, sink));
    const std::size_t cells = session.simulation().world().cell_count();
    const std::size_t active = v2::synapse_offset(cells, 0, synapse_id.slot);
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
    CHECK_EQ(read_u16(sink.bytes, v2::controller_slot_offset(cells, 0) + 11),
             1U);

    const std::size_t inactive = v2::synapse_offset(cells, 0, 1);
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
    CaptureSink uninitialized_out;
    nw::SnapshotSink out{};
    out.context = &uninitialized_out;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write_v2(uninitialized, out) ==
          SnapshotError::InvalidSession);
    CHECK_EQ(uninitialized_out.calls, 0U);

    SimulationSession mismatched;
    CHECK(SimulationSession::create(make_session_config(), mismatched).ok());
    nw::SimulationSessionTestAccess::tuning(mismatched).basal_cost_per_tick += 1;
    CaptureSink mismatch_out;
    nw::SnapshotSink out2{};
    out2.context = &mismatch_out;
    out2.write = &CaptureSink::write;
    CHECK(nw::snapshot_write_v2(mismatched, out2) == SnapshotError::InvalidSession);
    CHECK_EQ(mismatch_out.calls, 0U);

    SimulationSession custom_session;
    CHECK(SimulationSession::create(make_session_config(), custom_session).ok());
    NetworkFactory custom;
    custom.build = &custom_factory;
    nw::NeuralControllerTestAccess::set_factory(
        nw::SimulationSessionTestAccess::controller(custom_session), custom);
    CaptureSink custom_out;
    nw::SnapshotSink out3{};
    out3.context = &custom_out;
    out3.write = &CaptureSink::write;
    CHECK(nw::snapshot_write_v2(custom_session, out3) ==
          SnapshotError::UnsupportedFactory);
    CHECK_EQ(custom_out.calls, 0U);
}

TEST(snapshot_v1_is_rejected_and_target_unchanged) {
    SimulationSession source;
    CHECK(SimulationSession::create(make_session_config(), source).ok());
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    CaptureSink sink;
    CHECK(snapshot_ok(source, sink));

    auto v1 = sink.bytes;
    v1[0] = 0x4EU;
    v1[1] = 0x57U;
    v1[2] = 0x53U;
    v1[3] = 0x35U; // NWS5
    v1[4] = 1;
    v1[5] = 0;
    v1[6] = 108;
    v1[7] = 0;

    BytesSource v1_source;
    v1_source.bytes = v1;
    nw::SnapshotSource input{};
    input.context = &v1_source;
    input.read = &BytesSource::read;
    input.rewind = &BytesSource::rewind;
    input.size = &BytesSource::size;
    nw::SnapshotInfo info{};
    CHECK(nw::snapshot_validate_v2(input, info) ==
          SnapshotError::UnsupportedVersion);

    SimulationSession target;
    CHECK(SimulationSession::create(make_session_config(), target).ok());
    OrganismId target_id{};
    CHECK(target.spawn_in_cave(make_physiology(), target_id).ok());
    CHECK(target.tick().ok());
    const std::uint64_t before_hash = target.state_hash();
    CaptureSink before_sink;
    CHECK(snapshot_ok(target, before_sink));

    BytesSource restore_source;
    restore_source.bytes = v1;
    nw::SnapshotSource restore_input{};
    restore_input.context = &restore_source;
    restore_input.read = &BytesSource::read;
    restore_input.rewind = &BytesSource::rewind;
    restore_input.size = &BytesSource::size;
    CHECK(nw::snapshot_restore_v2(restore_input, target) ==
          SnapshotError::UnsupportedVersion);
    CHECK_EQ(target.state_hash(), before_hash);
    CaptureSink after_sink;
    CHECK(snapshot_ok(target, after_sink));
    CHECK(after_sink.bytes == before_sink.bytes);

    // v2 magic with version 1 is also rejected.
    auto old_version = sink.bytes;
    old_version[v2::kVersionOffset] = 1;
    old_version[v2::kVersionOffset + 1] = 0;
    BytesSource old_source;
    old_source.bytes = old_version;
    nw::SnapshotSource old_input{};
    old_input.context = &old_source;
    old_input.read = &BytesSource::read;
    old_input.rewind = &BytesSource::rewind;
    old_input.size = &BytesSource::size;
    CHECK(nw::snapshot_validate_v2(old_input, info) ==
          SnapshotError::UnsupportedVersion);
}

TEST(snapshot_noexcept_contract) {
    static_assert(noexcept(nw::snapshot_measure_v2(
                      std::declval<const SimulationSession&>(),
                      std::declval<std::uint64_t&>())),
                  "snapshot_measure must be noexcept");
    static_assert(noexcept(nw::snapshot_write_v2(
                      std::declval<const SimulationSession&>(),
                      std::declval<nw::SnapshotSink&>())),
                  "snapshot_write must be noexcept");
    static_assert(noexcept(nw::snapshot_validate_v2(
                      std::declval<nw::SnapshotSource&>(),
                      std::declval<nw::SnapshotInfo&>())),
                  "snapshot_validate must be noexcept");
    static_assert(noexcept(nw::snapshot_restore_v2(
                      std::declval<nw::SnapshotSource&>(),
                      std::declval<SimulationSession&>())),
                  "snapshot_restore must be noexcept");
    CHECK(true);
}

TEST(snapshot_v2_uniform_counter_rejection_and_zero_restore) {
    SimulationSession source;
    CHECK(SimulationSession::create(make_session_config(), source).ok());
    OrganismId id{};
    CHECK(source.spawn_in_cave(make_physiology(), id).ok());
    CHECK(source.tick().ok());
    Simulation& source_simulation =
        nw::SimulationSessionTestAccess::simulation(source);
    nw::Organism* source_organism =
        nw::SimulationTestAccess::organism_slot(source_simulation, id.slot);
    CHECK(source_organism != nullptr);
    if (source_organism == nullptr) {
        return;
    }
    source_organism->uniform_attempt_counter = 1;

    CaptureSink rejected;
    nw::SnapshotSink rejected_out{};
    rejected_out.context = &rejected;
    rejected_out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write_v2(source, rejected_out) ==
          SnapshotError::SchemaMismatch);
    CHECK_EQ(rejected.calls, 0U);

    source_organism->uniform_attempt_counter = 0;
    CaptureSink sink;
    CHECK(snapshot_ok(source, sink));

    SimulationSession target;
    CHECK(SimulationSession::create(make_session_config(), target).ok());
    BytesSource input;
    input.bytes = sink.bytes;
    nw::SnapshotSource source_input{};
    source_input.context = &input;
    source_input.read = &BytesSource::read;
    source_input.rewind = &BytesSource::rewind;
    source_input.size = &BytesSource::size;
    CHECK(nw::snapshot_restore_v2(source_input, target) == SnapshotError::None);
    Simulation& target_simulation =
        nw::SimulationSessionTestAccess::simulation(target);
    const nw::Organism* target_organism =
        nw::SimulationTestAccess::organism_slot(target_simulation, id.slot);
    CHECK(target_organism != nullptr);
    if (target_organism != nullptr) {
        CHECK_EQ(target_organism->uniform_attempt_counter, 0U);
    }
}
