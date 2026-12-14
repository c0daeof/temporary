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
#include "snapshot_v3_plants_layout.h"
#include "world_test_access.h"

namespace {

namespace v3p = nw::test::snapshot_v3_plants;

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

nw::SnapshotError write_plants_to(const nw::Simulation& sim,
                                  CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_v3_internal::write_plants_section_v3(sim, out);
}

std::vector<std::uint8_t> write_plants(const nw::Simulation& sim,
                                       nw::SnapshotError& error) {
    CaptureSink sink;
    error = write_plants_to(sim, sink);
    return sink.bytes;
}

nw::SnapshotError parse_plants(const std::vector<std::uint8_t>& bytes,
                               std::uint64_t section_size,
                               nw::Simulation& out) {
    VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_v3_internal::parse_plants_section_v3(
        input, section_size, out);
}

void expect_writer_invalid(const nw::Simulation& sim) {
    CaptureSink sink;
    CHECK(write_plants_to(sim, sink) == nw::SnapshotError::InvalidFlora);
    CHECK(sink.bytes.empty());
    CHECK_EQ(sink.calls, 0U);
}

void expect_parser_invalid(const std::vector<std::uint8_t>& bytes) {
    nw::Simulation target;
    CHECK(create_cleared(target, 16, 16));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::InvalidFlora);
}

std::uint8_t read_u8(const std::vector<std::uint8_t>& bytes,
                     std::size_t offset) {
    return bytes[offset];
}

std::uint16_t read_u16(const std::vector<std::uint8_t>& bytes,
                       std::size_t offset) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(bytes[offset]) |
        (static_cast<std::uint16_t>(bytes[offset + 1]) << 8));
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes,
                       std::size_t offset) {
    std::uint32_t value = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        value |= static_cast<std::uint32_t>(
                     bytes[offset + static_cast<std::size_t>(shift / 8)])
                 << shift;
    }
    return value;
}

std::int32_t read_i32(const std::vector<std::uint8_t>& bytes,
                      std::size_t offset) {
    return static_cast<std::int32_t>(read_u32(bytes, offset));
}

void put_u8(std::vector<std::uint8_t>& bytes, std::size_t offset,
            std::uint8_t value) {
    if (offset < bytes.size()) {
        bytes[offset] = value;
    }
}

void put_u16(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::uint16_t value) {
    if (offset + 1 < bytes.size()) {
        bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
        bytes[offset + 1] =
            static_cast<std::uint8_t>((value >> 8) & 0xFFU);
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

void put_i32(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::int32_t value) {
    put_u32(bytes, offset, static_cast<std::uint32_t>(value));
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

void set_cell_by_index(nw::Simulation& sim, std::uint32_t cell_index,
                       nw::CellType type) {
    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    int x = 0;
    int y = 0;
    world.coords_of(cell_index, x, y);
    CHECK(nw::WorldTestAccess::set_cell(world, x, y, type));
}

} // namespace

// P1: empty Plant Registry, exact size, canonical Free slots, determinism.
TEST(snapshot_v3_plants_empty_registry) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 16, 16));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3p::kSectionSize);
    CHECK_EQ(read_u32(bytes, v3p::kActivePlantsOffset), 0U);
    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        const std::size_t base = v3p::plant_slot_offset(slot);
        CHECK_EQ(read_u8(bytes, base + v3p::kStateOffset), 0U);
        CHECK_EQ(read_u32(bytes, base + v3p::kGenerationOffset), 0U);
        CHECK_EQ(read_u8(bytes, base + v3p::kSpeciesOffset), 0U);
        CHECK_EQ(read_u8(bytes, base + v3p::kSegmentCountOffset), 0U);
        for (std::uint32_t index = 0; index < nw::kMaxPlantSegments;
             ++index) {
            const std::size_t seg = v3p::segment_offset(slot, index);
            CHECK_EQ(read_u32(bytes, seg + v3p::kSegmentCellOffset), 0U);
            CHECK_EQ(read_u8(bytes, seg + v3p::kSegmentKindOffset), 0U);
            CHECK_EQ(read_u8(bytes, seg + v3p::kSegmentFlagsOffset), 0U);
            CHECK_EQ(read_u16(bytes, seg + v3p::kSegmentTissueOffset), 0U);
        }
    }

    const std::vector<std::uint8_t> again = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(bytes == again);

    nw::Simulation target;
    CHECK(create_cleared(target, 16, 16));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::SimulationTestAccess::plant_count(target), 0U);
    CHECK(write_plants(target, error) == bytes);
    CHECK(error == nw::SnapshotError::None);
}

