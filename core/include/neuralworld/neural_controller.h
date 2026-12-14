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

    // Read-only access to the organism's bound network. Returns nullptr when
    // the organism has no bound network (empty/failed slot or different id).
    // This never binds, evaluates or otherwise mutates controller state.
    const Network* network(OrganismId organism) const noexcept;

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

    // v3 hash: factory identity is 0 for the schema-3 default factory, 1 for
    // the schema-2 historical default factory, 0xFF for unsupported factories.
    std::uint64_t state_hash_v3() const noexcept;
    std::uint64_t state_hash_impl(std::uint8_t factory_kind) const noexcept;

    NetworkFactory factory_{};
    mutable std::array<NetworkSlot, kMaxOrganisms> slots_{};

    friend struct NeuralControllerTestAccess;
    friend struct SnapshotAccess;
};

} // namespace nw

#endif // NEURALWORLD_NEURAL_CONTROLLER_H
