#ifndef NEURALWORLD_PHYSIOLOGY_TUNING_H
#define NEURALWORLD_PHYSIOLOGY_TUNING_H

#include "neuralworld/milli.h"

namespace nw {

// Centralized provisional physiology parameters. Units are milli-units and
// milli-units per tick. Every value is a simulation hypothesis, not a
// validated biological constant.
//
// Field                       Unit            Valid range              Purpose / hypothesis
// default_max_energy          milli           1..kMaxPhysiologyMilli   energy cap; defines starvation timescale
// default_max_health          milli           1..kMaxPhysiologyMilli   health cap; defines damage budget
// initial_energy              milli           0..default_max_energy    starting reserve; 80000 gives ~8000
//                                                                      ticks at basal cost 10/tick
// initial_health              milli           1..default_max_health    starting health
// basal_cost_per_tick         milli/tick      0..kMaxPhysiologyMilli   idle drain; dominant long-term cost
// starvation_damage_per_tick  milli/tick      0..kMaxPhysiologyMilli   damage at zero energy; 50/tick kills
//                                                                      full health in ~2000 ticks
// regeneration_per_tick       milli/tick      0..kMaxPhysiologyMilli   recovery when energy > 0; kept slower
//                                                                      than starvation damage
// move_cost_per_tick          milli/tick      0..kMaxPhysiologyMilli   cost of one successful movement step;
//                                                                      blocked/None are not charged.
//                                                                      Wired in Stage 02.6d; 2x basal.
struct PhysiologyTuning {
    Milli default_max_energy;
    Milli default_max_health;
    Milli initial_energy;
    Milli initial_health;
    Milli basal_cost_per_tick;
    Milli starvation_damage_per_tick;
    Milli regeneration_per_tick;
    Milli move_cost_per_tick;
};

constexpr bool physiology_tuning_is_valid(const PhysiologyTuning& t) {
    return t.default_max_energy > 0 &&
           t.default_max_energy <= kMaxPhysiologyMilli &&
           t.default_max_health > 0 &&
           t.default_max_health <= kMaxPhysiologyMilli &&
           t.initial_energy >= 0 &&
           t.initial_energy <= t.default_max_energy &&
           t.initial_health > 0 &&
           t.initial_health <= t.default_max_health &&
           t.basal_cost_per_tick >= 0 &&
           t.basal_cost_per_tick <= kMaxPhysiologyMilli &&
           t.starvation_damage_per_tick >= 0 &&
           t.starvation_damage_per_tick <= kMaxPhysiologyMilli &&
           t.regeneration_per_tick >= 0 &&
           t.regeneration_per_tick <= kMaxPhysiologyMilli &&
           t.move_cost_per_tick >= 0 &&
           t.move_cost_per_tick <= kMaxPhysiologyMilli;
}

// Provisional defaults, chosen only for internal consistency and testability.
inline constexpr PhysiologyTuning kDefaultPhysiologyTuning{
    100000, // default_max_energy
    100000, // default_max_health
    80000,  // initial_energy
    100000, // initial_health
    10,     // basal_cost_per_tick
    50,     // starvation_damage_per_tick
    10,     // regeneration_per_tick
    20,     // move_cost_per_tick (reserved)
};

} // namespace nw

#endif // NEURALWORLD_PHYSIOLOGY_TUNING_H
