#ifndef NEURALWORLD_SIMULATION_H
#define NEURALWORLD_SIMULATION_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "neuralworld/config.h"
#include "neuralworld/controller.h"
#include "neuralworld/limits.h"
#include "neuralworld/environment_tuning.h"
#include "neuralworld/flora_tuning.h"
#include "neuralworld/organism.h"
#include "neuralworld/plant.h"
#include "neuralworld/world.h"

namespace nw {

// Read-only diagnostics for the last successfully completed tick of one
// organism. Non-serialized and not part of any state hash; exists only to let
// hosts display the processed Core command and its actual outcome.
struct ActionExecutionDiagnostics {
    bool valid = false;
    ActionCommand command{};
    bool moved = false;
    bool ate = false;
    bool picked = false;
    bool dropped = false;
    bool rested = false;
};

// Read-only diagnostics for the last completed Gravity phase of one organism.
// Non-serialized, not part of any state hash, and not an ActionCommand result.
struct GravityExecutionDiagnostics {
    bool valid = false;
    bool fell = false;
};

// Owns the physical world and a fixed-capacity biological registry. Simulation
// is the only bridge between World and organisms; it never exposes a mutable
// World reference. tick(Controller&) runs the full deterministic lifecycle;
// Sensors, Controller and move_phase are composed by that tick.
class Simulation {
public:
    Simulation() = default;

    // Creates the world from config. The first overload uses
    // kDefaultPhysiologyTuning. On failure `out` is left invalid
    // (world width 0, no organisms).
    static Status create(const Config& config, Simulation& out);
    static Status create(const Config& config, const PhysiologyTuning& tuning,
                         Simulation& out);

    const World& world() const { return world_; }
    const PhysiologyTuning& physiology_tuning() const { return tuning_; }
    const FloraTuning& flora_tuning() const { return flora_tuning_; }
    const EnvironmentTuning& environment_tuning() const {
        return environment_tuning_;
    }
    std::uint64_t seed() const { return seed_; }
    std::uint64_t tick_count() const { return tick_count_; }
    Environment environment() const noexcept;
    std::size_t organism_count() const {
        return static_cast<std::size_t>(active_organisms_);
    }
    std::size_t plant_count() const {
        return static_cast<std::size_t>(active_plants_);
    }

    const Organism* organism(OrganismId id) const;
    // Returns the last completed tick's processed ActionCommand and execution
    // outcome for this exact organism id; invalid after create/reset, after a
    // failed tick, or for an organism that did not participate in the last tick.
    ActionExecutionDiagnostics last_action_diagnostics(
        OrganismId id) const noexcept;
    // Returns the last completed tick's Gravity result for this exact organism
    // id (valid for living Active organisms that participated in Gravity).
    GravityExecutionDiagnostics last_gravity_diagnostics(
        OrganismId id) const noexcept;
    const Plant* plant(PlantId id) const;
    bool plant_id_at_slot(std::uint32_t slot, PlantId& out) const;
    const Plant* plant_at_cell(std::uint32_t cell_index) const;

    // Deterministic atomic Plant lifecycle. Registry and overlay are updated
    // as one logical operation.
    Status spawn_plant(std::uint8_t species, std::uint32_t anchor_cell,
                       PlantId& out);
    Status remove_plant(PlantId id);

    // Deterministic cave-first single spawn.
    Status spawn_in_cave(const Physiology& initial, OrganismId& out);

    // Atomic cave-first group spawn. On success writes all IDs in creation
    // order. On failure writes nothing to `out_ids`.
    Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                               OrganismId* out_ids, std::size_t out_capacity);

    // Removes the associated physical body first, then frees the organism slot.
    Status remove_organism(OrganismId id);

    // Ground-item access. Items are stored in World; Simulation is the only
    // bridge used by biological code.
    Status spawn_item(const ItemValue& value, int x, int y, ItemId& out);
    Status remove_item(ItemId id);
    const Item* item(ItemId id) const;
    bool item_at(int x, int y, ItemId* out = nullptr) const;

    // Read-only inventory helpers. Mass is sum(quantity * unit_mass) in int64;
    // consistency requires every valid inventory ID to be active and carried.
    std::int64_t inventory_mass(OrganismId id) const noexcept;
    bool inventory_is_consistent(OrganismId id) const noexcept;
    // Global ownership check: each active item is either ground and unclaimed,
    // or carried and referenced by exactly one inventory slot.
    bool inventory_ownership_is_consistent() const noexcept;