// P2: one Root+Stem(+Leaf) plant with exact field offsets and round trip.
TEST(snapshot_v3_plants_single_plant_exact_offsets) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(sim, 0, id));
    const nw::Plant& plant =
        nw::SimulationTestAccess::plant_slot(sim, id.slot);
    CHECK_EQ(plant.segment_count, 3U);
    CHECK_EQ(plant.segments[0].kind, nw::PlantSegmentKind::Root);
    CHECK_EQ(plant.segments[1].kind, nw::PlantSegmentKind::Stem);
    CHECK_EQ(plant.segments[2].kind, nw::PlantSegmentKind::Leaf);

    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3p::kSectionSize);
    CHECK_EQ(read_u32(bytes, v3p::kActivePlantsOffset), 1U);

    const std::size_t base = v3p::plant_slot_offset(id.slot);
    CHECK_EQ(read_u8(bytes, base + v3p::kStateOffset),
             static_cast<std::uint8_t>(plant.state));
    CHECK_EQ(read_u32(bytes, base + v3p::kGenerationOffset),
             plant.generation);
    CHECK_EQ(read_u8(bytes, base + v3p::kSpeciesOffset), plant.species);
    CHECK_EQ(read_u8(bytes, base + v3p::kFlagsOffset), plant.flags);
    CHECK_EQ(read_u32(bytes, base + v3p::kAgeOffset), plant.age_ticks);
    CHECK_EQ(read_i32(bytes, base + v3p::kBiomassOffset),
             plant.biomass_milli);
    CHECK_EQ(read_i32(bytes, base + v3p::kMaxBiomassOffset),
             plant.max_biomass_milli);
    CHECK_EQ(read_u8(bytes, base + v3p::kSegmentCountOffset),
             plant.segment_count);
    for (std::uint32_t index = 0; index < nw::kMaxPlantSegments; ++index) {
        const nw::PlantSegment& expected = plant.segments[index];
        const std::size_t seg = v3p::segment_offset(id.slot, index);
        CHECK_EQ(read_u32(bytes, seg + v3p::kSegmentCellOffset),
                 expected.cell_index);
        CHECK_EQ(read_u8(bytes, seg + v3p::kSegmentKindOffset),
                 static_cast<std::uint8_t>(expected.kind));
        CHECK_EQ(read_u8(bytes, seg + v3p::kSegmentFlagsOffset),
                 expected.flags);
        CHECK_EQ(read_u16(bytes, seg + v3p::kSegmentTissueOffset),
                 expected.remaining_tissue_milli);
    }

    nw::Simulation target;
    CHECK(create_cleared(target, 16, 16));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(plants_equal(sim, target));
    CHECK(write_plants(target, error) == bytes);
    CHECK(error == nw::SnapshotError::None);
}

// P3: optional leaves (species B) and multiple active plants.
TEST(snapshot_v3_plants_multiple_active_plants) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 32, 32));
    nw::PlantId first{};
    nw::PlantId second{};
    nw::PlantId third{};
    CHECK(spawn(sim, 1, first));
    CHECK(spawn(sim, 0, second));
    CHECK(spawn(sim, 1, third));
    CHECK_EQ(nw::SimulationTestAccess::plant_count(sim), 3U);
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(sim, first.slot)
                 .segment_count,
             4U);

    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_u32(bytes, v3p::kActivePlantsOffset), 3U);

    nw::Simulation target;
    CHECK(create_cleared(target, 32, 32));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::SimulationTestAccess::plant_count(target), 3U);
    CHECK(plants_equal(sim, target));
    CHECK(write_plants(target, error) == bytes);
}

