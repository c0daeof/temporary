#include "sim_runner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "neuralworld/neural_factory.h"
#include "neuralworld/physiology_tuning.h"
#include "neuralworld/sensors.h"
#include "../../tests/neural_controller_test_access.h"
#include "../../tests/simulation_session_test_access.h"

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

    static nw::SimulationSession& session(SimulationRunner& runner) {
        return runner.session_;
    }

    static nw::Config& config(SimulationRunner& runner) {
        return runner.config_;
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

nw::Physiology make_desktop_physiology() {
    nw::Physiology physiology{};
    physiology.energy = nw::kDefaultPhysiologyTuning.initial_energy;
    physiology.max_energy = nw::kDefaultPhysiologyTuning.default_max_energy;
    physiology.health = nw::kDefaultPhysiologyTuning.initial_health;
    physiology.max_health = nw::kDefaultPhysiologyTuning.default_max_health;
    physiology.max_fatigue = nw::kDefaultPhysiologyTuning.max_fatigue;
    physiology.age_ticks = 0;
    physiology.alive = true;
    return physiology;
}

nw::NetworkResult failing_neural_factory(
    nw::Network& out, const nw::NetworkBuildContext& context) noexcept {
    (void)context;
    out.clear();
    nw::NetworkResult result{};
    result.error = nw::NetworkError::CapacityExhausted;
    return result;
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

using BodyPosition = std::pair<int, int>;

std::vector<BodyPosition> body_positions(
    const nw::desktop::SimulationRunner& runner) {
    std::vector<BodyPosition> positions;
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = runner.simulation().organism(id);
        const nw::Body* body =
            organism == nullptr
                ? nullptr
                : runner.simulation().world().body(organism->body);
        positions.emplace_back(body == nullptr ? std::pair<int, int>{0, 0}
                                               : BodyPosition{body->x, body->y});
    }
    return positions;
}

int changed_positions(const std::vector<BodyPosition>& before,
                      const std::vector<BodyPosition>& after) {
    int changed = 0;
    const std::size_t count = std::min(before.size(), after.size());
    for (std::size_t i = 0; i < count; ++i) {
        if (before[i] != after[i]) {
            ++changed;
        }
    }
    return changed;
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
    check(!runner.demo_movement_enabled(),
          "create failure fell back to Demo Wander");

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

void test_demo_movement_moves_organisms() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    check(!runner.demo_movement_enabled(),
          "production default must use NeuralController, not Demo Wander");
    runner.set_demo_movement_enabled(true);
    check(runner.demo_movement_enabled(),
          "Demo Wander must be explicitly enableable");
    const std::vector<BodyPosition> before = body_positions(runner);
    const std::vector<nw::OrganismId> ids = runner.organism_ids();
    std::vector<bool> ever_moved(ids.size(), false);

    std::string error;
    for (int i = 0; i < 200; ++i) {
        if (!runner.step(error)) {
            break;
        }
        for (std::size_t index = 0; index < ids.size(); ++index) {
            if (runner.action_diagnostics(ids[index]).valid &&
                runner.action_diagnostics(ids[index]).moved) {
                ever_moved[index] = true;
            }
        }
    }
    check(runner.simulation().tick_count() == 200,
          "demo movement run did not execute 200 ticks");

    const std::vector<BodyPosition> after = body_positions(runner);
    const int final_changed = changed_positions(before, after);
    check(final_changed > 0,
          "no organism changed final position while demo movement was enabled");
    int moved = 0;
    for (bool flag : ever_moved) {
        if (flag) {
            ++moved;
        }
    }
    // A stuck organism is legitimate: the temporary source never bypasses
    // collision/space validation. Require a clear majority to have executed a
    // successful Move command. Under Gravity a floor Move may be returned to
    // the same coordinate in the same tick, so final-position-only counting is
    // not sufficient.
    check(moved >= static_cast<int>(before.size()) / 2,
          "too few demo organisms moved over 200 deterministic ticks");
}

void test_gravity_diagnostics_are_separate_from_action_diagnostics() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const std::vector<nw::OrganismId> ids = runner.organism_ids();
    check(!ids.empty(), "D2 scene has no organisms for gravity diagnostics");
    for (const nw::OrganismId id : ids) {
        check(!runner.gravity_diagnostics(id).valid,
              "gravity diagnostics must be invalid before the first tick");
        check(!runner.action_diagnostics(id).valid,
              "action diagnostics must be invalid before the first tick");
    }
    std::string error;
    check(runner.step(error), "D2 first production tick failed");
    for (const nw::OrganismId id : ids) {
        const nw::GravityExecutionDiagnostics gravity =
            runner.gravity_diagnostics(id);
        const nw::GravityExecutionDiagnostics core =
            runner.simulation().last_gravity_diagnostics(id);
        const nw::ActionExecutionDiagnostics action =
            runner.action_diagnostics(id);
        check(gravity.valid, "missing Core gravity diagnostics after tick");
        check(gravity.fell == core.fell,
              "Desktop gravity diagnostics diverged from Core");
        check(core.valid, "missing Core gravity validity after tick");
        check(action.valid,
              "missing Core action diagnostics after first D2 tick");
        check(runner.simulation().organism(id) != nullptr,
              "D2 organism missing after tick");
    }
}

void test_demo_movement_is_deterministic() {
    nw::desktop::SimulationRunner first;
    nw::desktop::SimulationRunner second;
    init_runner(first);
    init_runner(second);
    first.set_demo_movement_enabled(true);
    second.set_demo_movement_enabled(true);

    std::string error;
    for (int i = 0; i < 120; ++i) {
        check(first.step(error), "first deterministic step failed");
        check(second.step(error), "second deterministic step failed");
    }
    check(first.simulation().state_hash() == second.simulation().state_hash(),
          "same seed and ticks produced different state hashes");
    check(body_positions(first) == body_positions(second),
          "same seed and ticks produced different organism positions");
}

void test_disabling_demo_returns_to_neural_controller() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::OrganismId id = runner.organism_ids().front();
    runner.set_demo_movement_enabled(true);
    std::string error;
    for (int i = 0; i < 60; ++i) {
        check(runner.step(error), "demo step failed");
    }
    check(runner.network(id) == nullptr,
          "Demo Wander unexpectedly bound NeuralController");
    check(!runner.neural_intent(id).available,
          "Demo Wander produced a neural intent");

    runner.set_demo_movement_enabled(false);
    check(!runner.demo_movement_enabled(),
          "demo mode toggle did not turn off");
    check(!runner.neural_intent(id).available,
          "stale neural intent was shown before the next neural tick");
    check(runner.step(error), "neural step after demo mode failed");
    check(runner.network(id) != nullptr,
          "disabling demo mode did not bind the production NeuralController");
    const nw::desktop::SimulationRunner::NeuralIntentDiagnostics intent =
        runner.neural_intent(id);
    check(intent.available,
          "NeuralController tick did not produce neural intent");
    const nw::ActionExecutionDiagnostics execution =
        runner.action_diagnostics(id);
    check(execution.valid, "Core action diagnostics missing after neural tick");
    check(execution.command.action == intent.action &&
              execution.command.move == intent.move,
          "Core command does not match NeuralController intent");
    check(runner.simulation().tick_count() == 61,
          "ticks did not continue across the source switch");
}

void test_selection_and_stats_are_read_only() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    check(runner.organism_ids().empty() == false,
          "demo runner has no organisms");

    const nw::OrganismId id = runner.organism_ids().front();
    const nw::Organism* organism = runner.simulation().organism(id);
    check(organism != nullptr, "selected organism is missing");
    if (organism == nullptr) {
        return;
    }
    const nw::Body* body = runner.simulation().world().body(organism->body);
    check(body != nullptr, "selected organism body is missing");
    if (body == nullptr) {
        return;
    }

    const std::uint64_t hash_before = runner.simulation().state_hash();
    nw::OrganismId resolved{};
    const bool found = runner.organism_at_cell(body->x + 1, body->y + 1,
                                               resolved);
    check(found, "cell inside an organism body did not resolve");
    check(resolved.slot == id.slot && resolved.generation == id.generation,
          "resolved organism id mismatch");
    check(runner.organism_at_cell(body->x - 1, body->y - 1, resolved) == false ||
              (resolved.slot != id.slot),
          "cell outside the body resolved to the same organism");

    (void)runner.alive_organism_count();
    (void)runner.ground_item_count();
    (void)runner.ground_food_count();
    (void)runner.ground_food_total_quantity();
    (void)runner.inventory_item_count();
    (void)runner.simulation().organism(id);
    (void)runner.simulation().inventory_mass(id);
    check(runner.simulation().state_hash() == hash_before,
          "read-only viewer queries changed the simulation state hash");
}


