#include "neuralworld/organism.h"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace nw {

bool physiology_is_valid(const Physiology& phys) {
    if (phys.max_energy <= 0 || phys.max_energy > kMaxPhysiologyMilli) {
        return false;
    }
    if (phys.max_health <= 0 || phys.max_health > kMaxPhysiologyMilli) {
        return false;
    }
    if (phys.energy < 0 || phys.energy > phys.max_energy) {
        return false;
    }
    if (phys.health < 0 || phys.health > phys.max_health) {
        return false;
    }
    if (phys.max_fatigue <= 0 || phys.max_fatigue > kMaxPhysiologyMilli) {
        return false;
    }
    if (phys.fatigue < 0 || phys.fatigue > phys.max_fatigue) {
        return false;
    }
    if (phys.alive && phys.health <= 0) {
        return false;
    }
    if (!phys.alive && phys.health > 0) {
        return false;
    }
    return true;
}

Status initialize_organism(Organism& out, OrganismId id, BodyId body,
                           const PhysiologyTuning& tuning) {
    out = Organism{};
    if (!physiology_tuning_is_valid(tuning)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid physiology tuning");
    }
    out.id = id;
    out.body = body;
    out.phys.max_energy = tuning.default_max_energy;
    out.phys.max_health = tuning.default_max_health;
    out.phys.energy = tuning.initial_energy;
    out.phys.health = tuning.initial_health;
    out.phys.max_fatigue = tuning.max_fatigue;
    out.phys.fatigue = tuning.initial_fatigue;
    out.phys.age_ticks = 0;
    out.phys.alive = true;
    out.intent = MoveDir::None;
    return Status::success();
}

Milli hunger_milli(const Physiology& phys) {
    if (phys.max_energy > phys.energy) {
        return static_cast<Milli>(phys.max_energy - phys.energy);
    }
    return 0;
}

void apply_damage(Physiology& phys, Milli amount) {
    if (!phys.alive || amount <= 0) {
        return;
    }
    std::int64_t health = static_cast<std::int64_t>(phys.health) -
                          static_cast<std::int64_t>(amount);
    if (health < 0) {
        health = 0;
    }
    if (health > phys.max_health) {
        health = phys.max_health;
    }
    phys.health = static_cast<Milli>(health);
    if (phys.health == 0) {
        phys.alive = false;
    }
}

std::int64_t carry_energy_cost(const PhysiologyTuning& tuning,
                               Milli carried_mass_milli) noexcept {
    const Milli carried = carried_mass_milli > 0 ? carried_mass_milli : 0;
    if (carried == 0 || tuning.carry_cost_per_mass <= 0) {
        return 0;
    }
    return static_cast<std::int64_t>(milli_mul_div(
        carried, tuning.carry_cost_per_mass, kMilliPerUnit));
}

std::int64_t fatigue_energy_cost(const Physiology& phys,
                                 const PhysiologyTuning& tuning) noexcept {
    if (phys.fatigue <= 0 || tuning.fatigue_cost_at_max <= 0 ||
        tuning.max_fatigue <= 0) {
        return 0;
    }
    return static_cast<std::int64_t>(milli_mul_div(
        phys.fatigue, tuning.fatigue_cost_at_max, tuning.max_fatigue));
}

std::int64_t movement_energy_cost(const Physiology& phys,
                                  const PhysiologyTuning& tuning,
                                  Milli carried_mass_milli) noexcept {
    return static_cast<std::int64_t>(tuning.move_cost_per_tick) +
           carry_energy_cost(tuning, carried_mass_milli) +
           fatigue_energy_cost(phys, tuning);
}

void advance_physiology(Physiology& phys, const PhysiologyTuning& tuning,
                        Milli activity_cost_milli,
                        Milli carried_mass_milli, bool moved, bool resting) {
    if (!phys.alive) {
        return;
    }

    const Milli carried_mass =
        carried_mass_milli > 0 ? carried_mass_milli : 0;
    std::int64_t cost = static_cast<std::int64_t>(tuning.basal_cost_per_tick);
    if (activity_cost_milli > 0) {
        cost += static_cast<std::int64_t>(activity_cost_milli);
    }
    if (moved) {
        cost += movement_energy_cost(phys, tuning, carried_mass);
    }

    std::int64_t energy = static_cast<std::int64_t>(phys.energy) - cost;
    if (energy < 0) {
        energy = 0;
    }
    if (energy > phys.max_energy) {
        energy = phys.max_energy;
    }
    phys.energy = static_cast<Milli>(energy);

    std::int64_t health = phys.health;
    if (phys.energy == 0) {
        health -= static_cast<std::int64_t>(tuning.starvation_damage_per_tick);
    } else {
        health += static_cast<std::int64_t>(tuning.regeneration_per_tick);
    }
    if (health < 0) {
        health = 0;
    }
    if (health > phys.max_health) {
        health = phys.max_health;
    }
    phys.health = static_cast<Milli>(health);

    if (moved) {
        const Milli extra =
            milli_mul_div(carried_mass, tuning.fatigue_per_carried_mass,
                          kMilliPerUnit);
        const std::int64_t increased =
            static_cast<std::int64_t>(phys.fatigue) +
            static_cast<std::int64_t>(tuning.fatigue_per_move) + extra;
        phys.fatigue = static_cast<Milli>(std::min<std::int64_t>(
            increased, phys.max_fatigue));
    } else if (resting) {
        phys.fatigue = static_cast<Milli>(std::max<std::int64_t>(
            static_cast<std::int64_t>(phys.fatigue) -
                tuning.rest_recovery_per_tick,
            0));
    } else {
        phys.fatigue = static_cast<Milli>(std::max<std::int64_t>(
            static_cast<std::int64_t>(phys.fatigue) -
                tuning.fatigue_recovery_per_tick,
            0));
    }

    if (phys.age_ticks != std::numeric_limits<std::uint64_t>::max()) {
        ++phys.age_ticks;
    }

    if (phys.health == 0) {
        phys.alive = false;
    }
}

} // namespace nw
