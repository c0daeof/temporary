#include "neuralworld/neural_controller.h"

#include <cstdint>

#include "neuralworld/hash.h"
#include "neuralworld/neural_io.h"
#include "neuralworld/sensors.h"

namespace nw {
namespace {

constexpr std::uint8_t kControllerHashDomain[] = {'N', 'C', 'T', 'R'};
constexpr std::uint16_t kControllerHashSchemaVersion = 3;

bool same_organism(const OrganismId& a, const OrganismId& b) noexcept {
    return a.slot == b.slot && a.generation == b.generation;
}

bool supported_runtime_network(const Network& network) noexcept {
    // Schema 2 remains accepted for historical tests and bindings; newly built
    // default networks use schema 3.
    return (network.input_schema_version() == 2 &&
            network.output_schema_version() == 2) ||
           (network.input_schema_version() == 3 &&
            network.output_schema_version() == 3);
}

// Stable v3 factory identities (owner-approved).
std::uint8_t v3_factory_kind(NetworkFactoryFn build) noexcept {
    if (build == &build_default_network) {
        return 0U;
    }
    if (build == &build_default_network_schema2) {
        return 1U;
    }
    return 0xFFU;
}

} // namespace

NeuralController::NeuralController(NetworkFactory factory) noexcept
    : factory_(factory), slots_{} {
    if (factory_.build == nullptr) {
        factory_.build = &build_default_network;
    }
}

bool NeuralController::configure(NetworkFactory factory) noexcept {
    for (const NetworkSlot& slot : slots_) {
        if (slot.state != SlotState::Empty) {
            return false;
        }
    }
    if (factory.build == nullptr) {
        factory.build = &build_default_network;
    }
    factory_ = factory;
    return true;
}

std::uint64_t NeuralController::state_hash() const noexcept {
    const std::uint8_t kind =
        (factory_.build == &build_default_network ||
         factory_.build == &build_default_network_schema2)
            ? 0U
            : 1U;
    return state_hash_impl(kind);
}

std::uint64_t NeuralController::state_hash_v3() const noexcept {
    return state_hash_impl(v3_factory_kind(factory_.build));
}

std::uint64_t NeuralController::state_hash_impl(
    std::uint8_t factory_kind) const noexcept {
    Fnv1a64 hash;
    hash.update_bytes(kControllerHashDomain, sizeof(kControllerHashDomain));
    hash.update_u16(kControllerHashSchemaVersion);

    hash.update_u8(factory_kind);
    hash.update_u64(factory_.seed);

    for (std::uint8_t slot_index = 0; slot_index < kMaxOrganisms;
         ++slot_index) {
        const NetworkSlot& slot = slots_[slot_index];
        hash.update_u8(slot_index);
        hash.update_u8(static_cast<std::uint8_t>(slot.state));
        hash.update_u32(slot.organism.slot);
        hash.update_u32(slot.organism.generation);

        const Network& network = slot.network;
        hash.update_u16(network.active_neurons_);
        hash.update_u16(network.active_synapses_);
        hash.update_u64(network.topology_revision_);
        hash.update_u32(network.input_schema_version_);
        hash.update_u32(network.output_schema_version_);

        for (const Neuron& neuron : network.neurons_) {
            hash.update_u16(neuron.id.slot);
            hash.update_u16(neuron.id.generation);
            hash.update_i16(neuron.bias_q8_8);
            hash.update_i16(neuron.output_q8_8);
            hash.update_u8(static_cast<std::uint8_t>(neuron.kind));
            hash.update_u8(static_cast<std::uint8_t>(neuron.activation));
            hash.update_u8(neuron.channel);
            hash.update_u8(neuron.flags);
        }

        for (const Synapse& synapse : network.synapses_) {
            hash.update_u16(synapse.id.slot);
            hash.update_u16(synapse.id.generation);
            hash.update_u16(synapse.from.slot);
            hash.update_u16(synapse.from.generation);
            hash.update_u16(synapse.to.slot);
            hash.update_u16(synapse.to.generation);
            hash.update_i16(synapse.weight_q8_8);
            hash.update_u8(synapse.flags);
            hash.update_u8(synapse.reserved);
        }
    }

    return hash.value();
}

void NeuralController::reset() noexcept {
    for (NetworkSlot& slot : slots_) {
        slot.network.clear();
        slot.organism = OrganismId{};
        slot.state = SlotState::Empty;
    }
}

const Network* NeuralController::network(OrganismId organism) const noexcept {
    if (organism.slot >= kMaxOrganisms || organism.generation == 0) {
        return nullptr;
    }
    const NetworkSlot& slot = slots_[organism.slot];
    if (slot.state != SlotState::Bound ||
        !same_organism(slot.organism, organism)) {
        return nullptr;
    }
    return &slot.network;
}

ActionCommand NeuralController::evaluate(
    Network& network, const Sensors& sensors) const noexcept {
    NeuralInputs inputs{};
    NeuralOutputs outputs{};
    encode_sensors(sensors, inputs);
    if (!network.evaluate(inputs, outputs).ok()) {
        return ActionCommand{};
    }
    return decode_action(outputs);
}

ActionCommand NeuralController::decide(
    const Sensors& sensors, const Organism& self) const noexcept {
    if (self.id.slot >= kMaxOrganisms) {
        return ActionCommand{};
    }
    if (self.id.generation == 0) {
        return ActionCommand{};
    }
    if (!self.phys.alive) {
        return ActionCommand{};
    }

    NetworkSlot& slot = slots_[self.id.slot];

    if (slot.state == SlotState::Bound &&
        same_organism(slot.organism, self.id)) {
        if (!supported_runtime_network(slot.network)) {
            slot.network.clear();
            slot.state = SlotState::Failed;
            return ActionCommand{};
        }
        return evaluate(slot.network, sensors);
    }

    if (slot.state == SlotState::Failed &&
        same_organism(slot.organism, self.id)) {
        return ActionCommand{};
    }

    slot.network.clear();
    slot.organism = self.id;
    slot.state = SlotState::Failed;

    const NetworkBuildContext context{factory_.seed, self.id};
    const NetworkResult build_result = factory_.build(slot.network, context);
    if (!build_result.ok()) {
        slot.network.clear();
        return ActionCommand{};
    }

    const NetworkResult validation = slot.network.validate();
    if (!validation.ok() || !supported_runtime_network(slot.network)) {
        slot.network.clear();
        return ActionCommand{};
    }

    slot.state = SlotState::Bound;
    return evaluate(slot.network, sensors);
}

} // namespace nw
