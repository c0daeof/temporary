#ifndef NEURALWORLD_SIMULATION_SESSION_H
#define NEURALWORLD_SIMULATION_SESSION_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/config.h"
#include "neuralworld/item.h"
#include "neuralworld/item_id.h"
#include "neuralworld/neural_controller.h"
#include "neuralworld/neural_factory.h"
#include "neuralworld/organism.h"
#include "neuralworld/plant.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/simulation.h"
#include "neuralworld/status.h"

namespace nw {

struct SimulationSessionTestAccess;

struct SimulationSessionConfig {
    Config config{};
    PhysiologyTuning tuning = kDefaultPhysiologyTuning;
    NetworkFactory factory{};
};

class SimulationSession {
public:
    SimulationSession() = default;
    SimulationSession(const SimulationSession&) = delete;
    SimulationSession& operator=(const SimulationSession&) = delete;
    SimulationSession(SimulationSession&&) = delete;
    SimulationSession& operator=(SimulationSession&&) = delete;

    static Status create(const SimulationSessionConfig& config,
                         SimulationSession& out);

    Status reset();
    Status tick();
    // Runs one biological tick with an explicitly supplied Controller instead
    // of the session's internal NeuralController. The controller is neither
    // stored nor copied and must outlive the call; this overload does not touch
    // the internal NeuralController state or its hash. It exists so hosts can
    // inject a temporary, clearly separated command source without bypassing
    // the Simulation pipeline.
    Status tick(Controller& controller);

    Status spawn_in_cave(const Physiology& initial, OrganismId& out);
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids,
                               std::size_t out_capacity);
    Status remove_organism(OrganismId id);

    // Scene-setup API. Allowed only before the first simulation tick (setup
    // opens on successful create()/reset(), closes on any tick() call, and is
    // closed after Snapshot restore). Calling these methods after setup is
    // closed returns an explicit error and changes nothing. `out` is cleared
    // to OrganismId{} on any spawn_organism_at error.
    // spawn_organism_at places a 3x3 body at exact (x,y) using the existing
    // World placement/organism registry rules; it is atomic and does not
    // search or relocate on failure.
    Status spawn_organism_at(const Physiology& initial, int x, int y,
                             OrganismId& out);
    // Thin wrappers over World::dig / World::move_soil (which own validation
    // and stabilization semantics); no automatic organism/item/plant removal.
    Status dig_cell(int x, int y);
    Status move_soil(int from_x, int from_y, int to_x, int to_y);

    // Thin ground-item passthroughs to Simulation. No extra validation or
    // item rules are added here; see Simulation for the authoritative
    // contract. Available so hosts (for example the Desktop viewer) can build
    // deterministic scenes through the canonical integration API.
    Status spawn_item(const ItemValue& value, int x, int y, ItemId& out);
    Status remove_item(ItemId id);

    // Plant lifecycle passthroughs to the canonical Simulation registry.
    Status spawn_plant(std::uint8_t species, std::uint32_t anchor_cell,
                       PlantId& out);
    Status remove_plant(PlantId id);

    const Simulation& simulation() const noexcept { return simulation_; }

    std::uint64_t simulation_hash() const noexcept;
    std::uint64_t controller_hash() const noexcept;
    std::uint64_t state_hash() const noexcept;

    // Read-only view of an organism's bound NeuralController network. Returns
    // nullptr when no network is bound (including while a temporary explicit
    // controller is used). This never binds or mutates the controller.
    const Network* network(OrganismId organism) const noexcept;

private:
    void clear_state() noexcept;

    Config config_{};
    PhysiologyTuning tuning_{};
    Simulation simulation_{};
    NeuralController controller_{};
    bool initialized_ = false;
    // Explicit non-serialized lifecycle state for the scene-setup API. It is
    // intentionally excluded from session/state hashes and Snapshot v3.
    bool scene_setup_allowed_ = false;

    friend struct SimulationSessionTestAccess;
    friend struct SnapshotAccess;
};

} // namespace nw

#endif // NEURALWORLD_SIMULATION_SESSION_H
