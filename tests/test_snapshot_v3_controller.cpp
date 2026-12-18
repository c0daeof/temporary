#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "neuralworld/neural_controller.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/simulation.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/snapshot.h"
#include "neural_controller_test_access.h"
#include "neural_network_test_access.h"
#include "simulation_session_test_access.h"
#include "simulation_test_access.h"
#include "snapshot_v3_controller_layout.h"
#include "snapshot_v3_controller_support.h"
#include "snapshot_v3_simulation_layout.h"
#include "snapshot_v3_test_support.h"

namespace {

namespace v3c = nw::test::snapshot_v3_controller;
namespace cs = nw::test::snapshot_v3_controller_support;
namespace sup = nw::test::snapshot_v3_support;

nw::Network make_default_schema3() {
    nw::Network network;
    nw::NetworkBuildContext context{};
    (void)nw::build_default_network(network, context);
    return network;
}

nw::Network make_default_schema2() {
    nw::Network network;
    nw::NetworkBuildContext context{};
    (void)nw::build_default_network_schema2(network, context);
    return network;
}

nw::Network make_action_network() {
    nw::Network network;
    network.clear();
    network.set_schema_versions(3, 3);
    nw::NeuronId hidden;
    nw::NeuronId move_out;
    nw::NeuronId eat_out;
    (void)network.add_neuron(nw::NeuronKind::Hidden, nw::Activation::Identity,
                             0, 256, hidden);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             2, 0, move_out);
    (void)network.add_neuron(nw::NeuronKind::Output, nw::Activation::Identity,
                             10, 0, eat_out);
    nw::SynapseId synapse;
    (void)network.add_synapse(hidden, move_out, 256, synapse);
    (void)network.add_synapse(hidden, eat_out, 256, synapse);
    return network;
}

nw::Network make_max_network() {
    nw::Network network;
    network.clear();
    network.set_schema_versions(3, 3);
    std::array<nw::NeuronId, 80> inputs{};
    for (std::uint8_t i = 0; i < 80; ++i) {
        (void)network.add_neuron(nw::NeuronKind::Input,
                                 nw::Activation::Identity, i, 0, inputs[i]);
    }
    std::array<nw::NeuronId, 14> outputs{};
    for (std::uint8_t i = 0; i < 14; ++i) {
        (void)network.add_neuron(nw::NeuronKind::Output,
                                 nw::Activation::Identity, i, 0, outputs[i]);
    }
    std::array<nw::NeuronId, 34> hidden{};
    for (std::uint8_t i = 0; i < 34; ++i) {
        (void)network.add_neuron(nw::NeuronKind::Hidden,
                                 nw::Activation::Identity, 0, 0, hidden[i]);
    }
    std::size_t added = 0;
    for (std::size_t s = 0; s < inputs.size() && added < 192; ++s) {
        for (std::size_t d = 0; d < 34 && added < 192; ++d) {
            nw::SynapseId id;
            (void)network.add_synapse(inputs[s], hidden[d], 1, id);
            ++added;
        }
        for (std::size_t d = 0; d < 14 && added < 192; ++d) {
            nw::SynapseId id;
            (void)network.add_synapse(inputs[s], outputs[d], 1, id);
            ++added;
        }
    }
    return network;
}

void expect_writer_error(const nw::NeuralController& controller,
                         nw::SnapshotError expected) {
    sup::CaptureSink sink;
    CHECK(cs::write_controller_to(controller, sink) == expected);
    CHECK(sink.bytes.empty());
    CHECK_EQ(sink.calls, 0U);
}

nw::SnapshotError parse_sized(const std::vector<std::uint8_t>& bytes,
                              std::uint64_t size, std::uint16_t kind,
                              std::uint64_t seed, nw::NeuralController& out) {
    sup::VectorSource source;
    source.bytes = bytes;
    nw::SnapshotSource input{};
    input.context = &source;
    input.read = &sup::VectorSource::read;
    input.rewind = &sup::VectorSource::rewind;
    input.size = &sup::VectorSource::size;
    return nw::snapshot_v3_internal::parse_controller_section_v3(
        input, size, kind, seed, out);
}

