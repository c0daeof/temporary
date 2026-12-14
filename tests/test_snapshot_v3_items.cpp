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
#include "world_test_access.h"

namespace {

namespace v3i = nw::test::snapshot_v3_items;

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

nw::SnapshotError write_items_to(const nw::World& world,
                                 CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    return nw::snapshot_v3_internal::write_items_section_v3(world, out);
}

std::vector<std::uint8_t> write_items(const nw::World& world,
                                      nw::SnapshotError& error) {
    CaptureSink sink;
    error = write_items_to(world, sink);
    return sink.bytes;
}

nw::SnapshotError parse_items(const std::vector<std::uint8_t>& bytes,
                              std::uint64_t section_size, nw::World& out) {
    VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_v3_internal::parse_items_section_v3(
        input, section_size, out);
}

void expect_writer_invalid(const nw::World& world) {
    CaptureSink sink;
    CHECK(write_items_to(world, sink) == nw::SnapshotError::InvalidWorld);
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

void set_active_value(nw::World& world, std::uint32_t slot,
                      std::uint32_t generation,
                      const nw::ItemValue& value,
                      bool carried = false) {
    nw::Item item{};
    item.value = value;
    item.x = 0;
    item.y = 0;
    set_active(world, slot, generation, item, carried);
}

bool make_active_world(nw::World& world, const nw::ItemValue& value,
                       bool carried = false) {
    if (!make_world(world, 8, 8)) {
        return false;
    }
    if (!carried &&
        !nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty)) {
        return false;
    }
    set_active_value(world, 0, 1, value, carried);
    nw::WorldTestAccess::set_active_items(world, 1);
    return true;
}

bool make_target(nw::World& world) {
    return make_world(world, 8, 8) && clear_cells(world);
}

void expect_active_value_valid(const nw::ItemValue& value) {
    nw::World world;
    CHECK(make_active_world(world, value));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3i::kSectionSize);
    nw::World parsed;
    CHECK(make_target(parsed));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK(write_items(parsed, error) == bytes);
}

void expect_active_value_invalid(const nw::ItemValue& value) {
    nw::World world;
    CHECK(make_active_world(world, value));
    expect_writer_invalid(world);
}

void expect_parser_invalid(const std::vector<std::uint8_t>& bytes) {
    nw::World target;
    CHECK(make_target(target));
    CHECK(parse_items(bytes, bytes.size(), target) ==
          nw::SnapshotError::InvalidWorld);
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

nw::SnapshotError parse_items_with(nw::SnapshotSource& input,
                                   std::uint64_t section_size,
                                   nw::World& out) {
    return nw::snapshot_v3_internal::parse_items_section_v3(
        input, section_size, out);
}

nw::SnapshotError write_items_with(const nw::World& world,
                                   FailingSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &FailingSink::write;
    return nw::snapshot_v3_internal::write_items_section_v3(world, out);
}

} // namespace

TEST(snapshot_v3_items_empty_registry) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3i::kSectionSize);
    CHECK_EQ(read_u32(bytes, v3i::kActiveItemsOffset), 0U);
    CHECK_EQ(v3i::item_slot_offset(0), 4U);
    CHECK_EQ(v3i::item_slot_offset(255), 9694U);
    CHECK_EQ(9694U + 37U, 9731U);
    CHECK_EQ(bytes[4], 0U);
    CHECK_EQ(bytes[9731], 0U);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 0U);
    for (std::uint32_t slot = 0; slot < 256; ++slot) {
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, slot), 0U);
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, slot), 0U);
    }
}

TEST(snapshot_v3_items_single_ground_exact) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(world.add_item(make_food(), 0, 0, id).ok());

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t base = v3i::item_slot_offset(id.slot);
    CHECK_EQ(read_u32(bytes, v3i::kActiveItemsOffset), 1U);
    CHECK_EQ(bytes[base], 1U);
    CHECK_EQ(read_u32(bytes, base + 1), id.generation);
    CHECK_EQ(read_u32(bytes, base + 5), id.slot);
    CHECK_EQ(read_u32(bytes, base + 9), id.generation);
    CHECK_EQ(bytes[base + 13], static_cast<std::uint8_t>(nw::ItemCategory::Food));
    CHECK_EQ(bytes[base + 14], static_cast<std::uint8_t>(nw::ItemKind::TestFood));
    CHECK_EQ(bytes[base + 15] |
                 (static_cast<std::uint16_t>(bytes[base + 16]) << 8),
             3U);
    CHECK_EQ(read_i32(bytes, base + 17), 120);
    CHECK_EQ(read_i32(bytes, base + 21), 4000);
    CHECK_EQ(bytes[base + 25] |
                 (static_cast<std::uint16_t>(bytes[base + 26]) << 8),
             900U);
    CHECK_EQ(bytes[base + 27] |
                 (static_cast<std::uint16_t>(bytes[base + 28]) << 8),
             5U);
    CHECK_EQ(read_i32(bytes, base + 29), 0);
    CHECK_EQ(read_i32(bytes, base + 33), 0);
    CHECK_EQ(bytes[base + 37], 0U);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(clear_cells(parsed));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    const nw::Item item = nw::WorldTestAccess::item(parsed, id.slot);
    CHECK_EQ(item.x, 0);
    CHECK_EQ(item.y, 0);
    CHECK_EQ(item.value.quantity, 3U);
    CHECK_EQ(item.value.unit_mass, 120);
    CHECK_EQ(item.value.unit_nutrition, 4000);
    CHECK_EQ(nw::WorldTestAccess::item_carried(parsed, id.slot), false);
    CHECK(write_items(parsed, error) == bytes);
}

