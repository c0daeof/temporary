#include "neuralworld/neural_controller.h"

#include <cstdint>

#include "neuralworld/neural_io.h"
#include "neuralworld/sensors.h"

namespace nw {
namespace {

bool same_organism(const OrganismId& a, const OrganismId& b) noexcept {
    return a.slot == b.slot && a.generation == b.generation;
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

void NeuralController::reset() noexcept {
    for (NetworkSlot& slot : slots_) {
        slot.network.clear();
        slot.organism = OrganismId{};
        slot.state = SlotState::Empty;
    }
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
    if (!validation.ok()) {
        slot.network.clear();
        return ActionCommand{};
    }

    slot.state = SlotState::Bound;
    return evaluate(slot.network, sensors);
}

} // namespace nw