void expect_target_unchanged(nw::SimulationSession& target,
                             const std::vector<std::uint8_t>& before,
                             std::uint64_t before_hash) {
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(target),
             before_hash);
    std::vector<std::uint8_t> after;
    CHECK(cs::write_full(target, after) == nw::SnapshotError::None);
    CHECK(after == before);
}

nw::NeuralController make_bound_controller(const nw::Network& network,
                                           std::uint32_t slot = 0,
                                           std::uint32_t generation = 1,
                                           std::uint64_t seed = 0) {
    nw::NeuralController controller;
    nw::NetworkFactory factory{};
    factory.build = &nw::build_default_network;
    factory.seed = seed;
    (void)controller.configure(factory);
    cs::set_bound_network(controller, slot,
                          nw::OrganismId{slot, generation}, network);
    return controller;
}

} // namespace

// C1: Empty controller round trip.
TEST(snapshot_v3_controller_empty_round_trip) {
    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16));
    const nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    nw::SnapshotError error = nw::SnapshotError::InvalidNetwork;
    const std::vector<std::uint8_t> bytes =
        cs::write_controller(controller, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3c::kSectionSize);
    for (std::uint32_t slot = 0; slot < v3c::kSlotCount; ++slot) {
        const std::size_t base = v3c::slot_offset(slot);
        CHECK_EQ(bytes[base + v3c::kStateOffset], 0U);
        CHECK_EQ(sup::read_u32(bytes, base + v3c::kOrganismSlotOffset), 0U);
        CHECK_EQ(sup::read_u32(bytes, base + v3c::kOrganismGenerationOffset),
                 0U);
        CHECK_EQ(sup::read_u32(bytes, base + v3c::kInputSchemaOffset), 1U);
        CHECK_EQ(sup::read_u32(bytes, base + v3c::kOutputSchemaOffset), 1U);
    }
    nw::NeuralController parsed;
    CHECK(cs::parse_controller(bytes, 0, 0, parsed) ==
          nw::SnapshotError::None);
    CHECK(cs::controller_equal(controller, parsed));
    const std::vector<std::uint8_t> again =
        cs::write_controller(controller, error);
    CHECK(again == bytes);
}

// C2: Failed slot round trip (canonical arrays, stale binding allowed).
TEST(snapshot_v3_controller_failed_slot_round_trip) {
    nw::NeuralController controller;
    nw::NetworkFactory factory{};
    factory.build = &nw::build_default_network;
    (void)controller.configure(factory);
    nw::NeuralControllerTestAccess::set_state(controller, 3, 2);
    nw::NeuralControllerTestAccess::set_organism(
        controller, 3, nw::OrganismId{3, 5});
    nw::SnapshotError error = nw::SnapshotError::InvalidNetwork;
    const std::vector<std::uint8_t> bytes =
        cs::write_controller(controller, error);
    CHECK(error == nw::SnapshotError::None);
    const std::size_t base = v3c::slot_offset(3);
    CHECK_EQ(bytes[base + v3c::kStateOffset], 2U);
    CHECK_EQ(sup::read_u32(bytes, base + v3c::kOrganismSlotOffset), 3U);
    CHECK_EQ(sup::read_u32(bytes, base + v3c::kOrganismGenerationOffset), 5U);
    nw::NeuralController parsed;
    CHECK(cs::parse_controller(bytes, 0, 0, parsed) ==
          nw::SnapshotError::None);
    CHECK(cs::controller_equal(controller, parsed));
}

