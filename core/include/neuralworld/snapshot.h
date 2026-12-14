#ifndef NEURALWORLD_SNAPSHOT_H
#define NEURALWORLD_SNAPSHOT_H

#include <cstddef>
#include <cstdint>

namespace nw {

// Current on-disk format written by snapshot_write and accepted by
// snapshot_validate/snapshot_restore. Snapshot v1 is not supported.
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

SnapshotError snapshot_measure(const SimulationSession& session,
                               std::uint64_t& out_size) noexcept;

SnapshotError snapshot_write(const SimulationSession& session,
                             SnapshotSink& sink) noexcept;

SnapshotError snapshot_validate(SnapshotSource& source,
                                SnapshotInfo& out_info) noexcept;

SnapshotError snapshot_restore(SnapshotSource& source,
                               SimulationSession& out_session) noexcept;

// Historical Snapshot v2 regression/test helpers. The current public v3 reader
// (snapshot_validate) rejects v2. These functions keep the frozen v2 reader and
// size calculation available for historical layout tests; they are not a v2->v3
// migration path and do not alter v2 binary layout.
SnapshotError snapshot_validate_v2(SnapshotSource& source,
                                   SnapshotInfo& out_info) noexcept;
SnapshotError snapshot_measure_v2(const SimulationSession& session,
                                  std::uint64_t& out_size) noexcept;
SnapshotError snapshot_restore_v2(SnapshotSource& source,
                                 SimulationSession& out_session) noexcept;

} // namespace nw

#endif // NEURALWORLD_SNAPSHOT_H