TEST(snapshot_v3_items_multiple_ground) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(clear_cells(world));
    nw::ItemId food{};
    nw::ItemId material{};
    CHECK(world.add_item(make_food(), 0, 0, food).ok());
    CHECK(world.add_item(make_material(), 1, 0, material).ok());

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_u32(bytes, v3i::kActiveItemsOffset), 2U);
    CHECK_EQ(bytes[v3i::item_slot_offset(food.slot)], 1U);
    CHECK_EQ(bytes[v3i::item_slot_offset(material.slot)], 1U);
    CHECK_EQ(bytes[v3i::item_slot_offset(food.slot) + 13],
             static_cast<std::uint8_t>(nw::ItemCategory::Food));
    CHECK_EQ(bytes[v3i::item_slot_offset(material.slot) + 13],
             static_cast<std::uint8_t>(nw::ItemCategory::Material));

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(clear_cells(parsed));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 2U);
    CHECK(write_items(parsed, error) == bytes);
}

TEST(snapshot_v3_items_free_generation_history) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    set_free(world, 0, 7);
    nw::WorldTestAccess::set_active_items(world, 0);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes[v3i::item_slot_offset(0)], 0U);
    CHECK_EQ(read_u32(bytes, v3i::item_slot_offset(0) + 1), 7U);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 0U);
    CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 0), 7U);
    CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 0U);
}

TEST(snapshot_v3_items_retired_tombstone) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    set_retired(world, 0);
    nw::WorldTestAccess::set_active_items(world, 0);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes[v3i::item_slot_offset(0)], 2U);
    CHECK_EQ(read_u32(bytes, v3i::item_slot_offset(0) + 1), 0xFFFFFFFFU);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 2U);
    CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 0), 0xFFFFFFFFU);
    CHECK(write_items(parsed, error) == bytes);
}

TEST(snapshot_v3_items_generation_boundary) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    set_free(world, 0, 0xFFFFFFFEU);
    set_retired(world, 1);
    nw::WorldTestAccess::set_active_items(world, 0);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_u32(bytes, v3i::item_slot_offset(0) + 1), 0xFFFFFFFEU);
    CHECK_EQ(read_u32(bytes, v3i::item_slot_offset(1) + 1), 0xFFFFFFFFU);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 0), 0xFFFFFFFEU);
    CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 1), 0xFFFFFFFFU);
}

TEST(snapshot_v3_items_capacity_256) {
    nw::World world;
    CHECK(make_world(world, 16, 16));
    CHECK(clear_cells(world));
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            nw::ItemId id{};
            CHECK(world.add_item(make_food(), x, y, id).ok());
        }
    }
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_u32(bytes, v3i::kActiveItemsOffset), 256U);
    CHECK_EQ(bytes.size(), v3i::kSectionSize);
    CHECK_EQ(bytes[v3i::item_slot_offset(255)], 1U);
    CHECK_EQ(read_i32(bytes, v3i::item_slot_offset(255) + 29), 15);
    CHECK_EQ(read_i32(bytes, v3i::item_slot_offset(255) + 33), 15);

    nw::World parsed;
    CHECK(make_world(parsed, 16, 16));
    CHECK(clear_cells(parsed));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 256U);
    CHECK(write_items(parsed, error) == bytes);
}

TEST(snapshot_v3_items_invalid_state) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    nw::WorldTestAccess::set_item_slot(world, 0, 3, 0, nw::Item{}, false);
    nw::WorldTestAccess::set_active_items(world, 0);
    expect_writer_invalid(world);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_items(world, error);
    CHECK(error == nw::SnapshotError::InvalidWorld);
    CHECK(base.empty());
}

