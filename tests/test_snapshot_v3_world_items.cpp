#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "neuralworld/item.h"
#include "neuralworld/snapshot.h"
#include "neuralworld/world.h"
#include "snapshot_v3_items_layout.h"
#include "snapshot_v3_world_items_layout.h"
#include "snapshot_v3_world_layout.h"
#include "world_test_access.h"

namespace {

namespace v3w = nw::test::snapshot_v3_world;
namespace v3i = nw::test::snapshot_v3_items;
namespace v3j = nw::test::snapshot_v3_world_items;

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

bool clear_cells(nw::World& world) {
    for (int y = 0; y < static_cast<int>(world.height()); ++y) {
        for (int x = 0; x < static_cast<int>(world.width()); ++x) {
            if (!nw::WorldTestAccess::set_cell(world, x, y,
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
    value.quantity = 3;
    value.unit_mass = 120;
    value.unit_nutrition = 4000;
    value.freshness = 900;
    value.decay_per_tick = 5;
    return value;
}

nw::ItemValue make_material() {
    nw::ItemValue value{};
    value.category = nw::ItemCategory::Material;
    value.kind = nw::ItemKind::TestMaterial;
    value.quantity = 2;
    value.unit_mass = 80;
    value.unit_nutrition = 0;
    value.freshness = 1000;
    value.decay_per_tick = 0;
    return value;
}

void set_active(nw::World& world, std::uint32_t slot,
                std::uint32_t generation, nw::Item item,
                bool carried = false) {
    item.id = nw::ItemId{slot, generation};
    nw::WorldTestAccess::set_item_slot(world, slot, 1, generation, item,
                                       carried);
}

void set_free(nw::World& world, std::uint32_t slot,
              std::uint32_t generation) {
    nw::WorldTestAccess::set_item_slot(world, slot, 0, generation,
                                       nw::Item{}, false);
}

void set_retired(nw::World& world, std::uint32_t slot) {
    nw::WorldTestAccess::set_item_slot(world, slot, 2, 0xFFFFFFFFU,
                                       nw::Item{}, false);
}

nw::SnapshotError write_world_to(const nw::World& world,
                                 CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_v3_internal::write_world_section_v3(world, out);
}

nw::SnapshotError write_items_to(const nw::World& world,
                                 CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_v3_internal::write_items_section_v3(world, out);
}

nw::SnapshotError write_joint(const nw::World& world,
                              std::vector<std::uint8_t>& out) {
    CaptureSink sink;
    nw::SnapshotSink world_sink{};
    world_sink.context = &sink;
    world_sink.write = &CaptureSink::write;
    nw::SnapshotError error =
        nw::snapshot_v3_internal::write_world_section_v3(world, world_sink);
    if (error != nw::SnapshotError::None) {
        return error;
    }
    nw::SnapshotSink items_sink{};
    items_sink.context = &sink;
    items_sink.write = &CaptureSink::write;
    error =
        nw::snapshot_v3_internal::write_items_section_v3(world, items_sink);
    if (error != nw::SnapshotError::None) {
        return error;
    }
    out = sink.bytes;
    return nw::SnapshotError::None;
}

nw::SnapshotError parse_joint(const std::vector<std::uint8_t>& bytes,
                              std::uint32_t width, std::uint32_t height,
                              std::uint32_t cell_count, nw::World& out) {
    VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_v3_internal::parse_world_items_sections_v3(
        input, v3j::world_section_size(cell_count), v3j::kItemsSectionSize,
        width, height, cell_count, out);
}

void expect_item_writer_invalid(const nw::World& world) {
    CaptureSink sink;
    CHECK(write_items_to(world, sink) == nw::SnapshotError::InvalidWorld);
    CHECK(sink.bytes.empty());
    CHECK_EQ(sink.calls, 0U);
}

void expect_world_writer_invalid(const nw::World& world) {
    CaptureSink sink;
    CHECK(write_world_to(world, sink) == nw::SnapshotError::InvalidWorld);
    CHECK(sink.bytes.empty());
    CHECK_EQ(sink.calls, 0U);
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

bool item_value_equal(const nw::ItemValue& a, const nw::ItemValue& b) {
    return a.category == b.category && a.kind == b.kind &&
           a.quantity == b.quantity && a.unit_mass == b.unit_mass &&
           a.unit_nutrition == b.unit_nutrition &&
           a.freshness == b.freshness &&
           a.decay_per_tick == b.decay_per_tick;
}

void compare_world_fields(const nw::World& expected, const nw::World& actual) {
    CHECK_EQ(actual.width(), expected.width());
    CHECK_EQ(actual.height(), expected.height());
    CHECK_EQ(actual.cell_count(), expected.cell_count());
    CHECK_EQ(actual.start_cave().x, expected.start_cave().x);
    CHECK_EQ(actual.start_cave().y, expected.start_cave().y);
    CHECK_EQ(actual.start_cave().width, expected.start_cave().width);
    CHECK_EQ(actual.start_cave().height, expected.start_cave().height);
    CHECK_EQ(actual.body_count(), expected.body_count());
    CHECK_EQ(nw::WorldTestAccess::active_bodies(actual),
             nw::WorldTestAccess::active_bodies(expected));
    CHECK_EQ(nw::WorldTestAccess::active_items(actual),
             nw::WorldTestAccess::active_items(expected));
    for (std::uint32_t y = 0; y < expected.height(); ++y) {
        for (std::uint32_t x = 0; x < expected.width(); ++x) {
            CHECK_EQ(actual.cell(static_cast<int>(x), static_cast<int>(y)),
                     expected.cell(static_cast<int>(x), static_cast<int>(y)));
        }
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxBodies; ++slot) {
        CHECK_EQ(nw::WorldTestAccess::body_state(actual, slot),
                 nw::WorldTestAccess::body_state(expected, slot));
        CHECK_EQ(nw::WorldTestAccess::body_generation(actual, slot),
                 nw::WorldTestAccess::body_generation(expected, slot));
        const nw::Body a = nw::WorldTestAccess::body(actual, slot);
        const nw::Body b = nw::WorldTestAccess::body(expected, slot);
        CHECK_EQ(a.x, b.x);
        CHECK_EQ(a.y, b.y);
        CHECK_EQ(a.width, b.width);
        CHECK_EQ(a.height, b.height);
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxItems; ++slot) {
        CHECK_EQ(nw::WorldTestAccess::item_state(actual, slot),
                 nw::WorldTestAccess::item_state(expected, slot));
        CHECK_EQ(nw::WorldTestAccess::item_generation(actual, slot),
                 nw::WorldTestAccess::item_generation(expected, slot));
        CHECK_EQ(nw::WorldTestAccess::item_carried(actual, slot),
                 nw::WorldTestAccess::item_carried(expected, slot));
        const nw::Item a = nw::WorldTestAccess::item(actual, slot);
        const nw::Item b = nw::WorldTestAccess::item(expected, slot);
        CHECK_EQ(a.id.slot, b.id.slot);
        CHECK_EQ(a.id.generation, b.id.generation);
        CHECK(item_value_equal(a.value, b.value));
        CHECK_EQ(a.x, b.x);
        CHECK_EQ(a.y, b.y);
    }
}

void make_mixed(nw::World& world) {
    CHECK(make_world(world, 16, 16));
    CHECK(clear_cells(world));
    nw::BodyId first{};
    nw::BodyId second{};
    CHECK(world.add_body(nw::Body{1, 1, 2, 2}, first).ok());
    CHECK(world.add_body(nw::Body{6, 6, 3, 2}, second).ok());
    nw::ItemId food{};
    nw::ItemId material{};
    nw::ItemId second_food{};
    CHECK(world.add_item(make_food(), 0, 0, food).ok());
    CHECK(world.add_item(make_material(), 5, 0, material).ok());
    CHECK(world.add_item(make_food(), 0, 10, second_food).ok());
    nw::Item carried{};
    carried.value = make_food();
    carried.x = 9;
    carried.y = 9;
    set_active(world, 3, 1, carried, true);
    set_free(world, 4, 7);
    set_retired(world, 5);
    nw::WorldTestAccess::set_active_items(world, 4);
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

nw::SnapshotError parse_joint_with(nw::SnapshotSource& input,
                                   std::uint32_t width,
                                   std::uint32_t height,
                                   std::uint32_t cell_count,
                                   nw::World& out) {
    return nw::snapshot_v3_internal::parse_world_items_sections_v3(
        input, v3j::world_section_size(cell_count), v3j::kItemsSectionSize,
        width, height, cell_count, out);
}

nw::SnapshotError write_joint_failing(const nw::World& world,
                                      FailingSink& sink,
                                      std::vector<std::uint8_t>* out) {
    nw::SnapshotSink world_sink{};
    world_sink.context = &sink;
    world_sink.write = &FailingSink::write;
    nw::SnapshotError error =
        nw::snapshot_v3_internal::write_world_section_v3(world, world_sink);
    if (error != nw::SnapshotError::None) {
        return error;
    }
    nw::SnapshotSink items_sink{};
    items_sink.context = &sink;
    items_sink.write = &FailingSink::write;
    error =
        nw::snapshot_v3_internal::write_items_section_v3(world, items_sink);
    if (error != nw::SnapshotError::None) {
        return error;
    }
    if (out != nullptr) {
        *out = sink.bytes;
    }
    return nw::SnapshotError::None;
}

} // namespace

TEST(snapshot_v3_world_items_joint_round_trip) {
    {
        nw::World empty;
        CHECK(make_world(empty, 8, 8));
        std::vector<std::uint8_t> bytes;
        CHECK(write_joint(empty, bytes) == nw::SnapshotError::None);
        nw::World parsed;
        CHECK(parse_joint(bytes, 8, 8, 64, parsed) ==
              nw::SnapshotError::None);
        compare_world_fields(empty, parsed);
        CHECK_EQ(parsed.plant_overlay_is_empty(), true);
    }

    nw::World source;
    make_mixed(source);
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    nw::World parsed;
    CHECK(parse_joint(bytes, 16, 16, 256, parsed) ==
          nw::SnapshotError::None);
    compare_world_fields(source, parsed);
    CHECK_EQ(parsed.body_count(), 2U);
    CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 4U);
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(parsed, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

TEST(snapshot_v3_world_items_body_item_occupancy) {
    nw::World invalid;
    CHECK(make_world(invalid, 8, 8));
    CHECK(clear_cells(invalid));
    nw::BodyId body{};
    CHECK(invalid.add_body(nw::Body{1, 1, 2, 2}, body).ok());
    nw::Item item{};
    item.value = make_food();
    item.x = 1;
    item.y = 1;
    set_active(invalid, 0, 1, item);
    nw::WorldTestAccess::set_active_items(invalid, 1);
    expect_item_writer_invalid(invalid);

    nw::World source;
    CHECK(make_world(source, 8, 8));
    CHECK(clear_cells(source));
    nw::BodyId source_body{};
    CHECK(source.add_body(nw::Body{1, 1, 2, 2}, source_body).ok());
    nw::ItemId ground{};
    CHECK(source.add_item(make_food(), 0, 0, ground).ok());
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    put_i32(bytes, v3j::joint_item_slot_offset(64, ground.slot) + 29, 1);
    put_i32(bytes, v3j::joint_item_slot_offset(64, ground.slot) + 33, 1);
    nw::World out;
    CHECK(parse_joint(bytes, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_items_cell_overlap) {
    nw::World soil_world;
    CHECK(make_world(soil_world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(soil_world, 0, 0,
                                        nw::CellType::Soil));
    nw::Item item{};
    item.value = make_food();
    item.x = 0;
    item.y = 0;
    set_active(soil_world, 0, 1, item);
    nw::WorldTestAccess::set_active_items(soil_world, 1);
    expect_item_writer_invalid(soil_world);

    nw::World duplicate_world;
    CHECK(make_world(duplicate_world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(duplicate_world, 0, 0,
                                        nw::CellType::Empty));
    set_active(duplicate_world, 0, 1, item);
    set_active(duplicate_world, 1, 2, item);
    nw::WorldTestAccess::set_active_items(duplicate_world, 2);
    expect_item_writer_invalid(duplicate_world);

    nw::World source;
    CHECK(make_world(source, 8, 8));
    CHECK(clear_cells(source));
    nw::ItemId first{};
    nw::ItemId second{};
    CHECK(source.add_item(make_food(), 0, 0, first).ok());
    CHECK(source.add_item(make_food(), 1, 0, second).ok());
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    const std::vector<std::uint8_t> base = bytes;
    put_i32(bytes, v3j::joint_item_slot_offset(64, second.slot) + 29, 0);
    put_i32(bytes, v3j::joint_item_slot_offset(64, second.slot) + 33, 0);
    nw::World out;
    CHECK(parse_joint(bytes, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);

    auto soil_bytes = base;
    soil_bytes[16] = static_cast<std::uint8_t>(nw::CellType::Soil);
    CHECK(parse_joint(soil_bytes, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_world_items_counts) {
    nw::World empty;
    CHECK(make_world(empty, 8, 8));
    std::vector<std::uint8_t> base;
    CHECK(write_joint(empty, base) == nw::SnapshotError::None);

    auto bad_bodies = base;
    put_u32(bad_bodies, v3w::active_bodies_offset(64), 1);
    nw::World out;
    CHECK(parse_joint(bad_bodies, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);

    auto bad_items = base;
    put_u32(bad_items, v3j::items_section_offset(64), 1);
    CHECK(parse_joint(bad_items, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);

    auto both = bad_bodies;
    put_u32(both, v3j::items_section_offset(64), 1);
    CHECK(parse_joint(both, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);

    nw::World body_count;
    CHECK(make_world(body_count, 8, 8));
    nw::WorldTestAccess::set_active_bodies(body_count, 1);
    expect_world_writer_invalid(body_count);

    nw::World item_count;
    CHECK(make_world(item_count, 8, 8));
    nw::WorldTestAccess::set_active_items(item_count, 1);
    expect_item_writer_invalid(item_count);
}

TEST(snapshot_v3_world_items_staging_errors) {
    nw::World out;
    CHECK(make_world(out, 12, 10));
    CHECK(clear_cells(out));
    nw::BodyId out_body{};
    CHECK(out.add_body(nw::Body{1, 1, 2, 2}, out_body).ok());
    nw::ItemId out_item{};
    CHECK(out.add_item(make_food(), 0, 0, out_item).ok());
    std::vector<std::uint8_t> before;
    CHECK(write_joint(out, before) == nw::SnapshotError::None);

    nw::World source;
    CHECK(make_world(source, 8, 8));
    CHECK(clear_cells(source));
    nw::ItemId source_item{};
    CHECK(source.add_item(make_food(), 0, 0, source_item).ok());
    std::vector<std::uint8_t> source_bytes;
    CHECK(write_joint(source, source_bytes) == nw::SnapshotError::None);

    auto bad_world = source_bytes;
    bad_world[16] = 2;
    CHECK(parse_joint(bad_world, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);
    std::vector<std::uint8_t> after_world;
    CHECK(write_joint(out, after_world) == nw::SnapshotError::None);
    CHECK(after_world == before);

    auto bad_items = source_bytes;
    bad_items[v3j::joint_item_slot_offset(64, source_item.slot)] = 3;
    CHECK(parse_joint(bad_items, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);
    std::vector<std::uint8_t> after_items;
    CHECK(write_joint(out, after_items) == nw::SnapshotError::None);
    CHECK(after_items == before);

    nw::World body_source;
    CHECK(make_world(body_source, 8, 8));
    CHECK(clear_cells(body_source));
    nw::BodyId body{};
    CHECK(body_source.add_body(nw::Body{1, 1, 2, 2}, body).ok());
    nw::ItemId item{};
    CHECK(body_source.add_item(make_food(), 0, 0, item).ok());
    std::vector<std::uint8_t> cross_bytes;
    CHECK(write_joint(body_source, cross_bytes) ==
          nw::SnapshotError::None);
    put_i32(cross_bytes,
            v3j::joint_item_slot_offset(64, item.slot) + 29, 1);
    put_i32(cross_bytes,
            v3j::joint_item_slot_offset(64, item.slot) + 33, 1);
    CHECK(parse_joint(cross_bytes, 8, 8, 64, out) ==
          nw::SnapshotError::InvalidWorld);
    std::vector<std::uint8_t> after_cross;
    CHECK(write_joint(out, after_cross) == nw::SnapshotError::None);
    CHECK(after_cross == before);
}

TEST(snapshot_v3_world_items_plant_cross_check_deferred) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::WorldTestAccess::set_overlay_ref(source, 0, 0x0000U);
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    nw::World parsed;
    CHECK(parse_joint(bytes, 8, 8, 64, parsed) ==
          nw::SnapshotError::None);
    CHECK(parsed.plant_overlay_is_empty());
    for (std::size_t cell = 0; cell < parsed.cell_count(); ++cell) {
        CHECK_EQ(nw::WorldTestAccess::overlay_ref(parsed, cell), 0xFFFFU);
    }
}

TEST(snapshot_v3_world_items_ownership_deferred) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::Item carried{};
    carried.value = make_food();
    carried.x = 4;
    carried.y = 4;
    set_active(source, 0, 1, carried, true);
    nw::WorldTestAccess::set_active_items(source, 1);
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);

    nw::World parsed;
    CHECK(parse_joint(bytes, 8, 8, 64, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 1U);
    CHECK(nw::WorldTestAccess::item_carried(parsed, 0));
    CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 1U);
    // Inventory ownership is deliberately not checked in WORLD+ITEMS.
}

TEST(snapshot_v3_world_items_determinism) {
    nw::World source;
    make_mixed(source);
    std::vector<std::uint8_t> first;
    std::vector<std::uint8_t> second;
    CHECK(write_joint(source, first) == nw::SnapshotError::None);
    CHECK(write_joint(source, second) == nw::SnapshotError::None);
    CHECK(first == second);

    nw::World parsed;
    CHECK(parse_joint(first, 16, 16, 256, parsed) ==
          nw::SnapshotError::None);
    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(parsed, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == first);
}

// H1: maximum World joint write/parse with exact frozen section sizes.
TEST(snapshot_v3_world_items_max_world) {
    constexpr std::uint32_t kSide = 1024;
    constexpr std::uint32_t kCells = kSide * kSide; // 1,048,576
    constexpr std::size_t kWorldSize = 1049940;
    constexpr std::size_t kItemsSize = 9732;
    constexpr std::size_t kJointSize = 1059672;

    nw::World source;
    CHECK(make_world(source, kSide, kSide, 3));
    CHECK(nw::WorldTestAccess::set_cell(source, 0, 0, nw::CellType::Empty));
    nw::Item ground{};
    ground.value = make_food();
    ground.x = 0;
    ground.y = 0;
    set_active(source, 0, 1, ground, false);
    nw::Item carried_a{};
    carried_a.value = make_material();
    carried_a.x = 5;
    carried_a.y = 5;
    set_active(source, 1, 2, carried_a, true);
    nw::Item carried_b{};
    carried_b.value = make_food();
    carried_b.x = 6;
    carried_b.y = 6;
    set_active(source, 2, 0xFFFFFFFEU, carried_b, true);
    nw::WorldTestAccess::set_active_items(source, 3);

    // Nonzero overlay refs must not leak into the serialized payload.
    nw::WorldTestAccess::set_overlay_ref(source, 0, 1);
    nw::WorldTestAccess::set_overlay_ref(source, kCells / 2, 2);
    nw::WorldTestAccess::set_overlay_ref(source, kCells - 1, 3);

    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), kJointSize);
    CHECK_EQ(v3j::world_section_size(kCells), kWorldSize);
    CHECK_EQ(v3j::items_section_offset(kCells), kWorldSize);
    CHECK_EQ(nw::snapshot_v3_internal::world_section_size_v3(kCells),
             kWorldSize);
    CHECK_EQ(kWorldSize + kItemsSize, kJointSize);
    CHECK_EQ(read_u32(bytes, v3w::active_bodies_offset(kCells)), 0U);
    CHECK_EQ(read_u32(bytes, v3j::items_section_offset(kCells)), 3U);

    nw::World parsed;
    CHECK(parse_joint(bytes, kSide, kSide, kCells, parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(parsed.width(), kSide);
    CHECK_EQ(parsed.height(), kSide);
    CHECK_EQ(parsed.cell_count(), kCells);
    CHECK_EQ(parsed.body_count(), 0U);
    CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 3U);
    CHECK(parsed.plant_overlay_is_empty());
    CHECK_EQ(nw::WorldTestAccess::overlay_ref(parsed, 0), 0xFFFFU);
    CHECK_EQ(nw::WorldTestAccess::overlay_ref(parsed, kCells / 2), 0xFFFFU);
    CHECK_EQ(nw::WorldTestAccess::overlay_ref(parsed, kCells - 1), 0xFFFFU);
    CHECK_EQ(parsed.cell(0, 0), source.cell(0, 0));
    CHECK_EQ(parsed.cell(static_cast<int>(kSide - 1),
                         static_cast<int>(kSide - 1)),
             source.cell(static_cast<int>(kSide - 1),
                         static_cast<int>(kSide - 1)));

    std::vector<std::uint8_t> rewritten;
    CHECK(write_joint(parsed, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// H2: joint truncation at every seam leaves out untouched and reports the
// existing Truncated error.
TEST(snapshot_v3_world_items_truncation_matrix) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    CHECK(clear_cells(source));
    nw::BodyId body{};
    CHECK(source.add_body(nw::Body{1, 1, 2, 2}, body).ok());
    nw::ItemId item{};
    CHECK(source.add_item(make_food(), 0, 0, item).ok());
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    const std::uint32_t cells = 64;
    const std::size_t world_size = v3j::world_section_size(cells);
    CHECK_EQ(bytes.size(), world_size + v3j::kItemsSectionSize);

    nw::World out;
    CHECK(make_world(out, 12, 10));
    CHECK(clear_cells(out));
    nw::BodyId out_body{};
    CHECK(out.add_body(nw::Body{2, 2, 2, 2}, out_body).ok());
    nw::ItemId out_item{};
    CHECK(out.add_item(make_material(), 5, 5, out_item).ok());
    std::vector<std::uint8_t> before;
    CHECK(write_joint(out, before) == nw::SnapshotError::None);

    const std::array<std::size_t, 7> cuts{
        0,
        16 + cells / 2,
        v3w::body_slot_offset(cells, 20) + 5,
        world_size,
        world_size + 2,
        world_size + 4 + 10 * 38 + 10,
        bytes.size() - 1};
    for (const std::size_t cut : cuts) {
        std::vector<std::uint8_t> truncated(
            bytes.begin(),
            bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        CHECK(parse_joint(truncated, 8, 8, cells, out) ==
              nw::SnapshotError::Truncated);
        std::vector<std::uint8_t> after;
        CHECK(write_joint(out, after) == nw::SnapshotError::None);
        CHECK(after == before);
    }
}

// H3: joint source-side I/O errors keep the existing classification and leave
// the target World untouched.
TEST(snapshot_v3_world_items_source_io_errors) {
    nw::World source;
    make_mixed(source);
    std::vector<std::uint8_t> bytes;
    CHECK(write_joint(source, bytes) == nw::SnapshotError::None);
    const std::uint32_t cells = 256;
    const std::size_t world_size = v3j::world_section_size(cells);

    nw::World out;
    CHECK(make_world(out, 12, 10));
    CHECK(clear_cells(out));
    nw::ItemId out_item{};
    CHECK(out.add_item(make_food(), 0, 0, out_item).ok());
    std::vector<std::uint8_t> before;
    CHECK(write_joint(out, before) == nw::SnapshotError::None);

    {
        nw::SnapshotSource input{};
        CHECK(parse_joint_with(input, 16, 16, cells, out) ==
              nw::SnapshotError::InvalidSource);
        std::vector<std::uint8_t> after;
        CHECK(write_joint(out, after) == nw::SnapshotError::None);
        CHECK(after == before);
    }

    struct Fault {
        std::size_t at;
        nw::SnapshotReadResult result;
        nw::SnapshotError expected;
    };
    const std::array<Fault, 4> faults{{
        {16, nw::SnapshotReadResult::EndOfStream,
         nw::SnapshotError::Truncated},
        {world_size + 4 + 10, nw::SnapshotReadResult::EndOfStream,
         nw::SnapshotError::Truncated},
        {16, nw::SnapshotReadResult::IoError, nw::SnapshotError::IoError},
        {world_size + 4 + 10, nw::SnapshotReadResult::IoError,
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
        CHECK(parse_joint_with(input, 16, 16, cells, out) ==
              fault_case.expected);
        std::vector<std::uint8_t> after;
        CHECK(write_joint(out, after) == nw::SnapshotError::None);
        CHECK(after == before);
    }
}

// H4: joint sink failures during WORLD, during ITEMS and at each final flush
// report IoError, never publish output, and leave the source World unchanged.
TEST(snapshot_v3_world_items_writer_sink_failure) {
    nw::World source;
    make_mixed(source);
    std::vector<std::uint8_t> baseline;
    CHECK(write_joint(source, baseline) == nw::SnapshotError::None);

    FailingSink world_counter;
    {
        nw::SnapshotSink world_sink{};
        world_sink.context = &world_counter;
        world_sink.write = &FailingSink::write;
        CHECK(nw::snapshot_v3_internal::write_world_section_v3(
                  source, world_sink) == nw::SnapshotError::None);
    }
    const std::size_t world_calls = world_counter.calls;
    CHECK(world_calls > 1);

    FailingSink counter;
    std::vector<std::uint8_t> counted;
    CHECK(write_joint_failing(source, counter, &counted) ==
          nw::SnapshotError::None);
    CHECK(counted == baseline);
    const std::size_t total_calls = counter.calls;
    CHECK(total_calls > world_calls);

    const std::array<std::size_t, 4> failures{
        1, world_calls, world_calls + 1, total_calls};
    for (const std::size_t fail : failures) {
        FailingSink sink;
        sink.fail_on_call = fail;
        std::vector<std::uint8_t> out;
        CHECK(write_joint_failing(source, sink, &out) ==
              nw::SnapshotError::IoError);
        CHECK_EQ(sink.calls, fail);
        CHECK(out.empty());
    }

    std::vector<std::uint8_t> after;
    CHECK(write_joint(source, after) == nw::SnapshotError::None);
    CHECK(after == baseline);
}

// H5: repeated joint writes are byte-identical, repeated parses agree on all
// persistent fields, and parsing does not mutate the serialized state.
TEST(snapshot_v3_world_items_repeated_round_trips) {
    nw::World source;
    make_mixed(source);
    std::vector<std::uint8_t> first;
    std::vector<std::uint8_t> second;
    CHECK(write_joint(source, first) == nw::SnapshotError::None);
    CHECK(write_joint(source, second) == nw::SnapshotError::None);
    CHECK(first == second);

    nw::World parsed_a;
    nw::World parsed_b;
    CHECK(parse_joint(first, 16, 16, 256, parsed_a) ==
          nw::SnapshotError::None);
    CHECK(parse_joint(second, 16, 16, 256, parsed_b) ==
          nw::SnapshotError::None);
    compare_world_fields(source, parsed_a);
    compare_world_fields(parsed_a, parsed_b);

    std::vector<std::uint8_t> rewritten_a;
    std::vector<std::uint8_t> rewritten_b;
    CHECK(write_joint(parsed_a, rewritten_a) == nw::SnapshotError::None);
    CHECK(write_joint(parsed_b, rewritten_b) == nw::SnapshotError::None);
    CHECK(rewritten_a == first);
    CHECK(rewritten_b == first);
}

// H7: overlay is neither serialized nor rebuilt, and a carried item without an
// Inventory owner is accepted at the WORLD+ITEMS boundary.
TEST(snapshot_v3_world_items_overlay_not_serialized) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::Item carried{};
    carried.value = make_food();
    carried.x = 4;
    carried.y = 4;
    set_active(source, 0, 1, carried, true);
    nw::WorldTestAccess::set_active_items(source, 1);

    nw::WorldTestAccess::set_overlay_ref(source, 0, 1);
    nw::WorldTestAccess::set_overlay_ref(source, 17, 2);
    nw::WorldTestAccess::set_overlay_ref(source, 63, 3);
    std::vector<std::uint8_t> with_overlay;
    CHECK(write_joint(source, with_overlay) == nw::SnapshotError::None);

    nw::WorldTestAccess::set_overlay_ref(source, 0, 0xFFFFU);
    nw::WorldTestAccess::set_overlay_ref(source, 17, 0xFFFFU);
    nw::WorldTestAccess::set_overlay_ref(source, 63, 0xFFFFU);
    std::vector<std::uint8_t> without_overlay;
    CHECK(write_joint(source, without_overlay) == nw::SnapshotError::None);
    CHECK(with_overlay == without_overlay);

    nw::World parsed;
    CHECK(parse_joint(with_overlay, 8, 8, 64, parsed) ==
          nw::SnapshotError::None);
    CHECK(parsed.plant_overlay_is_empty());
    CHECK_EQ(nw::WorldTestAccess::overlay_ref(parsed, 0), 0xFFFFU);
    CHECK_EQ(nw::WorldTestAccess::overlay_ref(parsed, 17), 0xFFFFU);
    CHECK_EQ(nw::WorldTestAccess::overlay_ref(parsed, 63), 0xFFFFU);
    CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 1U);
    CHECK(nw::WorldTestAccess::item_carried(parsed, 0));
}
