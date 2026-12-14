#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "neuralworld/snapshot.h"
#include "neuralworld/world.h"
#include "snapshot_v3_world_layout.h"
#include "world_test_access.h"

namespace {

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

bool make_world(nw::World& world, std::uint32_t width,
                std::uint32_t height, std::uint64_t seed = 1) {
    return nw::World::create(width, height, seed, world).ok();
}

nw::SnapshotError write_world_to(const nw::World& world,
                                 CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_v3_internal::write_world_section_v3(world, out);
}

std::vector<std::uint8_t> write_world(const nw::World& world,
                                      nw::SnapshotError& error) {
    CaptureSink sink;
    error = write_world_to(world, sink);
    return sink.bytes;
}

void expect_writer_invalid(const nw::World& world) {
    CaptureSink sink;
    CHECK(write_world_to(world, sink) == nw::SnapshotError::InvalidWorld);
    CHECK(sink.bytes.empty());
    CHECK_EQ(sink.calls, 0U);
}

nw::SnapshotError parse_world(const std::vector<std::uint8_t>& bytes,
                              std::uint64_t section_size,
                              std::uint32_t width, std::uint32_t height,
                              std::uint32_t cell_count, nw::World& out) {
    VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_v3_internal::parse_world_section_v3(
        input, section_size, width, height, cell_count, out);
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

bool clear_rect(nw::World& world, int x, int y, int width, int height) {
    for (int yy = y; yy < y + height; ++yy) {
        for (int xx = x; xx < x + width; ++xx) {
            if (!nw::WorldTestAccess::set_cell(world, xx, yy,
                                               nw::CellType::Empty)) {
                return false;
            }
        }
    }
    return true;
}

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

struct FailingSink {
    std::vector<std::uint8_t> bytes;
    std::size_t calls = 0;
    std::size_t fail_on_call = 0;

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<FailingSink*>(context);
        ++sink->calls;
        if (sink->fail_on_call != 0 && sink->calls == sink->fail_on_call) {
            return false;
        }
        const auto* source = static_cast<const std::uint8_t*>(data);
        sink->bytes.insert(sink->bytes.end(), source, source + size);
        return true;
    }
};

nw::SnapshotError parse_world_with(nw::SnapshotSource& input,
                                   std::uint64_t section_size,
                                   std::uint32_t width,
                                   std::uint32_t height,
                                   std::uint32_t cell_count,
                                   nw::World& out) {
    return nw::snapshot_v3_internal::parse_world_section_v3(
        input, section_size, width, height, cell_count, out);
}

nw::SnapshotError write_world_with(const nw::World& world,
                                   FailingSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &FailingSink::write;
    return nw::snapshot_v3_internal::write_world_section_v3(world, out);
}

} // namespace

TEST(snapshot_v3_world_minimal_1x1) {
    nw::World source;
    CHECK(make_world(source, 1, 1));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3w::section_size(1));
    CHECK_EQ(read_i32(bytes, 0), source.start_cave().x);
    CHECK_EQ(read_i32(bytes, 4), source.start_cave().y);
    CHECK_EQ(read_i32(bytes, 8), source.start_cave().width);
    CHECK_EQ(read_i32(bytes, 12), source.start_cave().height);
    CHECK_EQ(bytes[16],
             static_cast<std::uint8_t>(source.cell(0, 0)));
    CHECK_EQ(read_u32(bytes, v3w::active_bodies_offset(1)), 0U);

    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 1, 1, 1, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.width(), 1U);
    CHECK_EQ(parsed.height(), 1U);
    CHECK_EQ(parsed.cell_count(), 1U);
    CHECK_EQ(parsed.start_cave().x, source.start_cave().x);
    CHECK_EQ(parsed.start_cave().width, source.start_cave().width);
    CHECK_EQ(parsed.cell(0, 0), source.cell(0, 0));
    CHECK_EQ(parsed.body_count(), 0U);
    CHECK(write_world(parsed, error) == bytes);
}