// P4: Free slot retains generation history across round trip.
TEST(snapshot_v3_plants_free_generation_history) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 16, 16));
    nw::PlantId removed{};
    nw::PlantId kept{};
    CHECK(spawn(sim, 0, removed));
    CHECK(spawn(sim, 0, kept));
    CHECK(sim.remove_plant(removed).ok());
    const nw::Plant& free_slot =
        nw::SimulationTestAccess::plant_slot(sim, removed.slot);
    CHECK_EQ(free_slot.state, nw::PlantState::Free);
    CHECK(free_slot.generation != 0U);
    CHECK_EQ(nw::SimulationTestAccess::plant_count(sim), 1U);

    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_u8(bytes, v3p::plant_slot_offset(removed.slot) +
                                v3p::kStateOffset),
             0U);
    CHECK_EQ(read_u32(bytes, v3p::plant_slot_offset(removed.slot) +
                                 v3p::kGenerationOffset),
             free_slot.generation);

    nw::Simulation target;
    CHECK(create_cleared(target, 16, 16));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(plants_equal(sim, target));
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, removed.slot)
                 .generation,
             free_slot.generation);
}

// P5: Retired canonical tombstone. Constructed via the test-only access seam;
// no public API creates a Retired plant.
TEST(snapshot_v3_plants_retired_tombstone) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 16, 16));
    nw::Plant& slot = nw::SimulationTestAccess::plant_slot(sim, 0);
    slot = nw::Plant{};
    slot.state = nw::PlantState::Retired;
    slot.generation = 0xFFFFFFFFU;
    nw::SimulationTestAccess::set_plant_count(sim, 0);

    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_u8(bytes, v3p::plant_slot_offset(0) + v3p::kStateOffset),
             2U);
    CHECK_EQ(read_u32(bytes, v3p::plant_slot_offset(0) +
                                 v3p::kGenerationOffset),
             0xFFFFFFFFU);

    nw::Simulation target;
    CHECK(create_cleared(target, 16, 16));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(plants_equal(sim, target));
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, 0).state,
             nw::PlantState::Retired);
    CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, 0).generation,
             0xFFFFFFFFU);
}

// P6: Active generation boundaries 1 and 0xFFFFFFFE.
TEST(snapshot_v3_plants_active_generation_boundary) {
    for (const std::uint32_t generation : {1U, 0xFFFFFFFEU}) {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        nw::SimulationTestAccess::plant_slot(sim, id.slot).generation =
            generation;

        nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
        const std::vector<std::uint8_t> bytes = write_plants(sim, error);
        CHECK(error == nw::SnapshotError::None);
        nw::Simulation target;
        CHECK(create_cleared(target, 16, 16));
        CHECK(parse_plants(bytes, bytes.size(), target) ==
              nw::SnapshotError::None);
        CHECK_EQ(nw::SimulationTestAccess::plant_slot(target, id.slot)
                     .generation,
                 generation);
        CHECK(plants_equal(sim, target));
    }
}

// P7: invalid slot state and generation rules.
TEST(snapshot_v3_plants_invalid_slot_state_and_generation) {
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        nw::SimulationTestAccess::plant_slot(sim, id.slot).state =
            static_cast<nw::PlantState>(3);
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        nw::SimulationTestAccess::plant_slot(sim, id.slot).generation = 0;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        nw::SimulationTestAccess::plant_slot(sim, id.slot).generation =
            0xFFFFFFFFU;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::Plant& slot = nw::SimulationTestAccess::plant_slot(sim, 0);
        slot = nw::Plant{};
        slot.state = nw::PlantState::Free;
        slot.generation = 0xFFFFFFFFU;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::Plant& slot = nw::SimulationTestAccess::plant_slot(sim, 0);
        slot = nw::Plant{};
        slot.state = nw::PlantState::Retired;
        slot.generation = 0;
        expect_writer_invalid(sim);
    }

    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);

    auto bad_state = base;
    put_u8(bad_state, v3p::plant_slot_offset(id.slot) + v3p::kStateOffset, 3);
    expect_parser_invalid(bad_state);

    auto bad_generation = base;
    put_u32(bad_generation,
            v3p::plant_slot_offset(id.slot) + v3p::kGenerationOffset, 0);
    expect_parser_invalid(bad_generation);
}

// P8: Active count mismatch in writer and parser.
TEST(snapshot_v3_plants_invalid_active_count) {
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        nw::SimulationTestAccess::set_plant_count(sim, 0);
        expect_writer_invalid(sim);
    }

    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);
    for (const std::uint32_t count : {0U, 2U, 33U}) {
        auto bad = base;
        put_u32(bad, v3p::kActivePlantsOffset, count);
        expect_parser_invalid(bad);
    }
}

// P9: invalid species.
TEST(snapshot_v3_plants_invalid_species) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(sim, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);

    nw::SimulationTestAccess::plant_slot(sim, id.slot).species = 2;
    expect_writer_invalid(sim);

    auto bad = base;
    put_u8(bad, v3p::plant_slot_offset(id.slot) + v3p::kSpeciesOffset, 2);
    expect_parser_invalid(bad);
}

