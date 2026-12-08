#ifndef NEURALWORLD_NEURAL_CONTROLLER_H
#define NEURALWORLD_NEURAL_CONTROLLER_H

#include <array>
#include <cstdint>

#include "neuralworld/controller.h"
#include "neuralworld/limits.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/neural_network.h"

namespace nw {

struct NeuralControllerTestAccess;

class NeuralController final : public Controller {
public:
    explicit NeuralController(
        NetworkFactory factory = NetworkFactory{}) noexcept;

    bool configure(NetworkFactory factory) noexcept;

    std::uint64_t state_hash() const noexcept;

    void reset() noexcept;

    ActionCommand decide(const Sensors& sensors,
                         const Organism& self) const noexcept override;

private:
    enum class SlotState : std::uint8_t {
        Empty = 0,
        Bound = 1,
        Failed = 2,
    };

    struct NetworkSlot {
        Network network{};
        OrganismId organism{};
        SlotState state = SlotState::Empty;
    };

    ActionCommand evaluate(Network& network, const Sensors& sensors) const
        noexcept;

    NetworkFactory factory_{};
    mutable std::array<NetworkSlot, kMaxOrganisms> slots_{};

    friend struct NeuralControllerTestAccess;
    friend struct SnapshotAccess;
};

} // namespace nw

#endif // NEURALWORLD_NEURAL_CONTROLLER_H