void test_neural_network_data_is_read_only() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::OrganismId id = runner.organism_ids().front();
    check(!runner.demo_movement_enabled(),
          "production default must use NeuralController");
    std::string error;
    check(runner.step(error), "default neural step failed");

    const nw::Network* network = runner.network(id);
    check(network != nullptr, "production default did not bind network");
    if (network == nullptr) {
        return;
    }
    check(network->input_schema_version() == 3u,
          "unexpected input schema version");
    check(network->output_schema_version() == 3u,
          "unexpected output schema version");
    check(network->active_neuron_count() ==
              nw::kNeuralInputChannels + nw::kNeuralOutputChannels,
          "unexpected active neuron count");
    check(network->active_synapse_count() == 80,
          "default network synapse count changed");
    check(network->input_channel_count() == nw::kNeuralInputChannels,
          "unexpected input channel count");
    check(network->output_channel_count() == nw::kNeuralOutputChannels,
          "unexpected output channel count");

    const std::uint64_t hash_before = runner.simulation().state_hash();
    (void)runner.network(id);
    (void)runner.neural_intent(id);
    (void)runner.action_diagnostics(id);
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        (void)network->neuron_at_slot(slot);
    }
    for (std::uint16_t slot = 0; slot < nw::kMaxSynapsesPerNetwork; ++slot) {
        (void)network->synapse_at_slot(slot);
    }
    check(runner.simulation().state_hash() == hash_before,
          "read-only network/diagnostic inspection changed the state hash");

    nw::desktop::SimulationRunner demo;
    init_runner(demo);
    const nw::OrganismId demo_id = demo.organism_ids().front();
    demo.set_demo_movement_enabled(true);
    for (int i = 0; i < 20; ++i) {
        check(demo.step(error), "demo step failed");
    }
    check(demo.network(demo_id) == nullptr,
          "Demo Wander bound NeuralController");
    check(!demo.neural_intent(demo_id).available,
          "Demo Wander produced neural intent");
    check(demo.action_diagnostics(demo_id).valid,
          "Demo Wander did not produce Core execution diagnostics");
}


constexpr std::array<std::pair<int, int>, 8> kDirectionVectors{{
    {0, -1}, {1, -1}, {1, 0}, {1, 1},
    {0, 1},  {-1, 1}, {-1, 0}, {-1, -1}}};

bool find_adjacent_ground_item(const nw::desktop::SimulationRunner& runner,
                               nw::OrganismId& out_id, nw::MoveDir& out_dir,
                               nw::ItemId& out_item, int& out_x, int& out_y) {
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = runner.simulation().organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const nw::Body* body =
            runner.simulation().world().body(organism->body);
        if (body == nullptr) {
            continue;
        }
        const int cx = body->x + 1;
        const int cy = body->y + 1;
        for (std::size_t i = 0; i < kDirectionVectors.size(); ++i) {
            const int px = cx + 2 * kDirectionVectors[i].first;
            const int py = cy + 2 * kDirectionVectors[i].second;
            nw::ItemId item{};
            if (runner.simulation().world().item_at(px, py, &item)) {
                out_id = id;
                out_dir = nw::kSensorDirections[i];
                out_item = item;
                out_x = px;
                out_y = py;
                return true;
            }
        }
    }
    return false;
}

bool advance_until_adjacent(nw::desktop::SimulationRunner& runner,
                            nw::OrganismId& out_id, nw::MoveDir& out_dir,
                            nw::ItemId& out_item, int& out_x, int& out_y) {
    for (int i = 0; i < 4000; ++i) {
        if (find_adjacent_ground_item(runner, out_id, out_dir, out_item,
                                      out_x, out_y)) {
            return true;
        }
        std::string error;
        if (!runner.step(error)) {
            return false;
        }
    }
    return false;
}

void test_manual_pickup_and_drop_through_core() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    check(!runner.demo_movement_enabled(),
          "production default must not enable Demo Wander");
    runner.set_demo_movement_enabled(true);
    check(runner.demo_movement_enabled(),
          "manual test control requires explicit Demo Wander mode");

    nw::OrganismId id{};
    nw::MoveDir pickup_dir = nw::MoveDir::None;
    nw::ItemId item{};
    int pickup_x = 0;
    int pickup_y = 0;
    check(advance_until_adjacent(runner, id, pickup_dir, item, pickup_x,
                                 pickup_y),
          "no organism ever became adjacent to a ground item");
    if (id.generation == 0) {
        return;
    }
    const nw::Organism* before = runner.simulation().organism(id);
    check(before != nullptr, "selected organism missing before pickup");
    if (before == nullptr) {
        return;
    }
    const std::size_t before_inventory = before->inventory.size();

    nw::ActionCommand pickup{};
    pickup.move = pickup_dir;
    pickup.action = nw::ActionKind::Pickup;
    check(runner.queue_manual_command(id, pickup),
          "manual pickup command was not accepted");
    check(runner.manual_command_pending(),
          "manual command was not queued");
    const std::uint64_t before_hash = runner.simulation().state_hash();
    std::string error;
    check(runner.step(error), "manual pickup tick failed");
    check(!runner.manual_command_pending(),
          "manual command was not consumed");
    check(runner.simulation().state_hash() != before_hash,
          "manual pickup did not change Core state");
    {
        const nw::ActionExecutionDiagnostics pickup_result =
            runner.action_diagnostics(id);
        check(pickup_result.valid &&
                  pickup_result.command.action == nw::ActionKind::Pickup &&
                  pickup_result.command.move == pickup_dir &&
                  pickup_result.picked && !pickup_result.moved,
              "pickup diagnostics do not match the executed Core command");
    }

    const nw::Organism* after = runner.simulation().organism(id);
    check(after != nullptr, "selected organism missing after pickup");
    if (after == nullptr) {
        return;
    }
    check(after->inventory.size() == before_inventory + 1,
          "pickup did not add exactly one inventory item");
    check(after->inventory.contains(item),
          "pickup did not reference the same ItemId");
    check(runner.simulation().world().item_is_carried(item),
          "picked item is not carried");
    check(!runner.simulation().world().item_at(pickup_x, pickup_y, nullptr),
          "picked item is still on the ground cell");
    check(runner.inventory_item_count() >= 1,
          "carried item statistic did not update");
    check(runner.total_carried_mass() > 0,
          "carried mass statistic did not update");

    // Drop the same ItemId into a placeable probe cell.
    const nw::Body* body = runner.simulation().world().body(after->body);
    check(body != nullptr, "organism body missing before drop");
    if (body == nullptr) {
        return;
    }
    const int cx = body->x + 1;
    const int cy = body->y + 1;
    nw::MoveDir drop_dir = nw::MoveDir::None;
    int drop_x = 0;
    int drop_y = 0;
    for (std::size_t i = 0; i < kDirectionVectors.size(); ++i) {
        const int px = cx + 2 * kDirectionVectors[i].first;
        const int py = cy + 2 * kDirectionVectors[i].second;
        if (runner.simulation().world().can_place_item(px, py)) {
            drop_dir = nw::kSensorDirections[i];
            drop_x = px;
            drop_y = py;
            break;
        }
    }
    check(drop_dir != nw::MoveDir::None, "no placeable drop target found");
    if (drop_dir == nw::MoveDir::None) {
        return;
    }

    nw::ActionCommand drop{};
    drop.move = drop_dir;
    drop.action = nw::ActionKind::Drop;
    const std::size_t drop_inventory = after->inventory.size();
    check(runner.queue_manual_command(id, drop),
          "manual drop command was not accepted");
    check(runner.step(error), "manual drop tick failed");
    {
        const nw::ActionExecutionDiagnostics drop_result =
            runner.action_diagnostics(id);
        check(drop_result.valid &&
                  drop_result.command.action == nw::ActionKind::Drop &&
                  drop_result.command.move == drop_dir &&
                  drop_result.dropped && !drop_result.moved,
              "drop diagnostics do not match the executed Core command");
    }
    const nw::Organism* dropped = runner.simulation().organism(id);
    check(dropped != nullptr, "selected organism missing after drop");
    if (dropped == nullptr) {
        return;
    }
    check(dropped->inventory.size() == drop_inventory - 1,
          "drop did not remove exactly one inventory item");
    nw::ItemId ground{};
    check(runner.simulation().world().item_at(drop_x, drop_y, &ground),
          "dropped item is not on the target cell");
    check(ground.slot == item.slot && ground.generation == item.generation,
          "drop did not preserve the ItemId");
    check(!runner.simulation().world().item_is_carried(item),
          "dropped item is still carried");
}

