#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "neuralworld/plant.h"
#include "neuralworld/simulation.h"
#include "neuralworld/snapshot.h"
#include "simulation_test_access.h"
#include "snapshot_v3_items_layout.h"
#include "snapshot_v3_plants_layout.h"
#include "snapshot_v3_world_layout.h"
#include "world_test_access.h"

namespace {

namespace v3p = nw::test::snapshot_v3_plants;
namespace v3i = nw::test::snapshot_v3_items;
namespace v3w = nw::test::snapshot_v3_world;

struct CaptureSink {
    std::vector<std::uint8_t> bytes;
    std::size_t calls = 0;

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<CaptureSink*>(context);
        ++sink->calls;
        const auto* source = static_cast<const std::uint8_t*>(data);
        sink->bytes.insert(sink->bytes.end(), source, source + size);
        return true;
    }
};

struct VectorSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;

    static nw::SnapshotReadResult read(void* context, void* data,
                                       std::size_t size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        if (source->pos > source->bytes.size() ||
            size > source->bytes.size() - source->pos) {
            return nw::SnapshotReadResult::EndOfStream;
        }
        for (std::size_t i = 0; i < size; ++i) {
            static_cast<std::uint8_t*>(data)[i] =
                source->bytes[source->pos + i];
        }
        source->pos += size;
        return nw::SnapshotReadResult::Ok;
    }
    static bool rewind(void* context) noexcept {
        static_cast<VectorSource*>(context)->pos = 0;
        return true;
    }
    static bool size(void* context, std::uint64_t& out) noexcept {
        out = static_cast<std::uint64_t>(
            static_cast<VectorSource*>(context)->bytes.size());
        return true;
    }
};

struct FaultSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;
    std::size_t fault_at = std::numeric_limits<std::size_t>::max();
    nw::SnapshotReadResult fault_result = nw::SnapshotReadResult::Ok;

    static nw::SnapshotReadResult read(void* context, void* data,
                                       std::size_t size) noexcept {
        auto* source = static_cast<FaultSource*>(context);
        if (source->fault_result != nw::SnapshotReadResult::Ok &&
            source->pos >= source->fault_at) {
            return source->fault_result;
        }
        if (source->pos > source->bytes.size() ||
            size > source->bytes.size() - source->pos) {
            return nw::SnapshotReadResult::EndOfStream;
        }
        for (std::size_t i = 0; i < size; ++i) {
            static_cast<std::uint8_t*>(data)[i] =
                source->bytes[source->pos + i];
        }
        source->pos += size;
        return nw::SnapshotReadResult::Ok;
    }
    static bool rewind(void* context) noexcept {
        static_cast<FaultSource*>(context)->pos = 0;
        return true;
    }
    static bool size(void* context, std::uint64_t& out) noexcept {
        out = static_cast<std::uint64_t>(
            static_cast<FaultSource*>(context)->bytes.size());
        return true;
    }
};

nw::Config make_config(std::uint32_t width, std::uint32_t height,
                       std::uint64_t seed = 7) {
    nw::Config config{};
    config.world_width = width;
    config.world_height = height;
    config.seed = seed;
    return config;
}

bool create_cleared(nw::Simulation& sim, std::uint32_t width,
                    std::uint32_t height, std::uint64_t seed = 7) {
    if (!nw::Simulation::create(make_config(width, height, seed), sim).ok()) {
        return false;
    }
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            if (!nw::WorldTestAccess::set_cell(
                    world, static_cast<int>(x), static_cast<int>(y),
                    nw::CellType::Empty)) {
                return false;
            }
        }
    }
    return true;
}

nw::ItemValue make_food() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Food;
    value.kind = nw::ItemKind::TestFood;
    value.quantity = 1;
    value.unit_mass = 1;
    value.unit_nutrition = 1;
    value.freshness = 1;
    value.decay_per_tick = 0;
    return value;
}

bool find_anchor_cell(const nw::Simulation& sim, std::uint32_t& out) {
    const nw::World& world = sim.world();
    if (world.width() == 0 || world.height() == 0) {
        return false;
    }
    for (std::int32_t y = 0; y + 1 < static_cast<std::int32_t>(world.height());
         ++y) {
        for (std::int32_t x = 0;
             x + 1 < static_cast<std::int32_t>(world.width()); ++x) {
            if (world.cell(x, y) != nw::CellType::Empty ||
                world.body_at(x, y, nullptr) ||
                world.item_at(x, y, nullptr) ||
                world.flora_ref(x, y) != 0xFFFFU) {
                continue;
            }
            out = static_cast<std::uint32_t>(world.index_of(x, y));
            return true;
        }
    }
    return false;
}