// P10: invalid biomass and tissue values.
TEST(snapshot_v3_plants_invalid_biomass_and_tissue) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t slot_base = v3p::plant_slot_offset(id.slot);
    const std::size_t stem_seg = v3p::segment_offset(id.slot, 1);
    const std::size_t root_seg = v3p::segment_offset(id.slot, 0);

    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .max_biomass_milli = 999999;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot).biomass_milli = -1;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot).biomass_milli =
            nw::SimulationTestAccess::plant_slot(sim, id.slot)
                .max_biomass_milli + 1;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[1].remaining_tissue_milli = 0;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[1].remaining_tissue_milli = 6001;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[0].remaining_tissue_milli = 1;
        expect_writer_invalid(sim);
    }

    for (const std::int32_t value : {-1, 999999}) {
        auto bad = base;
        put_i32(bad, slot_base + v3p::kBiomassOffset, value);
        expect_parser_invalid(bad);
    }
    {
        auto bad = base;
        put_i32(bad, slot_base + v3p::kMaxBiomassOffset, 999999);
        expect_parser_invalid(bad);
    }
    {
        auto bad = base;
        put_u16(bad, stem_seg + v3p::kSegmentTissueOffset, 0);
        expect_parser_invalid(bad);
    }
    {
        auto bad = base;
        put_u16(bad, stem_seg + v3p::kSegmentTissueOffset, 6001);
        expect_parser_invalid(bad);
    }
    {
        auto bad = base;
        put_u16(bad, root_seg + v3p::kSegmentTissueOffset, 1);
        expect_parser_invalid(bad);
    }
}

// P11: invalid segment count, kind and coordinates.
TEST(snapshot_v3_plants_invalid_segment_count_kind_coordinates) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t slot_base = v3p::plant_slot_offset(id.slot);

    for (const std::uint8_t count : {std::uint8_t{0}, std::uint8_t{9}}) {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot).segment_count =
            count;
        expect_writer_invalid(sim);

        auto bad = base;
        put_u8(bad, slot_base + v3p::kSegmentCountOffset, count);
        expect_parser_invalid(bad);
    }

    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[1].kind = static_cast<nw::PlantSegmentKind>(3);
        expect_writer_invalid(sim);

        auto bad = base;
        put_u8(bad, v3p::segment_offset(id.slot, 1) +
                        v3p::kSegmentKindOffset,
               3);
        expect_parser_invalid(bad);
    }

    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[1].cell_index = 256;
        expect_writer_invalid(sim);

        auto bad = base;
        put_u32(bad, v3p::segment_offset(id.slot, 1) +
                         v3p::kSegmentCellOffset,
                256);
        expect_parser_invalid(bad);
    }
}

// P12: missing required Root or Stem, and nonzero Root tissue.
TEST(snapshot_v3_plants_missing_root_or_stem_and_root_tissue) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);

    {
        nw::Simulation sim = source;
        nw::Plant& plant = nw::SimulationTestAccess::plant_slot(sim, id.slot);
        plant.segments[0].kind = nw::PlantSegmentKind::Leaf;
        plant.segments[0].remaining_tissue_milli = 1000;
        plant.biomass_milli = 13000;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim = source;
        nw::Plant& plant = nw::SimulationTestAccess::plant_slot(sim, id.slot);
        plant.segments[1].kind = nw::PlantSegmentKind::Leaf;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim = source;
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[0].remaining_tissue_milli = 5;
        expect_writer_invalid(sim);
    }

    {
        auto bad = base;
        put_u8(bad, v3p::segment_offset(id.slot, 0) +
                        v3p::kSegmentKindOffset,
               static_cast<std::uint8_t>(nw::PlantSegmentKind::Leaf));
        put_u16(bad, v3p::segment_offset(id.slot, 0) +
                         v3p::kSegmentTissueOffset,
                1000);
        put_i32(bad, v3p::plant_slot_offset(id.slot) + v3p::kBiomassOffset,
                13000);
        expect_parser_invalid(bad);
    }
    {
        auto bad = base;
        put_u8(bad, v3p::segment_offset(id.slot, 1) +
                        v3p::kSegmentKindOffset,
               static_cast<std::uint8_t>(nw::PlantSegmentKind::Leaf));
        expect_parser_invalid(bad);
    }
}

