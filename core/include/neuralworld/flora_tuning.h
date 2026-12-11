#ifndef NEURALWORLD_FLORA_TUNING_H
#define NEURALWORLD_FLORA_TUNING_H

#include <array>
#include <cstdint>

#include "neuralworld/milli.h"

namespace nw {

inline constexpr std::uint8_t kFloraSpeciesCount = 2;
inline constexpr std::int32_t kPlantBiteBiomassMilli = 250;

struct FloraSpeciesTuning {
    std::int32_t max_biomass_milli = 0;
    std::int32_t max_segment_tissue_milli = 0;
    std::int32_t growth_rate_milli = 0;
    std::int32_t regen_rate_milli = 0;
    std::int32_t nutrition_per_1000_biomass_milli = 0;
    std::uint32_t flags = 0;
};

constexpr bool flora_species_tuning_is_valid(
    const FloraSpeciesTuning& species) noexcept {
    return species.max_biomass_milli > 0 &&
           species.max_biomass_milli <= kMaxPhysiologyMilli &&
           species.max_segment_tissue_milli > 0 &&
           species.max_segment_tissue_milli <= 65535 &&
           species.growth_rate_milli >= 0 &&
           species.growth_rate_milli <= 65535 &&
           species.regen_rate_milli >= 0 &&
           species.regen_rate_milli <= 65535 &&
           species.nutrition_per_1000_biomass_milli >= 0 &&
           species.nutrition_per_1000_biomass_milli <=
               kMaxPhysiologyMilli &&
           species.flags == 0;
}

inline constexpr FloraSpeciesTuning kFloraSpeciesA{
    24000, // max_biomass_milli
    6000,  // max_segment_tissue_milli
    8,     // growth_rate_milli
    40,    // regen_rate_milli
    2500,  // nutrition_per_1000_biomass_milli
    0,     // flags
};

inline constexpr FloraSpeciesTuning kFloraSpeciesB{
    63000, // max_biomass_milli
    9000,  // max_segment_tissue_milli
    4,     // growth_rate_milli
    20,    // regen_rate_milli
    2000,  // nutrition_per_1000_biomass_milli
    0,     // flags
};

struct FloraTuning {
    std::int32_t bite_biomass_milli = kPlantBiteBiomassMilli;
    std::int32_t seed_viability_loss_per_tick_milli = 0;
    std::uint16_t seed_germination_rate_q8 = 0;
    std::uint8_t species_count = kFloraSpeciesCount;
    std::uint8_t reserved = 0;
    std::array<FloraSpeciesTuning, kFloraSpeciesCount> species{{
        kFloraSpeciesA,
        kFloraSpeciesB,
    }};
};

inline constexpr FloraTuning kDefaultFloraTuning{};

static_assert(sizeof(FloraSpeciesTuning) == 24,
              "Flora species tuning layout must remain 24 bytes");
static_assert(sizeof(FloraTuning) == 60,
              "Flora tuning layout must remain 60 bytes");

constexpr bool flora_tuning_is_valid(const FloraTuning& tuning) noexcept {
    if (tuning.bite_biomass_milli < 1 ||
        tuning.bite_biomass_milli > 65535) {
        return false;
    }
    if (tuning.seed_viability_loss_per_tick_milli < 0 ||
        tuning.seed_viability_loss_per_tick_milli > 1000) {
        return false;
    }
    if (tuning.seed_germination_rate_q8 > 256) {
        return false;
    }
    if (tuning.species_count != kFloraSpeciesCount ||
        tuning.reserved != 0) {
        return false;
    }
    for (const FloraSpeciesTuning& species : tuning.species) {
        if (!flora_species_tuning_is_valid(species)) {
            return false;
        }
    }
    return true;
}

} // namespace nw

#endif // NEURALWORLD_FLORA_TUNING_H