void test_manual_command_rejected_while_running() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);

    nw::OrganismId id{};
    nw::MoveDir dir = nw::MoveDir::None;
    nw::ItemId item{};
    int item_x = 0;
    int item_y = 0;
    check(advance_until_adjacent(runner, id, dir, item, item_x, item_y),
          "no organism became adjacent to a ground item");
    if (id.generation == 0) {
        return;
    }
    const nw::Organism* before = runner.simulation().organism(id);
    check(before != nullptr, "selected organism missing before running test");
    if (before == nullptr) {
        return;
    }
    const std::size_t inventory_before = before->inventory.size();

    nw::ActionCommand pickup{};
    pickup.move = dir;
    pickup.action = nw::ActionKind::Pickup;

    runner.set_max_ticks_per_frame(1);
    runner.start();
    check(!runner.queue_manual_command(id, pickup),
          "manual command was accepted while the simulation is running");
    check(!runner.manual_command_pending(),
          "rejected manual command left the queue non-empty");
    const std::uint64_t before_tick = runner.simulation().tick_count();
    runner.update(1.0);
    check(runner.simulation().tick_count() == before_tick + 1,
          "automatic update did not execute exactly one tick");
    check(!runner.manual_command_pending(),
          "manual command appeared after an automatic tick");
    check(!runner.simulation().world().item_is_carried(item),
          "rejected manual pickup executed on an automatic tick");
    const nw::Organism* after_auto = runner.simulation().organism(id);
    check(after_auto != nullptr, "selected organism missing after auto tick");
    if (after_auto != nullptr) {
        check(after_auto->inventory.size() == inventory_before,
              "inventory changed without a manual command");
    }

    runner.pause();
    // The automatic tick may have moved organisms, so find an adjacent item
    // again before issuing the manual command.
    nw::OrganismId paused_id{};
    nw::MoveDir paused_dir = nw::MoveDir::None;
    nw::ItemId paused_item{};
    int paused_x = 0;
    int paused_y = 0;
    check(advance_until_adjacent(runner, paused_id, paused_dir, paused_item,
                                 paused_x, paused_y),
          "no adjacent ground item after pause");
    if (paused_id.generation == 0) {
        return;
    }
    nw::ActionCommand paused_pickup{};
    paused_pickup.move = paused_dir;
    paused_pickup.action = nw::ActionKind::Pickup;
    check(runner.queue_manual_command(paused_id, paused_pickup),
          "manual command was rejected after pause");
    check(runner.manual_command_pending(),
          "manual command was not queued after pause");
    std::string error;
    check(runner.step(error), "manual step after pause failed");
    check(!runner.manual_command_pending(),
          "manual command was not consumed by one paused step");
    check(runner.simulation().world().item_is_carried(paused_item),
          "manual pickup after pause did not execute");
}

void test_start_clears_pending_manual_command() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);
    const nw::OrganismId id = runner.organism_ids().front();
    nw::ActionCommand command{};
    command.move = nw::MoveDir::E;
    command.action = nw::ActionKind::Pickup;
    check(runner.queue_manual_command(id, command),
          "manual command was rejected while paused");
    check(runner.manual_command_pending(),
          "manual command was not queued while paused");
    runner.start();
    check(!runner.manual_command_pending(),
          "start did not clear a pending manual command");
    runner.update(0.25);
    check(!runner.manual_command_pending(),
          "pending manual command survived into the automatic run");
}

void test_manual_command_requires_temporary_source() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    check(!runner.demo_movement_enabled(),
          "Demo Wander must be disabled by default");
    const nw::OrganismId id = runner.organism_ids().front();
    runner.set_demo_movement_enabled(false);
    nw::ActionCommand command{};
    command.move = nw::MoveDir::E;
    command.action = nw::ActionKind::Pickup;
    check(!runner.queue_manual_command(id, command),
          "manual command was accepted while the temporary source is off");
    check(!runner.manual_command_pending(),
          "manual command stayed pending while the source is off");

    runner.set_demo_movement_enabled(true);
    check(runner.queue_manual_command(id, command),
          "manual command was rejected with the temporary source on");
    std::string error;
    check(runner.step(error), "manual command tick failed");
    check(!runner.manual_command_pending(),
          "manual command was not consumed by one tick");
    const nw::ActionExecutionDiagnostics manual_result =
        runner.action_diagnostics(id);
    check(manual_result.valid &&
              manual_result.command.action == nw::ActionKind::Pickup &&
              manual_result.command.move == nw::MoveDir::E &&
              !manual_result.moved,
          "manual command diagnostics do not reflect the Core command");
}

void test_food_decay_over_ticks_in_demo() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);
    const nw::desktop::SimulationRunner::FoodStats initial = runner.food_stats();
    check(initial.count > 0, "demo scene has no Food");
    check(initial.freshness_min == 900, "demo Food must start at freshness 900");
    check(initial.freshness_avg == 900, "demo Food average must start at 900");
    check(initial.spoiled == 0, "demo Food must not start spoiled");

    const std::uint64_t initial_hash = runner.simulation().state_hash();
    std::string error;
    for (int i = 0; i < 60; ++i) {
        check(runner.step(error), "decay step failed");
    }
    const nw::desktop::SimulationRunner::FoodStats after = runner.food_stats();
    check(after.count == initial.count, "decay changed the Food count");
    check(after.freshness_min == 600,
          "60 ticks at decay 5 must reduce freshness to 600");
    check(after.freshness_avg == 600, "Food decay must be uniform");
    check(runner.simulation().state_hash() != initial_hash,
          "Food decay did not change the state hash");
}

void test_food_stats_and_move_cost_are_read_only() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const std::uint64_t before = runner.simulation().state_hash();
    const nw::OrganismId id = runner.organism_ids().front();
    const std::int64_t cost = runner.predicted_move_energy_cost(id);
    check(cost >= 20, "predicted move cost must include the base move cost");
    check(runner.food_stats().count > 0, "Food stats returned no Food");
    check(runner.simulation().state_hash() == before,
          "read-only Food/move-cost queries changed the state hash");
}

void test_manual_rest_through_core() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);
    std::string error;
    nw::OrganismId target{};
    const nw::Organism* organism = nullptr;
    for (int i = 0; i < 200; ++i) {
        for (const nw::OrganismId id : runner.organism_ids()) {
            const nw::Organism* candidate = runner.simulation().organism(id);
            if (candidate != nullptr && candidate->phys.alive &&
                candidate->phys.fatigue > 0) {
                target = id;
                organism = candidate;
                break;
            }
        }
        if (organism != nullptr) {
            break;
        }
        check(runner.step(error), "pre-rest step failed");
    }
    check(organism != nullptr, "no organism accumulated fatigue");
    if (organism == nullptr) {
        return;
    }
    const nw::Milli fatigue_before = organism->phys.fatigue;
    const nw::Milli energy_before = organism->phys.energy;
    const nw::Body* body = runner.simulation().world().body(organism->body);
    check(body != nullptr, "target body missing before Rest");
    if (body == nullptr) {
        return;
    }
    const int bx = body->x;
    const int by = body->y;

    nw::ActionCommand rest{};
    rest.move = nw::MoveDir::None;
    rest.action = nw::ActionKind::Rest;
    check(runner.queue_manual_command(target, rest),
          "manual Rest was not queued while paused");
    check(runner.manual_command_pending(), "manual Rest was not pending");
    check(runner.step(error), "manual Rest step failed");
    check(!runner.manual_command_pending(), "manual Rest was not consumed");
    {
        const nw::ActionExecutionDiagnostics rest_result =
            runner.action_diagnostics(target);
        check(rest_result.valid &&
                  rest_result.command.action == nw::ActionKind::Rest &&
                  rest_result.command.move == nw::MoveDir::None &&
                  rest_result.rested && !rest_result.moved,
              "Rest diagnostics do not reflect a successful Core Rest");
    }

    const nw::Organism* after = runner.simulation().organism(target);
    check(after != nullptr, "target missing after Rest");
    if (after == nullptr) {
        return;
    }
    const nw::Milli expected_fatigue =
        fatigue_before > 1000 ? fatigue_before - 1000 : 0;
    check(after->phys.fatigue == expected_fatigue,
          "Rest did not recover rest_recovery_per_tick");
    check(after->phys.energy == energy_before - 20,
          "Rest did not charge basal + rest energy cost");
    const nw::Body* after_body =
        runner.simulation().world().body(after->body);
    check(after_body != nullptr, "target body missing after Rest");
    if (after_body != nullptr) {
        check(after_body->x == bx && after_body->y == by,
              "Rest moved the organism");
    }
}

