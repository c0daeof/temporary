#ifndef NEURALWORLD_ENVIRONMENT_TUNING_H
#define NEURALWORLD_ENVIRONMENT_TUNING_H

#include <cstdint>

namespace nw {

// Compile-time suitability thresholds. They are Core constants, not
// EnvironmentTuning fields and not Snapshot/state fields.
inline constexpr std::int32_t kSuitabilityTemperatureMinMilli = 14000;
inline constexpr std::int32_t kSuitabilityTemperatureMaxMilli = 22000;
inline constexpr std::int32_t kSuitabilityHumidityMinMilli = 450;

constexpr bool environment_is_suitable(std::int32_t temperature_milli,
                                       std::int32_t humidity_milli) noexcept {
    return temperature_milli >= kSuitabilityTemperatureMinMilli &&
           temperature_milli <= kSuitabilityTemperatureMaxMilli &&
           humidity_milli >= kSuitabilityHumidityMinMilli;
}

struct EnvironmentTuning {
    std::uint32_t day_cycle_ticks = 6000;
    std::int32_t temperature_base_milli = 18000;
    std::int32_t temperature_amplitude_milli = 5000;
    std::int32_t humidity_base_milli = 550;
    std::int32_t humidity_amplitude_milli = 150;
    std::uint32_t precipitation_period_ticks = 9000;
    std::uint16_t precipitation_intensity_milli = 300;
    std::uint16_t reserved = 0;
};

inline constexpr EnvironmentTuning kDefaultEnvironmentTuning{};

static_assert(sizeof(EnvironmentTuning) == 28,
              "Environment tuning layout must remain 28 bytes");

struct Environment {
    std::uint16_t day_phase = 0;
    std::int32_t temperature_milli = 0;
    std::int32_t humidity_milli = 0;
    std::uint16_t precipitation_milli = 0;
};

constexpr bool environment_tuning_is_valid(
    const EnvironmentTuning& tuning) noexcept {
    return tuning.day_cycle_ticks >= 1 &&
           tuning.temperature_base_milli >= -1000000 &&
           tuning.temperature_base_milli <= 1000000 &&
           tuning.temperature_amplitude_milli >= 0 &&
           tuning.temperature_amplitude_milli <= 1000000 &&
           tuning.humidity_base_milli >= 0 &&
           tuning.humidity_base_milli <= 1000 &&
           tuning.humidity_amplitude_milli >= 0 &&
           tuning.humidity_amplitude_milli <= 1000 &&
           tuning.precipitation_period_ticks >= 1 &&
           tuning.precipitation_intensity_milli <= 1000 &&
           tuning.reserved == 0;
}

// Precondition: environment_tuning_is_valid(tuning) is true.
Environment derive_environment(std::uint64_t seed, std::uint64_t tick,
                               const EnvironmentTuning& tuning) noexcept;

} // namespace nw

#endif // NEURALWORLD_ENVIRONMENT_TUNING_H