bool spawn(nw::Simulation& sim, std::uint8_t species, nw::PlantId& id) {
    std::uint32_t anchor = 0;
    if (!find_anchor_cell(sim, anchor)) {
        return false;
    }
    return sim.spawn_plant(species, anchor, id).ok();
}

nw::SnapshotError write_joint(const nw::Simulation& sim,
                              std::vector<std::uint8_t>& out) {
    CaptureSink sink;
    nw::SnapshotSink sink_api{};
    sink_api.context = &sink;
    sink_api.write = &CaptureSink::write;
    nw::SnapshotError error =
        nw::snapshot_v3_internal::write_world_section_v3(sim.world(),
                                                         sink_api);
    if (error != nw::SnapshotError::None) {
        return error;
    }
    error = nw::snapshot_v3_internal::write_items_section_v3(sim.world(),
                                                             sink_api);
    if (error != nw::SnapshotError::None) {
        return error;
    }
    error = nw::snapshot_v3_internal::write_plants_section_v3(sim, sink_api);
    if (error != nw::SnapshotError::None) {
        return error;
    }
    out = sink.bytes;
    return nw::SnapshotError::None;
}

nw::SnapshotError parse_joint(const std::vector<std::uint8_t>& bytes,
                              std::uint32_t width, std::uint32_t height,
                              std::uint32_t cell_count,
                              nw::Simulation& out) {
    VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_v3_internal::parse_world_items_plants_sections_v3(
        input, v3w::section_size(cell_count), v3i::kSectionSize,
        v3p::kSectionSize, width, height, cell_count, out);
}

nw::SnapshotError parse_joint_source(nw::SnapshotSource& input,
                                     std::uint32_t width,
                                     std::uint32_t height,
                                     std::uint32_t cell_count,
                                     nw::Simulation& out) {
    return nw::snapshot_v3_internal::parse_world_items_plants_sections_v3(
        input, v3w::section_size(cell_count), v3i::kSectionSize,
        v3p::kSectionSize, width, height, cell_count, out);
}

bool plant_equal(const nw::Plant& a, const nw::Plant& b) {
    if (a.state != b.state || a.generation != b.generation ||
        a.species != b.species || a.flags != b.flags ||
        a.age_ticks != b.age_ticks || a.biomass_milli != b.biomass_milli ||
        a.max_biomass_milli != b.max_biomass_milli ||
        a.segment_count != b.segment_count) {
        return false;
    }
    for (std::size_t i = 0; i < nw::kMaxPlantSegments; ++i) {
        const nw::PlantSegment& sa = a.segments[i];
        const nw::PlantSegment& sb = b.segments[i];
        if (sa.cell_index != sb.cell_index || sa.kind != sb.kind ||
            sa.flags != sb.flags ||
            sa.remaining_tissue_milli != sb.remaining_tissue_milli) {
            return false;
        }
    }
    return true;
}

bool plants_equal(const nw::Simulation& a, const nw::Simulation& b) {
    if (nw::SimulationTestAccess::plant_count(a) !=
        nw::SimulationTestAccess::plant_count(b)) {
        return false;
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        if (!plant_equal(nw::SimulationTestAccess::plant_slot(a, slot),
                         nw::SimulationTestAccess::plant_slot(b, slot))) {
            return false;
        }
    }
    return true;
}

void put_u8(std::vector<std::uint8_t>& bytes, std::size_t offset,
            std::uint8_t value) {
    if (offset < bytes.size()) {
        bytes[offset] = value;
    }
}

void put_u32(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::uint32_t value) {
    if (offset > bytes.size() || bytes.size() - offset < 4) {
        return;
    }
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

std::vector<std::uint16_t> capture_overlay(const nw::Simulation& sim) {
    const nw::World& world = sim.world();
    std::vector<std::uint16_t> refs;
    refs.reserve(world.cell_count());
    for (std::uint32_t y = 0; y < world.height(); ++y) {
        for (std::uint32_t x = 0; x < world.width(); ++x) {
            refs.push_back(world.flora_ref(static_cast<int>(x),
                                            static_cast<int>(y)));
        }
    }
    return refs;
}

std::uint32_t flat_plant_offset(std::uint32_t cell_count,
                                std::uint32_t slot) {
    return static_cast<std::uint32_t>(v3w::section_size(cell_count)) +
           static_cast<std::uint32_t>(v3i::kSectionSize) +
           static_cast<std::uint32_t>(v3p::plant_slot_offset(slot));
}

void prepare_target(nw::Simulation& target, std::uint32_t width,
                    std::uint32_t height, std::vector<std::uint8_t>& bytes,
                    std::uint64_t& hash) {
    CHECK(create_cleared(target, width, height));
    nw::PlantId id{};
    CHECK(spawn(target, 0, id));
    CHECK(write_joint(target, bytes) == nw::SnapshotError::None);
    hash = nw::SimulationTestAccess::state_hash_v3(target);
}

void expect_unchanged(nw::Simulation& target,
                      const std::vector<std::uint8_t>& before_bytes,
                      std::uint64_t before_hash) {
    CHECK_EQ(nw::SimulationTestAccess::state_hash_v3(target), before_hash);
    std::vector<std::uint8_t> after;
    CHECK(write_joint(target, after) == nw::SnapshotError::None);
    CHECK(after == before_bytes);
}

} // namespace

