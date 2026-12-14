#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_CONTROLLER_SUPPORT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_CONTROLLER_SUPPORT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "neuralworld/crc32.h"
#include "neuralworld/neural_controller.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neural_controller_test_access.h"
#include "neural_network_test_access.h"
#include "simulation_session_test_access.h"
#include "snapshot_v3_controller_layout.h"
#include "snapshot_v3_test_support.h"

namespace nw::test::snapshot_v3_controller_support {

namespace sup = nw::test::snapshot_v3_support;

inline constexpr std::uint16_t kWorldId = 0x4F57;
inline constexpr std::uint16_t kItemsId = 0x5449;
inline constexpr std::uint16_t kPlantsId = 0x4C50;
inline constexpr std::uint16_t kSimulationId = 0x4953;
inline constexpr std::uint16_t kControllerId = 0x4F43;
inline constexpr std::uint16_t kFungiId = 0x5546;
inline constexpr std::uint32_t kMagicV3 = 0x3353574EU;
inline constexpr std::uint32_t kFooterMagicV3 = 0x3346574EU;
inline constexpr std::size_t kHeaderSize = 128;
inline constexpr std::size_t kDirectoryEntrySize = 28;
inline constexpr std::size_t kFooterSize = 8;

inline std::uint16_t cget_u16(const std::vector<std::uint8_t>& b,
                              std::size_t o) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(b[o]) |
        (static_cast<std::uint16_t>(b[o + 1]) << 8));
}

inline std::uint32_t cget_u32(const std::vector<std::uint8_t>& b,
                              std::size_t o) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(b[o + static_cast<std::size_t>(i)])
             << (8 * i);
    }
    return v;
}

inline std::uint64_t cget_u64(const std::vector<std::uint8_t>& b,
                              std::size_t o) {
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(b[o + static_cast<std::size_t>(i)])
             << (8 * i);
    }
    return v;
}

inline void cput_u16(std::vector<std::uint8_t>& b, std::size_t o,
                     std::uint16_t v) {
    b[o] = static_cast<std::uint8_t>(v & 0xFFU);
    b[o + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFFU);
}

inline void cput_u32(std::vector<std::uint8_t>& b, std::size_t o,
                     std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        b[o + static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFU);
    }
}

inline void cput_u64(std::vector<std::uint8_t>& b, std::size_t o,
                     std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        b[o + static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFU);
    }
}

inline bool create_session(nw::SimulationSession& session,
                           std::uint32_t width = 16,
                           std::uint32_t height = 16,
                           std::uint64_t seed = 7,
                           nw::NetworkFactoryFn factory =
                               &nw::build_default_network) {
    nw::SimulationSessionConfig config{};
    config.config = sup::make_config(width, height, seed);
    config.factory.build = factory;
    return nw::SimulationSession::create(config, session).ok();
}

inline nw::SnapshotError write_controller_to(
    const nw::NeuralController& controller, sup::CaptureSink& sink) {
    nw::SnapshotSink out{};
    out.context = &sink;
    out.write = &sup::CaptureSink::write;
    return nw::snapshot_v3_internal::write_controller_section_v3(controller,
                                                                 out);
}

inline std::vector<std::uint8_t> write_controller(
    const nw::NeuralController& controller, nw::SnapshotError& error) {
    sup::CaptureSink sink;
    error = write_controller_to(controller, sink);
    return sink.bytes;
}

inline nw::SnapshotError parse_controller(
    const std::vector<std::uint8_t>& bytes, std::uint16_t factory_kind,
    std::uint64_t factory_seed, nw::NeuralController& out) {
    sup::VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &sup::VectorSource::read;
    input.rewind = &sup::VectorSource::rewind;
    input.size = &sup::VectorSource::size;
    return nw::snapshot_v3_internal::parse_controller_section_v3(
        input, bytes.size(), factory_kind, factory_seed, out);
}

