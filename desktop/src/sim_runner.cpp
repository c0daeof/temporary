#include "sim_runner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "neuralworld/sensors.h"
#include "neuralworld/world.h"

namespace nw::desktop {
namespace {

constexpr std::uint32_t kDemoOrganismCount = 8;
constexpr std::size_t kDemoFoodCount = 12;
constexpr std::size_t kDemoMaterialCount = 6;
constexpr std::uint32_t kDemoCaveWidth = 24;
constexpr std::uint32_t kDemoCaveHeight = 14;
constexpr int kDemoPlatformHeight = 5;
constexpr int kDemoButtressHeight = 8;
constexpr std::array<int, 4> kDemoButtressOffsets{{0, 1, 22, 23}};
constexpr int kDemoLowerGalleryTopOffset = 11;

// Scene layout is expressed relative to the generated cave origin. With
// 384x224 / seed 123456789 the cave is at x=180..203, y=105..118.
constexpr std::array<std::pair<int, int>, 8> kDemoOrganismOffsets{{
    {0, 11},  {6, 11},  {12, 11}, {18, 11},
    {3, 6},   {8, 6},   {14, 6},  {19, 6},
}};

constexpr std::array<std::pair<int, int>, 12> kDemoFoodOffsets{{
    {4, 3},  {6, 2},  {8, 4},
    {0, 5},  {2, 5},  {6, 5},
    {12, 2}, {18, 4}, {20, 4},
    {12, 5}, {18, 5}, {20, 5},
}};

constexpr std::array<std::pair<int, int>, 6> kDemoMaterialOffsets{{
    {7, 0},  {8, 0},  {8, 1},
    {13, 0}, {14, 0}, {13, 1},
}};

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

ItemValue demo_food() {
    ItemValue value{};
    value.category = ItemCategory::Food;
    value.kind = ItemKind::TestFood;
    value.quantity = 5;
    value.unit_mass = 120;
    value.unit_nutrition = 4000;
    value.freshness = 900;
    value.decay_per_tick = 5;
    return value;
}

ItemValue demo_material() {
    ItemValue value{};
    value.category = ItemCategory::Material;
    value.kind = ItemKind::TestMaterial;
    value.quantity = 1;
    value.unit_mass = 300;
    value.unit_nutrition = 0;
    value.freshness = kMilliPerUnit;
    value.decay_per_tick = 0;
    return value;
}

class ManualOverrideController final : public Controller {
public:
    ManualOverrideController(const Controller& fallback, OrganismId target,
                             ActionCommand command)
        : fallback_(fallback), target_(target), command_(command) {}

    ActionCommand decide(const Sensors& sensors,
                         const Organism& self) const noexcept override {
        if (self.id.slot == target_.slot &&
            self.id.generation == target_.generation) {
            return command_;
        }
        return fallback_.decide(sensors, self);
    }

private:
    const Controller& fallback_;
    OrganismId target_;
    ActionCommand command_;
};

} // namespace

SimulationRunner::SimulationRunner() {
    config_.seed = 123456789ULL;
    // Cave is max(4, width/16) x max(3, height/16). 384x224 yields a 24x14
    // two-dimensional cave at x=180..203, y=105..118.
    config_.world_width = 384;
    config_.world_height = 224;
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
    manual_pending_ = false;
    manual_target_ = OrganismId{};
    manual_command_ = ActionCommand{};
    last_tick_used_neural_ = false;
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
    last_tick_used_neural_ = false;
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
        if (!prepare_demo_terrain(error)) {
            initialized_ = false;
            return false;
        }
    } catch (...) {
        initialized_ = false;
        running_ = false;
        accumulator_ticks_ = 0.0;
        set_error("failed to prepare demo terrain: exception");
        error = error_;
        return false;
    }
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
    try {
        if (!spawn_demo_items(error)) {
            initialized_ = false;
            return false;
        }
    } catch (...) {
        initialized_ = false;
        running_ = false;
        accumulator_ticks_ = 0.0;
        set_error("failed to spawn demo items: exception");
        error = error_;
        return false;
    }
    last_tick_count_ = session_.simulation().tick_count();
    return true;
}

