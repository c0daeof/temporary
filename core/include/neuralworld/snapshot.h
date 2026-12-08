#ifndef NEURALWORLD_SNAPSHOT_H
#define NEURALWORLD_SNAPSHOT_H

#include <cstddef>
#include <cstdint>

namespace nw {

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

SnapshotError snapshot_measure(const SimulationSession& session,
                               std::uint64_t& out_size) noexcept;

SnapshotError snapshot_write(const SimulationSession& session,
                             SnapshotSink& sink) noexcept;

} // namespace nw

#endif // NEURALWORLD_SNAPSHOT_H