// C3/C4: Bound schema 3 and schema 2 round trip plus exact offsets.
TEST(snapshot_v3_controller_bound_schemas) {
    {
        const nw::Network network = make_default_schema3();
        const nw::NeuralController controller = make_bound_controller(network);
        nw::SnapshotError error = nw::SnapshotError::InvalidNetwork;
        const std::vector<std::uint8_t> bytes =
            cs::write_controller(controller, error);
        CHECK(error == nw::SnapshotError::None);
        CHECK_EQ(bytes.size(), v3c::kSectionSize);
        CHECK_EQ(bytes[v3c::kStateOffset], 1U);
        CHECK_EQ(sup::read_u32(bytes, v3c::kOrganismSlotOffset), 0U);
        CHECK_EQ(sup::read_u32(bytes, v3c::kOrganismGenerationOffset), 1U);
        CHECK_EQ(sup::read_u16(bytes, v3c::kActiveNeuronsOffset), 94U);
        CHECK_EQ(sup::read_u16(bytes, v3c::kActiveSynapsesOffset), 80U);
        CHECK_EQ(sup::read_u32(bytes, v3c::kInputSchemaOffset), 3U);
        CHECK_EQ(sup::read_u32(bytes, v3c::kOutputSchemaOffset), 3U);
        const std::size_t n0 = v3c::neuron_offset(0, 0);
        CHECK_EQ(sup::read_u16(bytes, n0 + v3c::kNeuronIdSlotOffset), 0U);
        CHECK_EQ(sup::read_u16(bytes, n0 + v3c::kNeuronIdGenerationOffset),
                 1U);
        CHECK_EQ(bytes[n0 + v3c::kNeuronKindOffset], 0U);
        CHECK_EQ(bytes[n0 + v3c::kNeuronActivationOffset], 0U);
        const std::size_t n80 = v3c::neuron_offset(0, 80);
        CHECK_EQ(bytes[n80 + v3c::kNeuronKindOffset], 2U);

        nw::NeuralController parsed;
        CHECK(cs::parse_controller(bytes, 0, 0, parsed) ==
              nw::SnapshotError::None);
        CHECK(cs::controller_equal(controller, parsed));
    }
    {
        nw::NeuralController controller;
        nw::NetworkFactory factory{};
        factory.build = &nw::build_default_network_schema2;
        (void)controller.configure(factory);
        cs::set_bound_network(controller, 1, nw::OrganismId{1, 2},
                              make_default_schema2());
        nw::SnapshotError error = nw::SnapshotError::InvalidNetwork;
        const std::vector<std::uint8_t> bytes =
            cs::write_controller(controller, error);
        CHECK(error == nw::SnapshotError::None);
        const std::size_t base = v3c::slot_offset(1);
        CHECK_EQ(sup::read_u16(bytes, base + v3c::kActiveNeuronsOffset),
                 78U);
        CHECK_EQ(sup::read_u16(bytes, base + v3c::kActiveSynapsesOffset),
                 0U);
        CHECK_EQ(sup::read_u32(bytes, base + v3c::kInputSchemaOffset), 2U);
        nw::NeuralController parsed;
        CHECK(cs::parse_controller(bytes, 1, 0, parsed) ==
              nw::SnapshotError::None);
        CHECK(cs::controller_equal(controller, parsed));
    }
}

// C5: Schema 1 Bound is rejected as an active runtime controller.
TEST(snapshot_v3_controller_schema1_bound_rejected) {
    nw::Network network;
    network.clear();
    network.set_schema_versions(1, 1);
    const nw::NeuralController controller = make_bound_controller(network);
    expect_writer_error(controller, nw::SnapshotError::InvalidNetwork);
}

// C6: Maximum 128 neurons / 192 synapses round trip.
TEST(snapshot_v3_controller_max_capacity) {
    const nw::Network network = make_max_network();
    CHECK_EQ(network.active_neuron_count(), 128U);
    CHECK_EQ(network.active_synapse_count(), 192U);
    CHECK(network.validate().ok());
    const nw::NeuralController controller = make_bound_controller(network);
    nw::SnapshotError error = nw::SnapshotError::InvalidNetwork;
    const std::vector<std::uint8_t> bytes =
        cs::write_controller(controller, error);
    CHECK(error == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), v3c::kSectionSize);
    nw::NeuralController parsed;
    CHECK(cs::parse_controller(bytes, 0, 0, parsed) ==
          nw::SnapshotError::None);
    CHECK(cs::controller_equal(controller, parsed));
}

