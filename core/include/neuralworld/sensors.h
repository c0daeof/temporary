#ifndef NEURALWORLD_SENSORS_H
#define NEURALWORLD_SENSORS_H

#include <array>
#include <cstdint>

#include "neuralworld/milli.h"
#include "neuralworld/organism.h"

namespace nw {

class World;
class Simulation;

// Index order for the eight sensor probes.
inline constexpr std::array<MoveDir, 8> kSensorDirections = {
    MoveDir::N,
    MoveDir::NE,
    MoveDir::E,
    MoveDir::SE,
    MoveDir::S,
    MoveDir::SW,
    MoveDir::W,
    MoveDir::NW,
};

// Read-only snapshot of the environment and internal state for one organism.
// Arrays are indexed by kSensorDirections.
struct Sensors {
    std::array<std::int8_t, 8> terrain{};         // -1 OOB, 0 Empty, 1 Soil
    std::array<std::uint8_t, 8> neighbour_body{}; // 1 if another body at probe
    std::array<std::uint8_t, 8> item_present{};   // ground item at probe
    std::array<std::uint8_t, 8> item_is_food{};   // 1 if ground item is food
    std::array<std::uint8_t, 8> item_freshness{}; // normalized 0..255
    std::array<std::uint8_t, 8> plant_present{};  // live Plant segment at probe
    std::array<std::uint8_t, 8> plant_edible{};   // normalized 0..255

    std::int32_t body_x = 0;
    std::int32_t body_y = 0;

    std::uint8_t supported = 0;
    MoveDir last_intent = MoveDir::None;

    Milli energy = 0;
    Milli max_energy = 0;
    Milli health = 0;
    Milli max_health = 0;
    Milli fatigue = 0;
    Milli max_fatigue = 0;
    Milli carried_mass = 0;
    Milli max_carry_mass = 0;
    std::uint8_t carried_items = 0;

    std::uint64_t age_ticks = 0;
    std::uint8_t alive = 0;
};

// Gathers sensors for `self` from `world`. Pure read-only; no allocation, no
// floating point, no RNG, no mutation. `tuning` is read only for the current
// carry capacity (`max_carry_mass`); the default keeps standalone callers and
// tests working.
//
// Returns false (and writes Sensors{}) if self.body is invalid/stale in the
// supplied World or does not reference a 3x3 body.
bool gather_sensors(
    const World& world, const Organism& self, Sensors& out,
    const PhysiologyTuning& tuning = kDefaultPhysiologyTuning);

// Flora-aware overload. Fills plant_present/plant_edible from the selected
// plant segment in each probe cell. The World-only overload above leaves both
// arrays zero, preserving standalone callers and historical behavior.
bool gather_sensors(
    const Simulation& simulation, const Organism& self, Sensors& out,
    const PhysiologyTuning& tuning = kDefaultPhysiologyTuning);

} // namespace nw

#endif // NEURALWORLD_SENSORS_H
