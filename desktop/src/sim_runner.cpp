#include "sim_runner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "neuralworld/world.h"

namespace nw::desktop {
namespace {

constexpr std::uint32_t kDemoOrganismCount = 8;
constexpr std::size_t kDemoFoodCount = 12;
constexpr std::size_t kDemoMaterialCount = 6;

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

bool is_free_for_item(const World& world, int x, int y) {
    return world.cell(x, y) == CellType::Empty &&
           !world.body_at(x, y, nullptr) && !world.item_at(x, y, nullptr);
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
    // Cave is max(4, width/16) x max(3, height/16). A 32x3 cave in a
    // 512x48 world lets the 8 production organisms spawn on the supported
    // cave floor with open room and demo food nearby, so real NeuralController
    // movement/Eat is visible immediately in the Viewer.
    config_.world_width = 512;
    config_.world_height = 48;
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

bool SimulationRunner::spawn_demo_items(std::string& error) {
    const World& world = session_.simulation().world();
    if (world.width() == 0 || world.height() == 0) {
        error_ = "failed to spawn demo items: world is not initialized";
        error = error_;
        return false;
    }

    const int world_width = static_cast<int>(world.width());
    const int world_height = static_cast<int>(world.height());
    const World::CellRect cave = world.start_cave();

    std::vector<std::pair<int, int>> cave_middle_cells;
    std::vector<std::pair<int, int>> other_free_cells;
    other_free_cells.reserve(static_cast<std::size_t>(world_width) *
                             static_cast<std::size_t>(world_height) / 4U);

    auto collect_cave = [&](int x, int y) {
        if (x >= 0 && y >= 0 && x < world_width && y < world_height &&
            is_free_for_item(world, x, y) &&
            cave.height > 0 && y == cave.y + cave.height / 2) {
            cave_middle_cells.emplace_back(x, y);
        }
    };
    auto collect_other = [&](int x, int y) {
        if (x >= 0 && y >= 0 && x < world_width && y < world_height &&
            is_free_for_item(world, x, y)) {
            other_free_cells.emplace_back(x, y);
        }
    };

    for (int y = cave.y; y < cave.y + cave.height; ++y) {
        for (int x = cave.x; x < cave.x + cave.width; ++x) {
            collect_cave(x, y);
        }
    }
    for (int y = 0; y < world_height; ++y) {
        for (int x = 0; x < world_width; ++x) {
            if (x >= cave.x && x < cave.x + cave.width && y >= cave.y &&
                y < cave.y + cave.height) {
                continue;
            }
            collect_other(x, y);
        }
    }

    const std::size_t total_free =
        cave_middle_cells.size() + other_free_cells.size();
    const std::size_t food_count = std::min(kDemoFoodCount, total_free);
    const std::size_t material_count = std::min(
        kDemoMaterialCount, total_free - food_count);
    const std::size_t total = food_count + material_count;
    if (total == 0) {
        error_ = "failed to spawn demo items: no free cells";
        error = error_;
        return false;
    }

    // Place a small number of Food items on the cave middle row (the only row
    // probed horizontally by 3x3 bodies in a height-3 cave). This gives the
    // production NeuralController visible Eat targets and open movement room
    // instead of filling every destination cell with blocking items.
    // Leave the first cave-middle cell empty so the rightmost organism has a
    // free Move on tick 1 and can reach the contiguous Food cells on the next
    // step (visible neural Move + Eat instead of an immediately blocked probe).
    std::vector<std::pair<int, int>> cave_food_cells;
    const std::size_t cave_food_target =
        cave_middle_cells.size() > 1
            ? std::min(food_count, cave_middle_cells.size() - 1)
            : 0;
    for (std::size_t i = 0; i < cave_food_target; ++i) {
        cave_food_cells.push_back(cave_middle_cells[i + 1]);
    }

    const std::vector<std::pair<int, int>>& rest_cells = other_free_cells;

    for (const auto& cell : cave_food_cells) {
        ItemId id{};
        const Status status =
            session_.spawn_item(demo_food(), cell.first, cell.second, id);
        if (!status.ok()) {
            error_ = "failed to spawn demo item: " + status.message;
            error = error_;
            return false;
        }
    }

    const std::size_t remaining_food = food_count - cave_food_cells.size();
    const std::size_t remaining_total = remaining_food + material_count;
    if (remaining_total > rest_cells.size()) {
        error_ = "failed to spawn demo items: insufficient free cells";
        error = error_;
        return false;
    }
    for (std::size_t index = 0; index < remaining_total; ++index) {
        const std::size_t free_index =
            remaining_total > 1
                ? (index * (rest_cells.size() - 1)) / (remaining_total - 1)
                : 0;
        const auto& cell = rest_cells[free_index];
        const ItemValue value =
            index < remaining_food ? demo_food() : demo_material();
        ItemId id{};
        const Status status =
            session_.spawn_item(value, cell.first, cell.second, id);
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