// C7: Unused neuron/synapse generation history is preserved; noncanonical
// unused payload is rejected.
TEST(snapshot_v3_controller_unused_generation_history) {
    nw::NeuralController controller =
        make_bound_controller(make_default_schema3());
    nw::Network& network =
        nw::NeuralControllerTestAccess::network(controller, 0);
    CHECK_EQ(nw::NetworkTestAccess::neuron(network, 94).id.slot,
             nw::kInvalidNetworkSlot);
    CHECK_EQ(nw::NetworkTestAccess::synapse(network, 80).id.slot,
             nw::kInvalidNetworkSlot);
    nw::NetworkTestAccess::neuron(network, 94).id.generation = 5;
    nw::NetworkTestAccess::synapse(network, 80).id.generation = 7;
    nw::SnapshotError error = nw::SnapshotError::InvalidNetwork;
    const std::vector<std::uint8_t> bytes =
        cs::write_controller(controller, error);
    CHECK(error == nw::SnapshotError::None);
    nw::NeuralController parsed;
    CHECK(cs::parse_controller(bytes, 0, 0, parsed) ==
          nw::SnapshotError::None);
    CHECK(cs::controller_equal(controller, parsed));
    CHECK_EQ(nw::NetworkTestAccess::neuron(
                 nw::NeuralControllerTestAccess::network(parsed, 0), 94)
                 .id.generation,
             5U);
    CHECK_EQ(nw::NetworkTestAccess::synapse(
                 nw::NeuralControllerTestAccess::network(parsed, 0), 80)
                 .id.generation,
             7U);

    nw::NeuralController bad = controller;
    nw::NetworkTestAccess::neuron(
        nw::NeuralControllerTestAccess::network(bad, 0), 95)
        .bias_q8_8 = 1;
    expect_writer_error(bad, nw::SnapshotError::InvalidNetwork);
}

// C8: Invalid registry states / bindings.
TEST(snapshot_v3_controller_invalid_bindings) {
    {
        nw::NeuralController controller;
        nw::NeuralControllerTestAccess::set_state(controller, 0, 3);
        expect_writer_error(controller, nw::SnapshotError::InvalidBinding);
    }
    {
        nw::NeuralController controller;
        nw::NeuralControllerTestAccess::set_organism(
            controller, 0, nw::OrganismId{1, 1});
        expect_writer_error(controller, nw::SnapshotError::InvalidBinding);
    }
    {
        nw::NeuralController controller =
            make_bound_controller(make_default_schema3());
        nw::NeuralControllerTestAccess::set_organism(
            controller, 0, nw::OrganismId{1, 1});
        expect_writer_error(controller, nw::SnapshotError::InvalidBinding);
    }
    {
        nw::NeuralController controller =
            make_bound_controller(make_default_schema3());
        nw::NeuralControllerTestAccess::set_organism(
            controller, 0, nw::OrganismId{0, 0});
        expect_writer_error(controller, nw::SnapshotError::InvalidBinding);
    }
    {
        nw::NeuralController controller;
        nw::NeuralControllerTestAccess::set_state(controller, 0, 2);
        nw::NeuralControllerTestAccess::set_organism(
            controller, 0, nw::OrganismId{0, 1});
        nw::NetworkTestAccess::active_neurons(
            nw::NeuralControllerTestAccess::network(controller, 0)) = 1;
        expect_writer_error(controller, nw::SnapshotError::InvalidNetwork);
    }
}