// P13: duplicate segment cell within a single plant.
TEST(snapshot_v3_plants_duplicate_segments_within_plant) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::uint32_t root_cell =
        nw::SimulationTestAccess::plant_slot(source, id.slot)
            .segments[0].cell_index;

    nw::Simulation sim = source;
    nw::SimulationTestAccess::plant_slot(sim, id.slot)
        .segments[2].cell_index = root_cell;
    expect_writer_invalid(sim);

    auto bad = base;
    put_u32(bad, v3p::segment_offset(id.slot, 2) +
                     v3p::kSegmentCellOffset,
            root_cell);
    expect_parser_invalid(bad);
}

// P14: writer placement conflict with Soil, Active body, ground Item and a
// second plant. Plant slot cells are redirected via the test-only access seam.
TEST(snapshot_v3_plants_writer_placement_conflicts) {
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        set_cell_by_index(sim, 200, nw::CellType::Soil);
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[1].cell_index = 200;
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        nw::World& world = nw::SimulationTestAccess::world_mut(sim);
        nw::BodyId body{};
        CHECK(world.add_body(nw::Body{12, 12, 1, 1}, body).ok());
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[1].cell_index =
            static_cast<std::uint32_t>(world.index_of(12, 12));
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 16, 16));
        nw::PlantId id{};
        CHECK(spawn(sim, 0, id));
        nw::World& world = nw::SimulationTestAccess::world_mut(sim);
        nw::ItemValue value{};
        value.quantity = 1;
        value.unit_mass = 1;
        value.unit_nutrition = 1;
        value.freshness = 1;
        value.decay_per_tick = 0;
        nw::ItemId item{};
        CHECK(world.add_item(value, 13, 12, item).ok());
        nw::SimulationTestAccess::plant_slot(sim, id.slot)
            .segments[1].cell_index =
            static_cast<std::uint32_t>(world.index_of(13, 12));
        expect_writer_invalid(sim);
    }
    {
        nw::Simulation sim;
        CHECK(create_cleared(sim, 32, 32));
        nw::PlantId first{};
        nw::PlantId second{};
        CHECK(spawn(sim, 0, first));
        CHECK(spawn(sim, 0, second));
        const std::uint32_t first_cell =
            nw::SimulationTestAccess::plant_slot(sim, first.slot)
                .segments[0].cell_index;
        nw::SimulationTestAccess::plant_slot(sim, second.slot)
            .segments[1].cell_index = first_cell;
        expect_writer_invalid(sim);
    }
}

// P15: parser placement conflicts against the already parsed World state.
TEST(snapshot_v3_plants_parser_placement_conflicts) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    const nw::Plant source_plant =
        nw::SimulationTestAccess::plant_slot(source, id.slot);
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> base = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);

    {
        nw::Simulation target;
        CHECK(create_cleared(target, 16, 16));
        set_cell_by_index(target, source_plant.segments[1].cell_index,
                          nw::CellType::Soil);
        CHECK(parse_plants(base, base.size(), target) ==
              nw::SnapshotError::InvalidFlora);
    }
    {
        nw::Simulation target;
        CHECK(create_cleared(target, 16, 16));
        const std::uint32_t cell = source_plant.segments[1].cell_index;
        nw::World& world = nw::SimulationTestAccess::world_mut(target);
        int x = 0;
        int y = 0;
        world.coords_of(cell, x, y);
        nw::BodyId body{};
        CHECK(world.add_body(nw::Body{x, y, 1, 1}, body).ok());
        CHECK(parse_plants(base, base.size(), target) ==
              nw::SnapshotError::InvalidFlora);
    }
    {
        nw::Simulation target;
        CHECK(create_cleared(target, 16, 16));
        const std::uint32_t cell = source_plant.segments[2].cell_index;
        nw::World& world = nw::SimulationTestAccess::world_mut(target);
        int x = 0;
        int y = 0;
        world.coords_of(cell, x, y);
        nw::ItemValue value{};
        value.quantity = 1;
        value.unit_mass = 1;
        value.unit_nutrition = 1;
        value.freshness = 1;
        nw::ItemId item{};
        CHECK(world.add_item(value, x, y, item).ok());
        CHECK(parse_plants(base, base.size(), target) ==
              nw::SnapshotError::InvalidFlora);
    }
    {
        nw::Simulation two;
        CHECK(create_cleared(two, 32, 32));
        nw::PlantId first{};
        nw::PlantId second{};
        CHECK(spawn(two, 0, first));
        CHECK(spawn(two, 0, second));
        const std::vector<std::uint8_t> two_bytes =
            write_plants(two, error);
        CHECK(error == nw::SnapshotError::None);
        const std::uint32_t first_cell =
            nw::SimulationTestAccess::plant_slot(two, first.slot)
                .segments[0].cell_index;
        auto bad = two_bytes;
        put_u32(bad, v3p::segment_offset(second.slot, 1) +
                         v3p::kSegmentCellOffset,
                first_cell);
        nw::Simulation target;
        CHECK(create_cleared(target, 32, 32));
        CHECK(parse_plants(bad, bad.size(), target) ==
              nw::SnapshotError::InvalidFlora);
    }
}

