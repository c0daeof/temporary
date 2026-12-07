#include "sim_runner.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

namespace nw::desktop {

struct SimulationRunnerTestAccess {
    static double accumulator(const SimulationRunner& runner) {
        return runner.accumulator_ticks_;
    }

    static void set_accumulator(SimulationRunner& runner, double value) {
        runner.accumulator_ticks_ = value;
    }

    static void set_throw_on_create(SimulationRunner& runner, bool value) {
        runner.test_throw_on_create_ = value;
    }

    static void set_throw_on_reset(SimulationRunner& runner, bool value) {
        runner.test_throw_on_reset_ = value;
    }

    static void set_throw_on_tick(SimulationRunner& runner, bool value) {
        runner.test_throw_on_tick_ = value;
    }

    static void set_throw_on_spawn(SimulationRunner& runner, bool value) {
        runner.test_throw_on_spawn_ = value;
    }
};

} // namespace nw::desktop

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "[FAIL] %s\n", message);
        ++failures;
    }
}

bool nearly_equal(double a, double b) {
    return std::abs(a - b) <= 1e-12;
}

void init_runner(nw::desktop::SimulationRunner& runner) {
    std::string error;
    check(runner.initialize(error), "runner initialization failed");
    if (!error.empty()) {
        std::fprintf(stderr, "runner error: %s\n", error.c_str());
    }
}

void test_paused_start_pause_reset() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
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
    nw::desktop::SimulationRunner a;
    init_runner(a);
    nw::desktop::SimulationRunner b;
    init_runner(b);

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

void test_speed_clamping_and_nonfinite() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);

    runner.set_speed(0.0);
    check(nearly_equal(runner.speed(), nw::desktop::SimulationRunner::kMinSpeed),
          "speed below minimum was not clamped");
    runner.set_speed(-10.0);
    check(nearly_equal(runner.speed(), nw::desktop::SimulationRunner::kMinSpeed),
          "negative speed was not clamped");
    runner.set_speed(1000.0);
    check(nearly_equal(runner.speed(), nw::desktop::SimulationRunner::kMaxSpeed),
          "speed above maximum was not clamped");
    runner.set_speed(std::numeric_limits<double>::quiet_NaN());
    check(nearly_equal(runner.speed(), nw::desktop::SimulationRunner::kMaxSpeed),
          "NaN speed changed the current speed");
    runner.set_speed(std::numeric_limits<double>::infinity());
    check(nearly_equal(runner.speed(), nw::desktop::SimulationRunner::kMaxSpeed),
          "infinite speed changed the current speed");
    runner.set_speed(-std::numeric_limits<double>::infinity());
    check(nearly_equal(runner.speed(), nw::desktop::SimulationRunner::kMaxSpeed),
          "negative infinite speed changed the current speed");
}

void test_wall_dt_rejection_and_clamping() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.start();

    runner.update(-1.0);
    check(runner.simulation().tick_count() == 0, "negative wall_dt advanced");
    runner.update(0.0);
    check(runner.simulation().tick_count() == 0, "zero wall_dt advanced");
    runner.update(std::numeric_limits<double>::quiet_NaN());
    check(runner.simulation().tick_count() == 0, "NaN wall_dt advanced");
    runner.update(std::numeric_limits<double>::infinity());
    check(runner.simulation().tick_count() == 0, "infinite wall_dt advanced");
    runner.update(-std::numeric_limits<double>::infinity());
    check(runner.simulation().tick_count() == 0,
          "negative infinite wall_dt advanced");
    check(runner.executed_ticks_last_update() == 0,
          "rejected wall_dt executed ticks");

    runner.update(1000.0);
    check(runner.simulation().tick_count() == 7,
          "large wall_dt was not clamped to the fixed frame budget");
    check(runner.executed_ticks_last_update() == 7,
          "clamped frame executed the wrong number of ticks");
}

void test_backlog_limit() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.start();
    nw::desktop::SimulationRunnerTestAccess::set_accumulator(runner, 1000.0);
    runner.update(1e-9);

    check(runner.simulation().tick_count() ==
              nw::desktop::SimulationRunner::kMaxTicksPerFrame,
          "backlog test did not hit the per-frame tick cap");
    check(nearly_equal(
              nw::desktop::SimulationRunnerTestAccess::accumulator(runner),
              nw::desktop::SimulationRunner::kMaxAccumulatedTicks),
          "backlog was not capped to the documented maximum");
}

void test_reset_while_running() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const std::uint64_t initial_hash = runner.simulation().state_hash();
    runner.start();
    runner.update(0.25);
    check(runner.simulation().tick_count() == 7,
          "pre-reset runner did not advance");

    std::string error;
    check(runner.reset(error), "running reset failed");
    check(!runner.running(), "reset while running did not pause");
    check(runner.simulation().tick_count() == 0,
          "reset while running did not clear tick");
    check(runner.simulation().organism_count() == 8,
          "reset while running did not restore population");
    check(runner.simulation().state_hash() == initial_hash,
          "reset while running did not restore initial state hash");
    check(runner.executed_ticks_last_update() == 0,
          "reset while running kept the last executed-tick count");
}