// C9: Invalid neuron/synapse records and counters.
TEST(snapshot_v3_controller_invalid_records) {
    const nw::NeuralController base =
        make_bound_controller(make_default_schema3());
    auto expect_invalid = [](nw::NeuralController controller,
                             nw::SnapshotError expected) {
        nw::SnapshotError error = nw::SnapshotError::None;
        sup::CaptureSink sink;
        error = cs::write_controller_to(controller, sink);
        CHECK(error == expected);
        CHECK(sink.bytes.empty());
        CHECK_EQ(sink.calls, 0U);
    };

    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::neuron(n, 0).kind =
            static_cast<nw::NeuronKind>(3);
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::neuron(n, 0).activation =
            static_cast<nw::Activation>(2);
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::neuron(n, 0).channel = 200;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::neuron(n, 0).flags = 1;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::neuron(n, 0).bias_q8_8 = 2000;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::neuron(n, 0).id.generation = 0;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::neuron(n, 0).id.slot = 1;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController c = base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        ++nw::NetworkTestAccess::active_neurons(n);
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        const nw::NeuralController action_base =
            make_bound_controller(make_action_network());
        nw::NeuralController c = action_base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::synapse(n, 0).reserved = 1;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        const nw::NeuralController action_base =
            make_bound_controller(make_action_network());
        nw::NeuralController c = action_base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::synapse(n, 0).flags = 2;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        const nw::NeuralController action_base =
            make_bound_controller(make_action_network());
        nw::NeuralController c = action_base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::synapse(n, 0).weight_q8_8 = 2000;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        const nw::NeuralController action_base =
            make_bound_controller(make_action_network());
        nw::NeuralController c = action_base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::synapse(n, 0).from.slot =
            nw::kInvalidNetworkSlot;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        const nw::NeuralController action_base =
            make_bound_controller(make_action_network());
        nw::NeuralController c = action_base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        nw::NetworkTestAccess::synapse(n, 1).from =
            nw::NetworkTestAccess::synapse(n, 0).from;
        nw::NetworkTestAccess::synapse(n, 1).to =
            nw::NetworkTestAccess::synapse(n, 0).to;
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
    {
        const nw::NeuralController action_base =
            make_bound_controller(make_action_network());
        nw::NeuralController c = action_base;
        nw::Network& n = nw::NeuralControllerTestAccess::network(c, 0);
        ++nw::NetworkTestAccess::active_synapses(n);
        expect_invalid(c, nw::SnapshotError::InvalidNetwork);
    }
}

// C10: Parser rejects invalid fields, wrong sizes, truncation and sources.
TEST(snapshot_v3_controller_parser_errors) {
    const nw::NeuralController base =
        make_bound_controller(make_default_schema3());
    nw::SnapshotError error = nw::SnapshotError::None;
    const std::vector<std::uint8_t> bytes = cs::write_controller(base, error);
    CHECK(error == nw::SnapshotError::None);

    auto expect_parse = [&](const std::vector<std::uint8_t>& bad,
                            std::uint16_t kind, std::uint64_t seed,
                            nw::SnapshotError expected) {
        nw::NeuralController out;
        CHECK(parse_sized(bad, v3c::kSectionSize, kind, seed, out) ==
              expected);
    };

    {
        auto bad = bytes;
        bad[v3c::kStateOffset] = 3;
        expect_parse(bad, 0, 0, nw::SnapshotError::InvalidBinding);
    }
    {
        auto bad = bytes;
        sup::put_u32(bad, v3c::kOrganismSlotOffset, 1);
        expect_parse(bad, 0, 0, nw::SnapshotError::InvalidBinding);
    }
    {
        auto bad = bytes;
        sup::put_u16(bad, v3c::kActiveNeuronsOffset, 0);
        expect_parse(bad, 0, 0, nw::SnapshotError::InvalidNetwork);
    }
    {
        auto bad = bytes;
        sup::put_u32(bad, v3c::kInputSchemaOffset, 1);
        expect_parse(bad, 0, 0, nw::SnapshotError::InvalidNetwork);
    }
    {
        auto bad = bytes;
        bad[v3c::neuron_offset(0, 0) + v3c::kNeuronKindOffset] = 3;
        expect_parse(bad, 0, 0, nw::SnapshotError::InvalidNetwork);
    }
    {
        auto bad = bytes;
        bad[v3c::neuron_offset(0, 0) + v3c::kNeuronFlagsOffset] = 1;
        expect_parse(bad, 0, 0, nw::SnapshotError::InvalidNetwork);
    }
    {
        auto bad = bytes;
        sup::put_u16(bad,
                     v3c::neuron_offset(0, 94) + v3c::kNeuronBiasOffset,
                     1);
        expect_parse(bad, 0, 0, nw::SnapshotError::InvalidNetwork);
    }
    {
        auto bad = bytes;
        expect_parse(bad, 2, 0, nw::SnapshotError::UnsupportedFactory);
    }
    {
        nw::NeuralController out;
        CHECK(parse_sized(bytes, v3c::kSectionSize - 1, 0, 0, out) ==
              nw::SnapshotError::SchemaMismatch);
        CHECK(parse_sized(bytes, v3c::kSectionSize + 1, 0, 0, out) ==
              nw::SnapshotError::SchemaMismatch);
    }
    {
        std::vector<std::uint8_t> truncated(bytes.begin(),
                                            bytes.begin() + 100);
        nw::NeuralController out;
        CHECK(parse_sized(truncated, v3c::kSectionSize, 0, 0, out) ==
              nw::SnapshotError::Truncated);
    }
    {
        nw::NeuralController out;
        nw::SnapshotSource input{};
        CHECK(nw::snapshot_v3_internal::parse_controller_section_v3(
                  input, v3c::kSectionSize, 0, 0, out) ==
              nw::SnapshotError::InvalidSource);
    }
    {
        for (const std::size_t at :
             {std::size_t{0}, v3c::kNeuronsOffset,
              v3c::synapse_offset(0, 0)}) {
            sup::FaultSource fault;
            fault.bytes = bytes;
            fault.fault_at = at;
            fault.fault_result = nw::SnapshotReadResult::EndOfStream;
            nw::SnapshotSource input{};
            input.context = &fault;
            input.read = &sup::FaultSource::read;
            input.rewind = &sup::FaultSource::rewind;
            input.size = &sup::FaultSource::size;
            nw::NeuralController out;
            CHECK(nw::snapshot_v3_internal::parse_controller_section_v3(
                      input, v3c::kSectionSize, 0, 0, out) ==
                  nw::SnapshotError::Truncated);
        }
    }
}