// P16: parser truncation, wrong size, null source and I/O errors.
TEST(snapshot_v3_plants_parser_truncation_and_sources) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);

    const std::array<std::size_t, 7> cuts{
        0, 1, 3, 4, v3p::plant_slot_offset(0) + 10,
        v3p::segment_offset(id.slot, 0) + 2, bytes.size() - 1};
    for (const std::size_t cut : cuts) {
        std::vector<std::uint8_t> truncated(
            bytes.begin(),
            bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        nw::Simulation target;
        CHECK(create_cleared(target, 16, 16));
        CHECK(parse_plants(truncated, v3p::kSectionSize, target) ==
              nw::SnapshotError::Truncated);
    }

    nw::Simulation target;
    CHECK(create_cleared(target, 16, 16));
    {
        nw::SnapshotSource input{};
        CHECK(nw::snapshot_v3_internal::parse_plants_section_v3(
                  input, v3p::kSectionSize, target) ==
              nw::SnapshotError::InvalidSource);
    }
    CHECK(parse_plants(bytes, v3p::kSectionSize - 1, target) ==
          nw::SnapshotError::SchemaMismatch);
    CHECK(parse_plants(bytes, v3p::kSectionSize + 1, target) ==
          nw::SnapshotError::SchemaMismatch);

    for (const std::size_t at :
         {std::size_t{0}, v3p::plant_slot_offset(0) + 5,
          v3p::segment_offset(id.slot, 0) + 3}) {
        FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = at;
        fault.fault_result = nw::SnapshotReadResult::EndOfStream;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &FaultSource::read;
        input.rewind = &FaultSource::rewind;
        input.size = &FaultSource::size;
        CHECK(nw::snapshot_v3_internal::parse_plants_section_v3(
                  input, v3p::kSectionSize, target) ==
              nw::SnapshotError::Truncated);
    }
    for (const std::size_t at :
         {std::size_t{0}, v3p::plant_slot_offset(0) + 5,
          v3p::segment_offset(id.slot, 0) + 3}) {
        FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = at;
        fault.fault_result = nw::SnapshotReadResult::IoError;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &FaultSource::read;
        input.rewind = &FaultSource::rewind;
        input.size = &FaultSource::size;
        CHECK(nw::snapshot_v3_internal::parse_plants_section_v3(
                  input, v3p::kSectionSize, target) ==
              nw::SnapshotError::IoError);
    }
}

// P17: deterministic repeated writes and parse stability.
TEST(snapshot_v3_plants_deterministic_repeated_writes) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 32, 32));
    nw::PlantId first{};
    nw::PlantId second{};
    CHECK(spawn(sim, 0, first));
    CHECK(spawn(sim, 1, second));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> first_bytes = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    const std::vector<std::uint8_t> second_bytes = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(first_bytes == second_bytes);

    nw::Simulation target;
    CHECK(create_cleared(target, 32, 32));
    CHECK(parse_plants(first_bytes, first_bytes.size(), target) ==
          nw::SnapshotError::None);
    const std::vector<std::uint8_t> rewritten = write_plants(target, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(rewritten == first_bytes);
}

// O1: the PLANTS section does not serialize the derived overlay.
TEST(snapshot_v3_plants_overlay_not_serialized) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(sim, 0, id));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> with_overlay = write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);

    nw::World& world = nw::SimulationTestAccess::world_mut(sim);
    nw::WorldTestAccess::set_overlay_ref(world, 0, 0x0001U);
    nw::WorldTestAccess::set_overlay_ref(world, 100, 0x0002U);
    const std::vector<std::uint8_t> without_overlay =
        write_plants(sim, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(with_overlay == without_overlay);
}

