#ifndef NEURALWORLD_MILLI_H
#define NEURALWORLD_MILLI_H

#include <cstdint>

namespace nw {

// Fixed-point physiological quantity: 1000 milli-units == 1.0.
// All physiology values are non-negative and bounded by kMaxPhysiologyMilli.
using Milli = std::int32_t;

inline constexpr Milli kMilliPerUnit = 1000;
inline constexpr Milli kMinPhysiologyMilli = 0;
inline constexpr Milli kMaxPhysiologyMilli = 1000000; // 1000.0, provisional cap

// Clamps a wider intermediate value into the valid Milli range.
constexpr Milli clamp_milli(std::int64_t value) {
    if (value < static_cast<std::int64_t>(kMinPhysiologyMilli)) {
        return kMinPhysiologyMilli;
    }
    if (value > static_cast<std::int64_t>(kMaxPhysiologyMilli)) {
        return kMaxPhysiologyMilli;
    }
    return static_cast<Milli>(value);
}

constexpr bool is_valid_milli(std::int64_t value) {
    return value >= static_cast<std::int64_t>(kMinPhysiologyMilli) &&
           value <= static_cast<std::int64_t>(kMaxPhysiologyMilli);
}

// Saturating helpers: results below 0 become 0, above kMax become kMax.
constexpr Milli milli_add_sat(Milli a, Milli b) {
    return clamp_milli(static_cast<std::int64_t>(a) + static_cast<std::int64_t>(b));
}

constexpr Milli milli_sub_sat(Milli a, Milli b) {
    return clamp_milli(static_cast<std::int64_t>(a) - static_cast<std::int64_t>(b));
}

// Integer multiply/divide with int64 intermediate and truncation toward zero.
// Preconditions: denominator > 0 and |value * numerator| fits in int64.
// Invalid denominator returns 0. Result is clamped into the valid range.
constexpr Milli milli_mul_div(Milli value, std::int64_t numerator,
                               std::int64_t denominator) {
    if (denominator <= 0) {
        return kMinPhysiologyMilli;
    }
    return clamp_milli(static_cast<std::int64_t>(value) * numerator / denominator);
}

// Whole-unit conversion. Out-of-range inputs saturate.
constexpr Milli milli_from_whole(std::int64_t whole) {
    constexpr std::int64_t kMaxWhole =
        static_cast<std::int64_t>(kMaxPhysiologyMilli) /
        static_cast<std::int64_t>(kMilliPerUnit);
    if (whole < 0) {
        return kMinPhysiologyMilli;
    }
    if (whole > kMaxWhole) {
        return kMaxPhysiologyMilli;
    }
    return static_cast<Milli>(whole * static_cast<std::int64_t>(kMilliPerUnit));
}

// Truncates toward zero (for non-negative values this is floor).
constexpr std::int32_t milli_to_whole(Milli value) {
    return static_cast<std::int32_t>(value / kMilliPerUnit);
}

} // namespace nw

#endif // NEURALWORLD_MILLI_H