TEST(snapshot_v3_world_typical_32x32_exact_offsets) {
    nw::World source;
    CHECK(make_world(source, 32, 32));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3w::section_size(32U * 32U));
    CHECK_EQ(v3w::body_slot_offset(1024, 0), 1040U);
    CHECK_EQ(v3w::body_slot_offset(1024, 63), 2363U);
    CHECK_EQ(v3w::active_bodies_offset(1024), 2384U);
    CHECK_EQ(bytes[v3w::body_slot_offset(1024, 0)], 0U);
    CHECK_EQ(read_u32(bytes, v3w::body_slot_offset(1024, 0) + 1), 0U);
    CHECK_EQ(read_i32(bytes, v3w::body_slot_offset(1024, 0) + 5), 0);
    CHECK_EQ(read_i32(bytes, v3w::body_slot_offset(1024, 0) + 9), 0);
    CHECK_EQ(read_i32(bytes, v3w::body_slot_offset(1024, 0) + 13), 1);
    CHECK_EQ(read_i32(bytes, v3w::body_slot_offset(1024, 0) + 17), 1);
    CHECK_EQ(read_u32(bytes, v3w::active_bodies_offset(1024)), 0U);

    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 32, 32, 1024, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.cell_count(), 1024U);
    CHECK_EQ(parsed.body_count(), 0U);
    CHECK(write_world(parsed, error) == bytes);
}

TEST(snapshot_v3_world_max_1m_cells) {
    nw::World source;
    CHECK(make_world(source, 1024, 1024, 3));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3w::section_size(1024U * 1024U));
    CHECK_EQ(v3w::active_bodies_offset(1048576), 1049936U);
    CHECK_EQ(read_u32(bytes, v3w::active_bodies_offset(1048576)), 0U);

    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 1024, 1024, 1048576, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.cell_count(), 1048576U);
    CHECK_EQ(parsed.body_count(), 0U);
}

TEST(snapshot_v3_world_measure_formula_and_dimensions) {
    CHECK_EQ(nw::snapshot_v3_internal::world_section_size_v3(0), 1364U);
    CHECK_EQ(nw::snapshot_v3_internal::world_section_size_v3(1), 1365U);
    CHECK_EQ(nw::snapshot_v3_internal::world_section_size_v3(32768),
             34132U);
    CHECK_EQ(nw::snapshot_v3_internal::world_section_size_v3(1048576),
             1049940U);

    nw::World parsed;
    std::vector<std::uint8_t> bytes(v3w::section_size(16), 0);
    CHECK(parse_world(bytes, bytes.size(), 0, 4, 16, parsed) ==
          nw::SnapshotError::InvalidWorld);
    CHECK(parse_world(bytes, bytes.size(), 4, 0, 16, parsed) ==
          nw::SnapshotError::InvalidWorld);
    CHECK(parse_world(bytes, bytes.size(), 5, 4, 16, parsed) ==
          nw::SnapshotError::InvalidWorld);
    CHECK(parse_world(bytes, bytes.size(), 4, 4, 15, parsed) ==
          nw::SnapshotError::InvalidWorld);
    CHECK(parse_world(bytes, bytes.size() - 1, 4, 4, 16, parsed) ==
          nw::SnapshotError::SchemaMismatch);
}