inline nw::SnapshotError write_full(const nw::SimulationSession& session,
                                    std::vector<std::uint8_t>& out) {
    sup::CaptureSink sink;
    nw::SnapshotSink sink_api{};
    sink_api.context = &sink;
    sink_api.write = &sup::CaptureSink::write;
    const nw::SnapshotError error =
        nw::snapshot_v3_internal::write_full_v3_container(session, sink_api);
    if (error == nw::SnapshotError::None) {
        out = sink.bytes;
    }
    return error;
}

inline nw::SnapshotError parse_full(const std::vector<std::uint8_t>& bytes,
                                    nw::SimulationSession& out) {
    sup::VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &sup::VectorSource::read;
    input.rewind = &sup::VectorSource::rewind;
    input.size = &sup::VectorSource::size;
    return nw::snapshot_v3_internal::restore_full_v3(input, out);
}

inline nw::SnapshotError parse_full_source(nw::SnapshotSource& input,
                                           nw::SimulationSession& out) {
    return nw::snapshot_v3_internal::restore_full_v3(input, out);
}

inline bool capture_sections(const nw::SimulationSession& session,
                             std::vector<std::vector<std::uint8_t>>& out) {
    const nw::Simulation& simulation = session.simulation();
    const nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    out.clear();
    {
        sup::CaptureSink sink;
        nw::SnapshotSink api{};
        api.context = &sink;
        api.write = &sup::CaptureSink::write;
        if (nw::snapshot_v3_internal::write_world_section_v3(
                simulation.world(), api) != nw::SnapshotError::None) {
            return false;
        }
        out.push_back(sink.bytes);
    }
    {
        sup::CaptureSink sink;
        nw::SnapshotSink api{};
        api.context = &sink;
        api.write = &sup::CaptureSink::write;
        if (nw::snapshot_v3_internal::write_items_section_v3(
                simulation.world(), api) != nw::SnapshotError::None) {
            return false;
        }
        out.push_back(sink.bytes);
    }
    {
        sup::CaptureSink sink;
        nw::SnapshotSink api{};
        api.context = &sink;
        api.write = &sup::CaptureSink::write;
        if (nw::snapshot_v3_internal::write_plants_section_v3(
                simulation, api) != nw::SnapshotError::None) {
            return false;
        }
        out.push_back(sink.bytes);
    }
    {
        sup::CaptureSink sink;
        nw::SnapshotSink api{};
        api.context = &sink;
        api.write = &sup::CaptureSink::write;
        if (nw::snapshot_v3_internal::write_simulation_section_v3(
                simulation, api) != nw::SnapshotError::None) {
            return false;
        }
        out.push_back(sink.bytes);
    }
    {
        sup::CaptureSink sink;
        nw::SnapshotSink api{};
        api.context = &sink;
        api.write = &sup::CaptureSink::write;
        if (nw::snapshot_v3_internal::write_controller_section_v3(
                controller, api) != nw::SnapshotError::None) {
            return false;
        }
        out.push_back(sink.bytes);
    }
    return true;
}

inline std::uint8_t factory_kind(const nw::NeuralController& controller) {
    const nw::NetworkFactoryFn build =
        nw::NeuralControllerTestAccess::factory(controller).build;
    if (build == &nw::build_default_network) {
        return 0U;
    }
    if (build == &nw::build_default_network_schema2) {
        return 1U;
    }
    return 0xFFU;
}