void test_rest_at_zero_fatigue_charges_basal_only() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);
    const nw::OrganismId id = runner.organism_ids().front();
    const nw::Organism* organism = runner.simulation().organism(id);
    check(organism != nullptr, "selected organism missing");
    if (organism == nullptr) {
        return;
    }
    check(organism->phys.fatigue == 0, "fresh organism must start at zero fatigue");
    const nw::Milli energy_before = organism->phys.energy;

    nw::ActionCommand rest{};
    rest.move = nw::MoveDir::None;
    rest.action = nw::ActionKind::Rest;
    check(runner.queue_manual_command(id, rest), "manual Rest was rejected");
    std::string error;
    check(runner.step(error), "manual Rest step failed");
    {
        const nw::ActionExecutionDiagnostics rest_result =
            runner.action_diagnostics(id);
        check(rest_result.valid &&
                  rest_result.command.action == nw::ActionKind::Rest &&
                  !rest_result.rested && !rest_result.moved,
              "zero-fatigue Rest diagnostics reported false success");
    }

    const nw::Organism* after = runner.simulation().organism(id);
    check(after != nullptr, "selected organism missing after Rest");
    if (after != nullptr) {
        check(after->phys.fatigue == 0, "zero-fatigue Rest changed fatigue");
        check(after->phys.energy == energy_before - 10,
              "zero-fatigue Rest charged more than basal");
    }
}

void test_manual_rest_rejected_while_running() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);
    const nw::OrganismId id = runner.organism_ids().front();
    runner.start();
    nw::ActionCommand rest{};
    rest.move = nw::MoveDir::None;
    rest.action = nw::ActionKind::Rest;
    check(!runner.queue_manual_command(id, rest),
          "manual Rest was accepted while running");
    check(!runner.manual_command_pending(),
          "rejected Rest left the queue non-empty");
    runner.pause();
}

void test_wander_does_not_eat_or_rest_autonomously() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);
    const std::size_t ground_food_before = runner.ground_food_count();
    const std::uint64_t units_before = runner.ground_food_total_quantity();
    std::string error;
    for (int i = 0; i < 150; ++i) {
        check(runner.step(error), "autonomous step failed");
    }
    check(runner.inventory_item_count() == 0,
          "WanderController caused an autonomous Pickup");
    check(runner.ground_food_count() == ground_food_before,
          "WanderController caused an autonomous Eat");
    check(runner.ground_food_total_quantity() == units_before,
          "autonomous movement changed Food quantity");
}

bool same_environment(const nw::Environment& a, const nw::Environment& b) {
    return a.day_phase == b.day_phase &&
           a.temperature_milli == b.temperature_milli &&
           a.humidity_milli == b.humidity_milli &&
           a.precipitation_milli == b.precipitation_milli;
}

void test_environment_refresh_tracks_active_simulation() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::Environment initial = runner.simulation().environment();
    check(runner.simulation().tick_count() == 0,
          "initial Environment was not read at tick zero");
    check(same_environment(initial,
                           nw::derive_environment(runner.seed(), 0,
                                                  nw::kDefaultEnvironmentTuning)),
          "initial Environment did not match Core derivation");

    std::string error;
    check(runner.step(error), "Environment refresh step failed");
    check(runner.simulation().tick_count() == 1,
          "Environment refresh step did not advance one tick");
    const nw::Environment stepped = runner.simulation().environment();
    check(!same_environment(initial, stepped),
          "Environment did not change at the stepped tick");

    check(runner.reset(error), "Environment refresh reset failed");
    check(runner.simulation().tick_count() == 0,
          "Environment refresh reset did not clear the tick");
    check(same_environment(initial, runner.simulation().environment()),
          "Environment did not return to the initial state after reset");
}

void test_snapshot_diagnostics_are_read_only() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const std::uint64_t before = runner.simulation().state_hash();
    const nw::desktop::SimulationRunner::SnapshotDiagnostics diagnostics =
        runner.snapshot_diagnostics();
    check(diagnostics.format_version == 3,
          "snapshot diagnostics must report format v3");
    check(diagnostics.measure_ok,
          "schema 3 session must be measurable in snapshot v3");
    check(diagnostics.error == nw::SnapshotError::None,
          "snapshot v3 measure must succeed");
    check(diagnostics.size == 165552ULL + 384ULL * 224ULL,
          "snapshot v3 measure must report the frozen size");
    check(runner.simulation().state_hash() == before,
          "snapshot diagnostics changed the state hash");

    std::string error;
    for (int i = 0; i < 20; ++i) {
        check(runner.step(error), "pre-diagnostics step failed");
    }
    const std::uint64_t after_steps = runner.simulation().state_hash();
    const nw::desktop::SimulationRunner::SnapshotDiagnostics populated =
        runner.snapshot_diagnostics();
    check(populated.measure_ok &&
              populated.error == nw::SnapshotError::None &&
              populated.size == 165552ULL + 384ULL * 224ULL,
          "schema 3 session must remain measurable in snapshot v3");
    check(runner.simulation().state_hash() == after_steps,
          "populated snapshot diagnostics changed the state hash");
}

bool find_eat_noop_target(const nw::desktop::SimulationRunner& runner,
                          nw::OrganismId& out_id, nw::MoveDir& out_dir) {
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = runner.simulation().organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const nw::Body* body =
            runner.simulation().world().body(organism->body);
        if (body == nullptr) {
            continue;
        }
        const int cx = body->x + 1;
        const int cy = body->y + 1;
        for (std::size_t i = 0; i < kDirectionVectors.size(); ++i) {
            const int px = cx + 2 * kDirectionVectors[i].first;
            const int py = cy + 2 * kDirectionVectors[i].second;
            const nw::World& world = runner.simulation().world();
            if (!world.in_bounds(px, py) ||
                world.item_at(px, py, nullptr)) {
                continue;
            }
            const std::uint32_t cell = static_cast<std::uint32_t>(
                world.index_of(px, py));
            if (runner.simulation().plant_at_cell(cell) != nullptr) {
                continue;
            }
            out_id = id;
            out_dir = nw::kSensorDirections[i];
            return true;
        }
    }
    return false;
}

bool find_adjacent_ground_food(
    const nw::desktop::SimulationRunner& runner, nw::OrganismId& out_id,
    nw::MoveDir& out_dir, nw::ItemId& out_item) {
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = runner.simulation().organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const nw::Body* body =
            runner.simulation().world().body(organism->body);
        if (body == nullptr) {
            continue;
        }
        const int cx = body->x + 1;
        const int cy = body->y + 1;
        for (std::size_t i = 0; i < kDirectionVectors.size(); ++i) {
            const int px = cx + 2 * kDirectionVectors[i].first;
            const int py = cy + 2 * kDirectionVectors[i].second;
            nw::ItemId item{};
            if (!runner.simulation().world().item_at(px, py, &item)) {
                continue;
            }
            const nw::Item* item_ptr = runner.simulation().item(item);
            if (item_ptr != nullptr &&
                item_ptr->value.category == nw::ItemCategory::Food) {
                out_id = id;
                out_dir = nw::kSensorDirections[i];
                out_item = item;
                return true;
            }
        }
    }
    return false;
}