TEST(snapshot_v3_items_invalid_generation_id) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::Item item{};
    item.value = make_food();
    item.x = 0;
    item.y = 0;
    item.id = nw::ItemId{0, 0};
    nw::WorldTestAccess::set_item_slot(world, 0, 1, 0, item, false);
    nw::WorldTestAccess::set_active_items(world, 1);
    expect_writer_invalid(world);

    item.id = nw::ItemId{1, 1};
    nw::WorldTestAccess::set_item_slot(world, 0, 1, 1, item, false);
    expect_writer_invalid(world);

    nw::World world2;
    CHECK(make_world(world2, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world2, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(world2.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    std::vector<std::uint8_t> bytes = write_items(world2, error);
    CHECK(error == nw::SnapshotError::None);
    put_u32(bytes, v3i::item_slot_offset(id.slot) + 1, 0);
    CHECK(parse_items(bytes, bytes.size(), world2) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_invalid_category_kind) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::Item item{};
    item.value = make_food();
    item.x = 0;
    item.y = 0;
    set_active(world, 0, 1, item);
    nw::WorldTestAccess::set_active_items(world, 1);
    item.value.category = static_cast<nw::ItemCategory>(9);
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    item.value = make_food();
    item.value.kind = nw::ItemKind::TestMaterial;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    nw::World world2;
    CHECK(make_world(world2, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world2, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(world2.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_items(world2, error);
    CHECK(error == nw::SnapshotError::None);
    auto bad_category = base;
    bad_category[v3i::item_slot_offset(id.slot) + 13] = 9;
    CHECK(parse_items(bad_category, bad_category.size(), world2) ==
          nw::SnapshotError::InvalidWorld);
    auto bad_kind = base;
    bad_kind[v3i::item_slot_offset(id.slot) + 14] = 1;
    CHECK(parse_items(bad_kind, bad_kind.size(), world2) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_invalid_value_ranges) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::Item item{};
    item.x = 0;
    item.y = 0;
    set_active(world, 0, 1, item);
    nw::WorldTestAccess::set_active_items(world, 1);

    item = nw::WorldTestAccess::item(world, 0);
    item.value = make_food();
    item.value.quantity = 0;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    item.value = make_food();
    item.value.unit_mass = 0;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    item.value = make_food();
    item.value.unit_nutrition = 0;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    item.value = make_food();
    item.value.freshness = 1001;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    item.value = make_food();
    item.value.decay_per_tick = 1001;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    nw::World base;
    CHECK(make_world(base, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(base, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(base.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    std::vector<std::uint8_t> bytes = write_items(base, error);
    CHECK(error == nw::SnapshotError::None);
    bytes[v3i::item_slot_offset(id.slot) + 15] = 0;
    bytes[v3i::item_slot_offset(id.slot) + 16] = 0;
    nw::World target;
    CHECK(make_world(target, 8, 8));
    CHECK(clear_cells(target));
    CHECK(parse_items(bytes, bytes.size(), target) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_value_boundaries_valid) {
    nw::ItemValue food = make_food();
    food.quantity = 1;
    food.unit_mass = 1;
    food.unit_nutrition = 1;
    food.freshness = 0;
    food.decay_per_tick = 0;
    expect_active_value_valid(food);

    food.unit_mass = 1;
    food.unit_nutrition = 1000000;
    expect_active_value_valid(food);

    food.unit_mass = 1000000;
    food.unit_nutrition = 1;
    expect_active_value_valid(food);

    food.unit_mass = 1;
    food.quantity = 65535;
    expect_active_value_valid(food);

    nw::ItemValue material = make_material();
    material.quantity = 1;
    material.unit_mass = 1;
    material.unit_nutrition = 0;
    material.freshness = 1000;
    material.decay_per_tick = 0;
    expect_active_value_valid(material);

    material.quantity = 65535;
    material.unit_mass = 1;
    expect_active_value_valid(material);
}

TEST(snapshot_v3_items_value_boundaries_invalid_writer) {
    nw::ItemValue food = make_food();
    food.quantity = 0;
    expect_active_value_invalid(food);

    food = make_food();
    food.unit_mass = 0;
    expect_active_value_invalid(food);
    food.unit_mass = -1;
    expect_active_value_invalid(food);
    food.unit_mass = 1000001;
    expect_active_value_invalid(food);
    food.unit_mass = std::numeric_limits<std::int32_t>::min();
    expect_active_value_invalid(food);
    food.unit_mass = std::numeric_limits<std::int32_t>::max();
    expect_active_value_invalid(food);

    food = make_food();
    food.unit_nutrition = -1;
    expect_active_value_invalid(food);
    food.unit_nutrition = 0;
    expect_active_value_invalid(food);
    food.unit_nutrition = 1000001;
    expect_active_value_invalid(food);
    food.unit_nutrition = std::numeric_limits<std::int32_t>::min();
    expect_active_value_invalid(food);
    food.unit_nutrition = std::numeric_limits<std::int32_t>::max();
    expect_active_value_invalid(food);
}

TEST(snapshot_v3_items_value_boundaries_invalid_parser) {
    nw::World source;
    CHECK(make_active_world(source, make_food()));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t slot = v3i::item_slot_offset(0);

    auto malformed = base;
    malformed[slot + 15] = 0;
    malformed[slot + 16] = 0;
    expect_parser_invalid(malformed);

    for (const std::int32_t mass : {0, -1, 1000001,
                                    std::numeric_limits<std::int32_t>::min(),
                                    std::numeric_limits<std::int32_t>::max()}) {
        malformed = base;
        put_i32(malformed, slot + 17, mass);
        expect_parser_invalid(malformed);
    }

    for (const std::int32_t nutrition :
         {-1, 0, 1000001,
          std::numeric_limits<std::int32_t>::min(),
          std::numeric_limits<std::int32_t>::max()}) {
        malformed = base;
        put_i32(malformed, slot + 21, nutrition);
        expect_parser_invalid(malformed);
    }
}

TEST(snapshot_v3_items_generation_id_extremes) {
    nw::Item item{};
    item.value = make_food();
    item.x = 0;
    item.y = 0;

    {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        set_active(world, 0, 0xFFFFFFFFU, item);
        nw::WorldTestAccess::set_active_items(world, 1);
        expect_writer_invalid(world);
    }
    {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::Item copied = item;
        copied.id = nw::ItemId{0, 0};
        nw::WorldTestAccess::set_item_slot(world, 0, 1, 1, copied, false);
        nw::WorldTestAccess::set_active_items(world, 1);
        expect_writer_invalid(world);
    }
    {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::Item copied = item;
        copied.id = nw::ItemId{0, 2};
        nw::WorldTestAccess::set_item_slot(world, 0, 1, 1, copied, false);
        nw::WorldTestAccess::set_active_items(world, 1);
        expect_writer_invalid(world);
    }
    {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        nw::Item copied = item;
        copied.id = nw::ItemId{1, 1};
        nw::WorldTestAccess::set_item_slot(world, 0, 1, 1, copied, false);
        nw::WorldTestAccess::set_active_items(world, 1);
        expect_writer_invalid(world);
    }

    for (const std::uint32_t generation : {1U, 0xFFFFFFFEU}) {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        CHECK(nw::WorldTestAccess::set_cell(world, 0, 0,
                                            nw::CellType::Empty));
        set_active(world, 0, generation, item);
        nw::WorldTestAccess::set_active_items(world, 1);
        nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
        const std::vector<std::uint8_t> bytes = write_items(world, error);
        CHECK(error == nw::SnapshotError::None);
        nw::World parsed;
        CHECK(make_world(parsed, 32, 32));
        CHECK(clear_cells(parsed));
        CHECK(parse_items(bytes, bytes.size(), parsed) ==
              nw::SnapshotError::None);
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 0),
                 generation);
        CHECK_EQ(nw::WorldTestAccess::item(parsed, 0).id.generation,
                 generation);
    }

    nw::World source;
    CHECK(make_active_world(source, make_food()));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t slot = v3i::item_slot_offset(0);
    auto malformed = base;
    put_u32(malformed, slot + 1, 0xFFFFFFFFU);
    expect_parser_invalid(malformed);
    malformed = base;
    put_u32(malformed, slot + 1, 0);
    expect_parser_invalid(malformed);
    malformed = base;
    put_u32(malformed, slot + 9, 0);
    expect_parser_invalid(malformed);
    malformed = base;
    put_u32(malformed, slot + 9, 2);
    expect_parser_invalid(malformed);
    malformed = base;
    put_u32(malformed, slot + 5, 1);
    expect_parser_invalid(malformed);
}

TEST(snapshot_v3_items_material_rules) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(world.add_item(make_material(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    CHECK(!write_items(world, error).empty());
    CHECK(error == nw::SnapshotError::None);

    nw::Item item{};
    item.value = make_material();
    item.value.unit_nutrition = 1;
    item.x = 0;
    item.y = 0;
    set_active(world, 1, 1, item);
    nw::WorldTestAccess::set_active_items(world, 2);
    expect_writer_invalid(world);

    item.value = make_material();
    item.value.freshness = 999;
    nw::WorldTestAccess::set_item(world, 1, item);
    expect_writer_invalid(world);

    item.value = make_material();
    item.value.decay_per_tick = 1;
    nw::WorldTestAccess::set_item(world, 1, item);
    expect_writer_invalid(world);
}

TEST(snapshot_v3_items_invalid_coordinates) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    nw::Item item{};
    item.value = make_food();
    item.x = -1;
    item.y = 0;
    set_active(world, 0, 1, item, true);
    nw::WorldTestAccess::set_active_items(world, 1);
    expect_writer_invalid(world);

    item.x = 8;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    item.x = 0;
    item.y = 8;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    nw::World base;
    CHECK(make_world(base, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(base, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(base.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    std::vector<std::uint8_t> bytes = write_items(base, error);
    CHECK(error == nw::SnapshotError::None);
    put_i32(bytes, v3i::item_slot_offset(id.slot) + 29, -1);
    nw::World target;
    CHECK(make_world(target, 8, 8));
    CHECK(clear_cells(target));
    CHECK(parse_items(bytes, bytes.size(), target) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_ground_on_soil_or_body) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Soil));
    nw::Item item{};
    item.value = make_food();
    item.x = 0;
    item.y = 0;
    set_active(world, 0, 1, item);
    nw::WorldTestAccess::set_active_items(world, 1);
    expect_writer_invalid(world);

    nw::World body_world;
    CHECK(make_world(body_world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(body_world, 0, 0,
                                        nw::CellType::Empty));
    nw::BodyId body{};
    CHECK(body_world.add_body(nw::Body{0, 0, 1, 1}, body).ok());
    set_active(body_world, 0, 1, item);
    nw::WorldTestAccess::set_active_items(body_world, 1);
    expect_writer_invalid(body_world);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(parsed, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(parsed.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(parsed, error);
    CHECK(error == nw::SnapshotError::None);
    nw::World soil_target;
    CHECK(make_world(soil_target, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(soil_target, 0, 0,
                                        nw::CellType::Soil));
    CHECK(parse_items(bytes, bytes.size(), soil_target) ==
          nw::SnapshotError::InvalidWorld);

    nw::World body_target;
    CHECK(make_world(body_target, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(body_target, 0, 0,
                                        nw::CellType::Empty));
    nw::BodyId body_target_id{};
    CHECK(body_target.add_body(nw::Body{0, 0, 1, 1}, body_target_id).ok());
    CHECK(parse_items(bytes, bytes.size(), body_target) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_duplicate_ground) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::Item item{};
    item.value = make_food();
    item.x = 0;
    item.y = 0;
    set_active(world, 0, 1, item);
    set_active(world, 1, 2, item);
    nw::WorldTestAccess::set_active_items(world, 2);
    expect_writer_invalid(world);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(clear_cells(parsed));
    nw::ItemId first{};
    nw::ItemId second{};
    CHECK(parsed.add_item(make_food(), 0, 0, first).ok());
    CHECK(parsed.add_item(make_food(), 1, 0, second).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    std::vector<std::uint8_t> bytes = write_items(parsed, error);
    CHECK(error == nw::SnapshotError::None);
    put_i32(bytes, v3i::item_slot_offset(second.slot) + 29, 0);
    put_i32(bytes, v3i::item_slot_offset(second.slot) + 33, 0);
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_carried_rules) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    nw::Item item{};
    item.value = make_food();
    item.x = 3;
    item.y = 4;
    set_active(world, 0, 1, item, true);
    nw::WorldTestAccess::set_active_items(world, 1);
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes[v3i::item_slot_offset(0) + 37], 1U);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    CHECK(nw::WorldTestAccess::item_carried(parsed, 0));
    CHECK_EQ(nw::WorldTestAccess::item(parsed, 0).x, 3);
    CHECK_EQ(nw::WorldTestAccess::item(parsed, 0).y, 4);

    nw::World free_world;
    CHECK(make_world(free_world, 8, 8));
    set_free(free_world, 0, 1);
    nw::WorldTestAccess::set_item_slot(free_world, 0, 0, 1, nw::Item{},
                                       true);
    nw::WorldTestAccess::set_active_items(free_world, 0);
    expect_writer_invalid(free_world);

    nw::World retired_world;
    CHECK(make_world(retired_world, 8, 8));
    set_retired(retired_world, 0);
    nw::WorldTestAccess::set_item_slot(retired_world, 0, 2, 0xFFFFFFFFU,
                                       nw::Item{}, true);
    nw::WorldTestAccess::set_active_items(retired_world, 0);
    expect_writer_invalid(retired_world);

    nw::World out_of_bounds;
    CHECK(make_world(out_of_bounds, 8, 8));
    item.x = -1;
    set_active(out_of_bounds, 0, 1, item, true);
    nw::WorldTestAccess::set_active_items(out_of_bounds, 1);
    expect_writer_invalid(out_of_bounds);

    nw::World empty;
    CHECK(make_world(empty, 8, 8));
    const std::vector<std::uint8_t> empty_bytes =
        write_items(empty, error);
    CHECK(error == nw::SnapshotError::None);
    auto free_carried = empty_bytes;
    free_carried[v3i::item_slot_offset(0) + 37] = 1;
    nw::World target;
    CHECK(make_world(target, 8, 8));
    CHECK(clear_cells(target));
    CHECK(parse_items(free_carried, free_carried.size(), target) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_canonical_free_retired) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    set_free(world, 0, 3);
    nw::Item item = nw::WorldTestAccess::item(world, 0);
    item.x = 1;
    nw::WorldTestAccess::set_item(world, 0, item);
    nw::WorldTestAccess::set_active_items(world, 0);
    expect_writer_invalid(world);

    set_free(world, 0, 3);
    nw::WorldTestAccess::set_item_slot(world, 0, 1, 3, nw::Item{}, false);
    expect_writer_invalid(world);

    set_retired(world, 0);
    item = nw::WorldTestAccess::item(world, 0);
    item.y = 1;
    nw::WorldTestAccess::set_item(world, 0, item);
    expect_writer_invalid(world);

    nw::World base;
    CHECK(make_world(base, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    std::vector<std::uint8_t> bytes = write_items(base, error);
    CHECK(error == nw::SnapshotError::None);
    put_i32(bytes, v3i::item_slot_offset(0) + 29, 1);
    nw::World target;
    CHECK(make_world(target, 8, 8));
    CHECK(clear_cells(target));
    CHECK(parse_items(bytes, bytes.size(), target) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_free_canonical_boundaries) {
    for (const std::uint32_t generation : {0U, 0xFFFFFFFEU}) {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        set_free(world, 0, generation);
        nw::WorldTestAccess::set_active_items(world, 0);
        nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
        const std::vector<std::uint8_t> bytes = write_items(world, error);
        CHECK(error == nw::SnapshotError::None);
        nw::World parsed;
        CHECK(make_world(parsed, 32, 32));
        CHECK(clear_cells(parsed));
        CHECK(parse_items(bytes, bytes.size(), parsed) ==
              nw::SnapshotError::None);
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 0),
                 generation);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 0U);
    }

    {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        set_free(world, 0, 0xFFFFFFFFU);
        nw::WorldTestAccess::set_active_items(world, 0);
        expect_writer_invalid(world);
    }

    auto expect_free_payload_invalid = [](const nw::Item& payload) {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        set_free(world, 0, 3);
        nw::WorldTestAccess::set_item(world, 0, payload);
        nw::WorldTestAccess::set_active_items(world, 0);
        expect_writer_invalid(world);
    };
    nw::Item payload{};
    payload.id.slot = 0;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.id.generation = 1;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.category = nw::ItemCategory::Material;
    payload.value.kind = nw::ItemKind::TestMaterial;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.quantity = 1;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.unit_mass = 1;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.unit_nutrition = 1;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.freshness = 1;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.decay_per_tick = 1;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.x = 1;
    expect_free_payload_invalid(payload);
    payload = nw::Item{};
    payload.y = 1;
    expect_free_payload_invalid(payload);

    nw::World carried;
    CHECK(make_world(carried, 8, 8));
    nw::WorldTestAccess::set_item_slot(carried, 0, 0, 3, nw::Item{},
                                       true);
    nw::WorldTestAccess::set_active_items(carried, 0);
    expect_writer_invalid(carried);

    nw::World source;
    CHECK(make_world(source, 8, 8));
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);
    auto malformed = base;
    put_u32(malformed, v3i::item_slot_offset(0) + 1, 0xFFFFFFFFU);
    expect_parser_invalid(malformed);
    for (const std::size_t offset : {v3i::item_slot_offset(0) + 5,
                                     v3i::item_slot_offset(0) + 9,
                                     v3i::item_slot_offset(0) + 13,
                                     v3i::item_slot_offset(0) + 14,
                                     v3i::item_slot_offset(0) + 15,
                                     v3i::item_slot_offset(0) + 17,
                                     v3i::item_slot_offset(0) + 21,
                                     v3i::item_slot_offset(0) + 25,
                                     v3i::item_slot_offset(0) + 27,
                                     v3i::item_slot_offset(0) + 29,
                                     v3i::item_slot_offset(0) + 33,
                                     v3i::item_slot_offset(0) + 37}) {
        malformed = base;
        malformed[offset] = 1;
        expect_parser_invalid(malformed);
    }
}

TEST(snapshot_v3_items_retired_canonical_boundaries) {
    {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        set_retired(world, 0);
        nw::WorldTestAccess::set_active_items(world, 0);
        nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
        const std::vector<std::uint8_t> bytes = write_items(world, error);
        CHECK(error == nw::SnapshotError::None);
        nw::World parsed;
        CHECK(make_world(parsed, 32, 32));
        CHECK(clear_cells(parsed));
        CHECK(parse_items(bytes, bytes.size(), parsed) ==
              nw::SnapshotError::None);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 2U);
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 0),
                 0xFFFFFFFFU);
    }

    for (const std::uint32_t generation : {0U, 0xFFFFFFFEU}) {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        nw::WorldTestAccess::set_item_slot(world, 0, 2, generation,
                                           nw::Item{}, false);
        nw::WorldTestAccess::set_active_items(world, 0);
        expect_writer_invalid(world);
    }

    auto expect_retired_payload_invalid = [](const nw::Item& payload) {
        nw::World world;
        CHECK(make_world(world, 8, 8));
        set_retired(world, 0);
        nw::WorldTestAccess::set_item(world, 0, payload);
        nw::WorldTestAccess::set_active_items(world, 0);
        expect_writer_invalid(world);
    };
    nw::Item payload{};
    payload.id.slot = 0;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.id.generation = 1;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.category = nw::ItemCategory::Material;
    payload.value.kind = nw::ItemKind::TestMaterial;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.quantity = 1;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.unit_mass = 1;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.unit_nutrition = 1;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.freshness = 1;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.value.decay_per_tick = 1;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.x = 1;
    expect_retired_payload_invalid(payload);
    payload = nw::Item{};
    payload.y = 1;
    expect_retired_payload_invalid(payload);

    nw::World carried;
    CHECK(make_world(carried, 8, 8));
    nw::WorldTestAccess::set_item_slot(carried, 0, 2, 0xFFFFFFFFU,
                                       nw::Item{}, true);
    nw::WorldTestAccess::set_active_items(carried, 0);
    expect_writer_invalid(carried);

    nw::World source;
    CHECK(make_world(source, 8, 8));
    set_retired(source, 0);
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> base = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);
    auto malformed = base;
    put_u32(malformed, v3i::item_slot_offset(0) + 1, 0);
    expect_parser_invalid(malformed);
    malformed = base;
    put_u32(malformed, v3i::item_slot_offset(0) + 1, 0xFFFFFFFEU);
    expect_parser_invalid(malformed);
    for (const std::size_t offset : {v3i::item_slot_offset(0) + 5,
                                     v3i::item_slot_offset(0) + 9,
                                     v3i::item_slot_offset(0) + 13,
                                     v3i::item_slot_offset(0) + 14,
                                     v3i::item_slot_offset(0) + 15,
                                     v3i::item_slot_offset(0) + 17,
                                     v3i::item_slot_offset(0) + 21,
                                     v3i::item_slot_offset(0) + 25,
                                     v3i::item_slot_offset(0) + 27,
                                     v3i::item_slot_offset(0) + 29,
                                     v3i::item_slot_offset(0) + 33,
                                     v3i::item_slot_offset(0) + 37}) {
        malformed = base;
        malformed[offset] = 1;
        expect_parser_invalid(malformed);
    }
}

TEST(snapshot_v3_items_active_count_mismatch) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(world.add_item(make_food(), 0, 0, id).ok());
    nw::WorldTestAccess::set_active_items(world, 0);
    expect_writer_invalid(world);

    nw::World parsed;
    CHECK(make_world(parsed, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(parsed, 0, 0, nw::CellType::Empty));
    nw::ItemId id2{};
    CHECK(parsed.add_item(make_food(), 0, 0, id2).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    std::vector<std::uint8_t> bytes = write_items(parsed, error);
    CHECK(error == nw::SnapshotError::None);
    put_u32(bytes, v3i::kActiveItemsOffset, 0);
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::InvalidWorld);
}

TEST(snapshot_v3_items_truncated) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(world.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    const std::array<std::size_t, 7> cuts{
        0, 1, 3, 4, 5, v3i::item_slot_offset(id.slot) + 10,
        bytes.size() - 1};
    for (const std::size_t cut : cuts) {
        std::vector<std::uint8_t> truncated(
            bytes.begin(), bytes.begin() +
                               static_cast<std::ptrdiff_t>(cut));
        nw::World parsed;
        CHECK(make_world(parsed, 8, 8));
        CHECK(clear_cells(parsed));
        CHECK(parse_items(truncated, v3i::kSectionSize, parsed) ==
              nw::SnapshotError::Truncated);
    }
    CHECK(parse_items(bytes, bytes.size() + 1, world) ==
          nw::SnapshotError::SchemaMismatch);
}

TEST(snapshot_v3_items_full_round_trip) {
    nw::World world;
    CHECK(make_world(world, 16, 16));
    CHECK(clear_cells(world));
    nw::ItemId food{};
    nw::ItemId material{};
    CHECK(world.add_item(make_food(), 0, 0, food).ok());
    CHECK(world.add_item(make_material(), 1, 0, material).ok());
    nw::Item carried{};
    carried.value = make_food();
    carried.x = 2;
    carried.y = 2;
    set_active(world, 2, 1, carried, true);
    set_free(world, 3, 7);
    set_retired(world, 4);
    nw::WorldTestAccess::set_active_items(world, 3);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(world, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(read_u32(bytes, v3i::kActiveItemsOffset), 3U);

    nw::World parsed;
    CHECK(make_world(parsed, 16, 16));
    CHECK(clear_cells(parsed));
    CHECK(parse_items(bytes, bytes.size(), parsed) ==
          nw::SnapshotError::None);
    for (std::uint32_t slot = 0; slot < 256; ++slot) {
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, slot),
                 nw::WorldTestAccess::item_state(world, slot));
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, slot),
                 nw::WorldTestAccess::item_generation(world, slot));
        CHECK_EQ(nw::WorldTestAccess::item_carried(parsed, slot),
                 nw::WorldTestAccess::item_carried(world, slot));
    }
    CHECK(write_items(parsed, error) == bytes);
}

TEST(snapshot_v3_items_future_kinds) {
    nw::World world;
    CHECK(make_world(world, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(world, 0, 0, nw::CellType::Empty));
    nw::Item item{};
    item.value = make_food();
    item.x = 0;
    item.y = 0;
    for (std::uint8_t kind = 2; kind <= 5; ++kind) {
        item.value.kind = static_cast<nw::ItemKind>(kind);
        set_active(world, 0, 1, item);
        nw::WorldTestAccess::set_active_items(world, 1);
        expect_writer_invalid(world);
    }

    nw::World base;
    CHECK(make_world(base, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(base, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(base.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(base, error);
    CHECK(error == nw::SnapshotError::None);
    for (std::uint8_t kind = 2; kind <= 5; ++kind) {
        auto invalid = bytes;
        invalid[v3i::item_slot_offset(id.slot) + 14] = kind;
        nw::World parsed;
        CHECK(make_world(parsed, 8, 8));
        CHECK(clear_cells(parsed));
        CHECK(parse_items(invalid, invalid.size(), parsed) ==
              nw::SnapshotError::InvalidWorld);
    }
}

// H3: source-side I/O errors keep the existing classification. Section
// helpers write into the caller-provided staging World, so out preservation is
// asserted at the joint staging boundary (see the WORLD+ITEMS tests).
TEST(snapshot_v3_items_source_error_classification) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(source, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(source.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> bytes = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);

    {
        nw::SnapshotSource input{};
        nw::World target;
        CHECK(make_target(target));
        CHECK(parse_items_with(input, bytes.size(), target) ==
              nw::SnapshotError::InvalidSource);
    }

    const std::array<std::size_t, 3> points{
        0, 4, v3i::item_slot_offset(id.slot) + 10};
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
        nw::World target;
        CHECK(make_target(target));
        CHECK(parse_items_with(input, bytes.size(), target) ==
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
        nw::World target;
        CHECK(make_target(target));
        CHECK(parse_items_with(input, bytes.size(), target) ==
              nw::SnapshotError::IoError);
    }
}

// H4: sink failure during the section write or at the final flush must be
// reported as IoError, never as success, and must not alter the source World.
TEST(snapshot_v3_items_writer_sink_failure) {
    nw::World source;
    CHECK(make_world(source, 8, 8));
    CHECK(nw::WorldTestAccess::set_cell(source, 0, 0, nw::CellType::Empty));
    nw::ItemId id{};
    CHECK(source.add_item(make_food(), 0, 0, id).ok());
    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> baseline = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);

    FailingSink counter;
    CHECK(write_items_with(source, counter) == nw::SnapshotError::None);
    CHECK(counter.calls > 1);
    CHECK(counter.bytes == baseline);

    const std::array<std::size_t, 2> failures{1, counter.calls};
    for (const std::size_t fail : failures) {
        FailingSink sink;
        sink.fail_on_call = fail;
        CHECK(write_items_with(source, sink) == nw::SnapshotError::IoError);
        CHECK_EQ(sink.calls, fail);
    }

    CHECK(write_items(source, error) == baseline);
    CHECK(error == nw::SnapshotError::None);
}

// H5: repeated ITEMS writes are byte-identical and parsing does not mutate the
// serialized state.
TEST(snapshot_v3_items_deterministic_repeated_round_trip) {
    nw::World source;
    CHECK(make_world(source, 16, 16));
    CHECK(clear_cells(source));
    nw::ItemId food{};
    nw::ItemId material{};
    CHECK(source.add_item(make_food(), 0, 0, food).ok());
    CHECK(source.add_item(make_material(), 1, 0, material).ok());
    nw::Item carried{};
    carried.value = make_food();
    carried.x = 2;
    carried.y = 2;
    set_active(source, 2, 1, carried, true);
    set_free(source, 3, 7);
    set_retired(source, 4);
    nw::WorldTestAccess::set_active_items(source, 3);

    nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
    const std::vector<std::uint8_t> first = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);
    const std::vector<std::uint8_t> second = write_items(source, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(first == second);

    nw::World parsed;
    CHECK(make_target(parsed));
    CHECK(parse_items(first, first.size(), parsed) ==
          nw::SnapshotError::None);
    const std::vector<std::uint8_t> rewritten = write_items(parsed, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK(rewritten == first);

    nw::World parsed_again;
    CHECK(make_target(parsed_again));
    CHECK(parse_items(rewritten, rewritten.size(), parsed_again) ==
          nw::SnapshotError::None);
    CHECK(write_items(parsed_again, error) == first);
    CHECK(error == nw::SnapshotError::None);
}

// H6: mixed Active / Free-with-history / Retired slots, maximum Active
// generation, many ground and carried items, dense and sparse placement.
TEST(snapshot_v3_items_generation_registry_stress) {
    nw::ItemValue food = make_food();
    nw::ItemValue material = make_material();

    {
        nw::World world;
        CHECK(make_world(world, 32, 32));
        CHECK(clear_cells(world));

        for (std::uint32_t slot = 0; slot < 32; ++slot) {
            nw::Item item{};
            item.value = (slot % 2 == 0) ? food : material;
            item.x = static_cast<int>(slot);
            item.y = 0;
            set_active(world, slot, slot + 1, item, false);
        }
        nw::Item max_generation{};
        max_generation.value = food;
        max_generation.x = 0;
        max_generation.y = 4;
        set_active(world, 32, 0xFFFFFFFEU, max_generation, false);
        for (std::uint32_t slot = 33; slot < 41; ++slot) {
            nw::Item carried{};
            carried.value = (slot % 2 == 0) ? food : material;
            carried.x = 10;
            carried.y = 10;
            set_active(world, slot, slot + 1, carried, true);
        }
        for (std::uint32_t slot = 41; slot < 51; ++slot) {
            set_free(world, slot, 100 + slot);
        }
        for (std::uint32_t slot = 51; slot < 56; ++slot) {
            set_retired(world, slot);
        }
        nw::WorldTestAccess::set_active_items(world, 41);

        nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
        const std::vector<std::uint8_t> bytes = write_items(world, error);
        CHECK(error == nw::SnapshotError::None);
        CHECK_EQ(read_u32(bytes, v3i::kActiveItemsOffset), 41U);

        nw::World parsed;
        CHECK(make_world(parsed, 32, 32));
        CHECK(clear_cells(parsed));
        CHECK(parse_items(bytes, bytes.size(), parsed) ==
              nw::SnapshotError::None);
        CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 41U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 1U);
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 32),
                 0xFFFFFFFEU);
        CHECK(nw::WorldTestAccess::item_carried(parsed, 40));
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 41), 0U);
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 41), 141U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 51), 2U);
        CHECK_EQ(nw::WorldTestAccess::item_generation(parsed, 51),
                 0xFFFFFFFFU);
        CHECK(write_items(parsed, error) == bytes);
        CHECK(error == nw::SnapshotError::None);
    }

    {
        nw::World world;
        CHECK(make_world(world, 32, 32));
        CHECK(clear_cells(world));

        std::uint32_t expected_active = 0;
        for (std::uint32_t i = 0; i < 32; ++i) {
            const std::uint32_t slot = i * 8;
            nw::Item item{};
            item.value = (i % 2 == 0) ? food : material;
            item.x = static_cast<int>(i);
            item.y = 1;
            set_active(world, slot, i + 1, item, false);
            set_free(world, slot + 1, 200 + i);
            set_retired(world, slot + 2);
            ++expected_active;
        }
        nw::WorldTestAccess::set_active_items(world, expected_active);

        nw::SnapshotError error = nw::SnapshotError::InvalidWorld;
        const std::vector<std::uint8_t> bytes = write_items(world, error);
        CHECK(error == nw::SnapshotError::None);
        CHECK_EQ(read_u32(bytes, v3i::kActiveItemsOffset), 32U);

        nw::World parsed;
        CHECK(make_world(parsed, 32, 32));
        CHECK(clear_cells(parsed));
        CHECK(parse_items(bytes, bytes.size(), parsed) ==
              nw::SnapshotError::None);
        CHECK_EQ(nw::WorldTestAccess::active_items(parsed), 32U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 0), 1U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 1), 0U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 2), 2U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 248), 1U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 249), 0U);
        CHECK_EQ(nw::WorldTestAccess::item_state(parsed, 250), 2U);
        CHECK(write_items(parsed, error) == bytes);
        CHECK(error == nw::SnapshotError::None);
    }
}
