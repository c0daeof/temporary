#include "test_framework.h"

#include <array>
#include <cstdint>
#include <vector>

#include "neuralworld/crc32.h"
#include "neuralworld/snapshot.h"
#include "neuralworld/simulation_session.h"

namespace {

constexpr std::uint32_t kCells = 32U * 32U;
constexpr std::uint32_t kMagic = 0x3353574EU;
constexpr std::uint32_t kFooterMagic = 0x3346574EU;
constexpr std::uint16_t kVersion = 3;
constexpr std::uint16_t kHeaderSize = 128;
constexpr std::uint16_t kDirectoryEntrySize = 28;
constexpr std::uint16_t kSectionCount = 5;
constexpr std::uint32_t kWorldFixed = 1364;
constexpr std::uint32_t kItemsSize = 9732;
constexpr std::uint32_t kPlantsSize = 2692;
constexpr std::uint32_t kSimulationSize = 3104;
constexpr std::uint32_t kControllerSize = 148384;
constexpr std::uint64_t kFixedSize = 165552;
constexpr std::uint16_t kWorldId = 0x4F57;
constexpr std::uint16_t kItemsId = 0x5449;
constexpr std::uint16_t kPlantsId = 0x4C50;
constexpr std::uint16_t kSimulationId = 0x4953;
constexpr std::uint16_t kControllerId = 0x4F43;

void put_u16(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}

void put_u32(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

void put_u64(std::vector<std::uint8_t>& bytes, std::size_t offset,
             std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) {
        bytes[offset + static_cast<std::size_t>(shift / 8)] =
            static_cast<std::uint8_t>((value >> shift) & 0xFFU);
    }
}

std::uint32_t crc_of(const std::vector<std::uint8_t>& bytes,
                     std::size_t offset, std::size_t size) {
    nw::Crc32IsoHdlc crc;
    crc.update_bytes(bytes.data() + offset, size);
    return crc.value();
}

void fix_footer(std::vector<std::uint8_t>& bytes) {
    const std::size_t footer = bytes.size() - 8;
    put_u32(bytes, footer, kFooterMagic);
    put_u32(bytes, footer + 4, crc_of(bytes, 0, footer));
}

std::vector<std::uint8_t> make_v3_container() {
    const std::uint64_t total = kFixedSize + kCells;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(total), 0);
    const std::size_t directory_size = kSectionCount * kDirectoryEntrySize;
    const std::size_t header_end = kHeaderSize + directory_size;
    const std::size_t footer = static_cast<std::size_t>(total) - 8;
    put_u32(bytes, 0, kMagic);
    put_u16(bytes, 4, kVersion);
    put_u16(bytes, 6, kHeaderSize);
    put_u32(bytes, 8, 0);
    put_u64(bytes, 12, total);
    put_u16(bytes, 20, kSectionCount);
    put_u16(bytes, 22, 0);
    put_u64(bytes, 24, kHeaderSize);
    put_u64(bytes, 32, directory_size);
    put_u32(bytes, 40, 3);
    put_u32(bytes, 44, 3);
    put_u16(bytes, 48, 0);
    bytes[50] = 0;
    bytes[51] = 0;
    put_u64(bytes, 52, 7);
    put_u64(bytes, 60, 7);
    put_u64(bytes, 68, 0);
    put_u64(bytes, 76, 0x1111);
    put_u64(bytes, 84, 0x2222);
    put_u64(bytes, 92, 0x3333);
    put_u32(bytes, 100, 32);
    put_u32(bytes, 104, 32);
    put_u32(bytes, 108, kCells);
    const std::array<std::uint16_t, kSectionCount> ids{
        kWorldId, kItemsId, kPlantsId, kSimulationId, kControllerId};
    const std::array<std::uint64_t, kSectionCount> sizes{
        static_cast<std::uint64_t>(kWorldFixed) + kCells, kItemsSize,
        kPlantsSize, kSimulationSize, kControllerSize};
    std::size_t offset = header_end;
    for (std::uint16_t i = 0; i < kSectionCount; ++i) {
        const std::size_t entry = static_cast<std::size_t>(kHeaderSize) +
                                   static_cast<std::size_t>(i) *
                                       kDirectoryEntrySize;
        put_u16(bytes, entry, ids[i]);
        put_u16(bytes, entry + 2, 0);
        put_u64(bytes, entry + 4, offset);
        put_u64(bytes, entry + 12, sizes[i]);
        put_u32(bytes, entry + 20,
                crc_of(bytes, offset, static_cast<std::size_t>(sizes[i])));
        put_u32(bytes, entry + 24, 0);
        offset += static_cast<std::size_t>(sizes[i]);
    }
    CHECK_EQ(offset, footer);
    put_u32(bytes, 124, crc_of(bytes, 0, kHeaderSize - 4));
    fix_footer(bytes);
    return bytes;
}