// C11: Writer sink failure and deterministic bytes.
TEST(snapshot_v3_controller_writer_sink_and_determinism) {
    const nw::NeuralController controller =
        make_bound_controller(make_default_schema3());
    nw::SnapshotError error = nw::SnapshotError::None;
    const std::vector<std::uint8_t> first =
        cs::write_controller(controller, error);
    CHECK(error == nw::SnapshotError::None);
    const std::vector<std::uint8_t> second =
        cs::write_controller(controller, error);
    CHECK(first == second);

    sup::FailingSink counter;
    {
        nw::SnapshotSink out{};
        out.context = &counter;
        out.write = &sup::FailingSink::write;
        CHECK(nw::snapshot_v3_internal::write_controller_section_v3(
                  controller, out) == nw::SnapshotError::None);
    }
    CHECK(counter.bytes == first);
    for (const std::size_t fail : {std::size_t{1}, counter.calls}) {
        sup::FailingSink sink;
        sink.fail_on_call = fail;
        nw::SnapshotSink out{};
        out.context = &sink;
        out.write = &sup::FailingSink::write;
        CHECK(nw::snapshot_v3_internal::write_controller_section_v3(
                  controller, out) == nw::SnapshotError::IoError);
        CHECK_EQ(sink.calls, fail);
    }
}

// C12: Full container round trip including CONTROLLER; hash equality.
TEST(snapshot_v3_controller_full_round_trip) {
    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16, 7));
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(session), 0,
        nw::OrganismId{0, 1}, make_default_schema3());

    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(session, bytes) == nw::SnapshotError::None);
    CHECK_EQ(bytes.size(), 165552U + 256U);

    nw::SimulationSession target;
    CHECK(cs::parse_full(bytes, target) == nw::SnapshotError::None);
    CHECK(cs::controller_equal(
        nw::SimulationSessionTestAccess::controller(session),
        nw::SimulationSessionTestAccess::controller(target)));
    CHECK_EQ(nw::snapshot_v3_internal::simulation_state_hash_v3(
                 session.simulation()),
             nw::snapshot_v3_internal::simulation_state_hash_v3(
                 target.simulation()));
    CHECK_EQ(nw::snapshot_v3_internal::session_state_hash_v3(session),
             nw::snapshot_v3_internal::session_state_hash_v3(target));

    std::vector<std::uint8_t> rewritten;
    CHECK(cs::write_full(target, rewritten) == nw::SnapshotError::None);
    CHECK(rewritten == bytes);
}