void test_tick_exception_stops_runner_and_requires_reset() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.start();
    nw::desktop::SimulationRunnerTestAccess::set_throw_on_tick(runner, true);

    runner.update(0.25);
    check(!runner.running(), "tick exception did not stop runner");
    check(runner.has_error(), "tick exception did not set error");
    check(nearly_equal(
              nw::desktop::SimulationRunnerTestAccess::accumulator(runner), 0.0),
          "tick exception did not clear accumulator");
    check(runner.executed_ticks_last_update() == 0,
          "tick exception still counted an executed tick");
    check(runner.simulation().tick_count() == 0,
          "tick exception unexpectedly advanced tick count");

    runner.update(0.25);
    check(runner.simulation().tick_count() == 0,
          "runner continued damaged simulation after tick exception");

    runner.start();
    check(!runner.running(), "start resumed damaged simulation after tick exception");

    std::string error;
    check(!runner.initialize(error),
          "initialize bypassed tick-exception lock");
    check(runner.has_error(),
          "initialize cleared tick-exception error");
    check(!runner.running(),
          "initialize resumed damaged simulation after tick exception");

    check(runner.reset(error), "reset after tick exception failed");
    check(runner.initialized(), "reset after tick exception not initialized");
    check(!runner.running(), "reset after tick exception left runner running");
    check(!runner.has_error(), "reset after tick exception kept error");
    check(runner.simulation().tick_count() == 0,
          "reset after tick exception did not clear tick");
    check(runner.simulation().organism_count() == 8,
          "reset after tick exception did not restore population");

    runner.start();
    runner.update(0.25);
    check(runner.simulation().tick_count() > 0,
          "runner did not tick after reset following tick exception");
}

void test_create_exception_is_reported_and_recoverable() {
    nw::desktop::SimulationRunner runner;
    nw::desktop::SimulationRunnerTestAccess::set_throw_on_create(runner, true);
    std::string error;
    check(!runner.initialize(error), "create exception was not reported");
    check(!runner.initialized(), "create exception left runner initialized");
    check(runner.has_error(), "create exception did not set error");
    check(!runner.running(), "create exception left runner running");

    nw::desktop::SimulationRunnerTestAccess::set_throw_on_create(runner, false);
    check(runner.initialize(error), "retry after create exception failed");
    check(runner.initialized(), "retry after create exception not initialized");
    check(!runner.has_error(), "retry after create exception kept error");

    runner.start();
    runner.update(0.25);
    check(runner.simulation().tick_count() > 0,
          "runner did not tick after retry create");
}

void test_reset_exception_is_reported_and_recoverable() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    nw::desktop::SimulationRunnerTestAccess::set_throw_on_reset(runner, true);
    std::string error;
    check(!runner.reset(error), "reset exception was not reported");
    check(!runner.initialized(), "reset exception left runner initialized");
    check(runner.has_error(), "reset exception did not set error");
    check(!runner.running(), "reset exception left runner running");

    nw::desktop::SimulationRunnerTestAccess::set_throw_on_reset(runner, false);
    check(runner.reset(error), "retry after reset exception failed");
    check(runner.initialized(), "retry after reset exception not initialized");
    check(!runner.has_error(), "retry after reset exception kept error");
    check(runner.simulation().tick_count() == 0,
          "retry after reset exception did not clear tick");

    runner.start();
    runner.update(0.25);
    check(runner.simulation().tick_count() > 0,
          "runner did not tick after retry reset");
}

void test_spawn_exception_stops_and_reset_recovers() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    nw::desktop::SimulationRunnerTestAccess::set_throw_on_spawn(runner, true);
    std::string error;
    check(!runner.reset(error), "spawn exception was not reported");
    check(!runner.initialized(), "spawn exception left runner initialized");
    check(runner.has_error(), "spawn exception did not set error");
    check(!runner.running(), "spawn exception left runner running");
    check(nearly_equal(
              nw::desktop::SimulationRunnerTestAccess::accumulator(runner), 0.0),
          "spawn exception did not clear accumulator");

    runner.start();
    check(!runner.running(), "start resumed after spawn exception");

    nw::desktop::SimulationRunnerTestAccess::set_throw_on_spawn(runner, false);
    check(runner.reset(error), "reset after spawn exception failed");
    check(runner.initialized(), "reset after spawn exception not initialized");
    check(!runner.has_error(), "reset after spawn exception kept error");
    runner.start();
    runner.update(0.25);
    check(runner.simulation().tick_count() > 0,
          "runner did not tick after reset following spawn exception");
}

} // namespace

int main() {
    test_paused_start_pause_reset();
    test_speed_does_not_change_core_time();
    test_speed_clamping_and_nonfinite();
    test_wall_dt_rejection_and_clamping();
    test_backlog_limit();
    test_reset_while_running();
    test_tick_exception_stops_runner_and_requires_reset();
    test_create_exception_is_reported_and_recoverable();
    test_reset_exception_is_reported_and_recoverable();
    test_spawn_exception_stops_and_reset_recovers();
    if (failures != 0) {
        std::fprintf(stderr, "%d desktop runner check(s) failed\n", failures);
        return 1;
    }
    std::printf("desktop runner tests passed\n");
    return 0;
}