bool advance_until_adjacent_food(nw::desktop::SimulationRunner& runner,
                                 nw::OrganismId& out_id,
                                 nw::MoveDir& out_dir,
                                 nw::ItemId& out_item) {
    for (int i = 0; i < 4000; ++i) {
        if (find_adjacent_ground_food(runner, out_id, out_dir, out_item)) {
            return true;
        }
        std::string error;
        if (!runner.step(error)) {
            return false;
        }
    }
    return false;
}

bool find_blocked_move_direction(const nw::desktop::SimulationRunner& runner,
                                 nw::OrganismId& out_id,
                                 nw::MoveDir& out_dir) {
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = runner.simulation().organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const nw::World& world = runner.simulation().world();
        const nw::Body* body = world.body(organism->body);
        if (body == nullptr) {
            continue;
        }
        for (std::size_t i = 0; i < kDirectionVectors.size(); ++i) {
            const nw::Body candidate{
                body->x + kDirectionVectors[i].first,
                body->y + kDirectionVectors[i].second, 3, 3};
            if (!world.can_place_body(candidate, organism->body)) {
                out_id = id;
                out_dir = nw::kSensorDirections[i];
                return true;
            }
        }
    }
    return false;
}

void test_default_runner_uses_neural_controller() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    check(!runner.demo_movement_enabled(),
          "production default must not use Demo Wander");
    const nw::OrganismId id = runner.organism_ids().front();
    check(runner.network(id) == nullptr,
          "network bound before the first NeuralController tick");
    check(!runner.neural_intent(id).available,
          "neural intent reported before any tick");
    check(!runner.action_diagnostics(id).valid,
          "Core diagnostics reported before any tick");

    std::string error;
    check(runner.step(error), "default NeuralController step failed");
    const nw::Network* network = runner.network(id);
    check(network != nullptr,
          "default step did not bind the production NeuralController");
    if (network != nullptr) {
        check(network->input_schema_version() == 3u &&
                  network->output_schema_version() == 3u,
              "production binding used an unexpected schema");
        check(network->active_neuron_count() == 94u &&
                  network->active_synapse_count() == 80u,
              "production binding used an unexpected network");
    }
    const nw::desktop::SimulationRunner::NeuralIntentDiagnostics intent =
        runner.neural_intent(id);
    const nw::ActionExecutionDiagnostics execution =
        runner.action_diagnostics(id);
    check(intent.available,
          "production NeuralController did not expose neural intent");
    check(execution.valid,
          "production NeuralController did not expose Core execution result");
    check(execution.command.action == intent.action &&
              execution.command.move == intent.move,
          "default Core command differs from neural intent");
}

void test_neural_binding_failure_is_diagnosed_without_wander_fallback() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::OrganismId id = runner.organism_ids().front();
    const nw::Organism* organism_before = runner.simulation().organism(id);
    check(organism_before != nullptr, "selected organism missing before test");
    if (organism_before == nullptr) {
        return;
    }
    const nw::Body* body_before =
        runner.simulation().world().body(organism_before->body);
    check(body_before != nullptr, "selected body missing before test");
    if (body_before == nullptr) {
        return;
    }
    const int before_x = body_before->x;
    const int before_y = body_before->y;

    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    nw::NeuralController& controller =
        nw::SimulationSessionTestAccess::controller(session);
    nw::NetworkFactory failing{};
    failing.build = &failing_neural_factory;
    nw::NeuralControllerTestAccess::set_factory(controller, failing);

    std::string error;
    check(!runner.step(error),
          "neural binding failure was not reported as a step failure");
    check(runner.has_error(),
          "neural binding failure did not set runner error");
    check(error.find("neural controller binding failed") != std::string::npos,
          "neural binding failure diagnostic is missing");
    check(!runner.demo_movement_enabled(),
          "neural binding failure fell back to Demo Wander");
    check(runner.network(id) == nullptr,
          "failed binding unexpectedly produced a bound network");
    check(!runner.neural_intent(id).available,
          "failed binding produced neural intent");
    const nw::Organism* organism_after = runner.simulation().organism(id);
    check(organism_after != nullptr, "organism missing after failed tick");
    if (organism_after != nullptr) {
        const nw::Body* body_after =
            runner.simulation().world().body(organism_after->body);
        check(body_after != nullptr, "body missing after failed tick");
        if (body_after != nullptr) {
            check(body_after->x == before_x && body_after->y == before_y,
                  "binding failure moved the organism (Wander fallback)");
        }
    }

    check(runner.reset(error), "reset after binding failure failed");
    check(!runner.has_error(), "reset kept binding failure error");
    check(!runner.demo_movement_enabled(),
          "reset changed production controller mode");
    nw::SimulationSession& reset_session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    nw::NeuralController& reset_controller =
        nw::SimulationSessionTestAccess::controller(reset_session);
    nw::NeuralControllerTestAccess::set_factory(reset_controller,
                                                nw::NetworkFactory{});
    check(runner.step(error), "neural step after reset failed");
    check(runner.network(id) != nullptr,
          "reset did not restore working NeuralController binding");
}

void test_diagnostics_reset_and_organism_switch_are_not_stale() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::OrganismId first = runner.organism_ids()[0];
    const nw::OrganismId second = runner.organism_ids()[1];
    std::string error;
    check(runner.step(error), "default neural step failed");
    check(runner.action_diagnostics(first).valid &&
              runner.action_diagnostics(second).valid,
          "per-organism Core diagnostics missing after tick");
    check(runner.neural_intent(first).available &&
              runner.neural_intent(second).available,
          "per-organism neural intent missing after tick");

    check(runner.reset(error), "diagnostic reset failed");
    check(!runner.action_diagnostics(first).valid,
          "Core diagnostics survived reset");
    check(!runner.neural_intent(first).available,
          "neural intent survived reset");
    check(runner.network(first) == nullptr,
          "bound network survived reset");

    nw::desktop::SimulationRunner demo;
    init_runner(demo);
    demo.set_demo_movement_enabled(true);
    const nw::OrganismId manual_id = demo.organism_ids()[0];
    const nw::OrganismId wander_id = demo.organism_ids()[1];
    nw::ActionCommand rest{};
    rest.move = nw::MoveDir::None;
    rest.action = nw::ActionKind::Rest;
    check(demo.queue_manual_command(manual_id, rest),
          "manual diagnostic command was not queued");
    check(demo.step(error), "manual diagnostic step failed");
    const nw::ActionExecutionDiagnostics manual_result =
        demo.action_diagnostics(manual_id);
    const nw::ActionExecutionDiagnostics wander_result =
        demo.action_diagnostics(wander_id);
    check(manual_result.valid &&
              manual_result.command.action == nw::ActionKind::Rest &&
              manual_result.command.move == nw::MoveDir::None,
          "per-organism manual command diagnostics are stale or mixed");
    check(wander_result.valid &&
              wander_result.command.action == nw::ActionKind::Move,
          "other organism did not report its own Wander command");
    check(!demo.neural_intent(manual_id).available,
          "demo manual tick reported stale neural intent");
}