// C13: Stale controller binding is allowed (no Active organism required).
TEST(snapshot_v3_controller_stale_binding_allowed) {
    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16));
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(session), 7,
        nw::OrganismId{7, 9}, make_default_schema3());
    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(session, bytes) == nw::SnapshotError::None);
    nw::SimulationSession target;
    CHECK(cs::parse_full(bytes, target) == nw::SnapshotError::None);
    CHECK(cs::controller_equal(
        nw::SimulationSessionTestAccess::controller(session),
        nw::SimulationSessionTestAccess::controller(target)));
}

// C14: FUNGI present is rejected by full restore but the container itself is
// structurally valid.
TEST(snapshot_v3_controller_fungi_rejected) {
    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16));
    std::vector<std::uint8_t> bytes;
    CHECK(cs::build_container(session, true, bytes));

    {
        sup::VectorSource source;
        source.bytes = bytes;
        nw::SnapshotSource input{};
        input.context = &source;
        input.read = &sup::VectorSource::read;
        input.rewind = &sup::VectorSource::rewind;
        input.size = &sup::VectorSource::size;
        nw::SnapshotInfo info{};
        CHECK(nw::snapshot_validate_v3(input, info) ==
              nw::SnapshotError::None);
    }

    nw::SimulationSession target;
    CHECK(cs::create_session(target, 12, 10, 3));
    std::vector<std::uint8_t> before;
    CHECK(cs::write_full(target, before) == nw::SnapshotError::None);
    const std::uint64_t before_hash =
        nw::snapshot_v3_internal::session_state_hash_v3(target);
    CHECK(cs::parse_full(bytes, target) == nw::SnapshotError::SchemaMismatch);
    expect_target_unchanged(target, before, before_hash);
}

// C15: Corrupt controller payload/CRC, header CRC, truncation and target
// atomicity.
TEST(snapshot_v3_controller_corruption_and_atomicity) {
    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16));
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(session), 0,
        nw::OrganismId{0, 1}, make_default_schema3());
    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(session, bytes) == nw::SnapshotError::None);

    nw::SimulationSession target;
    CHECK(cs::create_session(target, 12, 10, 3));
    std::vector<std::uint8_t> before;
    CHECK(cs::write_full(target, before) == nw::SnapshotError::None);
    const std::uint64_t before_hash =
        nw::snapshot_v3_internal::session_state_hash_v3(target);

    {
        auto bad = bytes;
        bad[bytes.size() - 8 - 1] ^= 0x5AU;  // controller payload
        CHECK(cs::parse_full(bad, target) == nw::SnapshotError::BadChecksum);
        expect_target_unchanged(target, before, before_hash);
    }
    {
        auto bad = bytes;
        const std::size_t controller_offset = bytes.size() - 8 -
                                              v3c::kSectionSize;
        bad[controller_offset + v3c::kStateOffset] = 3;
        CHECK(cs::fix_container_crcs(bad));
        CHECK(cs::parse_full(bad, target) ==
              nw::SnapshotError::InvalidBinding);
        expect_target_unchanged(target, before, before_hash);
    }
    {
        auto bad = bytes;
        const std::size_t controller_offset = bytes.size() - 8 -
                                              v3c::kSectionSize;
        bad[controller_offset + v3c::neuron_offset(0, 0) +
            v3c::kNeuronKindOffset] = 3;
        CHECK(cs::fix_container_crcs(bad));
        CHECK(cs::parse_full(bad, target) ==
              nw::SnapshotError::InvalidNetwork);
        expect_target_unchanged(target, before, before_hash);
    }
    {
        auto bad = bytes;
        bad[124] ^= 0x5AU;
        CHECK(cs::parse_full(bad, target) == nw::SnapshotError::BadChecksum);
        expect_target_unchanged(target, before, before_hash);
    }
    {
        sup::FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = bytes.size() / 2;
        fault.fault_result = nw::SnapshotReadResult::EndOfStream;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &sup::FaultSource::read;
        input.rewind = &sup::FaultSource::rewind;
        input.size = &sup::FaultSource::size;
        CHECK(cs::parse_full_source(input, target) ==
              nw::SnapshotError::Truncated);
        expect_target_unchanged(target, before, before_hash);
    }
    {
        std::vector<std::uint8_t> truncated(
            bytes.begin(),
            bytes.begin() + static_cast<std::ptrdiff_t>(bytes.size() / 2));
        CHECK(cs::parse_full(truncated, target) ==
              nw::SnapshotError::SourceSizeMismatch);
        expect_target_unchanged(target, before, before_hash);
    }
    {
        sup::FaultSource fault;
        fault.bytes = bytes;
        fault.fault_at = 0;
        fault.fault_result = nw::SnapshotReadResult::IoError;
        nw::SnapshotSource input{};
        input.context = &fault;
        input.read = &sup::FaultSource::read;
        input.rewind = &sup::FaultSource::rewind;
        input.size = &sup::FaultSource::size;
        CHECK(cs::parse_full_source(input, target) ==
              nw::SnapshotError::IoError);
        expect_target_unchanged(target, before, before_hash);
    }
    {
        nw::SnapshotSource input{};
        CHECK(nw::snapshot_v3_internal::restore_full_v3(input, target) ==
              nw::SnapshotError::InvalidSource);
        expect_target_unchanged(target, before, before_hash);
    }
}