bool SimulationRunner::prepare_demo_terrain(std::string& error) {
    const nw::World& world = session_.simulation().world();
    if (world.width() == 0 || world.height() == 0) {
        error_ = "failed to prepare demo terrain: world is not initialized";
        error = error_;
        return false;
    }
    const nw::World::CellRect cave = world.start_cave();
    if (cave.width != kDemoCaveWidth || cave.height != kDemoCaveHeight) {
        error_ =
            "failed to prepare demo terrain: unexpected demo cave geometry";
        error = error_;
        return false;
    }
    for (int x_offset = 0; x_offset < static_cast<int>(kDemoCaveWidth);
         ++x_offset) {
        int height = kDemoPlatformHeight;
        for (const int buttress : kDemoButtressOffsets) {
            if (x_offset == buttress) {
                height = kDemoButtressHeight;
                break;
            }
        }
        const int x = cave.x + x_offset;
        for (int level = 0; level < height; ++level) {
            const int source_y = cave.y - 1 - level;
            const Status status = session_.move_soil(
                x, source_y, x, source_y + 1);
            if (!status.ok()) {
                error_ = "failed to prepare demo terrain: " + status.message;
                error = error_;
                return false;
            }
        }
    }
    for (int y_offset = static_cast<int>(kDemoCaveHeight) - 1;
         y_offset >= kDemoLowerGalleryTopOffset; --y_offset) {
        for (int x_offset = 0; x_offset < static_cast<int>(kDemoCaveWidth);
             ++x_offset) {
            const Status status = session_.dig_cell(
                cave.x + x_offset, cave.y + y_offset);
            if (!status.ok()) {
                error_ = "failed to prepare demo terrain: " + status.message;
                error = error_;
                return false;
            }
        }
    }
    return true;
}

bool SimulationRunner::spawn_demo_organisms(std::string& error) {
    if (test_throw_on_spawn_) {
        test_throw_on_spawn_ = false;
        throw std::runtime_error("injected spawn exception");
    }
    const nw::World& world = session_.simulation().world();
    const nw::World::CellRect cave = world.start_cave();
    std::array<OrganismId, kDemoOrganismCount> ids{};
    const Physiology initial = demo_physiology(tuning_);
    for (std::size_t i = 0; i < kDemoOrganismOffsets.size(); ++i) {
        const auto& offset = kDemoOrganismOffsets[i];
        const Status status = session_.spawn_organism_at(
            initial, cave.x + offset.first, cave.y + offset.second, ids[i]);
        if (!status.ok()) {
            error_ = "failed to spawn demo organism: " + status.message;
            error = error_;
            return false;
        }
    }
    organism_ids_.assign(ids.begin(), ids.end());
    return true;
}

bool SimulationRunner::spawn_demo_items(std::string& error) {
    const nw::World& world = session_.simulation().world();
    if (world.width() == 0 || world.height() == 0) {
        error_ = "failed to spawn demo items: world is not initialized";
        error = error_;
        return false;
    }
    const nw::World::CellRect cave = world.start_cave();
    for (const auto& offset : kDemoFoodOffsets) {
        ItemId id{};
        const Status status = session_.spawn_item(
            demo_food(), cave.x + offset.first, cave.y + offset.second, id);
        if (!status.ok()) {
            error_ = "failed to spawn demo item: " + status.message;
            error = error_;
            return false;
        }
    }
    for (const auto& offset : kDemoMaterialOffsets) {
        ItemId id{};
        const Status status = session_.spawn_item(
            demo_material(), cave.x + offset.first, cave.y + offset.second,
            id);
        if (!status.ok()) {
            error_ = "failed to spawn demo item: " + status.message;
            error = error_;
            return false;
        }
    }
    return true;
}

void SimulationRunner::start() {
    if (!initialized_ || has_error()) {
        return;
    }
    // A manual command is a one-shot paused test control; never let a queued
    // command survive into the automatic Run loop.
    manual_pending_ = false;
    manual_target_ = OrganismId{};
    manual_command_ = ActionCommand{};
    running_ = true;
    accumulator_ticks_ = 0.0;
}

void SimulationRunner::pause() {
    running_ = false;
    accumulator_ticks_ = 0.0;
}