TEST(snapshot_v3_world_cave_round_trip_and_zero_size) {
    nw::World source;
    CHECK(make_world(source, 16, 16));
    nw::WorldTestAccess::set_start_cave(
        source, nw::World::CellRect{2, 3, 7, 5});
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_i32(bytes, 0), 2);
    CHECK_EQ(read_i32(bytes, 4), 3);
    CHECK_EQ(read_i32(bytes, 8), 7);
    CHECK_EQ(read_i32(bytes, 12), 5);

    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.start_cave().x, 2);
    CHECK_EQ(parsed.start_cave().y, 3);
    CHECK_EQ(parsed.start_cave().width, 7);
    CHECK_EQ(parsed.start_cave().height, 5);

    nw::WorldTestAccess::set_start_cave(
        source, nw::World::CellRect{15, 15, 0, 0});
    const std::vector<std::uint8_t> zero_bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(parse_world(zero_bytes, zero_bytes.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.start_cave().width, 0);
    CHECK_EQ(parsed.start_cave().height, 0);

    auto negative = bytes;
    put_i32(negative, 0, -1);
    CHECK(parse_world(negative, negative.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::InvalidWorld);

    auto outside = bytes;
    put_i32(outside, 8, 100);
    CHECK(parse_world(outside, outside.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::InvalidWorld);

    auto overflow = bytes;
    put_i32(overflow, 0, std::numeric_limits<std::int32_t>::max());
    put_i32(overflow, 8, 2);
    CHECK(parse_world(overflow, overflow.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_cells_round_trip_and_invalid_value) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const nw::CellType type =
                ((x + y) % 2 == 0) ? nw::CellType::Soil
                                   : nw::CellType::Empty;
            CHECK(nw::WorldTestAccess::set_cell(source, x, y, type));
        }
    }
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            CHECK_EQ(bytes[v3w::kCellsOffset +
                           static_cast<std::size_t>(y) * 8U +
                           static_cast<std::size_t>(x)],
                     static_cast<std::uint8_t>(source.cell(x, y)));
        }
    }
    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, parsed) ==
          nw::SnapshotError::None);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            CHECK_EQ(parsed.cell(x, y), source.cell(x, y));
        }
    }

    auto invalid = bytes;
    invalid[v3w::kCellsOffset] = 2;
    CHECK(parse_world(invalid, invalid.size(), 8, 8, 64, parsed) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_active_body_round_trip) {
    nw::World source;
    CHECK(make_world(source, 16, 16));
    CHECK(clear_rect(source, 1, 1, 2, 3));
    nw::BodyId id{};
    CHECK(source.add_body(nw::Body{1, 1, 2, 3}, id).ok());
    CHECK(id.is_valid());

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t base = v3w::body_slot_offset(256, id.slot);
    CHECK_EQ(bytes[base], 1U);
    CHECK_EQ(read_u32(bytes, base + 1), id.generation);
    CHECK_EQ(read_i32(bytes, base + 5), 1);
    CHECK_EQ(read_i32(bytes, base + 9), 1);
    CHECK_EQ(read_i32(bytes, base + 13), 2);
    CHECK_EQ(read_i32(bytes, base + 17), 3);
    CHECK_EQ(read_u32(bytes, v3w::active_bodies_offset(256)), 1U);

    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.body_count(), 1U);
    const nw::Body* restored =
        parsed.body(nw::BodyId{id.slot, id.generation});
    CHECK(restored != nullptr);
    if (restored != nullptr) {
        CHECK_EQ(restored->x, 1);
        CHECK_EQ(restored->y, 1);
        CHECK_EQ(restored->width, 2);
        CHECK_EQ(restored->height, 3);
    }
}

TEST(snapshot_v3_world_free_retired_canonical_round_trip) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::WorldTestAccess::set_body(source, 0, nw::Body{});
    nw::WorldTestAccess::set_generation(source, 0, 7);
    nw::WorldTestAccess::set_state(source, 0, 0);
    nw::WorldTestAccess::set_body(source, 1, nw::Body{});
    nw::WorldTestAccess::set_generation(source, 1, 0xFFFFFFFFU);
    nw::WorldTestAccess::set_state(source, 1, 2);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::body_state(parsed, 0), 0U);
    CHECK_EQ(nw::WorldTestAccess::body_generation(parsed, 0), 7U);
    CHECK_EQ(nw::WorldTestAccess::body_state(parsed, 1), 2U);
    CHECK_EQ(nw::WorldTestAccess::body_generation(parsed, 1), 0xFFFFFFFFU);
    CHECK_EQ(nw::WorldTestAccess::active_bodies(parsed), 0U);
    CHECK(write_world(parsed, error) == bytes);
}