inline bool build_container(const nw::SimulationSession& session,
                            bool with_fungi, std::vector<std::uint8_t>& out) {
    std::vector<std::vector<std::uint8_t>> payloads;
    if (!capture_sections(session, payloads)) {
        return false;
    }
    std::vector<std::uint16_t> ids{kWorldId, kItemsId, kPlantsId,
                                   kSimulationId, kControllerId};
    if (with_fungi) {
        ids.push_back(kFungiId);
        payloads.push_back(std::vector<std::uint8_t>(4612, 0));
    }
    const nw::Simulation& simulation = session.simulation();
    const nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    const nw::Config& config =
        nw::SimulationSessionTestAccess::config(session);
    const std::uint16_t count = static_cast<std::uint16_t>(ids.size());
    const std::size_t directory_size = count * kDirectoryEntrySize;
    const std::size_t header_end = kHeaderSize + directory_size;
    std::size_t payload_size = 0;
    for (const auto& payload : payloads) {
        payload_size += payload.size();
    }
    const std::size_t total = header_end + payload_size + kFooterSize;
    out.assign(total, 0);

    cput_u32(out, 0, kMagicV3);
    cput_u16(out, 4, 3);
    cput_u16(out, 6, static_cast<std::uint16_t>(kHeaderSize));
    cput_u32(out, 8, 0);
    cput_u64(out, 12, total);
    cput_u16(out, 20, count);
    cput_u16(out, 22, 0);
    cput_u64(out, 24, kHeaderSize);
    cput_u64(out, 32, directory_size);
    cput_u32(out, 40, 3);
    cput_u32(out, 44, 3);
    cput_u16(out, 48, factory_kind(controller));
    out[50] = static_cast<std::uint8_t>(config.log_level);
    out[51] = 0;
    cput_u64(out, 52,
             nw::NeuralControllerTestAccess::factory(controller).seed);
    cput_u64(out, 60, simulation.seed());
    cput_u64(out, 68, simulation.tick_count());
    cput_u64(out, 76, nw::snapshot_v3_internal::simulation_state_hash_v3(
                          simulation));
    cput_u64(out, 84, nw::snapshot_v3_internal::controller_state_hash_v3(
                          controller));
    cput_u64(out, 92, nw::snapshot_v3_internal::session_state_hash_v3(
                          session));
    cput_u32(out, 100, simulation.world().width());
    cput_u32(out, 104, simulation.world().height());
    cput_u32(out, 108,
             static_cast<std::uint32_t>(simulation.world().cell_count()));

    std::size_t offset = header_end;
    for (std::uint16_t i = 0; i < count; ++i) {
        const std::size_t entry =
            kHeaderSize + static_cast<std::size_t>(i) * kDirectoryEntrySize;
        nw::Crc32IsoHdlc crc;
        crc.update_bytes(payloads[i].data(), payloads[i].size());
        cput_u16(out, entry, ids[i]);
        cput_u16(out, entry + 2, 0);
        cput_u64(out, entry + 4, offset);
        cput_u64(out, entry + 12, payloads[i].size());
        cput_u32(out, entry + 20, crc.value());
        cput_u32(out, entry + 24, 0);
        for (std::size_t j = 0; j < payloads[i].size(); ++j) {
            out[offset + j] = payloads[i][j];
        }
        offset += payloads[i].size();
    }

    nw::Crc32IsoHdlc header_crc;
    header_crc.update_bytes(out.data(), kHeaderSize - 4);
    cput_u32(out, 124, header_crc.value());
    nw::Crc32IsoHdlc full_crc;
    full_crc.update_bytes(out.data(), total - kFooterSize);
    cput_u32(out, total - kFooterSize, kFooterMagicV3);
    cput_u32(out, total - 4, full_crc.value());
    return true;
}

// Recompute directory CRCs, header CRC and footer magic/CRC after a test
// mutation, keeping the container structurally valid.
inline bool fix_container_crcs(std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < kHeaderSize + kFooterSize) {
        return false;
    }
    const std::uint16_t count = cget_u16(bytes, 20);
    const std::size_t directory_size =
        static_cast<std::size_t>(cget_u64(bytes, 32));
    if (bytes.size() < kHeaderSize + directory_size + kFooterSize) {
        return false;
    }
    for (std::uint16_t i = 0; i < count; ++i) {
        const std::size_t entry =
            kHeaderSize + static_cast<std::size_t>(i) * kDirectoryEntrySize;
        const std::size_t offset =
            static_cast<std::size_t>(cget_u64(bytes, entry + 4));
        const std::size_t size =
            static_cast<std::size_t>(cget_u64(bytes, entry + 12));
        if (offset + size > bytes.size() - kFooterSize) {
            return false;
        }
        nw::Crc32IsoHdlc crc;
        crc.update_bytes(bytes.data() + offset, size);
        cput_u32(bytes, entry + 20, crc.value());
    }
    nw::Crc32IsoHdlc header_crc;
    header_crc.update_bytes(bytes.data(), kHeaderSize - 4);
    cput_u32(bytes, 124, header_crc.value());
    const std::size_t total = bytes.size();
    nw::Crc32IsoHdlc full_crc;
    full_crc.update_bytes(bytes.data(), total - kFooterSize);
    cput_u32(bytes, total - kFooterSize, kFooterMagicV3);
    cput_u32(bytes, total - 4, full_crc.value());
    return true;
}