struct VectorSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;
    std::size_t reported_size = 0;

    static nw::SnapshotReadResult read(void* context, void* data,
                                       std::size_t size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        const std::size_t total = source->reported_size == 0
                                      ? source->bytes.size()
                                      : source->reported_size;
        if (source->pos > total || size > total - source->pos ||
            source->pos > source->bytes.size() ||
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
        static_cast<VectorSource*>(context)->pos = 0;
        return true;
    }
    static bool size(void* context, std::uint64_t& out_size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        out_size = source->reported_size == 0
                       ? static_cast<std::uint64_t>(source->bytes.size())
                       : static_cast<std::uint64_t>(source->reported_size);
        return true;
    }
};

nw::SnapshotError validate(std::vector<std::uint8_t> bytes,
                           nw::SnapshotInfo* out = nullptr) {
    VectorSource source;
    source.bytes = std::move(bytes);
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    nw::SnapshotInfo info{};
    return nw::snapshot_validate(input, out != nullptr ? *out : info);
}

nw::Config make_config(std::uint32_t width, std::uint32_t height) {
    nw::Config config{};
    config.world_width = width;
    config.world_height = height;
    config.seed = 1;
    return config;
}

} // namespace

TEST(snapshot_v3_container_accepts_nws3_and_rejects_v2) {
    nw::SnapshotInfo info{};
    CHECK(validate(make_v3_container(), &info) == nw::SnapshotError::None);
    CHECK_EQ(info.format_version, 3U);
    CHECK_EQ(info.input_schema_version, 3U);
    CHECK_EQ(info.output_schema_version, 3U);
    CHECK_EQ(info.world_width, 32U);
    CHECK_EQ(info.world_height, 32U);
    CHECK_EQ(info.cell_count, kCells);

    std::vector<std::uint8_t> v2(128, 0);
    put_u32(v2, 0, 0x3253574EU);
    put_u16(v2, 4, 2);
    put_u16(v2, 6, 128);
    CHECK(validate(std::move(v2)) == nw::SnapshotError::UnsupportedVersion);
}

TEST(snapshot_v3_container_header_errors) {
    auto bad_magic = make_v3_container();
    put_u32(bad_magic, 0, 0x12345678U);
    CHECK(validate(std::move(bad_magic)) == nw::SnapshotError::InvalidMagic);

    auto bad_version = make_v3_container();
    put_u16(bad_version, 4, 2);
    CHECK(validate(std::move(bad_version)) ==
          nw::SnapshotError::UnsupportedVersion);

    auto bad_flags = make_v3_container();
    put_u32(bad_flags, 8, 1);
    put_u32(bad_flags, 124, crc_of(bad_flags, 0, 124));
    CHECK(validate(std::move(bad_flags)) == nw::SnapshotError::SchemaMismatch);

    auto bad_crc = make_v3_container();
    bad_crc[124] ^= 0x5AU;
    CHECK(validate(std::move(bad_crc)) == nw::SnapshotError::BadChecksum);

    auto truncated = make_v3_container();
    truncated.resize(64);
    CHECK(validate(std::move(truncated)) == nw::SnapshotError::Truncated);
}

TEST(snapshot_v3_directory_errors) {
    auto missing = make_v3_container();
    put_u16(missing, 20, 4);
    CHECK(validate(std::move(missing)) == nw::SnapshotError::SchemaMismatch);

    auto unknown = make_v3_container();
    put_u16(unknown, 128, 0x1234);
    fix_footer(unknown);
    CHECK(validate(std::move(unknown)) == nw::SnapshotError::SchemaMismatch);

    auto flags = make_v3_container();
    put_u16(flags, 130, 1);
    fix_footer(flags);
    CHECK(validate(std::move(flags)) == nw::SnapshotError::SchemaMismatch);

    auto duplicate = make_v3_container();
    put_u16(duplicate, 128 + 28, kWorldId);
    fix_footer(duplicate);
    CHECK(validate(std::move(duplicate)) == nw::SnapshotError::SchemaMismatch);

    auto offset = make_v3_container();
    put_u64(offset, 128 + 28 + 4, 999);
    fix_footer(offset);
    CHECK(validate(std::move(offset)) == nw::SnapshotError::SchemaMismatch);

    auto size = make_v3_container();
    put_u64(size, 128 + 28 + 12, 1);
    fix_footer(size);
    CHECK(validate(std::move(size)) == nw::SnapshotError::SchemaMismatch);

    auto overlap = make_v3_container();
    put_u64(overlap, 128 + 28 + 4, 268);
    fix_footer(overlap);
    CHECK(validate(std::move(overlap)) == nw::SnapshotError::SchemaMismatch);
}