TEST(snapshot_v3_world_invalid_body_state_and_generation) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);

    auto bytes = base;
    bytes[v3w::body_slot_offset(64, 0)] = 3;
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    bytes[v3w::body_slot_offset(64, 0)] = 1;
    put_u32(bytes, v3w::body_slot_offset(64, 0) + 1, 0);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    bytes[v3w::body_slot_offset(64, 0)] = 1;
    put_u32(bytes, v3w::body_slot_offset(64, 0) + 1, 0xFFFFFFFFU);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    put_u32(bytes, v3w::body_slot_offset(64, 0) + 1, 0xFFFFFFFFU);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    bytes[v3w::body_slot_offset(64, 0)] = 2;
    put_u32(bytes, v3w::body_slot_offset(64, 0) + 1, 0);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    put_i32(bytes, v3w::body_slot_offset(64, 0) + 5, 1);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    bytes[v3w::body_slot_offset(64, 0)] = 2;
    put_u32(bytes, v3w::body_slot_offset(64, 0) + 1, 0xFFFFFFFFU);
    put_i32(bytes, v3w::body_slot_offset(64, 0) + 5, 1);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_body_bounds_zero_size_and_overlap) {
    nw::World source;
    CHECK(make_world(source, 16, 16));
    CHECK(clear_rect(source, 1, 1, 2, 2));
    CHECK(clear_rect(source, 5, 5, 2, 2));
    nw::BodyId first{};
    nw::BodyId second{};
    CHECK(source.add_body(nw::Body{1, 1, 2, 2}, first).ok());
    CHECK(source.add_body(nw::Body{5, 5, 2, 2}, second).ok());

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);

    auto bytes = base;
    put_i32(bytes, v3w::body_slot_offset(256, first.slot) + 5, 100);
    CHECK(parse_world(bytes, bytes.size(), 16, 16, 256, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    put_i32(bytes, v3w::body_slot_offset(256, first.slot) + 13, 0);
    CHECK(parse_world(bytes, bytes.size(), 16, 16, 256, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    put_i32(bytes, v3w::body_slot_offset(256, second.slot) + 5, 1);
    put_i32(bytes, v3w::body_slot_offset(256, second.slot) + 9, 1);
    CHECK(parse_world(bytes, bytes.size(), 16, 16, 256, source) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_active_body_on_soil) {
    nw::World source;
    CHECK(make_world(source, 16, 16));
    CHECK(clear_rect(source, 1, 1, 2, 2));
    nw::BodyId id{};
    CHECK(source.add_body(nw::Body{1, 1, 2, 2}, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);

    auto invalid = bytes;
    invalid[v3w::kCellsOffset + 1U * 16U + 1U] =
        static_cast<std::uint8_t>(nw::CellType::Soil);
    CHECK(parse_world(invalid, invalid.size(), 16, 16, 256, source) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_active_bodies_count_mismatch) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);

    auto bytes = base;
    put_u32(bytes, v3w::active_bodies_offset(64), 1);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);

    bytes = base;
    put_u32(bytes, v3w::active_bodies_offset(64), 65);
    CHECK(parse_world(bytes, bytes.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_truncated_payload) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::array<std::size_t, 7> cuts{
        0, 1, 15, 16, v3w::body_slot_offset(64, 0) + 5,
        v3w::active_bodies_offset(64) + 1, bytes.size() - 1};
    for (const std::size_t cut : cuts) {
        std::vector<std::uint8_t> truncated(bytes.begin(),
                                            bytes.begin() +
                                                static_cast<std::ptrdiff_t>(cut));
        CHECK(parse_world(truncated, bytes.size(), 8, 8, 64, source) ==
              nw::SnapshotError::Truncated);
    }
}

TEST(snapshot_v3_world_extra_and_wrong_section_size) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);

    auto extra = base;
    extra.push_back(0xAAU);
    CHECK(parse_world(extra, extra.size(), 8, 8, 64, source) ==
          nw::SnapshotError::SchemaMismatch);
    CHECK(parse_world(base, base.size() - 1, 8, 8, 64, source) ==
          nw::SnapshotError::SchemaMismatch);

    auto damaged = base;
    put_u32(damaged, v3w::active_bodies_offset(64), 0);
    damaged[v3w::body_slot_offset(64, 0)] = 1;
    put_u32(damaged, v3w::body_slot_offset(64, 0) + 1, 1);
    CHECK(parse_world(damaged, damaged.size(), 8, 8, 64, source) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_writer_rejects_invalid_state) {
    nw::World base;
    CHECK(make_world(base, 8, 8));

    {
        nw::World world = base;
        nw::WorldTestAccess::set_start_cave(
            world, nw::World::CellRect{-1, 0, 0, 0});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        nw::WorldTestAccess::set_start_cave(
            world, nw::World::CellRect{7, 7, 2, 0});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        nw::WorldTestAccess::set_state(world, 0, 3);
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 0);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 0, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 0xFFFFFFFFU);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 0, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        nw::WorldTestAccess::set_state(world, 0, 0);
        nw::WorldTestAccess::set_generation(world, 0, 0xFFFFFFFFU);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        nw::WorldTestAccess::set_state(world, 0, 2);
        nw::WorldTestAccess::set_generation(world, 0, 5);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        nw::WorldTestAccess::set_state(world, 0, 0);
        nw::WorldTestAccess::set_generation(world, 0, 1);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{1, 0, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        nw::WorldTestAccess::set_state(world, 0, 2);
        nw::WorldTestAccess::set_generation(world, 0, 0xFFFFFFFFU);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 1, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 1);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 0, 0, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 1);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 0, 1, 0});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 1);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{8, 0, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 1);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 0, 1, 1});
        nw::WorldTestAccess::set_state(world, 1, 1);
        nw::WorldTestAccess::set_generation(world, 1, 2);
        nw::WorldTestAccess::set_body(world, 1, nw::Body{0, 0, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Soil));
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 1);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 0, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::WorldTestAccess::set_state(world, 0, 1);
        nw::WorldTestAccess::set_generation(world, 0, 1);
        nw::WorldTestAccess::set_body(world, 0, nw::Body{0, 0, 1, 1});
        expect_writer_invalid(world);
    }
    {
        nw::World world = base;
        CHECK(nw::WorldTestAccess::set_cell(
            world, 0, 0, static_cast<nw::CellType>(2)));
        expect_writer_invalid(world);
    }
}