// C16: Invalid cross-section simulation reference is rejected atomically.
TEST(snapshot_v3_controller_invalid_cross_section) {
    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16));
    CHECK(sup::install_organism(
        nw::SimulationSessionTestAccess::simulation(session), 0, 1, 1,
        sup::make_physiology(), 1));
    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(session, bytes) == nw::SnapshotError::None);
    const std::size_t simulation_offset =
        128 + 5 * 28 + (1364 + 256) + 9732 + 2692;
    auto bad = bytes;
    sup::put_u32(bad, simulation_offset +
                          nw::test::snapshot_v3_simulation::organism_slot_offset(0) +
                          nw::test::snapshot_v3_simulation::kBodySlotOffset,
                 static_cast<std::uint32_t>(nw::kMaxBodies));
    CHECK(cs::fix_container_crcs(bad));

    nw::SimulationSession target;
    CHECK(cs::create_session(target, 12, 10, 3));
    std::vector<std::uint8_t> before;
    CHECK(cs::write_full(target, before) == nw::SnapshotError::None);
    const std::uint64_t before_hash =
        nw::snapshot_v3_internal::session_state_hash_v3(target);
    CHECK(cs::parse_full(bad, target) ==
          nw::SnapshotError::InvalidOrganism);
    expect_target_unchanged(target, before, before_hash);
}

// C17: Invalid schema pairs and factory identity mismatch.
TEST(snapshot_v3_controller_invalid_schema_pair_and_factory) {
    {
        nw::NeuralController controller =
            make_bound_controller(make_default_schema3());
        nw::NetworkTestAccess::input_schema(
            nw::NeuralControllerTestAccess::network(controller, 0)) = 2;
        expect_writer_error(controller, nw::SnapshotError::InvalidNetwork);
    }
    {
        nw::NeuralController controller =
            make_bound_controller(make_default_schema3());
        nw::NetworkTestAccess::output_schema(
            nw::NeuralControllerTestAccess::network(controller, 0)) = 2;
        expect_writer_error(controller, nw::SnapshotError::InvalidNetwork);
    }

    nw::SimulationSession session;
    CHECK(cs::create_session(session, 16, 16, 7));
    cs::set_bound_network(
        nw::SimulationSessionTestAccess::controller(session), 0,
        nw::OrganismId{0, 1}, make_default_schema3());
    std::vector<std::uint8_t> bytes;
    CHECK(cs::write_full(session, bytes) == nw::SnapshotError::None);
    auto bad = bytes;
    cs::cput_u16(bad, 48, 1);  // valid kind id, but mismatches controller hash
    CHECK(cs::fix_container_crcs(bad));

    nw::SimulationSession target;
    CHECK(cs::create_session(target, 12, 10, 3));
    std::vector<std::uint8_t> before;
    CHECK(cs::write_full(target, before) == nw::SnapshotError::None);
    const std::uint64_t before_hash =
        nw::snapshot_v3_internal::session_state_hash_v3(target);
    CHECK(cs::parse_full(bad, target) == nw::SnapshotError::HashMismatch);
    expect_target_unchanged(target, before, before_hash);
}
