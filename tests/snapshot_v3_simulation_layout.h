#ifndef NEURALWORLD_TESTS_SNAPSHOT_V3_SIMULATION_LAYOUT_H
#define NEURALWORLD_TESTS_SNAPSHOT_V3_SIMULATION_LAYOUT_H

#include <cstddef>
#include <cstdint>

#include "neuralworld/simulation.h"
#include "neuralworld/snapshot.h"

// Test-only NWS3 SIMULATION layout constants and internal helper declarations.
// These declarations are intentionally absent from the production snapshot.h.
namespace nw::test::snapshot_v3_simulation {

inline constexpr std::size_t kSectionSize = 3104;
inline constexpr std::size_t kTickOffset = 0;
inline constexpr std::size_t kSeedOffset = 8;
inline constexpr std::size_t kPhysiologyOffset = 16;
inline constexpr std::size_t kPhysiologyFieldCount = 21;
inline constexpr std::size_t kFloraOffset = 100;
inline constexpr std::size_t kEnvironmentOffset = 160;
inline constexpr std::size_t kActiveOrganismsOffset = 188;
inline constexpr std::size_t kOrganismsOffset = 192;

inline constexpr std::size_t kOrganismSlotSize = 91;
inline constexpr std::size_t kOrganismSlotCount = nw::kMaxOrganisms;

inline constexpr std::size_t kStateOffset = 0;
inline constexpr std::size_t kGenerationOffset = 1;
inline constexpr std::size_t kIdSlotOffset = 5;
inline constexpr std::size_t kIdGenerationOffset = 9;
inline constexpr std::size_t kBodySlotOffset = 13;
inline constexpr std::size_t kBodyGenerationOffset = 17;
inline constexpr std::size_t kEnergyOffset = 21;
inline constexpr std::size_t kMaxEnergyOffset = 25;
inline constexpr std::size_t kHealthOffset = 29;
inline constexpr std::size_t kMaxHealthOffset = 33;
inline constexpr std::size_t kFatigueOffset = 37;
inline constexpr std::size_t kMaxFatigueOffset = 41;
inline constexpr std::size_t kAgeOffset = 45;
inline constexpr std::size_t kAliveOffset = 53;
inline constexpr std::size_t kIntentOffset = 54;
inline constexpr std::size_t kInventoryOffset = 55;
inline constexpr std::size_t kInventoryCapacity = 4;
inline constexpr std::size_t kUniformCounterOffset = 87;

inline constexpr std::size_t kFloraBiteOffset = 0;
inline constexpr std::size_t kFloraViabilityOffset = 4;
inline constexpr std::size_t kFloraGerminationOffset = 8;
inline constexpr std::size_t kFloraSpeciesCountOffset = 10;
inline constexpr std::size_t kFloraReservedOffset = 11;
inline constexpr std::size_t kFloraSpeciesOffset = 12;
inline constexpr std::size_t kFloraSpeciesSize = 24;
inline constexpr std::size_t kFloraSpeciesCount = 2;

inline constexpr std::size_t kEnvironmentDayCycleOffset = 0;
inline constexpr std::size_t kEnvironmentTemperatureBaseOffset = 4;
inline constexpr std::size_t kEnvironmentTemperatureAmplitudeOffset = 8;
inline constexpr std::size_t kEnvironmentHumidityBaseOffset = 12;
inline constexpr std::size_t kEnvironmentHumidityAmplitudeOffset = 16;
inline constexpr std::size_t kEnvironmentPrecipitationPeriodOffset = 20;
inline constexpr std::size_t kEnvironmentPrecipitationIntensityOffset = 24;
inline constexpr std::size_t kEnvironmentReservedOffset = 26;

inline std::size_t organism_slot_offset(std::size_t slot) {
    return kOrganismsOffset + slot * kOrganismSlotSize;
}

inline std::size_t inventory_slot_offset(std::size_t slot,
                                         std::size_t index) {
    return organism_slot_offset(slot) + kInventoryOffset + index * 8;
}

} // namespace nw::test::snapshot_v3_simulation

namespace nw::snapshot_v3_internal {

SnapshotError write_simulation_section_v3(const Simulation& simulation,
                                          SnapshotSink& sink) noexcept;

SnapshotError parse_simulation_section_v3(SnapshotSource& source,
                                          std::uint64_t section_size,
                                          Simulation& out) noexcept;

SnapshotError parse_world_items_plants_simulation_sections_v3(
    SnapshotSource& source,
    std::uint64_t world_section_size,
    std::uint64_t items_section_size,
    std::uint64_t plants_section_size,
    std::uint64_t simulation_section_size,
    std::uint32_t world_width,
    std::uint32_t world_height,
    std::uint32_t cell_count,
    Simulation& out) noexcept;

} // namespace nw::snapshot_v3_internal

#endif // NEURALWORLD_TESTS_SNAPSHOT_V3_SIMULATION_LAYOUT_H
