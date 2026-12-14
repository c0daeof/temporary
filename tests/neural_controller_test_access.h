#ifndef NEURALWORLD_TESTS_NEURAL_CONTROLLER_TEST_ACCESS_H
#define NEURALWORLD_TESTS_NEURAL_CONTROLLER_TEST_ACCESS_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/neural_controller.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/organism.h"

namespace nw {

struct NeuralControllerTestAccess {
    static Network& network(NeuralController& controller, std::uint32_t slot) {
        return controller.slots_[slot].network;
    }
    static const Network& network(const NeuralController& controller,
                                  std::uint32_t slot) {
        return controller.slots_[slot].network;
    }
    static OrganismId organism(NeuralController& controller,
                               std::uint32_t slot) {
        return controller.slots_[slot].organism;
    }
    static OrganismId organism(const NeuralController& controller,
                               std::uint32_t slot) {
        return controller.slots_[slot].organism;
    }
    static bool is_empty(NeuralController& controller, std::uint32_t slot) {
        return controller.slots_[slot].state ==
               NeuralController::SlotState::Empty;
    }
    static bool is_empty(const NeuralController& controller,
                         std::uint32_t slot) {
        return controller.slots_[slot].state ==
               NeuralController::SlotState::Empty;
    }
    static bool is_bound(NeuralController& controller, std::uint32_t slot) {
        return controller.slots_[slot].state ==
               NeuralController::SlotState::Bound;
    }
    static bool is_bound(const NeuralController& controller,
                         std::uint32_t slot) {
        return controller.slots_[slot].state ==
               NeuralController::SlotState::Bound;
    }
    static bool is_failed(NeuralController& controller, std::uint32_t slot) {
        return controller.slots_[slot].state ==
               NeuralController::SlotState::Failed;
    }
    static bool is_failed(const NeuralController& controller,
                          std::uint32_t slot) {
        return controller.slots_[slot].state ==
               NeuralController::SlotState::Failed;
    }
    static void set_factory(NeuralController& controller,
                            NetworkFactory factory) {
        controller.factory_ = factory;
    }

    static NetworkFactory factory(const NeuralController& controller) {
        return controller.factory_;
    }

    static std::uint8_t state(const NeuralController& controller,
                              std::uint32_t slot) {
        return static_cast<std::uint8_t>(controller.slots_[slot].state);
    }
    static void set_state(NeuralController& controller, std::uint32_t slot,
                          std::uint8_t state) {
        controller.slots_[slot].state =
            static_cast<NeuralController::SlotState>(state);
    }
    static void set_organism(NeuralController& controller, std::uint32_t slot,
                             OrganismId organism) {
        controller.slots_[slot].organism = organism;
    }
    static std::size_t network_slot_size() {
        return sizeof(NeuralController::NetworkSlot);
    }
};

} // namespace nw

#endif // NEURALWORLD_TESTS_NEURAL_CONTROLLER_TEST_ACCESS_H