// J1: empty joint round trip with exact section sizes.
TEST(snapshot_v3_joint_empty) {
    nw::Simulation source;
    CHECK(create_cleared(source, 8, 8));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t world_size = v3w::section_size(64);
    const std::size_t items_offset = world_size;
    const std::size_t plants_offset = world_size + v3i::kSectionSize;
    CHECK_EQ(world_size, 1428U);
    CHECK_EQ(items_offset, 1428U);
    CHECK_EQ(plants_offset, 11160U);
    CHECK_EQ(bytes.size(), plants_offset + v3p::kSectionSize);
    CHECK_EQ(bytes.size(), 13852U);

    nw::Simulation target;
    CHECK(parse_joint(bytes, 8, 8, 64, target) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::SimulationTestAccess::plant_count(target), 0U);
    CHECK_EQ(target.world().width(), 8U);
    for (const std::uint16_t ref : capture_overlay(target)) {
        CHECK_EQ(ref, 0xFFFFU);
    }
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// J2: one Plant with valid WORLD and ITEMS state.
TEST(snapshot_v3_joint_one_plant) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::World& world = nw::SimulationTestAccess::world_mut(source);
    nw::ItemId item{};
    CHECK(world.add_item(make_food(), 0, 0, item).ok());
    nw::PlantId plant{};
    CHECK(spawn(source, 0, plant));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);

    nw::Simulation target;
    CHECK(parse_joint(bytes, 16, 16, 256, target) ==
          nw::SnapshotError::None);
    CHECK(plants_equal(source, target));
    CHECK_EQ(nw::SimulationTestAccess::plant_count(target), 1U);
    const nw::Plant& restored =
        nw::SimulationTestAccess::plant_slot(target, plant.slot);
    for (std::uint8_t index = 0; index < restored.segment_count; ++index) {
        const std::uint32_t cell = restored.segments[index].cell_index;
        int x = 0;
        int y = 0;
        target.world().coords_of(cell, x, y);
        CHECK_EQ(target.world().flora_ref(x, y),
                 static_cast<std::uint16_t>(
                     plant.slot * nw::kMaxPlantSegments + index));
    }
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// J3: multiple Plants with ground Items and Bodies at non-conflicting cells.
TEST(snapshot_v3_joint_multiple_plants_items_bodies) {
    nw::Simulation source;
    CHECK(create_cleared(source, 32, 32));
    nw::World& world = nw::SimulationTestAccess::world_mut(source);
    nw::BodyId body_a{};
    nw::BodyId body_b{};
    CHECK(world.add_body(nw::Body{20, 20, 2, 2}, body_a).ok());
    CHECK(world.add_body(nw::Body{24, 20, 2, 2}, body_b).ok());
    nw::ItemId item_a{};
    nw::ItemId item_b{};
    CHECK(world.add_item(make_food(), 0, 20, item_a).ok());
    CHECK(world.add_item(make_food(), 1, 20, item_b).ok());
    nw::PlantId first{};
    nw::PlantId second{};
    nw::PlantId third{};
    CHECK(spawn(source, 0, first));
    CHECK(spawn(source, 1, second));
    CHECK(spawn(source, 0, third));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);

    nw::Simulation target;
    CHECK(parse_joint(bytes, 32, 32, 1024, target) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::SimulationTestAccess::plant_count(target), 3U);
    CHECK(plants_equal(source, target));
    CHECK_EQ(target.world().body_count(), 2U);
    CHECK_EQ(target.world().item_count(), 2U);
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// J4: maximum Plant Registry occupancy.
TEST(snapshot_v3_joint_max_plants) {
    nw::Simulation source;
    CHECK(create_cleared(source, 32, 32));
    for (std::uint32_t i = 0; i < nw::kMaxPlants; ++i) {
        nw::PlantId id{};
        CHECK(spawn(source, static_cast<std::uint8_t>(i % 2), id));
    }
    CHECK_EQ(nw::SimulationTestAccess::plant_count(source),
             static_cast<std::uint32_t>(nw::kMaxPlants));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(),
             v3w::section_size(1024) + v3i::kSectionSize +
                 v3p::kSectionSize);

    nw::Simulation target;
    CHECK(parse_joint(bytes, 32, 32, 1024, target) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::SimulationTestAccess::plant_count(target),
             static_cast<std::uint32_t>(nw::kMaxPlants));
    CHECK(plants_equal(source, target));
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// J5: generation history (Free after removal, Retired tombstone) survives.
TEST(snapshot_v3_joint_generation_history) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId removed{};
    nw::PlantId kept{};
    CHECK(spawn(source, 0, removed));
    CHECK(spawn(source, 0, kept));
    CHECK(source.remove_plant(removed).ok());
    nw::Plant& retired = nw::SimulationTestAccess::plant_slot(source, 2);
    retired = nw::Plant{};
    retired.state = nw::PlantState::Retired;
    retired.generation = 0xFFFFFFFFU;

    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    nw::Simulation target;
    CHECK(parse_joint(bytes, 16, 16, 256, target) ==
          nw::SnapshotError::None);
    CHECK(plants_equal(source, target));
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, removed.slot)
                 .state,
             nw::PlantState::Free);
    CHECK(nw::SimulationTestAccess::plant_slot(target, removed.slot)
              .generation != 0U);
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, 2).state,
             nw::PlantState::Retired);
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, 2).generation,
             0xFFFFFFFFU);
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// J6: cross-section placement conflicts (Item, Soil, Body) after valid
// WORLD/ITEMS parsing.
TEST(snapshot_v3_joint_cross_section_conflicts) {
    {
        nw::Simulation source;
        CHECK(create_cleared(source, 16, 16));
        nw::World& world = nw::SimulationTestAccess::world_mut(source);
        nw::ItemId item{};
        CHECK(world.add_item(make_food(), 0, 0, item).ok());
        nw::PlantId plant{};
        CHECK(spawn(source, 0, plant));
        std::vector<std::uint8_t> bytes;
        CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
        put_u32(bytes,
                static_cast<std::size_t>(flat_plant_offset(256, plant.slot)) +
                    v3p::kSegmentsOffset + v3p::kSegmentCellOffset,
                0);
        nw::Simulation target;
        std::vector<std::uint8_t> before;
        std::uint64_t hash = 0;
        prepare_target(target, 12, 10, before, hash);
        CHECK(parse_joint(bytes, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidFlora);
        expect_unchanged(target, before, hash);
    }
    {
        nw::Simulation source;
        CHECK(create_cleared(source, 16, 16));
        CHECK(nw::WorldTestAccess::set_cell(
            nw::SimulationTestAccess::world_mut(source), 11, 10,
            nw::CellType::Soil));
        nw::PlantId plant{};
        CHECK(spawn(source, 0, plant));
        std::vector<std::uint8_t> bytes;
        CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
        const std::uint32_t soil_index = static_cast<std::uint32_t>(
            source.world().index_of(11, 10));
        put_u32(bytes,
                static_cast<std::size_t>(flat_plant_offset(256, plant.slot)) +
                    v3p::kSegmentsOffset + v3p::kSegmentCellOffset,
                soil_index);
        nw::Simulation target;
        std::vector<std::uint8_t> before;
        std::uint64_t hash = 0;
        prepare_target(target, 12, 10, before, hash);
        CHECK(parse_joint(bytes, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidFlora);
        expect_unchanged(target, before, hash);
    }
    {
        nw::Simulation source;
        CHECK(create_cleared(source, 16, 16));
        nw::World& world = nw::SimulationTestAccess::world_mut(source);
        nw::BodyId body{};
        CHECK(world.add_body(nw::Body{10, 10, 1, 1}, body).ok());
        nw::PlantId plant{};
        CHECK(spawn(source, 0, plant));
        std::vector<std::uint8_t> bytes;
        CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
        const std::uint32_t body_index = static_cast<std::uint32_t>(
            source.world().index_of(10, 10));
        put_u32(bytes,
                static_cast<std::size_t>(flat_plant_offset(256, plant.slot)) +
                    v3p::kSegmentsOffset + v3p::kSegmentCellOffset,
                body_index);
        nw::Simulation target;
        std::vector<std::uint8_t> before;
        std::uint64_t hash = 0;
        prepare_target(target, 12, 10, before, hash);
        CHECK(parse_joint(bytes, 16, 16, 256, target) ==
              nw::SnapshotError::InvalidFlora);
        expect_unchanged(target, before, hash);
    }
}

// J7: malformed PLANTS after successful WORLD and ITEMS parsing.
TEST(snapshot_v3_joint_malformed_plants) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId plant{};
    CHECK(spawn(source, 0, plant));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    put_u8(bytes,
           static_cast<std::size_t>(flat_plant_offset(256, plant.slot)) +
               v3p::kStateOffset,
           3);

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, 12, 10, before, hash);
    CHECK(parse_joint(bytes, 16, 16, 256, target) ==
          nw::SnapshotError::InvalidFlora);
    expect_unchanged(target, before, hash);
}

