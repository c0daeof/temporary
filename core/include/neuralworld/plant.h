#ifndef NEURALWORLD_PLANT_H
#define NEURALWORLD_PLANT_H

#include <array>
#include <cstdint>
#include <limits>

#include "neuralworld/flora_tuning.h"
#include "neuralworld/limits.h"
#include "neuralworld/milli.h"

namespace nw {

struct PlantId {
    static constexpr std::uint32_t kInvalidSlot = 0xFFFFFFFFu;

    std::uint32_t slot = kInvalidSlot;
    std::uint32_t generation = 0;

    bool is_valid() const noexcept { return slot != kInvalidSlot; }
};

enum class PlantState : std::uint8_t {
    Free = 0,
    Active = 1,
    Retired = 2,
};

enum class PlantSegmentKind : std::uint8_t {
    Root = 0,
    Stem = 1,
    Leaf = 2,
};

struct PlantSegment {
    std::uint32_t cell_index = 0;
    PlantSegmentKind kind = PlantSegmentKind::Root;
    std::uint8_t flags = 0;
    std::uint16_t remaining_tissue_milli = 0;
};

// Plain-data plant entity. Slot state and generation are part of the entity so
// the registry can validate canonical Free/Retired records without a separate
// ID field.
static_assert(sizeof(PlantSegment) == 8,
              "Plant segment layout must remain 8 bytes");

struct Plant {
    PlantState state = PlantState::Free;
    std::uint32_t generation = 0;
    std::uint8_t species = 0;
    std::uint8_t flags = 0;
    std::uint32_t age_ticks = 0;
    Milli biomass_milli = 0;
    Milli max_biomass_milli = 0;
    std::uint8_t segment_count = 0;
    std::array<PlantSegment, kMaxPlantSegments> segments{};
};

constexpr bool plant_segment_is_valid(
    const PlantSegment& segment,
    const FloraSpeciesTuning& species) noexcept {
    if (segment.flags != 0) {
        return false;
    }
    const std::uint32_t tissue = segment.remaining_tissue_milli;
    switch (segment.kind) {
    case PlantSegmentKind::Root:
        return tissue == 0;
    case PlantSegmentKind::Stem:
    case PlantSegmentKind::Leaf:
        return tissue > 0 &&
               tissue <= static_cast<std::uint32_t>(
                             species.max_segment_tissue_milli);
    }
    return false;
}

// Canonical Free/Retired payload: all biological fields zero. The generation
// rules are checked by the registry/snapshot layer.
constexpr bool plant_inactive_payload_is_canonical(
    const Plant& plant) noexcept {
    if (plant.species != 0 || plant.flags != 0 || plant.age_ticks != 0 ||
        plant.biomass_milli != 0 || plant.max_biomass_milli != 0 ||
        plant.segment_count != 0) {
        return false;
    }
    for (const PlantSegment& segment : plant.segments) {
        if (segment.cell_index != 0 ||
            segment.kind != PlantSegmentKind::Root ||
            segment.flags != 0 ||
            segment.remaining_tissue_milli != 0) {
            return false;
        }
    }
    return true;
}

// Validates an Active plant using the supplied tuning. If cell_count is
// provided, every segment cell_index is also checked to be in bounds.
constexpr bool plant_is_valid(
    const Plant& plant, const FloraTuning& tuning,
    std::uint32_t cell_count = std::numeric_limits<std::uint32_t>::max())
    noexcept {
    if (!flora_tuning_is_valid(tuning)) {
        return false;
    }
    switch (plant.state) {
    case PlantState::Free:
    case PlantState::Retired:
        return plant_inactive_payload_is_canonical(plant);
    case PlantState::Active:
        break;
    default:
        return false;
    }
    if (plant.generation == 0 ||
        plant.generation == std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    if (plant.species >= tuning.species_count || plant.flags != 0) {
        return false;
    }
    const FloraSpeciesTuning& species = tuning.species[plant.species];
    if (!flora_species_tuning_is_valid(species)) {
        return false;
    }
    if (plant.max_biomass_milli != species.max_biomass_milli ||
        plant.biomass_milli < 0 ||
        plant.biomass_milli > plant.max_biomass_milli) {
        return false;
    }
    if (plant.segment_count < 1 ||
        plant.segment_count > kMaxPlantSegments) {
        return false;
    }

    std::uint64_t tissue_sum = 0;
    bool has_root = false;
    bool has_stem = false;
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        const PlantSegment& segment = plant.segments[i];
        if (!plant_segment_is_valid(segment, species)) {
            return false;
        }
        if (cell_count != std::numeric_limits<std::uint32_t>::max() &&
            segment.cell_index >= cell_count) {
            return false;
        }
        for (std::uint8_t j = 0; j < i; ++j) {
            if (plant.segments[j].cell_index == segment.cell_index) {
                return false;
            }
        }
        tissue_sum += segment.remaining_tissue_milli;
        has_root = has_root || segment.kind == PlantSegmentKind::Root;
        has_stem = has_stem || segment.kind == PlantSegmentKind::Stem;
    }
    if (!has_root || !has_stem) {
        return false;
    }
    return tissue_sum <= static_cast<std::uint64_t>(plant.biomass_milli);
}

} // namespace nw

#endif // NEURALWORLD_PLANT_H
