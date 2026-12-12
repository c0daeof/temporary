#include "neuralworld/environment_tuning.h"

#include <cstdint>

#include "neuralworld/hash.h"

namespace nw {

namespace {

constexpr std::uint8_t kPrepDomain[4] = {0x50U, 0x52U, 0x45U, 0x50U};
constexpr std::uint8_t kEventHashVersion = 1;

std::int64_t triangle_delta(std::uint32_t cycle, std::uint64_t tick,
                            std::int32_t amplitude) noexcept {
    if (cycle == 1) {
        return 0;
    }
    const std::int64_t p = static_cast<std::int64_t>(tick % cycle);
    const std::int64_t half = static_cast<std::int64_t>(cycle / 2);
    const std::int64_t amp = static_cast<std::int64_t>(amplitude);
    if (p <= half) {
        return -amp + (2 * amp * p) / half;
    }
    return amp - (2 * amp * (p - half)) /
                     (static_cast<std::int64_t>(cycle) - half);
}

std::int32_t clamp_temperature(std::int64_t value) noexcept {
    if (value < -1000000) {
        return -1000000;
    }
    if (value > 1000000) {
        return 1000000;
    }
    return static_cast<std::int32_t>(value);
}

std::int32_t clamp_humidity(std::int64_t value) noexcept {
    if (value < 0) {
        return 0;
    }
    if (value > 1000) {
        return 1000;
    }
    return static_cast<std::int32_t>(value);
}

std::uint16_t precipitation_milli(std::uint64_t seed, std::uint64_t tick,
                                  const EnvironmentTuning& tuning) noexcept {
    const std::uint64_t period = tuning.precipitation_period_ticks;
    if (tick % period != 0) {
        return 0;
    }

    Fnv1a64 hash;
    hash.update_bytes(kPrepDomain, sizeof(kPrepDomain));
    hash.update_u8(kEventHashVersion);
    hash.update_u64(seed);
    hash.update_u64(tick);
    hash.update_u32(0xFFFFFFFFU);
    hash.update_u32(0U);
    hash.update_u32(0xFFFFFFFFU);
    hash.update_u32(0U);

    const std::uint64_t draw = hash.value() & 0xFFU;
    const std::uint64_t base = tuning.precipitation_intensity_milli;
    std::uint64_t intensity = (base * (128U + draw)) / 256U;
    if (intensity > 1000U) {
        intensity = 1000U;
    }
    return static_cast<std::uint16_t>(intensity);
}

} // namespace

Environment derive_environment(std::uint64_t seed, std::uint64_t tick,
                               const EnvironmentTuning& tuning) noexcept {
    const std::uint32_t cycle = tuning.day_cycle_ticks;
    const std::uint64_t p = tick % cycle;

    Environment environment{};
    if (cycle != 1) {
        environment.day_phase =
            static_cast<std::uint16_t>((p * 1000U) / cycle);
    }

    environment.temperature_milli = clamp_temperature(
        static_cast<std::int64_t>(tuning.temperature_base_milli) +
        triangle_delta(cycle, tick, tuning.temperature_amplitude_milli));
    environment.humidity_milli = clamp_humidity(
        static_cast<std::int64_t>(tuning.humidity_base_milli) +
        triangle_delta(cycle, tick, tuning.humidity_amplitude_milli));
    environment.precipitation_milli = precipitation_milli(seed, tick, tuning);
    return environment;
}

} // namespace nw
