#ifndef NEURALWORLD_DESKTOP_SIM_RUNNER_H
#define NEURALWORLD_DESKTOP_SIM_RUNNER_H

#include <cstdint>
#include <string>
#include <vector>

#include "neuralworld/item.h"
#include "neuralworld/neural_io.h"
#include "neuralworld/simulation_session.h"
#include "neuralworld/snapshot.h"
#include "wander_controller.h"

namespace nw::desktop {

class SimulationRunner {
public:
    static constexpr double kBaseTicksPerSecond = 30.0;
    static constexpr double kMinSpeed = 0.25;
    static constexpr double kMaxSpeed = 8.0;
    static constexpr std::uint32_t kMaxTicksPerFrame = 256;
    static constexpr double kMaxFrameDeltaSeconds = 0.25;
    static constexpr double kMaxAccumulatedTicks = kBaseTicksPerSecond;

    SimulationRunner();

    bool initialize(std::string& error);
    bool reset(std::string& error);

    void start();
    void pause();
    void update(double wall_dt_seconds);
    // Executes exactly one biological tick while paused. Returns false (and
    // leaves the simulation untouched) when running, uninitialized or in an
    // error state.
    bool step(std::string& error);
    void set_speed(double speed);

    // Explicit Desktop demo/test-only movement source. Disabled by default:
    // production ticks use the session's real NeuralController (factory ID 0).
    // When enabled, ticks are driven by WanderController (and manual test
    // commands are allowed); enabling never mutates the NeuralController state.
    // There is no automatic fallback to WanderController on neural errors.
    bool demo_movement_enabled() const { return demo_movement_enabled_; }
    void set_demo_movement_enabled(bool enabled) {
        demo_movement_enabled_ = enabled;
        last_tick_used_neural_ = false;
    }

    // One-shot manual test control. The command is delivered through the real
    // Controller -> Simulation tick pipeline on the next executed tick; it is
    // not applied directly to Core. Only available while paused and while Demo
    // Wander is enabled (other organisms keep using WanderController). While
    // running it is rejected and nothing is queued.
    bool queue_manual_command(OrganismId target, ActionCommand command);
    bool manual_command_pending() const { return manual_pending_; }

    // Read-only diagnostics derived from the last production neural tick's
    // persistent output neurons (no network re-evaluation). Available only when
    // the last tick used the internal NeuralController and is not stale after
    // demo/manual ticks, reset or demo-mode changes.
    struct NeuralIntentDiagnostics {
        bool available = false;
        MoveDir move = MoveDir::None;
        ActionKind action = ActionKind::Move;
        NeuralOutputs outputs{};
    };
    NeuralIntentDiagnostics neural_intent(OrganismId organism) const;
    struct SupportDiagnostics {
        bool available = false;
        std::uint8_t supported = 0;
    };
    SupportDiagnostics support_diagnostics(OrganismId organism) const;
    // Read-only Core command/execution result from the last completed tick.
    ActionExecutionDiagnostics action_diagnostics(OrganismId organism) const {
        return simulation().last_action_diagnostics(organism);
    }
    // Read-only non-serialized Gravity result from the last completed tick.
    // Separate from ActionCommand diagnostics; not part of Snapshot/hash.
    GravityExecutionDiagnostics gravity_diagnostics(OrganismId organism) const {
        return simulation().last_gravity_diagnostics(organism);
    }

    bool initialized() const { return initialized_; }
    bool running() const { return running_; }
    bool has_error() const { return !error_.empty(); }
    double speed() const { return speed_; }
    std::uint64_t seed() const { return config_.seed; }
    std::uint32_t max_ticks_per_frame() const { return max_ticks_per_frame_; }
    void set_max_ticks_per_frame(std::uint32_t value);
    std::uint64_t last_tick_count() const { return last_tick_count_; }
    std::uint64_t executed_ticks_last_update() const {
        return executed_ticks_last_update_;
    }

    // Read-only scene statistics derived from public Core accessors. They are
    // computed on demand and never cached or fabricated.
    std::size_t alive_organism_count() const;
    std::size_t ground_item_count() const;
    std::size_t ground_food_count() const;
    std::uint64_t ground_food_total_quantity() const;
    std::size_t inventory_item_count() const;
    std::int64_t total_carried_mass() const;

    // Stage 04.5 read-only Food freshness statistics over all active Food
    // (ground and carried). `freshness_min`/`freshness_avg` are 0 when there is
    // no Food; `spoiled` counts Food with freshness == 0.
    struct FoodStats {
        std::size_t count = 0;
        std::uint32_t freshness_min = 0;
        std::uint32_t freshness_avg = 0;
        std::size_t spoiled = 0;
    };
    FoodStats food_stats() const;
    // Full predicted successful-Move energy component (move + carry + fatigue)
    // for a living organism, using the Core formula. 0 for invalid ids.
    std::int64_t predicted_move_energy_cost(OrganismId organism) const;
    // Read-only: bound network for the organism, or nullptr. Never binds.
    const Network* network(OrganismId organism) const {
        return session_.network(organism);
    }
    // Resolves a world cell to the organism whose 3x3 body covers it. Read-only
    // and deterministic; returns false when the cell is empty.
    bool organism_at_cell(int x, int y, OrganismId& out) const;

    // Plant lifecycle controls. These call the real Core Simulation registry
    // and are used by the Viewer's explicit manual spawn/remove controls.
    Status spawn_plant(std::uint8_t species, std::uint32_t anchor_cell,
                       PlantId& out);
    Status remove_plant(PlantId id);

    // Read-only Snapshot v3 diagnostics. Calls Core snapshot_measure on the
    // underlying session without mutating it. No save/load UI is provided.
    struct SnapshotDiagnostics {
        std::uint16_t format_version = kCurrentSnapshotFormatVersion;
        bool measure_ok = false;
        std::uint64_t size = 0;
        SnapshotError error = SnapshotError::InvalidSession;
    };
    SnapshotDiagnostics snapshot_diagnostics() const;

    const Simulation& simulation() const { return session_.simulation(); }
    const std::vector<OrganismId>& organism_ids() const { return organism_ids_; }
    const std::string& error() const { return error_; }

private:
    friend struct SimulationRunnerTestAccess;

    bool create_world(std::string& error);
    bool prepare_demo_terrain(std::string& error);
    bool spawn_demo_organisms(std::string& error);
    bool spawn_demo_items(std::string& error);
    Status next_tick();
    void set_error(std::string error);

    SimulationSession session_{};
    Config config_{};
    PhysiologyTuning tuning_{};
    WanderController wander_controller_{};
    std::vector<OrganismId> organism_ids_{};
    bool initialized_ = false;
    bool session_created_ = false;
    bool running_ = false;
    bool demo_movement_enabled_ = false;
    bool last_tick_used_neural_ = false;
    bool manual_pending_ = false;
    OrganismId manual_target_{};
    ActionCommand manual_command_{};
    bool test_throw_on_create_ = false;
    bool test_throw_on_reset_ = false;
    bool test_throw_on_tick_ = false;
    bool test_throw_on_spawn_ = false;
    double speed_ = 1.0;
    double accumulator_ticks_ = 0.0;
    std::uint32_t max_ticks_per_frame_ = kMaxTicksPerFrame;
    std::uint64_t executed_ticks_last_update_ = 0;
    std::uint64_t last_tick_count_ = 0;
    std::string error_{};
};

} // namespace nw::desktop

#endif // NEURALWORLD_DESKTOP_SIM_RUNNER_H