TEST(snapshot_v3_footer_and_section_crc_errors) {
    auto footer = make_v3_container();
    footer[footer.size() - 8] ^= 0x5AU;
    CHECK(validate(std::move(footer)) == nw::SnapshotError::BadChecksum);

    auto footer_crc = make_v3_container();
    footer_crc[footer_crc.size() - 4] ^= 0x5AU;
    CHECK(validate(std::move(footer_crc)) == nw::SnapshotError::BadChecksum);

    auto section = make_v3_container();
    section[268] ^= 0x5AU;
    fix_footer(section);
    CHECK(validate(std::move(section)) == nw::SnapshotError::BadChecksum);

    auto directory_crc = make_v3_container();
    put_u32(directory_crc, 128 + 20, 0);
    fix_footer(directory_crc);
    CHECK(validate(std::move(directory_crc)) == nw::SnapshotError::BadChecksum);
}

TEST(snapshot_v3_measure_formula_and_limits) {
    nw::SimulationSessionConfig config{};
    config.config = make_config(32, 32);
    config.factory = nw::NetworkFactory{};
    nw::SimulationSession session;
    CHECK(nw::SimulationSession::create(config, session).ok());
    std::uint64_t size = 0;
    CHECK(nw::snapshot_measure(session, size) == nw::SnapshotError::None);
    CHECK_EQ(size, 165552ULL + kCells);

    nw::SimulationSession empty;
    std::uint64_t untouched = 77;
    CHECK(nw::snapshot_measure(empty, untouched) ==
          nw::SnapshotError::InvalidSession);
    CHECK_EQ(untouched, 77ULL);

    nw::SimulationSessionConfig max_config{};
    max_config.config = make_config(1024, 1024);
    max_config.factory = nw::NetworkFactory{};
    nw::SimulationSession max_session;
    CHECK(nw::SimulationSession::create(max_config, max_session).ok());
    CHECK(nw::snapshot_measure(max_session, size) == nw::SnapshotError::None);
    CHECK_EQ(size, 165552ULL + 1048576ULL);
}

TEST(snapshot_v3_public_restore_rejects_v2_and_v3_in_this_subphase) {
    nw::SimulationSessionConfig config{};
    config.config = make_config(32, 32);
    config.factory = nw::NetworkFactory{};
    nw::SimulationSession target;
    CHECK(nw::SimulationSession::create(config, target).ok());

    auto v2 = std::vector<std::uint8_t>(128, 0);
    put_u32(v2, 0, 0x3253574EU);
    put_u16(v2, 4, 2);
    put_u16(v2, 6, 128);
    VectorSource v2_source;
    v2_source.bytes = std::move(v2);
    nw::SnapshotSource v2_input{};
    v2_input.context = &v2_source;
    v2_input.read = &VectorSource::read;
    v2_input.rewind = &VectorSource::rewind;
    v2_input.size = &VectorSource::size;
    CHECK(nw::snapshot_restore(v2_input, target) ==
          nw::SnapshotError::UnsupportedVersion);

    VectorSource v3_source;
    v3_source.bytes = make_v3_container();
    nw::SnapshotSource v3_input{};
    v3_input.context = &v3_source;
    v3_input.read = &VectorSource::read;
    v3_input.rewind = &VectorSource::rewind;
    v3_input.size = &VectorSource::size;
    CHECK(nw::snapshot_restore(v3_input, target) ==
          nw::SnapshotError::UnsupportedVersion);
}

TEST(snapshot_v3_header_reserved_and_extra_bytes) {
    auto reserved = make_v3_container();
    reserved[51] = 1;
    put_u32(reserved, 124, crc_of(reserved, 0, 124));
    CHECK(validate(std::move(reserved)) == nw::SnapshotError::SchemaMismatch);

    auto extra = make_v3_container();
    extra.push_back(0xAAU);
    CHECK(validate(std::move(extra)) ==
          nw::SnapshotError::SourceSizeMismatch);
}