void test_diagnostics_noop_and_success_not_mixed() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    runner.set_demo_movement_enabled(true);
    std::string error;

    nw::OrganismId noop_id{};
    nw::MoveDir noop_dir = nw::MoveDir::None;
    check(find_eat_noop_target(runner, noop_id, noop_dir),
          "no empty probe direction found for Eat no-op test");
    if (noop_id.generation != 0) {
        nw::ActionCommand eat{};
        eat.move = noop_dir;
        eat.action = nw::ActionKind::Eat;
        check(runner.queue_manual_command(noop_id, eat),
              "manual Eat no-op command was not queued");
        check(runner.step(error), "manual Eat no-op step failed");
        const nw::ActionExecutionDiagnostics result =
            runner.action_diagnostics(noop_id);
        check(result.valid &&
                  result.command.action == nw::ActionKind::Eat &&
                  result.command.move == noop_dir &&
                  !result.ate && !result.moved,
              "Eat no-op was reported as a successful Eat");
    }

    nw::OrganismId food_actor{};
    nw::MoveDir food_dir = nw::MoveDir::None;
    nw::ItemId food_item{};
    check(advance_until_adjacent_food(runner, food_actor, food_dir,
                                       food_item),
          "no organism became adjacent to ground Food");
    if (food_actor.generation != 0) {
        nw::ActionCommand eat{};
        eat.move = food_dir;
        eat.action = nw::ActionKind::Eat;
        check(runner.queue_manual_command(food_actor, eat),
              "manual Eat success command was not queued");
        check(runner.step(error), "manual Eat success step failed");
        const nw::ActionExecutionDiagnostics result =
            runner.action_diagnostics(food_actor);
        check(result.valid &&
                  result.command.action == nw::ActionKind::Eat &&
                  result.command.move == food_dir &&
                  result.ate && !result.moved,
              "successful Eat was not reported by Core diagnostics");
    }

    nw::OrganismId blocked_id{};
    nw::MoveDir blocked_dir = nw::MoveDir::None;
    check(find_blocked_move_direction(runner, blocked_id, blocked_dir),
          "no blocked Move direction found in demo scene");
    if (blocked_id.generation != 0) {
        const nw::Organism* organism =
            runner.simulation().organism(blocked_id);
        check(organism != nullptr, "blocked test organism missing");
        if (organism != nullptr) {
            const nw::Body* body_before =
                runner.simulation().world().body(organism->body);
            check(body_before != nullptr, "blocked body missing");
            const int before_x = body_before != nullptr ? body_before->x : 0;
            const int before_y = body_before != nullptr ? body_before->y : 0;
            nw::ActionCommand move{};
            move.move = blocked_dir;
            move.action = nw::ActionKind::Move;
            check(runner.queue_manual_command(blocked_id, move),
                  "manual blocked Move was not queued");
            check(runner.step(error), "manual blocked Move step failed");
            const nw::ActionExecutionDiagnostics result =
                runner.action_diagnostics(blocked_id);
            check(result.valid &&
                      result.command.action == nw::ActionKind::Move &&
                      result.command.move == blocked_dir &&
                      !result.moved,
                  "blocked Move was reported as a successful Move");
            const nw::Organism* after =
                runner.simulation().organism(blocked_id);
            check(after != nullptr, "blocked organism missing after Move");
            if (after != nullptr) {
                const nw::Body* body_after =
                    runner.simulation().world().body(after->body);
                check(body_after != nullptr, "blocked body missing after Move");
                if (body_after != nullptr) {
                    check(body_after->x == before_x &&
                              body_after->y == before_y,
                          "blocked Move changed the organism position");
                }
            }
        }
    }
}

void test_demo_scene_2d_geometry_and_spawns() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::Simulation& simulation = runner.simulation();
    const nw::World& world = simulation.world();
    check(world.width() == 384U && world.height() == 224U,
          "D2 world dimensions must be 384x224");
    const nw::World::CellRect cave = world.start_cave();
    check(cave.x == 180 && cave.y == 105 &&
              cave.width == 24 && cave.height == 14,
          "D2 cave must be 24x14 at (180,105)");
    check(runner.organism_ids().size() == 8U,
          "D2 scene must contain exactly 8 organisms");
    check(simulation.organism_count() == 8U,
          "D2 Core organism count must be 8");

    struct BodyPos {
        int x;
        int y;
    };
    constexpr std::array<BodyPos, 8> expected{{
        {180, 116}, {186, 116}, {192, 116}, {198, 116},
        {183, 111}, {188, 111}, {194, 111}, {199, 111},
    }};
    std::array<BodyPos, 8> actual{};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const nw::Organism* organism =
            simulation.organism(runner.organism_ids()[i]);
        check(organism != nullptr, "D2 organism missing");
        if (organism == nullptr) {
            return;
        }
        const nw::Body* body = world.body(organism->body);
        check(body != nullptr, "D2 body missing");
        if (body == nullptr) {
            return;
        }
        check(body->width == 3 && body->height == 3,
              "D2 body must be 3x3");
        check(body->x == expected[i].x && body->y == expected[i].y,
              "D2 organism spawn position mismatch");
        actual[i] = BodyPos{body->x, body->y};

        // All 9 body cells are Empty terrain and owned by this body.
        for (int dy = 0; dy < 3; ++dy) {
            for (int dx = 0; dx < 3; ++dx) {
                check(world.cell(body->x + dx, body->y + dy) ==
                          nw::CellType::Empty,
                      "D2 body cell must be Empty terrain");
                check(!world.item_at(body->x + dx, body->y + dy, nullptr),
                      "D2 body cell must not contain an item");
                nw::BodyId at{};
                check(world.body_at(body->x + dx, body->y + dy, &at),
                      "D2 body cell must be occupied by its body");
            }
        }

        // The production network's supported sensor must be 1 before the first
        // neural tick.
        nw::Sensors sensors{};
        check(nw::gather_sensors(simulation, *organism, sensors,
                                 simulation.physiology_tuning()),
              "D2 sensors unavailable before first tick");
        check(sensors.supported == 1U,
              "D2 organism is not supported before first tick");
        for (int dx = 0; dx < 3; ++dx) {
            check(world.cell(body->x + dx, body->y + 3) ==
                      nw::CellType::Soil,
                  "D2 support row must be Soil under every body column");
        }
    }

    std::array<int, 8> xs{};
    std::array<int, 8> ys{};
    for (std::size_t i = 0; i < actual.size(); ++i) {
        xs[i] = actual[i].x;
        ys[i] = actual[i].y;
    }
    std::sort(xs.begin(), xs.end());
    std::sort(ys.begin(), ys.end());
    const std::size_t distinct_x =
        static_cast<std::size_t>(std::unique(xs.begin(), xs.end()) - xs.begin());
    const std::size_t distinct_y =
        static_cast<std::size_t>(std::unique(ys.begin(), ys.end()) - ys.begin());
    check(distinct_x >= 3U, "D2 spawn X distribution needs at least 3 values");
    check(distinct_y >= 2U, "D2 spawn Y distribution needs at least 2 values");

    for (std::size_t i = 0; i < actual.size(); ++i) {
        for (std::size_t j = i + 1; j < actual.size(); ++j) {
            const bool overlap =
                actual[i].x < actual[j].x + 3 &&
                actual[j].x < actual[i].x + 3 &&
                actual[i].y < actual[j].y + 3 &&
                actual[j].y < actual[i].y + 3;
            check(!overlap, "D2 initial organism bodies overlap");
        }
    }

    // Expected internal Soil geometry: full-width slab with edge buttresses.
    constexpr std::array<int, 4> buttress_offsets{{0, 1, 22, 23}};
    std::size_t soil_in_cave = 0;
    for (int y = cave.y; y < cave.y + cave.height; ++y) {
        for (int x = cave.x; x < cave.x + cave.width; ++x) {
            const bool soil = world.cell(x, y) == nw::CellType::Soil;
            if (soil) {
                ++soil_in_cave;
            }
            const int x_offset = x - cave.x;
            const int y_offset = y - cave.y;
            const bool slab = y_offset == 9 || y_offset == 10;
            bool buttress = false;
            for (const int offset : buttress_offsets) {
                if (x_offset == offset && y_offset >= 6 && y_offset <= 8) {
                    buttress = true;
                    break;
                }
            }
            check(soil == (slab || buttress),
                  "D2 cave Soil geometry mismatch");
        }
    }
    check(soil_in_cave == 60U,
          "D2 cave must contain exactly 60 Soil cells for slab/buttresses");

    // A clear 6-cell-high horizontal upper passage remains across the cave.
    for (int y = cave.y; y < cave.y + 6; ++y) {
        for (int x = cave.x; x < cave.x + cave.width; ++x) {
            check(world.cell(x, y) == nw::CellType::Empty,
                  "D2 cave must keep a clear upper passage");
        }
    }
}