bool SimulationRunner::step(std::string& error) {
    executed_ticks_last_update_ = 0;
    if (!initialized_ || has_error()) {
        error = error_;
        return false;
    }
    if (running_) {
        return false;
    }
    try {
        const Status status = next_tick();
        if (!status.ok()) {
            set_error("simulation step failed: " + status.message);
            accumulator_ticks_ = 0.0;
            error = error_;
            return false;
        }
    } catch (...) {
        set_error("simulation step failed: exception");
        accumulator_ticks_ = 0.0;
        error = error_;
        return false;
    }
    executed_ticks_last_update_ = 1;
    last_tick_count_ = session_.simulation().tick_count();
    error.clear();
    return true;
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
        std::min(budget, static_cast<double>(max_ticks_per_frame_));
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
            const Status status = next_tick();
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

Status SimulationRunner::next_tick() {
    if (manual_pending_) {
        manual_pending_ = false;
        last_tick_used_neural_ = false;
        ManualOverrideController controller(wander_controller_, manual_target_,
                                           manual_command_);
        return session_.tick(controller);
    }
    if (demo_movement_enabled_) {
        last_tick_used_neural_ = false;
        return session_.tick(wander_controller_);
    }
    const Status status = session_.tick();
    if (!status.ok()) {
        last_tick_used_neural_ = false;
        return status;
    }
    for (const OrganismId id : organism_ids_) {
        const Organism* organism = simulation().organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        if (session_.network(id) == nullptr) {
            last_tick_used_neural_ = false;
            return Status::error(
                ErrorCode::InvalidConfig,
                "neural controller binding failed for organism " +
                    std::to_string(id.slot) + "/" +
                    std::to_string(id.generation));
        }
    }
    last_tick_used_neural_ = true;
    return Status::success();
}

SimulationRunner::NeuralIntentDiagnostics SimulationRunner::neural_intent(
    OrganismId organism) const {
    NeuralIntentDiagnostics diagnostics{};
    if (demo_movement_enabled_ || !last_tick_used_neural_) {
        return diagnostics;
    }
    const Network* network = session_.network(organism);
    if (network == nullptr) {
        return diagnostics;
    }
    for (std::uint16_t slot = 0; slot < nw::kMaxNeuronsPerNetwork; ++slot) {
        const Neuron* neuron = network->neuron_at_slot(slot);
        if (neuron == nullptr || neuron->kind != NeuronKind::Output ||
            neuron->channel >= kNeuralOutputChannels) {
            continue;
        }
        diagnostics.outputs.values[neuron->channel] = neuron->output_q8_8;
    }
    const ActionCommand command = decode_action(diagnostics.outputs);
    diagnostics.move = command.move;
    diagnostics.action = command.action;
    diagnostics.available = true;
    return diagnostics;
}

SimulationRunner::SupportDiagnostics SimulationRunner::support_diagnostics(
    OrganismId organism) const {
    SupportDiagnostics diagnostics{};
    const Organism* self = simulation().organism(organism);
    if (self == nullptr || !self->phys.alive) {
        return diagnostics;
    }
    Sensors sensors{};
    if (!gather_sensors(simulation(), *self, sensors,
                        simulation().physiology_tuning())) {
        return diagnostics;
    }
    diagnostics.supported = sensors.supported;
    diagnostics.available = true;
    return diagnostics;
}

bool SimulationRunner::queue_manual_command(OrganismId target,
                                            ActionCommand command) {
    // Manual control is a paused-only test tool. While the simulation is
    // running, reject the command without leaving anything queued; otherwise it
    // could be executed by a later automatic tick.
    if (!initialized_ || has_error() || running_ || !demo_movement_enabled_) {
        return false;
    }
    const Organism* organism = simulation().organism(target);
    if (organism == nullptr || !organism->phys.alive) {
        return false;
    }
    manual_target_ = target;
    manual_command_ = command;
    manual_pending_ = true;
    return true;
}

void SimulationRunner::set_speed(double speed) {
    if (!std::isfinite(speed)) {
        return;
    }
    speed_ = std::clamp(speed, kMinSpeed, kMaxSpeed);
}

void SimulationRunner::set_max_ticks_per_frame(std::uint32_t value) {
    max_ticks_per_frame_ = std::clamp<std::uint32_t>(value, 1U, kMaxTicksPerFrame);
}

SimulationRunner::SnapshotDiagnostics SimulationRunner::snapshot_diagnostics()
    const {
    SnapshotDiagnostics diagnostics{};
    std::uint64_t size = 0;
    diagnostics.error = nw::snapshot_measure_v3(session_, size);
    diagnostics.measure_ok = diagnostics.error == SnapshotError::None;
    diagnostics.size = diagnostics.measure_ok ? size : 0;
    diagnostics.format_version = kCurrentSnapshotFormatVersion;
    return diagnostics;
}

std::size_t SimulationRunner::alive_organism_count() const {
    std::size_t count = 0;
    for (const OrganismId id : organism_ids_) {
        const Organism* organism = simulation().organism(id);
        if (organism != nullptr && organism->phys.alive) {
            ++count;
        }
    }
    return count;
}

std::size_t SimulationRunner::ground_item_count() const {
    const World& world = simulation().world();
    std::size_t count = 0;
    for (std::uint32_t slot = 0; slot < world.item_capacity(); ++slot) {
        ItemId id{};
        if (!world.item_id_at_slot(slot, id)) {
            continue;
        }
        if (!world.item_is_carried(id)) {
            ++count;
        }
    }
    return count;
}

std::size_t SimulationRunner::ground_food_count() const {
    const World& world = simulation().world();
    std::size_t count = 0;
    for (std::uint32_t slot = 0; slot < world.item_capacity(); ++slot) {
        ItemId id{};
        if (!world.item_id_at_slot(slot, id)) {
            continue;
        }
        const Item* item = world.item(id);
        if (item != nullptr && item->value.category == ItemCategory::Food &&
            !world.item_is_carried(id)) {
            ++count;
        }
    }
    return count;
}

std::uint64_t SimulationRunner::ground_food_total_quantity() const {
    const World& world = simulation().world();
    std::uint64_t total = 0;
    for (std::uint32_t slot = 0; slot < world.item_capacity(); ++slot) {
        ItemId id{};
        if (!world.item_id_at_slot(slot, id)) {
            continue;
        }
        const Item* item = world.item(id);
        if (item != nullptr && item->value.category == ItemCategory::Food &&
            !world.item_is_carried(id)) {
            total += item->value.quantity;
        }
    }
    return total;
}

std::size_t SimulationRunner::inventory_item_count() const {
    std::size_t count = 0;
    for (const OrganismId id : organism_ids_) {
        const Organism* organism = simulation().organism(id);
        if (organism != nullptr) {
            count += organism->inventory.size();
        }
    }
    return count;
}

std::int64_t SimulationRunner::total_carried_mass() const {
    std::int64_t total = 0;
    for (const OrganismId id : organism_ids_) {
        const std::int64_t mass = simulation().inventory_mass(id);
        if (mass > std::numeric_limits<std::int64_t>::max() - total) {
            return std::numeric_limits<std::int64_t>::max();
        }
        total += mass;
    }
    return total;
}

SimulationRunner::FoodStats SimulationRunner::food_stats() const {
    const World& world = simulation().world();
    FoodStats stats{};
    std::uint64_t freshness_sum = 0;
    std::uint32_t freshness_min = 1000;
    for (std::uint32_t slot = 0; slot < world.item_capacity(); ++slot) {
        ItemId id{};
        if (!world.item_id_at_slot(slot, id)) {
            continue;
        }
        const Item* item = world.item(id);
        if (item == nullptr || item->value.category != ItemCategory::Food) {
            continue;
        }
        ++stats.count;
        const std::uint32_t freshness = item->value.freshness;
        freshness_sum += freshness;
        if (freshness < freshness_min) {
            freshness_min = freshness;
        }
        if (freshness == 0) {
            ++stats.spoiled;
        }
    }
    if (stats.count == 0) {
        return stats;
    }
    stats.freshness_min = freshness_min;
    stats.freshness_avg = static_cast<std::uint32_t>(
        freshness_sum / static_cast<std::uint64_t>(stats.count));
    return stats;
}

std::int64_t SimulationRunner::predicted_move_energy_cost(
    OrganismId organism) const {
    const Organism* self = simulation().organism(organism);
    if (self == nullptr || !self->phys.alive) {
        return 0;
    }
    const std::int64_t mass = simulation().inventory_mass(organism);
    const Milli carried = static_cast<Milli>(std::min<std::int64_t>(
        mass, static_cast<std::int64_t>(kMaxPhysiologyMilli)));
    return nw::movement_energy_cost(self->phys, simulation().physiology_tuning(),
                                    carried);
}

bool SimulationRunner::organism_at_cell(int x, int y, OrganismId& out) const {
    out = OrganismId{};
    for (const OrganismId id : organism_ids_) {
        const Organism* organism = simulation().organism(id);
        if (organism == nullptr || !organism->phys.alive) {
            continue;
        }
        const Body* body = simulation().world().body(organism->body);
        if (body == nullptr) {
            continue;
        }
        if (x >= body->x && x < body->x + body->width && y >= body->y &&
            y < body->y + body->height) {
            out = id;
            return true;
        }
    }
    return false;
}

Status SimulationRunner::spawn_plant(std::uint8_t species,
                                     std::uint32_t anchor_cell,
                                     PlantId& out) {
    if (!initialized_ || has_error()) {
        out = PlantId{};
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation runner is not initialized");
    }
    return session_.spawn_plant(species, anchor_cell, out);
}

Status SimulationRunner::remove_plant(PlantId id) {
    if (!initialized_ || has_error()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation runner is not initialized");
    }
    return session_.remove_plant(id);
}

void SimulationRunner::set_error(std::string error) {
    error_ = std::move(error);
}

} // namespace nw::desktop
