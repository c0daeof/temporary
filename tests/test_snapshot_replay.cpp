#include "test_framework.h"

#include "snapshot_v2_layout.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include "neuralworld/neural_factory.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/snapshot.h"
#include "neuralworld/simulation_session.h"

namespace {

using nw::Config;
using nw::NetworkFactory;
using nw::OrganismId;
using nw::Physiology;
using nw::SimulationSession;
using nw::SimulationSessionConfig;
using nw::SnapshotError;
using nw::SnapshotReadResult;
using nw::SnapshotSource;

struct CaptureSink {
    std::vector<std::uint8_t> bytes;

    static bool write(void* context, const void* data,
                      std::size_t size) noexcept {
        auto* sink = static_cast<CaptureSink*>(context);
        const auto* source = static_cast<const std::uint8_t*>(data);
        try {
            sink->bytes.insert(sink->bytes.end(), source, source + size);
        } catch (...) {
            return false;
        }
        return true;
    }
};

struct VectorSource {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;

    static SnapshotReadResult read(void* context, void* data,
                                   std::size_t size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        if (size > source->bytes.size() - source->pos) {
            return SnapshotReadResult::EndOfStream;
        }
        std::memcpy(data, source->bytes.data() + source->pos, size);
        source->pos += size;
        return SnapshotReadResult::Ok;
    }

    static bool rewind(void* context) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        source->pos = 0;
        return true;
    }

