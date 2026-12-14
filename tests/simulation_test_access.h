#ifndef NEURALWORLD_TESTS_SIMULATION_TEST_ACCESS_H
#define NEURALWORLD_TESTS_SIMULATION_TEST_ACCESS_H

#include <array>
#include <cstdint>

#include "neuralworld/controller.h"
#include "neuralworld/simulation.h"
#include "neuralworld/world.h"
#include "world_test_access.h"

namespace nw {

// Test-only access seam declared as a friend in Simulation. Defined once in
// this shared header to avoid ODR conflicts across test translation units.
// Not part of the public API.
struct SimulationTestAccess {
    static void set_generation(Simulation& sim, std::uint32_t slot,
                               std::uint32_t generation) {
        if (slot < nw::kMaxOrganisms) {
            sim.organism_slots_[slot].generation = generation;
        }
    }

    static void set_state(Simulation& sim, std::uint32_t slot,
                          std::uint8_t state) {
        if (slot < nw::kMaxOrganisms) {
            sim.organism_slots_[slot].state =
                static_cast<Simulation::SlotState>(state);
        }
    }

    static Status run_move_phase(
        Simulation& sim,
        const std::array<ActionCommand, nw::kMaxOrganisms>& commands,
        const std::array<std::uint8_t, nw::kMaxOrganisms>& present,
        std::array<std::uint8_t, nw::kMaxOrganisms>& moved) {
        return sim.move_phase(commands, present, moved);
    }

    // Compatibility wrapper for tests that do not inspect movement outcomes.
    static Status run_move_phase(
        Simulation& sim,
        const std::array<ActionCommand, nw::kMaxOrganisms>& commands,
        const std::array<std::uint8_t, nw::kMaxOrganisms>& present) {
        std::array<std::uint8_t, nw::kMaxOrganisms> moved{};
        return run_move_phase(sim, commands, present, moved);
    }

    static void set_tick_count(Simulation& sim, std::uint64_t value) {
        sim.tick_count_ = value;
    }

    static void set_seed(Simulation& sim, std::uint64_t value) {
        sim.seed_ = value;
    }

    static std::uint8_t organism_state(const Simulation& sim,
                                       std::uint32_t slot) {
        return slot < nw::kMaxOrganisms
                   ? static_cast<std::uint8_t>(
                         sim.organism_slots_[slot].state)
                   : 0U;
    }

    static std::uint32_t organism_generation(const Simulation& sim,
                                             std::uint32_t slot) {
        return slot < nw::kMaxOrganisms
                   ? sim.organism_slots_[slot].generation
                   : 0U;
    }

    static Organism& organism_payload(Simulation& sim,
                                      std::uint32_t slot) {
        return sim.organism_slots_[slot].organism;
    }

    static const Organism& organism_payload(const Simulation& sim,
                                            std::uint32_t slot) {
        return sim.organism_slots_[slot].organism;
    }

    static void set_organism_count(Simulation& sim, std::uint32_t count) {
        sim.active_organisms_ = count;
    }

    static World& world_mut(Simulation& sim) { return sim.world_; }

    static Plant& plant_slot(Simulation& sim, std::uint32_t slot) {
        return sim.plant_slots_[slot];
    }

    static const Plant& plant_slot(const Simulation& sim,
                                   std::uint32_t slot) {
        return sim.plant_slots_[slot];
    }

    static std::uint32_t plant_count(const Simulation& sim) {
        return sim.active_plants_;
    }

    static void set_plant_count(Simulation& sim, std::uint32_t count) {
        sim.active_plants_ = count;
    }

    static std::uint64_t state_hash_v3(const Simulation& sim) {
        return sim.state_hash_v3();
    }

    static Status run_flora(Simulation& sim, const Environment& environment) {
        return sim.update_flora(environment);
    }

    static void set_flora_tuning(Simulation& sim, const FloraTuning& tuning) {
        sim.flora_tuning_ = tuning;
    }

    static void set_physiology_tuning(Simulation& sim,
                                      const PhysiologyTuning& tuning) {
        sim.tuning_ = tuning;
    }

    static void set_environment_tuning(Simulation& sim,
                                       const EnvironmentTuning& tuning) {
        sim.environment_tuning_ = tuning;
    }

    static void set_organism_counter(Simulation& sim, std::uint32_t slot,
                                     std::uint32_t value) {
        if (slot < nw::kMaxOrganisms) {
            sim.organism_slots_[slot].organism.uniform_attempt_counter = value;
        }
    }

    static Organism* organism_slot(Simulation& sim, std::uint32_t slot) {
        if (slot >= nw::kMaxOrganisms) {
            return nullptr;
        }
        Simulation::OrganismSlot& entry = sim.organism_slots_[slot];
        if (entry.state != Simulation::SlotState::Active) {
            return nullptr;
        }
        return &entry.organism;
    }

    // Test fixture helper: clear the target 3x3 footprint, register a physical
    // body, and install an active organism in a Free slot.
    static bool install_organism(Simulation& sim, std::uint32_t slot, int x,
                                 int y, const Physiology& physiology,
                                 MoveDir intent,
                                 std::uint32_t generation = 1) {
        if (slot >= nw::kMaxOrganisms || generation == 0) {
            return false;
        }
        Simulation::OrganismSlot& entry = sim.organism_slots_[slot];
        if (entry.state != Simulation::SlotState::Free) {
            return false;
        }
        for (int dy = 0; dy < 3; ++dy) {
            for (int dx = 0; dx < 3; ++dx) {
                if (!WorldTestAccess::set_cell(sim.world_, x + dx, y + dy,
                                               CellType::Empty)) {
                    return false;
                }
            }
        }
        BodyId body{};
        if (!sim.world_.add_body(Body{x, y, 3, 3}, body).ok()) {
            return false;
        }
        entry.generation = generation;
        entry.state = Simulation::SlotState::Active;
        entry.organism.id = OrganismId{slot, generation};
        entry.organism.body = body;
        entry.organism.phys = physiology;
        entry.organism.intent = intent;
        ++sim.active_organisms_;
        return true;
    }
};

} // namespace nw

#endif // NEURALWORLD_TESTS_SIMULATION_TEST_ACCESS_H
