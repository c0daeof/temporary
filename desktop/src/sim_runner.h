#ifndef NEURALWORLD_DESKTOP_SIM_RUNNER_H
#define NEURALWORLD_DESKTOP_SIM_RUNNER_H

#include <cstdint>
#include <string>
#include <vector>

#include "neuralworld/item.h"
#include "neuralworld/simulation_session.h"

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

    const Simulation& simulation() const { return session_.simulation(); }
    const std::vector<OrganismId>& organism_ids() const { return organism_ids_; }
    const std::string& error() const { return error_; }

private:
    friend struct SimulationRunnerTestAccess;

    bool create_world(std::string& error);
    bool spawn_demo_organisms(std::string& error);
    bool spawn_demo_items(std::string& error);
    void set_error(std::string error);

    SimulationSession session_{};
    Config config_{};
    PhysiologyTuning tuning_{};
    std::vector<OrganismId> organism_ids_{};
    bool initialized_ = false;
    bool session_created_ = false;
    bool running_ = false;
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