// O2: parsed staging overlay stays sentinel until rebuild, then all occupied
// references are reconstructed and empty cells remain 0xFFFF.
TEST(snapshot_v3_plants_overlay_sentinel_and_rebuild) {
    nw::Simulation source;
    CHECK(create_cleared(source, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(source, 0, id));
    const nw::Plant source_plant =
        nw::SimulationTestAccess::plant_slot(source, id.slot);
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);

    nw::Simulation target;
    CHECK(create_cleared(target, 16, 16));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    for (const std::uint16_t ref : capture_overlay(target)) {
        CHECK_EQ(ref, 0xFFFFU);
    }

    CHECK(nw::snapshot_v3_internal::rebuild_plant_overlay_v3(target) ==
          nw::SnapshotError::None);
    for (std::uint8_t index = 0; index < source_plant.segment_count;
         ++index) {
        const std::uint32_t cell = source_plant.segments[index].cell_index;
        const std::uint16_t expected = static_cast<std::uint16_t>(
            id.slot * nw::kMaxPlantSegments + index);
        int x = 0;
        int y = 0;
        target.world().coords_of(cell, x, y);
        CHECK_EQ(target.world().flora_ref(x, y), expected);
        CHECK(target.plant_at_cell(cell) != nullptr);
    }
    std::size_t reconstructed = 0;
    for (const std::uint16_t ref : capture_overlay(target)) {
        if (ref != 0xFFFFU) {
            ++reconstructed;
        }
    }
    CHECK_EQ(reconstructed,
             static_cast<std::size_t>(source_plant.segment_count));
}

// O3: multiple plants reconstruct deterministically and repeated rebuilds are
// stable.
TEST(snapshot_v3_plants_overlay_multiple_and_deterministic) {
    nw::Simulation source;
    CHECK(create_cleared(source, 32, 32));
    nw::PlantId first{};
    nw::PlantId second{};
    nw::PlantId third{};
    CHECK(spawn(source, 0, first));
    CHECK(spawn(source, 1, second));
    CHECK(spawn(source, 0, third));
    nw::SnapshotError error = nw::SnapshotError::InvalidFlora;
    const std::vector<std::uint8_t> bytes = write_plants(source, error);
    CHECK(error == nw::SnapshotError::None);

    nw::Simulation target;
    CHECK(create_cleared(target, 32, 32));
    CHECK(parse_plants(bytes, bytes.size(), target) ==
          nw::SnapshotError::None);
    CHECK(nw::snapshot_v3_internal::rebuild_plant_overlay_v3(target) ==
          nw::SnapshotError::None);
    const std::vector<std::uint16_t> first_overlay = capture_overlay(target);
    CHECK(nw::snapshot_v3_internal::rebuild_plant_overlay_v3(target) ==
          nw::SnapshotError::None);
    CHECK(capture_overlay(target) == first_overlay);

    for (const nw::PlantId id : {first, second, third}) {
        const nw::Plant& plant =
            nw::SimulationTestAccess::plant_slot(target, id.slot);
        for (std::uint8_t index = 0; index < plant.segment_count; ++index) {
            const std::uint32_t cell = plant.segments[index].cell_index;
            int x = 0;
            int y = 0;
            target.world().coords_of(cell, x, y);
            CHECK_EQ(target.world().flora_ref(x, y),
                     static_cast<std::uint16_t>(
                         id.slot * nw::kMaxPlantSegments + index));
        }
    }
}

// O4: overlay rebuild failure leaves the previous overlay untouched.
TEST(snapshot_v3_plants_overlay_failure_leaves_unchanged) {
    nw::Simulation sim;
    CHECK(create_cleared(sim, 16, 16));
    nw::PlantId id{};
    CHECK(spawn(sim, 0, id));
    const std::vector<std::uint16_t> before = capture_overlay(sim);

    nw::Plant& plant = nw::SimulationTestAccess::plant_slot(sim, id.slot);
    plant.segments[2].cell_index = plant.segments[0].cell_index;
    CHECK(nw::snapshot_v3_internal::rebuild_plant_overlay_v3(sim) ==
          nw::SnapshotError::InvalidFlora);
    CHECK(capture_overlay(sim) == before);
}
