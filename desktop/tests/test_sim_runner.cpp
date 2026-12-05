#include "sim_runner.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "[FAIL] %s\n", message);
        ++failures;
    }
}

nw::desktop::SimulationRunner make_runner() {
    nw::desktop::SimulationRunner runner;
    std::string error;
    check(runner.initialize(error), "runner initialization failed");
    if (!error.empty()) {
        std::fprintf(stderr, "runner error: %s\n", error.c_str());
    }
    return runner;
}

void test_paused_start_pause_reset() {
    nw::desktop::SimulationRunner runner = make_runner();
    check(runner.simulation().tick_count() == 0, "initial tick must be zero");
    check(runner.simulation().organism_count() == 8, "demo population must be 8");

    runner.update(1.0);
    check(runner.simulation().tick_count() == 0, "paused runner advanced");

    runner.start();
    runner.update(0.25);
    check(runner.running(), "start did not set running");
    check(runner.simulation().tick_count() == 7,
          "0.25s at 1x must execute 7 fixed ticks");
    check(runner.executed_ticks_last_update() == 7,
          "executed tick counter mismatch");

    runner.pause();
    runner.update(1.0);
    check(runner.simulation().tick_count() == 7, "paused runner advanced again");

    std::string error;
    check(runner.reset(error), "reset failed");
    check(!runner.running(), "reset must leave the runner paused");
    check(runner.simulation().tick_count() == 0, "reset did not clear tick");
    check(runner.simulation().organism_count() == 8,
          "reset did not restore demo population");
}

void test_speed_does_not_change_core_time() {
    nw::desktop::SimulationRunner a = make_runner();
    nw::desktop::SimulationRunner b = make_runner();

    a.set_speed(1.0);
    b.set_speed(2.0);
    a.start();
    b.start();
    a.update(0.25);
    b.update(0.125);

    check(a.simulation().tick_count() == b.simulation().tick_count(),
          "different wall-clock speed produced different tick counts");
    check(a.simulation().tick_count() == 7, "unexpected tick count at 1x");
    check(a.simulation().state_hash() == b.simulation().state_hash(),
          "equal executed tick counts must preserve Core state hash");
}

void test_accumulator_bounds() {
    nw::desktop::SimulationRunner runner = make_runner();
    runner.set_speed(8.0);
    runner.start();
    runner.update(1000.0);
    check(runner.simulation().tick_count() <=
              nw::desktop::SimulationRunner::kMaxTicksPerFrame,
          "per-frame tick cap was exceeded");
    check(runner.simulation().tick_count() > 0, "cap prevented all ticks");
}

} // namespace

int main() {
    test_paused_start_pause_reset();
    test_speed_does_not_change_core_time();
    test_accumulator_bounds();
    if (failures != 0) {
        std::fprintf(stderr, "%d desktop runner check(s) failed\n", failures);
        return 1;
    }
    std::printf("desktop runner tests passed\n");
    return 0;
}