    static bool size(void* context, std::uint64_t& out_size) noexcept {
        auto* source = static_cast<VectorSource*>(context);
        out_size = static_cast<std::uint64_t>(source->bytes.size());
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

SimulationSessionConfig make_session_config(std::uint64_t seed) {
    SimulationSessionConfig config{};
    config.config = make_config(256, 128, seed);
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
    physiology.age_ticks = 0;
    physiology.alive = true;
    return physiology;
}

bool create_session(std::uint64_t seed, SimulationSession& session) {
    return SimulationSession::create(make_session_config(seed), session).ok();
}

std::vector<std::uint8_t> snapshot_bytes(const SimulationSession& session) {
    CaptureSink sink;
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &CaptureSink::write;
    CHECK(nw::snapshot_write_v2(session, out) == SnapshotError::None);
    return sink.bytes;
}

bool restore_bytes(const std::vector<std::uint8_t>& bytes,
                   SimulationSession& target) {
    VectorSource source;
    source.bytes = bytes;
    SnapshotSource input{};
    input.context = &source;
    input.read = &VectorSource::read;
    input.rewind = &VectorSource::rewind;
    input.size = &VectorSource::size;
    return nw::snapshot_restore_v2(input, target) == SnapshotError::None;
}

bool run_ticks(SimulationSession& session, std::size_t count,
               std::vector<std::uint64_t>& hashes) {
    for (std::size_t i = 0; i < count; ++i) {
        if (!session.tick().ok()) {
            return false;
        }
        hashes.push_back(session.state_hash());
    }
    return true;
}

struct Divergence {
    bool equal = true;
    std::size_t first = 0;
};

Divergence compare_hashes(const std::vector<std::uint64_t>& a,
                          const std::vector<std::uint64_t>& b) {
    const std::size_t limit = a.size() < b.size() ? a.size() : b.size();
    for (std::size_t i = 0; i < limit; ++i) {
        if (a[i] != b[i]) {
            return Divergence{false, i};
        }
    }
    if (a.size() != b.size()) {
        return Divergence{false, limit};
    }
    return Divergence{true, 0};
}

void report_divergence(const char* scenario,
                       const std::vector<std::uint64_t>& a,
                       const std::vector<std::uint64_t>& b) {
    const Divergence divergence = compare_hashes(a, b);
    if (!divergence.equal) {
        std::fprintf(stderr,
                     "%s: first divergent hash index %zu (0-based after tick)\n",
                     scenario, divergence.first);
    }
}

void expect_equal_sequences(const char* scenario,
                            const std::vector<std::uint64_t>& a,
                            const std::vector<std::uint64_t>& b) {
    report_divergence(scenario, a, b);
    CHECK_EQ(a.size(), b.size());
    CHECK(compare_hashes(a, b).equal);
}

void expect_divergence_at(const char* scenario,
                          const std::vector<std::uint64_t>& a,
                          const std::vector<std::uint64_t>& b,
                          std::size_t expected_first) {
    const Divergence divergence = compare_hashes(a, b);
    if (divergence.equal) {
        std::fprintf(stderr, "%s: expected divergence but hashes match\n",
                     scenario);
    } else {
        std::fprintf(stderr,
                     "%s: first divergent hash index %zu (0-based after tick)\n",
                     scenario, divergence.first);
    }
    CHECK(!divergence.equal);
    CHECK_EQ(divergence.first, expected_first);
}

} // namespace

TEST(snapshot_replay_continue_after_tick_n) {
    SimulationSession source;
    CHECK(create_session(11, source));
    OrganismId first{};
    OrganismId second{};
    CHECK(source.spawn_in_cave(make_physiology(), first).ok());
    CHECK(source.spawn_in_cave(make_physiology(), second).ok());
    std::vector<std::uint64_t> ignored;
    CHECK(run_ticks(source, 3, ignored));

    const auto snapshot = snapshot_bytes(source);
    SimulationSession restored;
    CHECK(create_session(900, restored));
    CHECK(restore_bytes(snapshot, restored));
    CHECK_EQ(restored.state_hash(), source.state_hash());

    std::vector<std::uint64_t> source_hashes;
    std::vector<std::uint64_t> restored_hashes;
    CHECK(run_ticks(source, 7, source_hashes));
    CHECK(run_ticks(restored, 7, restored_hashes));
    expect_equal_sequences("continue-after-tick-n", source_hashes,
                           restored_hashes);
}

TEST(snapshot_replay_tick_zero) {
    SimulationSession source;
    SimulationSession target;
    CHECK(create_session(22, source));
    CHECK(create_session(22, target));
    OrganismId first{};
    OrganismId second{};
    CHECK(source.spawn_in_cave(make_physiology(), first).ok());
    CHECK(source.spawn_in_cave(make_physiology(), second).ok());

    const auto snapshot = snapshot_bytes(source);
    CHECK(restore_bytes(snapshot, target));
    CHECK_EQ(target.state_hash(), source.state_hash());

    std::vector<std::uint64_t> source_hashes;
    std::vector<std::uint64_t> target_hashes;
    CHECK(run_ticks(source, 8, source_hashes));
    CHECK(run_ticks(target, 8, target_hashes));
    expect_equal_sequences("tick-zero", source_hashes, target_hashes);
}

TEST(snapshot_replay_same_events_after_restore) {
    SimulationSession source;
    SimulationSession target;
    CHECK(create_session(33, source));
    CHECK(create_session(33, target));
    OrganismId first{};
    OrganismId second{};
    CHECK(source.spawn_in_cave(make_physiology(), first).ok());
    CHECK(source.spawn_in_cave(make_physiology(), second).ok());

    std::vector<std::uint64_t> ignored;
    CHECK(run_ticks(source, 2, ignored));
    const auto snapshot = snapshot_bytes(source);
    CHECK(restore_bytes(snapshot, target));
    CHECK_EQ(target.state_hash(), source.state_hash());

    std::vector<std::uint64_t> source_hashes;
    std::vector<std::uint64_t> target_hashes;
    auto run_events = [](SimulationSession& session, OrganismId remove_id,
                         std::vector<std::uint64_t>& hashes) {
        CHECK(session.remove_organism(remove_id).ok());
        CHECK(run_ticks(session, 2, hashes));
        OrganismId added{};
        CHECK(session.spawn_in_cave(make_physiology(), added).ok());
        CHECK(run_ticks(session, 3, hashes));
    };
    run_events(source, first, source_hashes);
    run_events(target, first, target_hashes);
    expect_equal_sequences("same-events-after-restore", source_hashes,
                           target_hashes);
}

TEST(snapshot_replay_event_order_diverges_with_diagnostic) {
    auto run_order = [](bool remove_before_second_spawn) {
        SimulationSession session;
        CHECK(create_session(44, session));
        OrganismId first{};
        CHECK(session.spawn_in_cave(make_physiology(), first).ok());
        OrganismId second{};
        if (remove_before_second_spawn) {
            CHECK(session.remove_organism(first).ok());
            CHECK(session.spawn_in_cave(make_physiology(), second).ok());
        } else {
            CHECK(session.spawn_in_cave(make_physiology(), second).ok());
            CHECK(session.remove_organism(first).ok());
        }
        std::vector<std::uint64_t> hashes;
        CHECK(run_ticks(session, 4, hashes));
        return hashes;
    };

    const auto remove_then_spawn = run_order(true);
    const auto spawn_then_remove = run_order(false);
    expect_divergence_at("event-order", remove_then_spawn, spawn_then_remove,
                         0);
}

TEST(snapshot_replay_event_boundary_diverges_with_diagnostic) {
    auto run_boundary = [](std::size_t remove_after_ticks) {
        SimulationSession session;
        CHECK(create_session(55, session));
        OrganismId id{};
        CHECK(session.spawn_in_cave(make_physiology(), id).ok());
        std::vector<std::uint64_t> hashes;
        CHECK(run_ticks(session, remove_after_ticks, hashes));
        CHECK(session.remove_organism(id).ok());
        CHECK(run_ticks(session, 5 - remove_after_ticks, hashes));
        return hashes;
    };

    const auto remove_after_two = run_boundary(2);
    const auto remove_after_three = run_boundary(3);
    expect_divergence_at("event-boundary", remove_after_two,
                         remove_after_three, 2);
}
