#include "neuralworld/simulation_session.h"

#include <utility>

#include "neuralworld/hash.h"

namespace nw {

namespace {

constexpr std::uint8_t kSessionHashSimuDomain[] = {'S', 'I', 'M', 'U'};
constexpr std::uint8_t kSessionHashNeurDomain[] = {'N', 'E', 'U', 'R'};
constexpr std::uint16_t kSessionHashSchemaVersion = 1;

NetworkFactory normalize_factory(NetworkFactory factory) noexcept {
    if (factory.build == nullptr) {
        factory.build = &build_default_network;
    }
    return factory;
}

Status invalid_session() {
    return Status::error(ErrorCode::InvalidArgument,
                         "simulation session is not initialized");
}

Status scene_setup_closed() {
    return Status::error(
        ErrorCode::InvalidArgument,
        "scene setup is only allowed before the first simulation tick");
}

} // namespace

void SimulationSession::clear_state() noexcept {
    controller_.reset();
    simulation_ = Simulation{};
    config_ = Config{};
    tuning_ = kDefaultPhysiologyTuning;
    initialized_ = false;
    scene_setup_allowed_ = false;
}

Status SimulationSession::create(const SimulationSessionConfig& config,
                                 SimulationSession& out) {
    if (out.initialized_) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation session is already initialized");
    }

    NetworkFactory factory = normalize_factory(config.factory);
    if (factory.build != &build_default_network &&
        factory.build != &build_default_network_schema2) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation session v1 supports only default factory");
    }

    out.config_ = config.config;
    out.tuning_ = config.tuning;
    out.controller_.reset();
    out.scene_setup_allowed_ = false;
    try {
        const Status status =
            Simulation::create(out.config_, out.tuning_, out.simulation_);
        if (!status.ok()) {
            out.clear_state();
            return status;
        }
        if (!out.controller_.configure(factory)) {
            out.clear_state();
            return Status::error(ErrorCode::InvalidArgument,
                                 "neural controller could not be configured");
        }
        out.initialized_ = true;
        out.scene_setup_allowed_ = true;
        return Status::success();
    } catch (...) {
        out.clear_state();
        throw;
    }
}

Status SimulationSession::reset() {
    if (!initialized_) {
        return invalid_session();
    }

    try {
        const Status status =
            Simulation::create(config_, tuning_, simulation_);
        if (!status.ok()) {
            clear_state();
            return status;
        }
        controller_.reset();
        initialized_ = true;
        scene_setup_allowed_ = true;
        return Status::success();
    } catch (...) {
        clear_state();
        throw;
    }
}

Status SimulationSession::tick() {
    scene_setup_allowed_ = false;
    if (!initialized_) {
        return invalid_session();
    }
    return simulation_.tick(controller_);
}

Status SimulationSession::tick(Controller& controller) {
    scene_setup_allowed_ = false;
    if (!initialized_) {
        return invalid_session();
    }
    return simulation_.tick(controller);
}

std::uint64_t SimulationSession::simulation_hash() const noexcept {
    return simulation_.state_hash();
}

std::uint64_t SimulationSession::controller_hash() const noexcept {
    return controller_.state_hash();
}

std::uint64_t SimulationSession::state_hash() const noexcept {
    Fnv1a64 hash;
    hash.update_u16(kSessionHashSchemaVersion);
    hash.update_u8(initialized_ ? 1U : 0U);
    hash.update_u64(config_.seed);

    hash.update_bytes(kSessionHashSimuDomain, sizeof(kSessionHashSimuDomain));
    hash.update_u64(simulation_hash());

    hash.update_bytes(kSessionHashNeurDomain, sizeof(kSessionHashNeurDomain));
    hash.update_u64(controller_hash());
    return hash.value();
}

const Network* SimulationSession::network(OrganismId organism) const noexcept {
    if (!initialized_) {
        return nullptr;
    }
    return controller_.network(organism);
}

Status SimulationSession::spawn_in_cave(const Physiology& initial,
                                        OrganismId& out) {
    if (!initialized_) {
        return invalid_session();
    }
    return simulation_.spawn_in_cave(initial, out);
}

Status SimulationSession::spawn_initial_group(
    const Physiology& initial, std::uint32_t count, OrganismId* out_ids,
    std::size_t out_capacity) {
    if (!initialized_) {
        return invalid_session();
    }
    return simulation_.spawn_initial_group(initial, count, out_ids,
                                            out_capacity);
}

Status SimulationSession::remove_organism(OrganismId id) {
    if (!initialized_) {
        return invalid_session();
    }
    return simulation_.remove_organism(id);
}

Status SimulationSession::spawn_organism_at(const Physiology& initial, int x,
                                            int y, OrganismId& out) {
    out = OrganismId{};
    if (!initialized_) {
        return invalid_session();
    }
    if (!scene_setup_allowed_) {
        return scene_setup_closed();
    }
    return simulation_.spawn_organism_at(initial, x, y, out);
}

Status SimulationSession::dig_cell(int x, int y) {
    if (!initialized_) {
        return invalid_session();
    }
    if (!scene_setup_allowed_) {
        return scene_setup_closed();
    }
    return simulation_.dig_cell(x, y);
}

Status SimulationSession::move_soil(int from_x, int from_y, int to_x, int to_y) {
    if (!initialized_) {
        return invalid_session();
    }
    if (!scene_setup_allowed_) {
        return scene_setup_closed();
    }
    return simulation_.move_soil(from_x, from_y, to_x, to_y);
}

Status SimulationSession::spawn_item(const ItemValue& value, int x, int y,
                                     ItemId& out) {
    if (!initialized_) {
        out = ItemId{};
        return invalid_session();
    }
    return simulation_.spawn_item(value, x, y, out);
}

Status SimulationSession::remove_item(ItemId id) {
    if (!initialized_) {
        return invalid_session();
    }
    return simulation_.remove_item(id);
}

Status SimulationSession::spawn_plant(std::uint8_t species,
                                      std::uint32_t anchor_cell,
                                      PlantId& out) {
    if (!initialized_) {
        out = PlantId{};
        return invalid_session();
    }
    return simulation_.spawn_plant(species, anchor_cell, out);
}

Status SimulationSession::remove_plant(PlantId id) {
    if (!initialized_) {
        return invalid_session();
    }
    return simulation_.remove_plant(id);
}

} // namespace nw
