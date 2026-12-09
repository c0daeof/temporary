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

    // Stage 04.2 provisional fatigue/load parameters.
    Milli max_fatigue = 100000;              // fatigue cap
    Milli initial_fatigue = 0;               // spawn fatigue
    Milli fatigue_per_move = 100;            // movement-only fatigue
    Milli fatigue_per_carried_mass = 10;     // fatigue per 1000 mass per move
    Milli fatigue_recovery_per_tick = 10;    // passive non-move recovery
    Milli carry_cost_per_mass = 10;          // extra energy per 1000 mass

    // Stage 04.3/04.4 provisional action and capacity parameters.
    Milli eat_action_cost = 0;               // successful Eat energy cost
    Milli base_carry_mass = 2000;            // carry capacity (mass units)
    Milli pickup_action_cost = 5;            // successful Pickup energy cost
    Milli drop_action_cost = 5;              // successful Drop energy cost

    // Stage 04.5 provisional fatigue/rest parameters.
    // fatigue_cost_at_max: extra successful-Move energy at max fatigue.
    // rest_energy_cost_per_tick: extra energy over basal while resting.
    // rest_recovery_per_tick: fatigue recovered by one successful Rest tick.
    Milli fatigue_cost_at_max = 100;
    Milli rest_energy_cost_per_tick = 10;
    Milli rest_recovery_per_tick = 1000;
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
           t.move_cost_per_tick <= kMaxPhysiologyMilli &&
           t.max_fatigue > 0 &&
           t.max_fatigue <= kMaxPhysiologyMilli &&
           t.initial_fatigue >= 0 &&
           t.initial_fatigue <= t.max_fatigue &&
           t.fatigue_per_move >= 0 &&
           t.fatigue_per_move <= kMaxPhysiologyMilli &&
           t.fatigue_per_carried_mass >= 0 &&
           t.fatigue_per_carried_mass <= kMaxPhysiologyMilli &&
           t.fatigue_recovery_per_tick >= 0 &&
           t.fatigue_recovery_per_tick <= kMaxPhysiologyMilli &&
           t.carry_cost_per_mass >= 0 &&
           t.carry_cost_per_mass <= kMaxPhysiologyMilli &&
           t.eat_action_cost >= 0 &&
           t.eat_action_cost <= kMaxPhysiologyMilli &&
           t.base_carry_mass > 0 &&
           t.base_carry_mass <= kMaxPhysiologyMilli &&
           t.pickup_action_cost >= 0 &&
           t.pickup_action_cost <= kMaxPhysiologyMilli &&
           t.drop_action_cost >= 0 &&
           t.drop_action_cost <= kMaxPhysiologyMilli &&
           t.fatigue_cost_at_max >= 0 &&
           t.fatigue_cost_at_max <= t.default_max_energy &&
           t.rest_energy_cost_per_tick >= 0 &&
           t.rest_energy_cost_per_tick <= kMaxPhysiologyMilli &&
           t.rest_recovery_per_tick >= 0 &&
           t.rest_recovery_per_tick <= t.max_fatigue;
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
    20,     // move_cost_per_tick
};

} // namespace nw

#endif // NEURALWORLD_PHYSIOLOGY_TUNING_H
