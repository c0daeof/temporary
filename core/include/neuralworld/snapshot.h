#ifndef NEURALWORLD_SNAPSHOT_H
#define NEURALWORLD_SNAPSHOT_H

#include <cstddef>
#include <cstdint>

namespace nw {

// Current supported reader/container format is NWS3 (format 3). NWS3 payload
// writing and restore are not implemented in Phase 1.2.4.1. The only production
// writer currently available is the historical NWS2 writer.
inline constexpr std::uint16_t kCurrentSnapshotFormatVersion = 3;

class SimulationSession;

enum class SnapshotError : std::uint8_t {
    None = 0,
    InvalidArgument,
    InvalidSession,
    IoError,
    InvalidMagic,
    UnsupportedVersion,
    UnsupportedFactory,
    Truncated,
    BadChecksum,
    SchemaMismatch,
    InvalidWorld,
    InvalidOrganism,
    InvalidFlora,
    InvalidNetwork,
    InvalidBinding,
    TargetMismatch,
    SourceChanged,
    HashMismatch,
    InvalidSource,
    SourceSizeMismatch,
    SourceNotSeekable,
};

struct SnapshotSink {
    void* context = nullptr;
    bool (*write)(void* context, const void* data,
                  std::size_t size) noexcept = nullptr;
};

enum class SnapshotReadResult : std::uint8_t {
    Ok = 0,
    EndOfStream = 1,
    IoError = 2,
};

struct SnapshotSource {
    void* context = nullptr;
    SnapshotReadResult (*read)(void* context, void* data,
                               std::size_t size) noexcept = nullptr;
    bool (*rewind)(void* context) noexcept = nullptr;
    bool (*size)(void* context, std::uint64_t& out_size) noexcept = nullptr;
};

struct SnapshotInfo {
    std::uint16_t format_version = kCurrentSnapshotFormatVersion;
    std::uint16_t factory_kind = 0;
    std::uint16_t reserved = 0;
    std::uint32_t input_schema_version = 3;
    std::uint32_t output_schema_version = 3;
    std::uint32_t world_width = 0;
    std::uint32_t world_height = 0;
    std::uint32_t cell_count = 0;
    std::uint64_t factory_seed = 0;
    std::uint64_t config_seed = 0;
    std::uint64_t tick_count = 0;
    std::uint64_t simulation_hash = 0;
    std::uint64_t controller_hash = 0;
    std::uint64_t state_hash = 0;
};

// Measure the complete future NWS3 container size. Payload writing is not
// implemented in this subphase.
SnapshotError snapshot_measure_v3(const SimulationSession& session,
                                  std::uint64_t& out_size) noexcept;

// Validate the complete NWS3 container (header, directory, footer and CRCs).
// Payload section parsing/restore is not implemented in this subphase.
SnapshotError snapshot_validate_v3(SnapshotSource& source,
                                   SnapshotInfo& out_info) noexcept;

// Historical NWS2 writer retained for regression tests and compatibility.
// NWS2 is rejected by the current NWS3 reader.
SnapshotError snapshot_write_v2(const SimulationSession& session,
                                SnapshotSink& sink) noexcept;

} // namespace nw

#endif // NEURALWORLD_SNAPSHOT_H