TEST(snapshot_v3_world_writer_valid_mixed_and_zero_cave) {
    nw::World source;
    CHECK(make_world(source, 16, 16));
    CHECK(clear_rect(source, 1, 1, 2, 3));
    nw::BodyId active{};
    CHECK(source.add_body(nw::Body{1, 1, 2, 3}, active).ok());
    nw::WorldTestAccess::set_start_cave(
        source, nw::World::CellRect{0, 0, 0, 0});
    nw::WorldTestAccess::set_state(source, 1, 0);
    nw::WorldTestAccess::set_generation(source, 1, 7);
    nw::WorldTestAccess::set_body(source, 1, nw::Body{});
    nw::WorldTestAccess::set_state(source, 2, 2);
    nw::WorldTestAccess::set_generation(source, 2, 0xFFFFFFFFU);
    nw::WorldTestAccess::set_body(source, 2, nw::Body{});

    CaptureSink sink;
    CHECK(write_world_to(source, sink) == nw::SnapshotError::None);
    CHECK(!sink.bytes.empty());
    CHECK_EQ(sink.bytes.size(), v3w::section_size(256));
    CHECK_EQ(read_i32(sink.bytes, 0), 0);
    CHECK_EQ(read_u32(sink.bytes, v3w::active_bodies_offset(256)), 1U);
    CHECK_EQ(sink.bytes[v3w::body_slot_offset(256, active.slot)], 1U);
    CHECK_EQ(sink.bytes[v3w::body_slot_offset(256, 1)], 0U);
    CHECK_EQ(sink.bytes[v3w::body_slot_offset(256, 2)], 2U);

    nw::World parsed;
    CHECK(parse_world(sink.bytes, sink.bytes.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::body_state(parsed, 0), 1U);
    CHECK_EQ(nw::WorldTestAccess::body_state(parsed, 1), 0U);
    CHECK_EQ(nw::WorldTestAccess::body_generation(parsed, 1), 7U);
    CHECK_EQ(nw::WorldTestAccess::body_state(parsed, 2), 2U);
    CHECK_EQ(nw::WorldTestAccess::body_generation(parsed, 2), 0xFFFFFFFFU);
    CHECK_EQ(parsed.start_cave().width, 0);
    CHECK_EQ(parsed.start_cave().height, 0);
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    CHECK(write_world(parsed, error) == sink.bytes);
    CHECK(error == nw::SnapshotError::None);
}

TEST(snapshot_v3_world_full_round_trip) {
    nw::World source;
    CHECK(make_world(source, 12, 10, 7));
    for (int y = 0; y < 10; ++y) {
        for (int x = 0; x < 12; ++x) {
            CHECK(nw::WorldTestAccess::set_cell(
                source, x, y,
                ((x + y) % 3 == 0) ? nw::CellType::Soil
                                   : nw::CellType::Empty));
        }
    }
    CHECK(clear_rect(source, 2, 2, 3, 3));
    nw::BodyId body{};
    CHECK(source.add_body(nw::Body{2, 2, 3, 3}, body).ok());
    nw::WorldTestAccess::set_start_cave(
        source, nw::World::CellRect{1, 1, 2, 2});
    nw::WorldTestAccess::set_state(source, 1, 2);
    nw::WorldTestAccess::set_generation(source, 1, 0xFFFFFFFFU);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);

    nw::World parsed;
    CHECK(parse_world(bytes, bytes.size(), 12, 10, 120, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.start_cave().x, 1);
    CHECK_EQ(parsed.start_cave().y, 1);
    CHECK_EQ(parsed.start_cave().width, 2);
    CHECK_EQ(parsed.start_cave().height, 2);
    CHECK_EQ(parsed.body_count(), 1U);
    const nw::Body* restored =
        parsed.body(nw::BodyId{body.slot, body.generation});
    CHECK(restored != nullptr);
    if (restored != nullptr) {
        CHECK_EQ(restored->x, 2);
        CHECK_EQ(restored->y, 2);
        CHECK_EQ(restored->width, 3);
        CHECK_EQ(restored->height, 3);
    }
    CHECK_EQ(nw::WorldTestAccess::body_state(parsed, 1), 2U);
    CHECK_EQ(nw::WorldTestAccess::body_generation(parsed, 1), 0xFFFFFFFFU);
    for (int y = 0; y < 10; ++y) {
        for (int x = 0; x < 12; ++x) {
            CHECK_EQ(parsed.cell(x, y), source.cell(x, y));
        }
    }
    CHECK(write_world(parsed, error) == bytes);
}

// H3: source-side I/O errors must keep the existing classification. Section
// helpers write into the caller-provided staging World, so out preservation is
// asserted at the joint staging boundary (see the WORLD+ITEMS tests).
TEST(snapshot_v3_world_source_error_classification) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::uint32_t cells = 64;

    {
        nw::SnapshotSource input{};
        nw::World out;
        CHECK(parse_world_with(input, bytes.size(), 8, 8, cells, out) ==
              nw::SnapshotError::InvalidSource);
    }

    const std::array<std::size_t, 3> points{
        0, 16, v3w::body_slot_offset(cells, 10) + 3};
    for (const std::size_t at : points) {
        FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = at;
        fault.fault_result = nw::SnapshotReadResult::EndOfStream;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &FaultSource::read;
        input.rewind = &FaultSource::rewind;
        input.size = &FaultSource::size;
        nw::World out;
        CHECK(parse_world_with(input, bytes.size(), 8, 8, cells, out) ==
              nw::SnapshotError::Truncated);
    }
    for (const std::size_t at : points) {
        FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = at;
        fault.fault_result = nw::SnapshotReadResult::IoError;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &FaultSource::read;
        input.rewind = &FaultSource::rewind;
        input.size = &FaultSource::size;
        nw::World out;
        CHECK(parse_world_with(input, bytes.size(), 8, 8, cells, out) ==
              nw::SnapshotError::IoError);
    }
}

