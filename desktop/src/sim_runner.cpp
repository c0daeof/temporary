#include "sim_runner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace nw::desktop {
namespace {

constexpr std::uint32_t kDemoOrganismCount = 8;

Physiology demo_physiology(const PhysiologyTuning& tuning) {
    Physiology physiology{};
    physiology.energy = tuning.initial_energy;
    physiology.max_energy = tuning.default_max_energy;
    physiology.health = tuning.initial_health;
    physiology.max_health = tuning.default_max_health;
    physiology.age_ticks = 0;
    physiology.alive = true;
    return physiology;
}

} // namespace

SimulationRunner::SimulationRunner() {
    config_.seed = 123456789ULL;
    config_.world_width = 256;
    config_.world_height = 128;
    tuning_ = kDefaultPhysiologyTuning;
}

bool SimulationRunner::initialize(std::string& error) {
    if (initialized_) {
        if (has_error()) {
            error = error_;
            return false;
        }
        error.clear();
        return true;
    }
    error_.clear();
    try {
        return create_world(error);
    } catch (...) {
        initialized_ = false;
        session_created_ = false;
        running_ = false;
        accumulator_ticks_ = 0.0;
        set_error("failed to initialize simulation: exception");
        error = error_;
        return false;
    }
}

bool SimulationRunner::reset(std::string& error) {
    running_ = false;
    accumulator_ticks_ = 0.0;
    executed_ticks_last_update_ = 0;
    last_tick_count_ = 0;
    error_.clear();
    organism_ids_.clear();
    initialized_ = false;
    try {
        if (test_throw_on_reset_) {
            test_throw_on_reset_ = false;
            throw std::runtime_error("injected reset exception");
        }
        return create_world(error);
    } catch (...) {
        running_ = false;
        accumulator_ticks_ = 0.0;
        initialized_ = false;
        set_error("failed to reset simulation: exception");
        error = error_;
        return false;
    }
}

bool SimulationRunner::create_world(std::string& error) {
    SimulationSessionConfig session_config{};
    session_config.config = config_;
    session_config.tuning = tuning_;
    session_config.factory = NetworkFactory{};

    Status status;
    try {
        if (test_throw_on_create_) {
            test_throw_on_create_ = false;
            throw std::runtime_error("injected create exception");
        }
        if (session_created_) {
            status = session_.reset();
        } else {
            status = SimulationSession::create(session_config, session_);
            if (status.ok()) {
                session_created_ = true;
            }
        }
    } catch (...) {
        initialized_ = false;
        session_created_ = false;
        running_ = false;
        accumulator_ticks_ = 0.0;
        set_error("failed to create simulation: exception");
        error = error_;
        return false;
    }
    if (!status.ok()) {
        session_created_ = false;
        error_ = "failed to create simulation: " + status.message;
        error = error_;
        return false;
    }
    initialized_ = true;
    try {
        if (!spawn_demo_organisms(error)) {
            initialized_ = false;
            return false;
        }
    } catch (...) {
        initialized_ = false;
        running_ = false;
        accumulator_ticks_ = 0.0;
        set_error("failed to spawn demo organisms: exception");
        error = error_;
        return false;
    }
    last_tick_count_ = session_.simulation().tick_count();
    return true;
}

bool SimulationRunner::spawn_demo_organisms(std::string& error) {
    if (test_throw_on_spawn_) {
        test_throw_on_spawn_ = false;
        throw std::runtime_error("injected spawn exception");
    }
    std::array<OrganismId, kDemoOrganismCount> ids{};
    const Physiology initial = demo_physiology(tuning_);
    const Status status = session_.spawn_initial_group(
        initial, kDemoOrganismCount, ids.data(), ids.size());
    if (!status.ok()) {
        error_ = "failed to spawn demo organisms: " + status.message;
        error = error_;
        return false;
    }
    organism_ids_.assign(ids.begin(), ids.end());
    return true;
}

void SimulationRunner::start() {
    if (!initialized_ || has_error()) {
        return;
    }
    running_ = true;
    accumulator_ticks_ = 0.0;
}

void SimulationRunner::pause() {
    running_ = false;
    accumulator_ticks_ = 0.0;
}

void SimulationRunner::update(double wall_dt_seconds) {
    executed_ticks_last_update_ = 0;
    if (!running_ || !initialized_ || has_error()) {
        return;
    }
    if (!std::isfinite(wall_dt_seconds) || wall_dt_seconds <= 0.0) {
        return;
    }

    const double clamped_dt =
        std::min(wall_dt_seconds, SimulationRunner::kMaxFrameDeltaSeconds);
    accumulator_ticks_ += clamped_dt * kBaseTicksPerSecond * speed_;

    const double budget = std::floor(accumulator_ticks_);
    const double limited =
        std::min(budget, static_cast<double>(kMaxTicksPerFrame));
    const auto ticks = static_cast<std::uint32_t>(std::max(0.0, limited));
    accumulator_ticks_ -= static_cast<double>(ticks);
    accumulator_ticks_ =
        std::min(accumulator_ticks_, SimulationRunner::kMaxAccumulatedTicks);

    for (std::uint32_t i = 0; i < ticks; ++i) {
        try {
            if (test_throw_on_tick_) {
                test_throw_on_tick_ = false;
                throw std::runtime_error("injected tick exception");
            }
            const Status status = session_.tick();
            if (!status.ok()) {
                set_error("simulation tick failed: " + status.message);
                running_ = false;
                accumulator_ticks_ = 0.0;
                break;
            }
        } catch (...) {
            set_error("simulation tick failed: exception");
            running_ = false;
            accumulator_ticks_ = 0.0;
            break;
        }
        ++executed_ticks_last_update_;
    }
    last_tick_count_ = session_.simulation().tick_count();
}

void SimulationRunner::set_speed(double speed) {
    if (!std::isfinite(speed)) {
        return;
    }
    speed_ = std::clamp(speed, kMinSpeed, kMaxSpeed);
}

void SimulationRunner::set_error(std::string error) {
    error_ = std::move(error);
}

} // namespace nw::desktop