// J8: truncated PLANTS section after valid WORLD and ITEMS parsing.
TEST(snapshot_v3_joint_truncated_plants) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId plant{};
    CHECK(spawn(source, 0, plant));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t plants_offset =
        v3w::section_size(256) + v3i::kSectionSize;

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, 12, 10, before, hash);

    for (const std::size_t cut : {plants_offset,
                                  plants_offset + 4 + 10,
                                  bytes.size() - 1}) {
        std::vector<std::uint8_t> truncated(
            bytes.begin(),
            bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        CHECK(parse_joint(truncated, 16, 16, 256, target) ==
              nw::SnapshotError::Truncated);
        expect_unchanged(target, before, hash);
    }
}

// J9: source I/O failure while reading PLANTS after valid WORLD and ITEMS.
TEST(snapshot_v3_joint_source_io_failure_plants) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId plant{};
    CHECK(spawn(source, 0, plant));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    const std::size_t plants_start =
        v3w::section_size(256) + v3i::kSectionSize;

    nw::Simulation target;
    std::vector<std::uint8_t> before;
    std::uint64_t hash = 0;
    prepare_target(target, 12, 10, before, hash);

    struct Fault {
        std::size_t at;
        nw::SnapshotReadResult result;
        nw::SnapshotError expected;
    };
    const std::array<Fault, 2> faults{{
        {plants_start + 4 + 10, nw::SnapshotReadResult::EndOfStream,
         nw::SnapshotError::Truncated},
        {plants_start + 4 + 10, nw::SnapshotReadResult::IoError,
         nw::SnapshotError::IoError},
    }};
    for (const Fault& fault_case : faults) {
        FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = fault_case.at;
        fault.fault_result = fault_case.result;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &FaultSource::read;
        input.rewind = &FaultSource::rewind;
        input.size = &FaultSource::size;
        CHECK(parse_joint_source(input, 16, 16, 256, target) ==
              fault_case.expected);
        expect_unchanged(target, before, hash);
    }
}