// H4: sink failure during the section write or at the final flush must be
// reported as IoError, never as success, and must not alter the source World.
TEST(snapshot_v3_world_writer_sink_failure) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> baseline = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);

    FailingSink counter;
    CHECK(write_world_with(source, counter) == nw::SnapshotError::None);
    CHECK(counter.calls > 1);
    CHECK(counter.bytes == baseline);

    const std::array<std::size_t, 2> failures{1, counter.calls};
    for (const std::size_t fail : failures) {
        FailingSink sink;
        sink.fail_on_call = fail;
        CHECK(write_world_with(source, sink) == nw::SnapshotError::IoError);
        CHECK_EQ(sink.calls, fail);
    }

    CHECK(write_world(source, error) == baseline);
    CHECK(error == nw::SnapshotError::None);
}

// H5: repeated WORLD writes are byte-identical and parsing does not mutate the
// serialized state.
TEST(snapshot_v3_world_deterministic_repeated_round_trip) {
    nw::World source;
    CHECK(make_world(source, 16, 16, 11));
    CHECK(clear_rect(source, 1, 1, 2, 3));
    nw::BodyId body{};
    CHECK(source.add_body(nw::Body{1, 1, 2, 3}, body).ok());
    nw::WorldTestAccess::set_state(source, 1, 0);
    nw::WorldTestAccess::set_generation(source, 1, 9);
    nw::WorldTestAccess::set_body(source, 1, nw::Body{});
    nw::WorldTestAccess::set_state(source, 2, 2);
    nw::WorldTestAccess::set_generation(source, 2, 0xFFFFFFFFU);
    nw::WorldTestAccess::set_body(source, 2, nw::Body{});

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> first = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::vector<std::uint8_t> second = write_world(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(first == second);

    nw::World parsed;
    CHECK(parse_world(first, first.size(), 16, 16, 256, parsed) ==
          nw::SnapshotError::None);
    const std::vector<std::uint8_t> rewritten = write_world(parsed, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(rewritten == first);

    nw::World parsed_again;
    CHECK(parse_world(rewritten, rewritten.size(), 16, 16, 256,
                      parsed_again) == nw::SnapshotError::None);
    CHECK(write_world(parsed_again, error) == first);
    CHECK(error == nw::SnapshotError::None);
}
