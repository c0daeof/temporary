#include "test_framework.h"

#include <cstdint>

#include "neuralworld/environment_tuning.h"

namespace {

nw::Environment make_default(std::uint64_t seed, std::uint64_t tick) {
    return nw::derive_environment(seed, tick, nw::kDefaultEnvironmentTuning);
}

void check_environment(const nw::Environment& environment,
                       std::uint16_t day_phase,
                       std::int32_t temperature_milli,
                       std::int32_t humidity_milli,
                       std::uint16_t precipitation_milli) {
    CHECK_EQ(environment.day_phase, day_phase);
    CHECK_EQ(environment.temperature_milli, temperature_milli);
    CHECK_EQ(environment.humidity_milli, humidity_milli);
    CHECK_EQ(environment.precipitation_milli, precipitation_milli);
}

} // namespace

TEST(environment_default_golden_vectors) {
    check_environment(make_default(0, 0), 0, 13000, 400, 169);
    check_environment(make_default(0, 1), 0, 13003, 400, 0);
    check_environment(make_default(0, 2999), 499, 22996, 699, 0);
    check_environment(make_default(0, 3000), 500, 23000, 700, 0);
    check_environment(make_default(0, 3001), 500, 22997, 700, 0);
    check_environment(make_default(0, 5999), 999, 13004, 401, 0);
    check_environment(make_default(0, 6000), 0, 13000, 400, 0);
    check_environment(make_default(0, 9000), 500, 23000, 700, 365);
    check_environment(make_default(0, 18000), 0, 13000, 400, 364);
}

TEST(environment_cycle_boundaries) {
    nw::EnvironmentTuning tuning = nw::kDefaultEnvironmentTuning;
    tuning.precipitation_intensity_milli = 0;

    tuning.day_cycle_ticks = 1;
    for (std::uint64_t tick = 0; tick < 4; ++tick) {
        check_environment(nw::derive_environment(0, tick, tuning), 0, 18000,
                          550, 0);
    }

    tuning.day_cycle_ticks = 2;
    check_environment(nw::derive_environment(0, 0, tuning), 0, 13000, 400, 0);
    check_environment(nw::derive_environment(0, 1, tuning), 500, 23000, 700, 0);
    check_environment(nw::derive_environment(0, 2, tuning), 0, 13000, 400, 0);

    tuning.day_cycle_ticks = 3;
    check_environment(nw::derive_environment(0, 0, tuning), 0, 13000, 400, 0);
    check_environment(nw::derive_environment(0, 1, tuning), 333, 23000, 700, 0);
    check_environment(nw::derive_environment(0, 2, tuning), 666, 18000, 550, 0);
    check_environment(nw::derive_environment(0, 3, tuning), 0, 13000, 400, 0);

    tuning = nw::kDefaultEnvironmentTuning;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).day_phase, 0);
    CHECK_EQ(nw::derive_environment(0, 6, tuning).day_phase, 1);
    CHECK_EQ(nw::derive_environment(0, 5999, tuning).day_phase, 999);
    CHECK_EQ(nw::derive_environment(0, 6000, tuning).day_phase, 0);
}

TEST(environment_temperature_humidity_boundaries) {
    nw::EnvironmentTuning tuning = nw::kDefaultEnvironmentTuning;
    tuning.precipitation_intensity_milli = 0;

    tuning.day_cycle_ticks = 2;
    check_environment(nw::derive_environment(0, 0, tuning), 0, 13000, 400, 0);
    check_environment(nw::derive_environment(0, 1, tuning), 500, 23000, 700, 0);

    tuning.humidity_base_milli = 980;
    tuning.humidity_amplitude_milli = 100;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).humidity_milli, 880);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).humidity_milli, 1000);

    tuning = nw::kDefaultEnvironmentTuning;
    tuning.precipitation_intensity_milli = 0;
    tuning.temperature_base_milli = -1000000;
    tuning.temperature_amplitude_milli = 1000000;
    tuning.day_cycle_ticks = 2;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).temperature_milli, -1000000);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).temperature_milli, 0);

    tuning.temperature_base_milli = 1000000;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).temperature_milli, 0);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).temperature_milli, 1000000);

    tuning.temperature_base_milli = 0;
    tuning.temperature_amplitude_milli = 0;
    tuning.humidity_base_milli = 0;
    tuning.humidity_amplitude_milli = 0;
    check_environment(nw::derive_environment(0, 0, tuning), 0, 0, 0, 0);
    check_environment(nw::derive_environment(0, 1, tuning), 500, 0, 0, 0);

    tuning.humidity_base_milli = 1000;
    tuning.humidity_amplitude_milli = 100;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).humidity_milli, 900);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).humidity_milli, 1000);
}

TEST(environment_precipitation_boundaries) {
    nw::EnvironmentTuning tuning = nw::kDefaultEnvironmentTuning;
    tuning.precipitation_period_ticks = 1;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).precipitation_milli, 169);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).precipitation_milli, 356);

    tuning = nw::kDefaultEnvironmentTuning;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).precipitation_milli, 169);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).precipitation_milli, 0);
    CHECK_EQ(nw::derive_environment(0, 8999, tuning).precipitation_milli, 0);
    CHECK_EQ(nw::derive_environment(0, 9000, tuning).precipitation_milli, 365);
    CHECK_EQ(nw::derive_environment(0, 9001, tuning).precipitation_milli, 0);
    CHECK_EQ(nw::derive_environment(0, 18000, tuning).precipitation_milli, 364);

    tuning.precipitation_period_ticks = 2;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).precipitation_milli, 169);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).precipitation_milli, 0);
    CHECK_NE(nw::derive_environment(0, 2, tuning).precipitation_milli, 0);

    tuning = nw::kDefaultEnvironmentTuning;
    tuning.precipitation_period_ticks = 1;
    tuning.precipitation_intensity_milli = 0;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).precipitation_milli, 0);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).precipitation_milli, 0);

    tuning.precipitation_intensity_milli = 1000;
    CHECK_EQ(nw::derive_environment(0, 0, tuning).precipitation_milli, 566);
    CHECK_EQ(nw::derive_environment(0, 1, tuning).precipitation_milli, 1000);
}

TEST(environment_is_deterministic_and_seed_only_affects_precipitation) {
    const nw::Environment a = make_default(0, 1234);
    const nw::Environment b = make_default(0, 1234);
    CHECK_EQ(a.day_phase, b.day_phase);
    CHECK_EQ(a.temperature_milli, b.temperature_milli);
    CHECK_EQ(a.humidity_milli, b.humidity_milli);
    CHECK_EQ(a.precipitation_milli, b.precipitation_milli);

    const nw::Environment c = make_default(1, 1234);
    CHECK_EQ(a.day_phase, c.day_phase);
    CHECK_EQ(a.temperature_milli, c.temperature_milli);
    CHECK_EQ(a.humidity_milli, c.humidity_milli);

    const nw::Environment d = make_default(0, 0);
    const nw::Environment e = make_default(1, 0);
    CHECK_EQ(d.day_phase, e.day_phase);
    CHECK_EQ(d.temperature_milli, e.temperature_milli);
    CHECK_EQ(d.humidity_milli, e.humidity_milli);
    CHECK_EQ(d.precipitation_milli, 169);
    CHECK_EQ(e.precipitation_milli, 318);
}