void test_demo_scene_2d_items_and_quadrants() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::Simulation& simulation = runner.simulation();
    const nw::World& world = simulation.world();
    const nw::World::CellRect cave = world.start_cave();

    constexpr std::array<std::pair<int, int>, 12> expected_food{{
        {4, 3},  {6, 2},  {8, 4},
        {0, 5},  {2, 5},  {6, 5},
        {12, 2}, {18, 4}, {20, 4},
        {12, 5}, {18, 5}, {20, 5},
    }};
    constexpr std::array<std::pair<int, int>, 6> expected_material{{
        {7, 0},  {8, 0},  {8, 1},
        {13, 0}, {14, 0}, {13, 1},
    }};

    std::size_t food_count = 0;
    std::size_t material_count = 0;
    std::array<std::size_t, 4> quadrant_food{{0, 0, 0, 0}};
    for (std::uint32_t slot = 0; slot < world.item_capacity(); ++slot) {
        nw::ItemId id{};
        if (!world.item_id_at_slot(slot, id)) {
            continue;
        }
        const nw::Item* item = simulation.item(id);
        check(item != nullptr, "D2 item must resolve in Core");
        if (item == nullptr) {
            continue;
        }
        check(world.in_bounds(item->x, item->y),
              "D2 item must be inside the world");
        check(world.cell(item->x, item->y) == nw::CellType::Empty,
              "D2 item must be on Empty terrain");
        check(!world.body_at(item->x, item->y, nullptr),
              "D2 item must not occupy a body cell");
        if (item->value.category == nw::ItemCategory::Food) {
            ++food_count;
            const int qx = item->x < cave.x + 12 ? 0 : 1;
            const int qy = item->y < cave.y + 5 ? 0 : 1;
            ++quadrant_food[static_cast<std::size_t>(qy * 2 + qx)];
        } else if (item->value.category == nw::ItemCategory::Material) {
            ++material_count;
        }
    }
    check(food_count == 12U, "D2 scene must contain exactly 12 Food");
    check(material_count == 6U,
          "D2 scene must contain exactly 6 Material");
    for (const std::size_t count : quadrant_food) {
        check(count == 3U,
              "D2 Food must be distributed as 3 per spatial quadrant");
    }

    for (const auto& offset : expected_food) {
        nw::ItemId id{};
        check(world.item_at(cave.x + offset.first, cave.y + offset.second,
                            &id),
              "D2 expected Food cell is missing");
        const nw::Item* item = simulation.item(id);
        check(item != nullptr &&
                  item->value.category == nw::ItemCategory::Food,
              "D2 expected Food category mismatch");
    }
    for (const auto& offset : expected_material) {
        nw::ItemId id{};
        check(world.item_at(cave.x + offset.first, cave.y + offset.second,
                            &id),
              "D2 expected Material cell is missing");
        const nw::Item* item = simulation.item(id);
        check(item != nullptr &&
                  item->value.category == nw::ItemCategory::Material,
              "D2 expected Material category mismatch");
        check(item != nullptr && item->y < cave.y + 5,
              "D2 Material must be separated from Food clusters");
    }
}

void test_demo_scene_2d_deterministic() {
    nw::desktop::SimulationRunner first;
    nw::desktop::SimulationRunner second;
    init_runner(first);
    init_runner(second);
    check(first.simulation().state_hash() == second.simulation().state_hash(),
          "D2 same seed/config produced different state hashes");
    check(nw::desktop::SimulationRunnerTestAccess::session(first).state_hash() ==
              nw::desktop::SimulationRunnerTestAccess::session(second)
                  .state_hash(),
          "D2 same seed/config produced different session hashes");
    check(body_positions(first) == body_positions(second),
          "D2 same seed/config produced different organism positions");
    const nw::World& a = first.simulation().world();
    const nw::World& b = second.simulation().world();
    for (int y = 0; y < 120; ++y) {
        for (int x = 170; x < 215; ++x) {
            check(a.cell(x, y) == b.cell(x, y),
                  "D2 deterministic terrain mismatch");
        }
    }
    const nw::World::CellRect cave = a.start_cave();
    for (int y = cave.y; y < cave.y + cave.height; ++y) {
        for (int x = cave.x; x < cave.x + cave.width; ++x) {
            nw::ItemId ia{};
            nw::ItemId ib{};
            const bool has_a = a.item_at(x, y, &ia);
            const bool has_b = b.item_at(x, y, &ib);
            check(has_a == has_b, "D2 deterministic item occupancy mismatch");
        }
    }
}

void test_demo_scene_2d_supported_walking_paths() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::Simulation& simulation = runner.simulation();
    const nw::World& world = simulation.world();
    const nw::World::CellRect cave = world.start_cave();

    nw::World probe = world;
    for (const nw::OrganismId id : runner.organism_ids()) {
        const nw::Organism* organism = simulation.organism(id);
        check(organism != nullptr, "D2 path probe organism missing");
        if (organism == nullptr) {
            return;
        }
        check(probe.remove_body(organism->body).ok(),
              "D2 path probe could not clear body");
    }

    auto verify_span = [&](int y_offset, int first_x_offset,
                           int last_x_offset) {
        for (int x_offset = first_x_offset; x_offset <= last_x_offset;
             ++x_offset) {
            nw::BodyId body_id{};
            check(probe
                      .add_body(nw::Body{cave.x + x_offset,
                                         cave.y + y_offset, 3, 3},
                                body_id)
                      .ok(),
                  "D2 continuous walking position rejected a 3x3 body");
            nw::Organism self{};
            self.body = body_id;
            nw::Sensors sensors{};
            check(nw::gather_sensors(probe, self, sensors),
                  "D2 continuous walking position sensors unavailable");
            check(sensors.supported == 1U,
                  "D2 continuous walking position lost full support");
            check(probe.remove_body(body_id).ok(),
                  "D2 path probe could not clear temporary body");
        }
    };
    verify_span(11, 0, 21);
    verify_span(6, 2, 19);

    nw::BodyId rejected{};
    check(!probe
               .add_body(nw::Body{cave.x + 1, cave.y + 6, 3, 3}, rejected)
               .ok(),
          "D2 upper walking lane must be bounded by its left buttress");
    check(!probe
               .add_body(nw::Body{cave.x + 20, cave.y + 6, 3, 3}, rejected)
               .ok(),
          "D2 upper walking lane must be bounded by its right buttress");
    check(!probe
               .add_body(nw::Body{cave.x - 1, cave.y + 11, 3, 3}, rejected)
               .ok(),
          "D2 lower walking lane must be bounded by the left wall");
    check(!probe
               .add_body(nw::Body{cave.x + 22, cave.y + 11, 3, 3}, rejected)
               .ok(),
          "D2 lower walking lane must be bounded by the right wall");
}

void test_demo_scene_2d_neural_exploration_stays_supported() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const std::vector<nw::OrganismId> ids = runner.organism_ids();
    check(ids.size() == 8U, "D2 exploration population must remain 8");
    std::vector<int> horizontal(ids.size(), 0);
    std::vector<int> fell(ids.size(), 0);
    std::vector<int> moved(ids.size(), 0);
    std::string error;
    for (int tick = 0; tick < 120; ++tick) {
        check(runner.step(error), "D2 neural exploration step failed");
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const nw::OrganismId id = ids[i];
            const nw::Organism* organism = runner.simulation().organism(id);
            check(organism != nullptr && organism->phys.alive,
                  "D2 exploring organism is unexpectedly dead");
            if (organism == nullptr || !organism->phys.alive) {
                continue;
            }
            const auto support = runner.support_diagnostics(id);
            check(support.available && support.supported == 1U,
                  "D2 organism left fully supported terrain during exploration");
            const nw::ActionExecutionDiagnostics action =
                runner.action_diagnostics(id);
            const nw::GravityExecutionDiagnostics gravity =
                runner.gravity_diagnostics(id);
            if (action.valid && action.moved) {
                ++moved[i];
                if (action.command.move == nw::MoveDir::E ||
                    action.command.move == nw::MoveDir::W) {
                    ++horizontal[i];
                }
            }
            if (gravity.valid && gravity.fell) {
                ++fell[i];
            }
        }
    }
    int lower_horizontal = 0;
    int upper_horizontal = 0;
    int total_moved_organisms = 0;
    int total_fell = 0;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (moved[i] > 0) {
            ++total_moved_organisms;
        }
        total_fell += fell[i];
        if (i < 4U) {
            lower_horizontal += horizontal[i];
        } else {
            upper_horizontal += horizontal[i];
        }
    }
    check(runner.simulation().tick_count() == 120U,
          "D2 exploration did not run 120 ticks");
    check(total_moved_organisms >= 4,
          "too few D2 organisms explored their supported paths");
    check(lower_horizontal > 0 && upper_horizontal > 0,
          "D2 tiers did not both permit horizontal neural exploration");
    check(lower_horizontal + upper_horizontal >= 20,
          "D2 supported paths were too short for repeated neural exploration");
    check(total_fell > 0,
          "D2 scene lost independent Gravity fall opportunities");
}

