#ifndef NEURALWORLD_ORGANISM_H
#define NEURALWORLD_ORGANISM_H

#include <cstdint>

#include "neuralworld/body_id.h"
#include "neuralworld/inventory.h"
#include "neuralworld/milli.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/status.h"

namespace nw {

// Stable biological identity. Managed by the future simulation registry.
struct OrganismId {
    std::uint32_t slot = 0;
    std::uint32_t generation = 0;
};

// Movement direction. The Move phase of Simulation::tick consumes this; the
// physiology layer itself does not implement movement.
enum class MoveDir : std::uint8_t {
    None = 0,
    N,
    NE,
    E,
    SE,
    S,
    SW,
    W,
    NW,
};

struct Physiology {
    Milli energy = 0;
    Milli max_energy = 0;
    Milli health = 0;
    Milli max_health = 0;
    Milli fatigue = 0;
    Milli max_fatigue = 100000;
    std::uint64_t age_ticks = 0;
    bool alive = false;
};

// Plain-data biological entity. It holds a BodyId value but never dereferences,
// validates or manipulates World. Physical state remains World's responsibility.
struct Organism {
    OrganismId id{};
    BodyId body{};
    Physiology phys{};
    MoveDir intent = MoveDir::None;
    Inventory inventory{};
    // Persistent per-organism Uniform selection counter. Active slots accept
    // any value; Free/Retired payloads are canonical zero.
    std::uint32_t uniform_attempt_counter = 0;
};

// True if all physiological ranges and the alive/dead invariant hold.
bool physiology_is_valid(const Physiology& phys);

// Builds an initial, alive organism from tuning values. Validates the tuning;
// on failure returns an error and leaves `out` zero-initialized.
Status initialize_organism(Organism& out, OrganismId id, BodyId body,
                           const PhysiologyTuning& tuning);

// Energy deficit in milli-units. Derived from energy; never stored.
Milli hunger_milli(const Physiology& phys);

// Applies damage to health. Dead organisms are unaffected. Health reaching zero
// sets the logical death state.
void apply_damage(Physiology& phys, Milli amount);

// Successful-Move energy components (excluding basal and action cost).
// carry_energy_cost: extra energy for carried mass.
// fatigue_energy_cost: extra energy for the current fatigue level.
// movement_energy_cost: total move component = move_cost_per_tick + carry +
// fatigue, using the current `phys.fatigue` before any this-tick increase.
// All integer-only and overflow-safe; the PC Viewer uses the exact same
// functions so displayed predictions cannot drift from Core.
std::int64_t carry_energy_cost(const PhysiologyTuning& tuning,
                               Milli carried_mass_milli) noexcept;
std::int64_t fatigue_energy_cost(const Physiology& phys,
                                 const PhysiologyTuning& tuning) noexcept;
std::int64_t movement_energy_cost(const Physiology& phys,
                                  const PhysiologyTuning& tuning,
                                  Milli carried_mass_milli) noexcept;

// Advances one biological tick for a living organism.
//
// Order:
//   1. spend basal + max(0, activity_cost_milli) + movement_energy_cost (only
//      when `moved`) energy (clamped at 0);
//   2. if energy == 0: subtract starvation damage; else add regeneration;
//   3. clamp health into [0, max_health];
//   4. update fatigue:
//        moved      -> += fatigue_per_move + carried-mass fatigue;
//        resting    -> -= rest_recovery_per_tick;
//        otherwise  -> -= fatigue_recovery_per_tick;
//      clamped into [0, max_fatigue];
//   5. increment age (saturating at UINT64_MAX);
//   6. health == 0 -> alive = false.
//
// Dead organisms are not updated. No random numbers or environmental inputs.
// `activity_cost_milli` is an explicit action cost injected by the interaction
// phase (Eat/Pickup/Drop/Rest); movement cost is owned by this function.
// `resting` must only be true for a successful Rest action. Tuning is expected
// to be valid.
void advance_physiology(Physiology& phys, const PhysiologyTuning& tuning,
                        Milli activity_cost_milli = 0,
                        Milli carried_mass_milli = 0,
                        bool moved = false, bool resting = false);

} // namespace nw

#endif // NEURALWORLD_ORGANISM_H