// J10: a carried Item without an Inventory owner remains accepted.
TEST(snapshot_v3_joint_carried_ownership_deferred) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::World& world = nw::SimulationTestAccess::world_mut(source);
    nw::ItemId item{};
    CHECK(world.add_item(make_food(), 0, 0, item).ok());
    CHECK(world.set_item_carried(item).ok());
    CHECK(world.item_is_carried(item));
    nw::PlantId plant{};
    CHECK(spawn(source, 0, plant));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);

    nw::Simulation target;
    CHECK(parse_joint(bytes, 16, 16, 256, target) ==
          nw::SnapshotError::None);
    CHECK_EQ(target.world().item_count(), 1U);
    CHECK(target.world().item_is_carried(item));
    CHECK(plants_equal(source, target));
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// J11: repeated joint parse/rebuild is deterministic.
TEST(snapshot_v3_joint_repeated_round_trips) {
    nw::Simulation source;
    CHECK(create_cleared(source, 32, 32));
    nw::World& world = nw::SimulationTestAccess::world_mut(source);
    nw::ItemId item{};
    CHECK(world.add_item(make_food(), 0, 0, item).ok());
    nw::PlantId first{};
    nw::PlantId second{};
    CHECK(spawn(source, 0, first));
    CHECK(spawn(source, 1, second));
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);

    nw::Simulation target_a;
    nw::Simulation target_b;
    CHECK(parse_joint(bytes, 32, 32, 1024, target_a) ==
          nw::SnapshotError::None);
    CHECK(parse_joint(bytes, 32, 32, 1024, target_b) ==
          nw::SnapshotError::None);
    CHECK(plants_equal(target_a, target_b));
    CHECK(capture_overlay(target_a) == capture_overlay(target_b));
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(target_a, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}