void test_supported_diagnostic_reports_core_value_and_partial_support() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::Simulation& simulation = runner.simulation();
    const std::uint64_t hash_before = simulation.state_hash();
    const std::vector<nw::OrganismId> ids = runner.organism_ids();
    check(ids.size() == 8U, "D2 support diagnostic population mismatch");
    for (const nw::OrganismId id : ids) {
        const nw::Organism* organism = simulation.organism(id);
        check(organism != nullptr && organism->phys.alive,
              "D2 support diagnostic organism missing");
        if (organism == nullptr) {
            continue;
        }
        nw::Sensors core_sensors{};
        check(nw::gather_sensors(simulation, *organism, core_sensors,
                                 simulation.physiology_tuning()),
              "Core sensors unavailable for D2 support diagnostic");
        const nw::desktop::SimulationRunner::SupportDiagnostics support =
            runner.support_diagnostics(id);
        check(support.available,
              "D2 support diagnostic reported unavailable");
        check(support.supported == core_sensors.supported,
              "D2 support diagnostic diverged from Core sensor support");
        check(support.supported == 1U,
              "D2 initial organism must report Supported: 1");
    }
    check(runner.simulation().state_hash() == hash_before,
          "read-only Supported diagnostic changed the simulation hash");
    check(!runner
               .support_diagnostics(nw::OrganismId{})
               .available,
          "invalid organism reported an available Supported diagnostic");

    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    const nw::OrganismId target = ids.front();
    check(session.dig_cell(180, 119).ok(),
          "partial-support fixture could not remove one support cell");
    const nw::World& world = session.simulation().world();
    const nw::World::CellRect cave = world.start_cave();
    check(world.cell(cave.x, cave.y + 14) == nw::CellType::Empty,
          "partial-support fixture support cell was not removed");
    check(world.cell(cave.x + 1, cave.y + 14) == nw::CellType::Soil &&
              world.cell(cave.x + 2, cave.y + 14) == nw::CellType::Soil,
          "partial-support fixture did not retain two solid support cells");
    const nw::Organism* partial_organism =
        session.simulation().organism(target);
    check(partial_organism != nullptr,
          "partial-support fixture organism missing");
    if (partial_organism != nullptr) {
        nw::Sensors core_sensors{};
        check(nw::gather_sensors(session.simulation(), *partial_organism,
                                 core_sensors,
                                 session.simulation().physiology_tuning()),
              "partial-support Core sensors unavailable");
        check(core_sensors.supported == 0U,
              "partial-support fixture did not produce Core supported=0");
        const std::uint64_t partial_hash =
            session.simulation().state_hash();
        const nw::desktop::SimulationRunner::SupportDiagnostics support =
            runner.support_diagnostics(target);
        check(support.available && support.supported == 0U,
              "Viewer support diagnostic did not report Supported: 0");
        check(session.simulation().state_hash() == partial_hash,
              "partial-support diagnostic changed the simulation hash");

        std::string error;
        check(runner.step(error),
              "partial-support Gravity/support fixture tick failed");
        const nw::Organism* after = runner.simulation().organism(target);
        const nw::Body* after_body =
            after == nullptr ? nullptr
                             : runner.simulation().world().body(after->body);
        check(after_body != nullptr && after_body->x == 180 &&
                  after_body->y == 116,
              "partial-support Gravity semantics changed: organism moved");
        const nw::ActionExecutionDiagnostics action =
            runner.action_diagnostics(target);
        const nw::GravityExecutionDiagnostics gravity =
            runner.gravity_diagnostics(target);
        check(action.valid && action.command.action == nw::ActionKind::Move &&
                  action.command.move == nw::MoveDir::None &&
                  !action.moved,
              "partial-support Core command changed");
        check(gravity.valid && !gravity.fell,
              "partial-support Gravity semantics changed: organism fell");
        const nw::desktop::SimulationRunner::SupportDiagnostics after_support =
            runner.support_diagnostics(target);
        check(after_support.available && after_support.supported == 0U,
              "partial-support post-tick Supported diagnostic mismatch");
    }
}

void test_demo_scene_setup_closed_after_first_tick() {
    nw::desktop::SimulationRunner runner;
    init_runner(runner);
    const nw::SimulationSession& const_session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    const nw::World::CellRect cave =
        const_session.simulation().world().start_cave();
    const std::uint64_t before = runner.simulation().state_hash();
    std::string error;
    check(runner.step(error), "D2 first neural tick failed");
    const std::uint64_t after_tick = runner.simulation().state_hash();
    check(after_tick != before, "D2 first tick did not change Core state");
    check(!runner.demo_movement_enabled(),
          "D2 production default must use NeuralController");

    nw::SimulationSession& session =
        nw::desktop::SimulationRunnerTestAccess::session(runner);
    nw::OrganismId rejected{55, 66};
    check(!session
               .spawn_organism_at(make_desktop_physiology(), cave.x + 1, cave.y + 1,
                                  rejected)
               .ok(),
          "D2 scene setup allowed after first tick");
    check(rejected.slot == 0U && rejected.generation == 0U,
          "D2 rejected spawn did not clear out id");
    check(!session.dig_cell(cave.x + 3, cave.y + 9).ok(),
          "D2 dig_cell allowed after first tick");
    check(!session.move_soil(cave.x + 3, cave.y + 9, cave.x + 4,
                             cave.y + 9)
               .ok(),
          "D2 move_soil allowed after first tick");
    check(runner.simulation().state_hash() == after_tick,
          "D2 closed setup call changed simulation hash");
}

void test_demo_scene_setup_failure_is_explicit() {
    nw::desktop::SimulationRunner runner;
    nw::Config& config = nw::desktop::SimulationRunnerTestAccess::config(runner);
    config.world_width = 256;
    config.world_height = 128;
    std::string error;
    check(!runner.initialize(error),
          "D2 scene setup failure must fail initialization");
    check(runner.has_error(), "D2 setup failure did not set runner error");
    check(error.find("unexpected demo cave geometry") != std::string::npos,
          "D2 setup failure diagnostic is missing");
    check(!runner.initialized(),
          "D2 setup failure left runner initialized");
    check(!runner.demo_movement_enabled(),
          "D2 setup failure enabled Demo Wander fallback");
    check(!runner.running(),
          "D2 failed setup left runner running");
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
    test_demo_movement_moves_organisms();
    test_gravity_diagnostics_are_separate_from_action_diagnostics();
    test_demo_movement_is_deterministic();
    test_disabling_demo_returns_to_neural_controller();
    test_selection_and_stats_are_read_only();
    test_neural_network_data_is_read_only();
    test_manual_pickup_and_drop_through_core();
    test_manual_command_requires_temporary_source();
    test_manual_command_rejected_while_running();
    test_start_clears_pending_manual_command();
    test_food_decay_over_ticks_in_demo();
    test_food_stats_and_move_cost_are_read_only();
    test_manual_rest_through_core();
    test_rest_at_zero_fatigue_charges_basal_only();
    test_manual_rest_rejected_while_running();
    test_wander_does_not_eat_or_rest_autonomously();
    test_environment_refresh_tracks_active_simulation();
    test_snapshot_diagnostics_are_read_only();
    test_default_runner_uses_neural_controller();
    test_demo_scene_2d_geometry_and_spawns();
    test_demo_scene_2d_items_and_quadrants();
    test_demo_scene_2d_deterministic();
    test_demo_scene_2d_supported_walking_paths();
    test_demo_scene_2d_neural_exploration_stays_supported();
    test_supported_diagnostic_reports_core_value_and_partial_support();
    test_demo_scene_setup_closed_after_first_tick();
    test_demo_scene_setup_failure_is_explicit();
    test_neural_binding_failure_is_diagnosed_without_wander_fallback();
    test_diagnostics_reset_and_organism_switch_are_not_stale();
    test_diagnostics_noop_and_success_not_mixed();
    if (failures != 0) {
        std::fprintf(stderr, "%d desktop runner check(s) failed\n", failures);
        return 1;
    }
    std::printf("desktop runner tests passed\n");
    return 0;
}