inline bool neuron_equal(const nw::Neuron& a, const nw::Neuron& b) {
    return a.id.slot == b.id.slot &&
           a.id.generation == b.id.generation &&
           a.bias_q8_8 == b.bias_q8_8 &&
           a.output_q8_8 == b.output_q8_8 && a.kind == b.kind &&
           a.activation == b.activation && a.channel == b.channel &&
           a.flags == b.flags;
}

inline bool synapse_equal(const nw::Synapse& a, const nw::Synapse& b) {
    return a.id.slot == b.id.slot &&
           a.id.generation == b.id.generation &&
           a.from.slot == b.from.slot &&
           a.from.generation == b.from.generation &&
           a.to.slot == b.to.slot && a.to.generation == b.to.generation &&
           a.weight_q8_8 == b.weight_q8_8 && a.flags == b.flags &&
           a.reserved == b.reserved;
}

inline bool network_equal(const nw::Network& a, const nw::Network& b) {
    if (a.active_neuron_count() != b.active_neuron_count() ||
        a.active_synapse_count() != b.active_synapse_count() ||
        nw::NetworkTestAccess::topology_revision(a) !=
            nw::NetworkTestAccess::topology_revision(b) ||
        a.input_schema_version() != b.input_schema_version() ||
        a.output_schema_version() != b.output_schema_version()) {
        return false;
    }
    for (std::uint16_t i = 0; i < nw::kMaxNeuronsPerNetwork; ++i) {
        if (!neuron_equal(nw::NetworkTestAccess::neuron(a, i),
                          nw::NetworkTestAccess::neuron(b, i))) {
            return false;
        }
    }
    for (std::uint16_t i = 0; i < nw::kMaxSynapsesPerNetwork; ++i) {
        if (!synapse_equal(nw::NetworkTestAccess::synapse(a, i),
                           nw::NetworkTestAccess::synapse(b, i))) {
            return false;
        }
    }
    return true;
}

inline bool controller_equal(const nw::NeuralController& a,
                             const nw::NeuralController& b) {
    const nw::NetworkFactory fa = nw::NeuralControllerTestAccess::factory(a);
    const nw::NetworkFactory fb = nw::NeuralControllerTestAccess::factory(b);
    if (fa.build != fb.build || fa.seed != fb.seed) {
        return false;
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxOrganisms; ++slot) {
        if (nw::NeuralControllerTestAccess::state(a, slot) !=
            nw::NeuralControllerTestAccess::state(b, slot)) {
            return false;
        }
        const nw::OrganismId oa =
            nw::NeuralControllerTestAccess::organism(a, slot);
        const nw::OrganismId ob =
            nw::NeuralControllerTestAccess::organism(b, slot);
        if (oa.slot != ob.slot || oa.generation != ob.generation) {
            return false;
        }
        if (!network_equal(
                nw::NeuralControllerTestAccess::network(a, slot),
                nw::NeuralControllerTestAccess::network(b, slot))) {
            return false;
        }
    }
    return true;
}

inline void set_bound_network(nw::NeuralController& controller,
                              std::uint32_t slot, nw::OrganismId organism,
                              const nw::Network& network) {
    nw::NeuralControllerTestAccess::network(controller, slot) = network;
    nw::NeuralControllerTestAccess::set_state(controller, slot, 1);
    nw::NeuralControllerTestAccess::set_organism(controller, slot, organism);
}

} // namespace nw::test::snapshot_v3_controller_support

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_CONTROLLER_SUPPORT_H