    // Full deterministic biological tick. Controller is injected per call and
    // never stored. See docs/architecture/SIMULATION.md for the phase order and
    // failure contract.
    Status tick(Controller& controller);

    std::uint64_t state_hash() const noexcept;

private:
    enum class SlotState : std::uint8_t {
        Free = 0,
        Active = 1,
        Retired = 2,
    };

    struct OrganismSlot {
        Organism organism{};
        std::uint32_t generation = 0;
        SlotState state = SlotState::Free;
    };

    struct ActionDiagnosticSlot {
        OrganismId organism{};
        ActionExecutionDiagnostics result{};
    };

    struct GravityDiagnosticSlot {
        OrganismId organism{};
        GravityExecutionDiagnostics result{};
    };

    World world_{};
    std::array<OrganismSlot, nw::kMaxOrganisms> organism_slots_{};
    std::array<ActionDiagnosticSlot, nw::kMaxOrganisms>
        action_diagnostics_{};
    std::array<GravityDiagnosticSlot, nw::kMaxOrganisms>
        gravity_diagnostics_{};
    std::array<Plant, nw::kMaxPlants> plant_slots_{};
    std::uint32_t active_organisms_ = 0;
    std::uint32_t active_plants_ = 0;
    PhysiologyTuning tuning_ = kDefaultPhysiologyTuning;
    FloraTuning flora_tuning_ = kDefaultFloraTuning;
    EnvironmentTuning environment_tuning_ = kDefaultEnvironmentTuning;
    // Seed needed by the future derived Environment. It is intentionally not
    // mixed into the current v2 state hash yet; Snapshot v3 will define that.
    std::uint64_t seed_ = 0;
    std::uint64_t tick_count_ = 0;

    const OrganismSlot* find_slot(OrganismId id) const;
    OrganismSlot* find_slot(OrganismId id);
    const Plant* find_plant(PlantId id) const;
    Plant* find_plant(PlantId id);

    std::uint32_t usable_organism_slots() const;
    bool plant_registry_is_valid() const noexcept;
    bool rebuild_plant_overlay_scratch() noexcept;
    bool plant_overlay_matches() const noexcept;
    bool plant_overlay_is_pristine() const noexcept;
    std::uint64_t state_hash_v3() const noexcept;
    Status update_flora(const Environment& environment);
    Status gravity_phase();
    Status validate_plants();
    Status install_plant_overlay(std::uint32_t slot, const Plant& plant);
    void clear_plant_overlay(std::uint32_t slot, const Plant& plant) noexcept;
    bool allocate_slot(OrganismId& out);

    static bool rects_overlap(const Body& a, const Body& b);

    // Returns the deterministic ground cell for a carried item dropped when an
    // organism dies: old body footprint row-major, then the surrounding ring in
    // N, NE, E, SE, S, SW, W, NW order. False when no placeable cell exists.
    bool find_death_drop_cell(const Body& body, int& out_x, int& out_y) const;

    // Stage 04.5 Food Decay phase. Applies exactly one freshness step to every
    // active Food (ground ascending world slot, then carried ascending organism
    // slot and inventory order). Read-only outside item values; no allocation.
    Status decay_items();

    // Preflight only: validates physiology/capacity and fills `positions`
    // without changing World or the registry.
    Status preflight(const Physiology& initial, std::uint32_t count,
                     std::array<Body, nw::kMaxOrganisms>& positions) const;

    // Applies already-staged decisions in ascending organism-slot order.
    // Validates the complete input before mutating anything. Private; not a
    // public Simulation API and not a tick.
    Status move_phase(
        const std::array<ActionCommand, nw::kMaxOrganisms>& commands,
        const std::array<std::uint8_t, nw::kMaxOrganisms>& present,
        std::array<std::uint8_t, nw::kMaxOrganisms>& moved);

    // Scene-setup helpers used only by SimulationSession before the first
    // tick. Not public Simulation API.
    Status spawn_organism_at(const Physiology& initial, int x, int y,
                             OrganismId& out);
    Status dig_cell(int x, int y);
    Status move_soil(int from_x, int from_y, int to_x, int to_y);

    // Test-only access seam for generation-wrap retirement. Not public API.
    friend class SimulationSession;
    friend struct SimulationTestAccess;
    friend struct SnapshotAccess;
};

} // namespace nw

#endif // NEURALWORLD_SIMULATION_H
