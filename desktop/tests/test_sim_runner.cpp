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

void test_step_executes_exactly_one_tick_when_paused() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    std::string error;
    check(runner.step(error), "step while paused failed");
    check(runner.simulation().tick_count() == 1,
          "step must execute exactly one tick");
    check(runner.executed_ticks_last_update() == 1,
          "step did not report one executed tick");
    check(runner.last_tick_count() == 1, "step did not update last tick");

    check(runner.step(error), "second step failed");
    check(runner.simulation().tick_count() == 2,
          "second step must execute exactly one more tick");

    runner.start();
    const std::uint64_t before = runner.simulation().tick_count();
    check(!runner.step(error), "step while running must be rejected");
    check(runner.simulation().tick_count() == before,
          "rejected step changed the tick count");

    runner.pause();
    check(runner.step(error), "step after pause failed");
    check(runner.simulation().tick_count() == before + 1,
          "step after pause did not execute one tick");
}

void test_demo_scene_has_real_items_and_stats() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    check(runner.simulation().organism_count() == 8,
          "demo population must be 8");
    check(runner.alive_organism_count() == 8,
          "all demo organisms must start alive");
    check(runner.ground_food_count() > 0,
          "demo scene must contain ground food");
    check(runner.ground_item_count() >= runner.ground_food_count(),
          "ground item count cannot be less than ground food count");
    check(runner.ground_food_total_quantity() ==
              static_cast<std::uint64_t>(runner.ground_food_count()) * 5ULL,
          "demo food quantity must match five units per item");
}

void test_reset_restores_identical_demo_scene() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const std::uint64_t initial_hash = runner.simulation().state_hash();
    const std::size_t initial_food = runner.ground_food_count();
    const std::uint64_t initial_units = runner.ground_food_total_quantity();

    runner.start();
    runner.update(0.25);
    runner.pause();
    check(runner.simulation().tick_count() == 7,
          "pre-reset simulation did not advance");

    std::string error;
    check(runner.reset(error), "reset failed");
    check(runner.simulation().tick_count() == 0, "reset did not clear tick");
    check(runner.simulation().state_hash() == initial_hash,
          "reset did not restore the deterministic initial scene");
    check(runner.ground_food_count() == initial_food,
          "reset did not restore the ground food count");
    check(runner.ground_food_total_quantity() == initial_units,
          "reset did not restore the ground food quantity");
}

void test_speed_changes_ticks_per_frame_not_timestep() {
    nw::desktop::SimulationRunner slow;
    nw::desktop::SimulationRunner fast;
    nw::desktop::SimulationRunner manual;
    init_runner(slow);
    init_runner(fast);
    init_runner(manual);

    slow.set_speed(1.0);
    fast.set_speed(2.0);
    slow.start();
    fast.start();
    slow.update(0.25);
    fast.update(0.25);

    check(slow.simulation().tick_count() == 7,
          "1x must execute seven fixed ticks for 0.25s");
    check(fast.simulation().tick_count() == 15,
          "2x must execute fifteen fixed ticks for 0.25s");
    check(fast.simulation().tick_count() > slow.simulation().tick_count(),
          "higher speed must execute more ticks per frame");

    std::string error;
    for (std::uint64_t i = 0; i < fast.simulation().tick_count(); ++i) {
        check(manual.step(error), "manual step failed");
    }
    check(fast.simulation().tick_count() == manual.simulation().tick_count(),
          "speed changed the per-tick work, not just the tick count");
    check(fast.simulation().state_hash() == manual.simulation().state_hash(),
          "accelerated ticks must match the same number of fixed ticks");
}

void test_max_ticks_per_frame_caps_execution() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_max_ticks_per_frame(3);
    check(runner.max_ticks_per_frame() == 3,
          "max ticks per frame was not stored");
    runner.start();
    runner.update(1.0);
    check(runner.simulation().tick_count() == 3,
          "frame tick cap was not applied");
    check(runner.executed_ticks_last_update() == 3,
          "executed tick counter ignored the frame cap");

    runner.set_max_ticks_per_frame(0);
    check(runner.max_ticks_per_frame() == 1,
          "zero frame cap must clamp to one tick");
    runner.set_max_ticks_per_frame(
        nw::desktop::SimulationRunner::kMaxTicksPerFrame + 10);
    check(runner.max_ticks_per_frame() ==
              nw::desktop::SimulationRunner::kMaxTicksPerFrame,
          "oversized frame cap must clamp to the hard maximum");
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
    test_step_executes_exactly_one_tick_when_paused();
    test_demo_scene_has_real_items_and_stats();
    test_reset_restores_identical_demo_scene();
    test_speed_changes_ticks_per_frame_not_timestep();
    test_max_ticks_per_frame_caps_execution();
    if (failures != 0) {
        std::fprintf(stderr, "%d desktop runner check(s) failed\n", failures);
        return 1;
    }
    std::printf("desktop runner tests passed\n");
    return 0;
}
