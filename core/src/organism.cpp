#include "neuralworld/organism.h"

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

void advance_physiology(Physiology& phys, const PhysiologyTuning& tuning,
                        Milli activity_cost_milli) {
    if (!phys.alive) {
        return;
    }

    std::int64_t cost = static_cast<std::int64_t>(tuning.basal_cost_per_tick);
    if (activity_cost_milli > 0) {
        cost += static_cast<std::int64_t>(activity_cost_milli);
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

    if (phys.age_ticks != std::numeric_limits<std::uint64_t>::max()) {
        ++phys.age_ticks;
    }

    if (phys.health == 0) {
        phys.alive = false;
    }
}

} // namespace nw
