#include "neuralworld/simulation.h"

#include <algorithm>

#include "neuralworld/sensors.h"

#include <cstdint>
#include <limits>

namespace nw {

namespace {

constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

void mix_byte(std::uint64_t& hash, std::uint8_t byte) {
    hash ^= static_cast<std::uint64_t>(byte);
    hash *= kFnvPrime;
}

void mix_u16(std::uint64_t& hash, std::uint16_t value) {
    for (int i = 0; i < 2; ++i) {
        mix_byte(hash, static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFU));
    }
}

void mix_u32(std::uint64_t& hash, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        mix_byte(hash, static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFU));
    }
}

void mix_u64(std::uint64_t& hash, std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        mix_byte(hash, static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFU));
    }
}

bool direction_vector(MoveDir direction, int& dx, int& dy) {
    switch (direction) {
    case MoveDir::None: dx = 0; dy = 0; return true;
    case MoveDir::N:    dx = 0; dy = -1; return true;
    case MoveDir::NE:   dx = 1; dy = -1; return true;
    case MoveDir::E:    dx = 1; dy = 0; return true;
    case MoveDir::SE:   dx = 1; dy = 1; return true;
    case MoveDir::S:    dx = 0; dy = 1; return true;
    case MoveDir::SW:   dx = -1; dy = 1; return true;
    case MoveDir::W:    dx = -1; dy = 0; return true;
    case MoveDir::NW:   dx = -1; dy = -1; return true;
    }
    return false;
}

bool valid_present_value(std::uint8_t value) {
    return value == 0 || value == 1;
}

bool valid_action_kind(ActionKind action) {
    switch (action) {
    case ActionKind::Move:
    case ActionKind::Eat:
    case ActionKind::Pickup:
    case ActionKind::Drop:
    case ActionKind::Rest:
        return true;
    }
    return false;
}

bool is_food(const Item& item) {
    return item.value.category == ItemCategory::Food &&
           item.value.quantity > 0;
}

std::uint64_t plant_tissue_sum(const Plant& plant) noexcept {
    std::uint64_t sum = 0;
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        sum += plant.segments[i].remaining_tissue_milli;
    }
    return sum;
}

bool plant_has_root(const Plant& plant) noexcept {
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        if (plant.segments[i].kind == PlantSegmentKind::Root) {
            return true;
        }
    }
    return false;
}

bool plant_has_stem(const Plant& plant) noexcept {
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        if (plant.segments[i].kind == PlantSegmentKind::Stem) {
            return true;
        }
    }
    return false;
}

bool plant_has_damage(const Plant& plant,
                      const FloraSpeciesTuning& species) noexcept {
    const std::uint32_t capacity =
        static_cast<std::uint32_t>(species.max_segment_tissue_milli);
    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
        const PlantSegment& segment = plant.segments[i];
        if (segment.kind != PlantSegmentKind::Root &&
            segment.remaining_tissue_milli < capacity) {
            return true;
        }
    }
    return false;
}

} // namespace

Status Simulation::create(const Config& config, Simulation& out) {
    return create(config, kDefaultPhysiologyTuning, out);
}

Status Simulation::create(const Config& config, const PhysiologyTuning& tuning,
                          Simulation& out) {
    out = Simulation{};
    if (!physiology_tuning_is_valid(tuning)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid physiology tuning");
    }
    const Status status = World::create(
        config.world_width, config.world_height, config.seed, out.world_);
    if (!status.ok()) {
        out = Simulation{};
        return status;
    }
    out.tuning_ = tuning;
    out.seed_ = config.seed;
    out.tick_count_ = 0;
    return Status::success();
}

Environment Simulation::environment() const noexcept {
    return derive_environment(seed_, tick_count_, environment_tuning_);
}

const Simulation::OrganismSlot* Simulation::find_slot(OrganismId id) const {
    if (id.slot >= nw::kMaxOrganisms) {
        return nullptr;
    }
    const OrganismSlot& slot = organism_slots_[id.slot];
    if (slot.state != SlotState::Active || slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

Simulation::OrganismSlot* Simulation::find_slot(OrganismId id) {
    if (id.slot >= nw::kMaxOrganisms) {
        return nullptr;
    }
    OrganismSlot& slot = organism_slots_[id.slot];
    if (slot.state != SlotState::Active || slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

const Organism* Simulation::organism(OrganismId id) const {
    const OrganismSlot* slot = find_slot(id);
    return slot == nullptr ? nullptr : &slot->organism;
}

const Plant* Simulation::find_plant(PlantId id) const {
    if (id.slot >= nw::kMaxPlants || !id.is_valid()) {
        return nullptr;
    }
    const Plant& plant = plant_slots_[id.slot];
    if (plant.state != PlantState::Active ||
        plant.generation != id.generation) {
        return nullptr;
    }
    return &plant;
}

Plant* Simulation::find_plant(PlantId id) {
    if (id.slot >= nw::kMaxPlants || !id.is_valid()) {
        return nullptr;
    }
    Plant& plant = plant_slots_[id.slot];
    if (plant.state != PlantState::Active ||
        plant.generation != id.generation) {
        return nullptr;
    }
    return &plant;
}

const Plant* Simulation::plant(PlantId id) const {
    return find_plant(id);
}

bool Simulation::plant_id_at_slot(std::uint32_t slot, PlantId& out) const {
    out = PlantId{};
    if (slot >= nw::kMaxPlants) {
        return false;
    }
    const Plant& plant = plant_slots_[slot];
    if (plant.state != PlantState::Active) {
        return false;
    }
    out = PlantId{slot, plant.generation};
    return true;
}

const Plant* Simulation::plant_at_cell(std::uint32_t cell_index) const {
    if (world_.cell_count() == 0 || cell_index >= world_.cell_count()) {
        return nullptr;
    }
    int x = 0;
    int y = 0;
    world_.coords_of(cell_index, x, y);
    const std::uint16_t ref = world_.flora_ref(x, y);
    if (ref > 0x00FFU) {
        return nullptr;
    }
    const std::uint32_t slot = ref / nw::kMaxPlantSegments;
    const std::uint8_t segment_index =
        static_cast<std::uint8_t>(ref % nw::kMaxPlantSegments);
    if (slot >= nw::kMaxPlants) {
        return nullptr;
    }
    const Plant& plant = plant_slots_[slot];
    if (plant.state != PlantState::Active ||
        segment_index >= plant.segment_count ||
        plant.segments[segment_index].cell_index != cell_index) {
        return nullptr;
    }
    return &plant;
}

std::uint32_t Simulation::usable_organism_slots() const {
    const std::uint32_t max_generation =
        std::numeric_limits<std::uint32_t>::max();
    std::uint32_t count = 0;
    for (const OrganismSlot& slot : organism_slots_) {
        if (slot.state == SlotState::Free && slot.generation != max_generation) {
            ++count;
        }
    }
    return count;
}

bool Simulation::allocate_slot(OrganismId& out) {
    const std::uint32_t max_generation =
        std::numeric_limits<std::uint32_t>::max();
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Free) {
            continue;
        }
        if (slot.generation == max_generation) {
            slot.state = SlotState::Retired;
            slot.organism = Organism{};
            continue;
        }
        slot.generation += 1;
        slot.state = SlotState::Active;
        slot.organism = Organism{};
        ++active_organisms_;
        out = OrganismId{i, slot.generation};
        return true;
    }
    return false;
}

bool Simulation::rects_overlap(const Body& a, const Body& b) {
    const std::int64_t ax0 = a.x;
    const std::int64_t ay0 = a.y;
    const std::int64_t ax1 = ax0 + static_cast<std::int64_t>(a.width);
    const std::int64_t ay1 = ay0 + static_cast<std::int64_t>(a.height);
    const std::int64_t bx0 = b.x;
    const std::int64_t by0 = b.y;
    const std::int64_t bx1 = bx0 + static_cast<std::int64_t>(b.width);
    const std::int64_t by1 = by0 + static_cast<std::int64_t>(b.height);
    return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
}

Status Simulation::preflight(
    const Physiology& initial, std::uint32_t count,
    std::array<Body, nw::kMaxOrganisms>& positions) const {
    if (!physiology_is_valid(initial) || !initial.alive) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or dead initial physiology");
    }
    if (count > nw::kMaxOrganisms) {
        return Status::error(ErrorCode::CapacityExhausted,
                             "organism capacity exhausted");
    }
    if (usable_organism_slots() < count) {
        return Status::error(ErrorCode::CapacityExhausted,
                             "organism capacity exhausted");
    }

    // Body capacity cannot bind: kMaxOrganisms <= kMaxBodies, Simulation is the
    // only body creator, and no mutable World access is exposed.

    const World::CellRect cave = world_.start_cave();
    if (cave.width < 3 || cave.height < 3) {
        return Status::error(ErrorCode::PlacementFailed,
                             "no cave space for a 3x3 organism");
    }

    const int max_x = cave.x + cave.width - 3;
    const int max_y = cave.y + cave.height - 3;
    std::uint32_t found = 0;
    for (int y = cave.y; y <= max_y; ++y) {
        for (int x = cave.x; x <= max_x; ++x) {
            const Body candidate{x, y, 3, 3};
            if (!world_.can_place_body(candidate)) {
                continue;
            }
            bool overlaps = false;
            for (std::uint32_t i = 0; i < found; ++i) {
                if (rects_overlap(candidate, positions[i])) {
                    overlaps = true;
                    break;
                }
            }
            if (overlaps) {
                continue;
            }
            positions[found] = candidate;
            ++found;
            if (found == count) {
                return Status::success();
            }
        }
    }
    return Status::error(ErrorCode::PlacementFailed,
                         "insufficient cave space for requested group");
}

Status Simulation::spawn_in_cave(const Physiology& initial, OrganismId& out) {
    out = OrganismId{};
    OrganismId id{};
    const Status status = spawn_initial_group(initial, 1, &id, 1);
    if (status.ok()) {
        out = id;
    }
    return status;
}

Status Simulation::spawn_initial_group(const Physiology& initial,
                                       std::uint32_t count,
                                       OrganismId* out_ids,
                                       std::size_t out_capacity) {
    if (world_.width() == 0) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation is not initialized");
    }
    if (count == 0) {
        return Status::success();
    }
    if (out_ids == nullptr || out_capacity < count) {
        return Status::error(ErrorCode::InvalidArgument,
                             "output id buffer is too small");
    }

    std::array<Body, nw::kMaxOrganisms> positions{};
    const Status preflight_status = preflight(initial, count, positions);
    if (!preflight_status.ok()) {
        return preflight_status;
    }

    // Preflight guarantees body placement, body capacity and organism capacity.
    std::array<OrganismId, nw::kMaxOrganisms> created{};
    for (std::uint32_t i = 0; i < count; ++i) {
        BodyId body_id{};
        const Status add_status = world_.add_body(positions[i], body_id);
        if (!add_status.ok()) {
            return add_status; // invariant violation; unreachable by preflight
        }
        OrganismId organism_id{};
        if (!allocate_slot(organism_id)) {
            return Status::error(ErrorCode::CapacityExhausted,
                                 "organism capacity exhausted"); // unreachable
        }
        OrganismSlot& slot = organism_slots_[organism_id.slot];
        slot.organism.id = organism_id;
        slot.organism.body = body_id;
        slot.organism.phys = initial;
        slot.organism.intent = MoveDir::None;
        created[i] = organism_id;
    }

    for (std::uint32_t i = 0; i < count; ++i) {
        out_ids[i] = created[i];
    }
    return Status::success();
}

Status Simulation::spawn_organism_at(const Physiology& initial, int x,
                                       int y, OrganismId& out) {
    out = OrganismId{};
    if (world_.width() == 0) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation is not initialized");
    }
    if (!physiology_is_valid(initial) || !initial.alive) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or dead initial physiology");
    }
    if (usable_organism_slots() == 0) {
        return Status::error(ErrorCode::CapacityExhausted,
                             "organism capacity exhausted");
    }
    std::uint32_t usable_body_slots = 0;
    const std::uint32_t max_generation =
        std::numeric_limits<std::uint32_t>::max();
    for (const World::BodySlot& slot : world_.body_slots_) {
        if (slot.state == World::SlotState::Free &&
            slot.generation != max_generation) {
            ++usable_body_slots;
        }
    }
    if (usable_body_slots == 0 ||
        world_.body_count() >= world_.body_capacity()) {
        return Status::error(ErrorCode::CapacityExhausted,
                             "body capacity exhausted");
    }

    const std::int64_t bx = x;
    const std::int64_t by = y;
    if (bx < 0 || by < 0 ||
        bx + 3 > static_cast<std::int64_t>(world_.width()) ||
        by + 3 > static_cast<std::int64_t>(world_.height())) {
        return Status::error(ErrorCode::InvalidArgument,
                             "organism position out of bounds");
    }
    const Body candidate{x, y, 3, 3};
    if (!world_.can_place_body(candidate)) {
        return Status::error(ErrorCode::PlacementFailed,
                             "cannot place organism body at requested position");
    }

    BodyId body_id{};
    const Status add_status = world_.add_body(candidate, body_id);
    if (!add_status.ok()) {
        return add_status; // invariant violation; unreachable by preflight
    }
    OrganismId organism_id{};
    if (!allocate_slot(organism_id)) {
        (void)world_.remove_body_deferred(body_id);
        return Status::error(ErrorCode::CapacityExhausted,
                             "organism capacity exhausted"); // unreachable
    }
    OrganismSlot& slot = organism_slots_[organism_id.slot];
    slot.organism.id = organism_id;
    slot.organism.body = body_id;
    slot.organism.phys = initial;
    slot.organism.intent = MoveDir::None;
    out = organism_id;
    return Status::success();
}

Status Simulation::dig_cell(int x, int y) {
    return world_.dig(x, y);
}

Status Simulation::move_soil(int from_x, int from_y, int to_x, int to_y) {
    return world_.move_soil(from_x, from_y, to_x, to_y);
}

bool Simulation::plant_registry_is_valid() const noexcept {
    if (!flora_tuning_is_valid(flora_tuning_)) {
        return false;
    }
    std::uint32_t active = 0;
    const std::uint32_t max_generation =
        std::numeric_limits<std::uint32_t>::max();
    for (const Plant& plant : plant_slots_) {
        switch (plant.state) {
        case PlantState::Free:
            if (plant.generation == max_generation ||
                !plant_inactive_payload_is_canonical(plant)) {
                return false;
            }
            break;
        case PlantState::Retired:
            if (plant.generation != max_generation ||
                !plant_inactive_payload_is_canonical(plant)) {
                return false;
            }
            break;
        case PlantState::Active:
            if (plant.generation == 0 || plant.generation == max_generation ||
                !plant_is_valid(plant, flora_tuning_, static_cast<std::uint32_t>(world_.cell_count()))) {
                return false;
            }
            ++active;
            break;
        default:
            return false;
        }
    }
    return active == active_plants_;
}

bool Simulation::rebuild_plant_overlay_scratch() noexcept {
    std::vector<std::uint16_t>& scratch = world_.overlay_scratch_;
    for (std::uint16_t& ref : scratch) {
        ref = 0xFFFFU;
    }
    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        const Plant& plant = plant_slots_[slot];
        if (plant.state != PlantState::Active) {
            continue;
        }
        for (std::uint8_t segment_index = 0;
             segment_index < plant.segment_count; ++segment_index) {
            const PlantSegment& segment = plant.segments[segment_index];
            if (segment.cell_index >= world_.cell_count()) {
                return false;
            }
            int x = 0;
            int y = 0;
            world_.coords_of(segment.cell_index, x, y);
            if (world_.cell(x, y) != CellType::Empty ||
                world_.body_at(x, y, nullptr) ||
                world_.item_at(x, y, nullptr)) {
                return false;
            }
            if (scratch[segment.cell_index] != 0xFFFFU) {
                return false;
            }
            scratch[segment.cell_index] =
                static_cast<std::uint16_t>(slot * nw::kMaxPlantSegments +
                                           segment_index);
        }
    }
    return true;
}

bool Simulation::plant_overlay_matches() const noexcept {
    if (world_.overlay_.size() != world_.overlay_scratch_.size()) {
        return false;
    }
    for (std::size_t i = 0; i < world_.overlay_.size(); ++i) {
        if (world_.overlay_[i] != world_.overlay_scratch_[i]) {
            return false;
        }
    }
    return true;
}

bool Simulation::plant_overlay_is_pristine() const noexcept {
    if (active_plants_ != 0) {
        return false;
    }
    for (const Plant& plant : plant_slots_) {
        if (plant.state != PlantState::Free || plant.generation != 0 ||
            !plant_inactive_payload_is_canonical(plant)) {
            return false;
        }
    }
    return world_.plant_overlay_is_empty();
}

Status Simulation::validate_plants() {
    if (!plant_registry_is_valid()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid plant registry");
    }
    if (!rebuild_plant_overlay_scratch()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid plant overlay rebuild");
    }
    if (!plant_overlay_matches()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "plant overlay mismatch");
    }
    return Status::success();
}

Status Simulation::install_plant_overlay(std::uint32_t slot,
                                         const Plant& plant) {
    if (slot >= nw::kMaxPlants) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid plant slot");
    }
    for (std::uint8_t segment_index = 0;
         segment_index < plant.segment_count; ++segment_index) {
        const std::uint32_t cell_index =
            plant.segments[segment_index].cell_index;
        if (cell_index >= world_.overlay_.size() ||
            world_.overlay_[cell_index] != 0xFFFFU) {
            for (std::uint8_t undo = 0; undo < segment_index; ++undo) {
                const std::uint32_t undo_cell =
                    plant.segments[undo].cell_index;
                if (undo_cell < world_.overlay_.size() &&
                    world_.overlay_[undo_cell] ==
                        static_cast<std::uint16_t>(
                            slot * nw::kMaxPlantSegments + undo)) {
                    world_.overlay_[undo_cell] = 0xFFFFU;
                }
            }
            return Status::error(ErrorCode::InvalidArgument,
                                 "cannot install plant overlay");
        }
        world_.overlay_[cell_index] = static_cast<std::uint16_t>(
            slot * nw::kMaxPlantSegments + segment_index);
    }
    return Status::success();
}

void Simulation::clear_plant_overlay(std::uint32_t slot,
                                     const Plant& plant) noexcept {
    for (std::uint8_t segment_index = 0;
         segment_index < plant.segment_count; ++segment_index) {
        const std::uint32_t cell_index =
            plant.segments[segment_index].cell_index;
        if (cell_index < world_.overlay_.size()) {
            const std::uint16_t expected = static_cast<std::uint16_t>(
                slot * nw::kMaxPlantSegments + segment_index);
            if (world_.overlay_[cell_index] == expected) {
                world_.overlay_[cell_index] = 0xFFFFU;
            }
        }
    }
}

Status Simulation::spawn_plant(std::uint8_t species,
                               std::uint32_t anchor_cell,
                               PlantId& out) {
    out = PlantId{};
    if (world_.cell_count() == 0 ||
        anchor_cell >= world_.cell_count() ||
        species >= flora_tuning_.species_count) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid plant spawn arguments");
    }
    const Status preflight_status = validate_plants();
    if (!preflight_status.ok()) {
        return preflight_status;
    }

    int anchor_x = 0;
    int anchor_y = 0;
    world_.coords_of(anchor_cell, anchor_x, anchor_y);
    auto cell_free = [this](std::uint32_t cell_index) -> bool {
        if (cell_index >= world_.cell_count()) {
            return false;
        }
        int x = 0;
        int y = 0;
        world_.coords_of(cell_index, x, y);
        return world_.cell(x, y) == CellType::Empty &&
               !world_.body_at(x, y, nullptr) &&
               !world_.item_at(x, y, nullptr) &&
               world_.flora_ref(x, y) == 0xFFFFU;
    };
    if (!cell_free(anchor_cell)) {
        return Status::error(ErrorCode::PlacementFailed,
                             "plant anchor is occupied");
    }

    const FloraSpeciesTuning& species_tuning =
        flora_tuning_.species[species];
    std::uint8_t segment_count = 0;
    std::array<PlantSegmentKind, nw::kMaxPlantSegments> kinds{};
    kinds[0] = PlantSegmentKind::Root;
    kinds[1] = PlantSegmentKind::Stem;
    if (species == 0) {
        kinds[2] = PlantSegmentKind::Leaf;
        segment_count = 3;
    } else {
        kinds[2] = PlantSegmentKind::Leaf;
        kinds[3] = PlantSegmentKind::Leaf;
        segment_count = 4;
    }

    Plant plant{};
    plant.state = PlantState::Active;
    plant.species = species;
    plant.max_biomass_milli = species_tuning.max_biomass_milli;
    plant.segment_count = segment_count;
    plant.segments[0] = PlantSegment{anchor_cell, PlantSegmentKind::Root,
                                     0, 0};

    std::array<std::uint32_t, nw::kMaxPlantSegments * 8> candidates{};
    for (std::uint8_t segment_index = 1; segment_index < segment_count;
         ++segment_index) {
        std::size_t candidate_count = 0;
        for (std::uint8_t placed = 0; placed < segment_index; ++placed) {
            int x = 0;
            int y = 0;
            world_.coords_of(plant.segments[placed].cell_index, x, y);
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) {
                        continue;
                    }
                    const int nx = x + dx;
                    const int ny = y + dy;
                    if (!world_.in_bounds(nx, ny)) {
                        continue;
                    }
                    const std::uint32_t cell = static_cast<std::uint32_t>(
                        world_.index_of(nx, ny));
                    bool duplicate = false;
                    for (std::size_t i = 0; i < candidate_count; ++i) {
                        if (candidates[i] == cell) {
                            duplicate = true;
                            break;
                        }
                    }
                    if (!duplicate &&
                        candidate_count < candidates.size()) {
                        candidates[candidate_count++] = cell;
                    }
                }
            }
        }
        std::sort(candidates.begin(),
                  candidates.begin() + static_cast<std::ptrdiff_t>(
                                          candidate_count));
        std::uint32_t chosen = 0;
        bool found = false;
        for (std::size_t i = 0; i < candidate_count; ++i) {
            if (i != 0 && candidates[i] == candidates[i - 1]) {
                continue;
            }
            bool overlaps_plant = false;
            for (std::uint8_t placed = 0; placed < segment_index; ++placed) {
                if (plant.segments[placed].cell_index == candidates[i]) {
                    overlaps_plant = true;
                    break;
                }
            }
            if (!overlaps_plant && cell_free(candidates[i])) {
                chosen = candidates[i];
                found = true;
                break;
            }
        }
        if (!found) {
            return Status::error(ErrorCode::PlacementFailed,
                                 "no free cell for initial plant segment");
        }
        const std::uint16_t tissue = static_cast<std::uint16_t>(
            species_tuning.max_segment_tissue_milli);
        plant.segments[segment_index] =
            PlantSegment{chosen, kinds[segment_index], 0, tissue};
        plant.biomass_milli += tissue;
    }

    std::uint32_t slot = nw::kMaxPlants;
    for (std::uint32_t i = 0; i < nw::kMaxPlants; ++i) {
        if (plant_slots_[i].state == PlantState::Free &&
            plant_slots_[i].generation !=
                std::numeric_limits<std::uint32_t>::max()) {
            slot = i;
            break;
        }
    }
    if (slot == nw::kMaxPlants) {
        return Status::error(ErrorCode::CapacityExhausted,
                             "plant capacity exhausted");
    }

    const std::uint32_t generation = plant_slots_[slot].generation + 1;
    plant.generation = generation;
    if (!plant_is_valid(plant, flora_tuning_, static_cast<std::uint32_t>(world_.cell_count()))) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid initial plant");
    }
    const Status overlay_status = install_plant_overlay(slot, plant);
    if (!overlay_status.ok()) {
        return overlay_status;
    }
    plant_slots_[slot] = plant;
    ++active_plants_;
    out = PlantId{slot, generation};
    return Status::success();
}

Status Simulation::remove_plant(PlantId id) {
    const Status preflight_status = validate_plants();
    if (!preflight_status.ok()) {
        return preflight_status;
    }
    Plant* plant = find_plant(id);
    if (plant == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or stale plant id");
    }
    const std::uint32_t slot = id.slot;
    const std::uint32_t generation = plant->generation;
    clear_plant_overlay(slot, *plant);
    Plant cleared{};
    cleared.state = PlantState::Free;
    cleared.generation = generation;
    *plant = cleared;
    --active_plants_;
    return world_.stabilize();
}

bool Simulation::find_death_drop_cell(const Body& body, int& out_x,
                                      int& out_y) const {
    auto try_cell = [&](int x, int y) -> bool {
        if (world_.can_place_item(x, y)) {
            out_x = x;
            out_y = y;
            return true;
        }
        return false;
    };

    // 1. Old 3x3 (or actual body) footprint row-major. The body has already
    // been freed, so these cells are empty before stabilization.
    for (int y = body.y; y < body.y + body.height; ++y) {
        for (int x = body.x; x < body.x + body.width; ++x) {
            if (try_cell(x, y)) {
                return true;
            }
        }
    }

    // 2. Surrounding ring in fixed N, NE, E, SE, S, SW, W, NW order.
    const int x0 = body.x;
    const int y0 = body.y;
    const int x1 = body.x + body.width - 1;
    const int y1 = body.y + body.height - 1;
    for (int x = x0; x <= x1; ++x) {
        if (try_cell(x, y0 - 1)) { // N
            return true;
        }
    }
    if (try_cell(x1 + 1, y0 - 1)) { // NE
        return true;
    }
    for (int y = y0; y <= y1; ++y) {
        if (try_cell(x1 + 1, y)) { // E
            return true;
        }
    }
    if (try_cell(x1 + 1, y1 + 1)) { // SE
        return true;
    }
    for (int x = x0; x <= x1; ++x) {
        if (try_cell(x, y1 + 1)) { // S
            return true;
        }
    }
    if (try_cell(x0 - 1, y1 + 1)) { // SW
        return true;
    }
    for (int y = y0; y <= y1; ++y) {
        if (try_cell(x0 - 1, y)) { // W
            return true;
        }
    }
    if (try_cell(x0 - 1, y0 - 1)) { // NW
        return true;
    }
    return false;
}

Status Simulation::remove_organism(OrganismId id) {
    OrganismSlot* slot = find_slot(id);
    if (slot == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or stale organism id");
    }
    const BodyId body_id = slot->organism.body;
    const Body* body_ptr = world_.body(body_id);
    if (body_ptr == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "invalid or stale organism body id");
    }
    const Body body = *body_ptr;

    // Stage 04 transitional death handling (see STAGE_04_DESIGN.md §5.1):
    // free the body without an intermediate stabilization, return every carried
    // item to the ground deterministically, then run one stabilization. Items
    // with no placeable cell are removed explicitly (documented Stage 04 rule).
    std::array<ItemId, nw::kInventoryCapacity> items{};
    std::size_t item_count = 0;
    for (std::size_t i = 0; i < slot->organism.inventory.capacity(); ++i) {
        const ItemId item_id = slot->organism.inventory.at(i);
        if (item_id.is_valid()) {
            items[item_count] = item_id;
            ++item_count;
        }
    }

    const Status status = world_.remove_body_deferred(body_id);
    if (!status.ok()) {
        return status; // keep the organism slot if the body cannot be removed
    }
    for (std::size_t i = 0; i < item_count; ++i) {
        const ItemId item_id = items[i];
        int drop_x = 0;
        int drop_y = 0;
        bool placed = false;
        if (world_.item(item_id) != nullptr &&
            find_death_drop_cell(body, drop_x, drop_y)) {
            placed = world_.place_item(item_id, drop_x, drop_y).ok();
        }
        if (!placed) {
            // No free cell (or an unexpected placement failure): the item is
            // lost. This is the explicit, documented Stage 04 rule.
            (void)world_.remove_item_deferred(item_id);
        }
        (void)slot->organism.inventory.remove(item_id);
    }
    const Status stabilize_status = world_.stabilize();
    if (!stabilize_status.ok()) {
        return stabilize_status;
    }
    slot->state = SlotState::Free;
    slot->organism = Organism{};
    --active_organisms_;
    return Status::success();
}

Status Simulation::spawn_item(const ItemValue& value, int x, int y,
                               ItemId& out) {
    if (world_.width() == 0) {
        out = ItemId{};
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation is not initialized");
    }
    return world_.add_item(value, x, y, out);
}

Status Simulation::remove_item(ItemId id) {
    if (world_.width() == 0) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation is not initialized");
    }
    // A carried item is owned by an inventory; deleting it here would leave a
    // stale reference and break the global ownership invariant. Removal must go
    // through the Inventory/Drop path.
    if (world_.item_is_carried(id)) {
        return Status::error(ErrorCode::InvalidArgument,
                             "cannot remove a carried item");
    }
    return world_.remove_item(id);
}

const Item* Simulation::item(ItemId id) const {
    return world_.item(id);
}

bool Simulation::item_at(int x, int y, ItemId* out) const {
    return world_.item_at(x, y, out);
}

std::int64_t Simulation::inventory_mass(OrganismId id) const noexcept {
    const Organism* organism = this->organism(id);
    if (organism == nullptr) {
        return 0;
    }
    std::int64_t total = 0;
    for (const ItemId& item_id : organism->inventory.slots()) {
        if (!item_id.is_valid()) {
            continue;
        }
        const Item* item = world_.item(item_id);
        if (item == nullptr) {
            continue;
        }
        std::int64_t item_mass = 0;
        if (!item_total_mass(item->value, item_mass)) {
            return std::numeric_limits<std::int64_t>::max();
        }
        if (total > std::numeric_limits<std::int64_t>::max() - item_mass) {
            return std::numeric_limits<std::int64_t>::max();
        }
        total += item_mass;
    }
    return total;
}

bool Simulation::inventory_is_consistent(OrganismId id) const noexcept {
    const Organism* organism = this->organism(id);
    if (organism == nullptr) {
        return false;
    }
    for (std::size_t i = 0; i < organism->inventory.capacity(); ++i) {
        const ItemId item_id = organism->inventory.at(i);
        if (!item_id.is_valid()) {
            continue;
        }
        if (world_.item(item_id) == nullptr ||
            !world_.item_is_carried(item_id)) {
            return false;
        }
        for (std::size_t j = i + 1; j < organism->inventory.capacity(); ++j) {
            const ItemId other = organism->inventory.at(j);
            if (other.is_valid() && other.slot == item_id.slot &&
                other.generation == item_id.generation) {
                return false;
            }
        }
    }
    return true;
}

bool Simulation::inventory_ownership_is_consistent() const noexcept {
    std::array<std::uint8_t, nw::kMaxItems> claimed{};
    for (std::uint32_t organism_slot = 0; organism_slot < nw::kMaxOrganisms;
         ++organism_slot) {
        const OrganismSlot& slot = organism_slots_[organism_slot];
        if (slot.state != SlotState::Active) {
            continue;
        }
        for (std::size_t inventory_slot = 0;
             inventory_slot < slot.organism.inventory.capacity();
             ++inventory_slot) {
            const ItemId item_id = slot.organism.inventory.at(inventory_slot);
            if (!item_id.is_valid()) {
                continue;
            }
            if (item_id.slot >= nw::kMaxItems ||
                world_.item(item_id) == nullptr ||
                !world_.item_is_carried(item_id)) {
                return false;
            }
            if (claimed[item_id.slot] != 0) {
                return false;
            }
            claimed[item_id.slot] = 1;
        }
    }

    for (std::size_t item_slot = 0; item_slot < nw::kMaxItems; ++item_slot) {
        ItemId item_id{};
        if (!world_.item_id_at_slot(item_slot, item_id)) {
            continue;
        }
        const bool carried = world_.item_is_carried(item_id);
        if (carried && claimed[item_slot] == 0) {
            return false;
        }
        if (!carried && claimed[item_slot] != 0) {
            return false;
        }
    }
    return true;
}

Status Simulation::move_phase(
    const std::array<ActionCommand, nw::kMaxOrganisms>& commands,
    const std::array<std::uint8_t, nw::kMaxOrganisms>& present,
    std::array<std::uint8_t, nw::kMaxOrganisms>& moved) {
    for (std::uint8_t& value : moved) {
        value = 0;
    }
    if (world_.width() == 0) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation is not initialized");
    }
    for (std::uint8_t value : present) {
        if (!valid_present_value(value)) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid presence mask value");
        }
    }

    // Validation pass: no mutation.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        const OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active) {
            if (slot.organism.uniform_attempt_counter != 0) {
                return Status::error(
                    ErrorCode::InvalidArgument,
                    "inactive organism counter must be zero");
            }
            continue;
        }
        const Organism& organism = slot.organism;
        if (!organism.phys.alive) {
            continue;
        }
        if (present[i] != 1) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "missing decision for living organism");
        }
        int dx = 0;
        int dy = 0;
        if (!direction_vector(commands[i].move, dx, dy)) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid move direction");
        }
        if (organism.id.slot != i ||
            organism.id.generation != slot.generation) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "organism id does not match registry slot");
        }
        const Body* body = world_.body(organism.body);
        if (body == nullptr) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid or stale organism body id");
        }
        if (body->width != 3 || body->height != 3) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "organism body must be 3x3");
        }
    }

    // Apply pass: deterministic ascending slot order.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active) {
            continue;
        }
        Organism& organism = slot.organism;
        if (!organism.phys.alive) {
            continue;
        }
        if (commands[i].action != ActionKind::Move) {
            continue;
        }

        organism.intent = commands[i].move;
        if (commands[i].move == MoveDir::None) {
            continue;
        }

        int dx = 0;
        int dy = 0;
        (void)direction_vector(commands[i].move, dx, dy);
        const Body* body = world_.body(organism.body);
        if (body == nullptr) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid or stale organism body id");
        }
        const Body candidate{body->x + dx, body->y + dy, 3, 3};
        if (!world_.can_place_body(candidate, organism.body)) {
            continue; // expected blocked movement
        }
        const Status status =
            world_.move_body(organism.body, candidate.x, candidate.y);
        if (!status.ok()) {
            return status; // invariant violation after successful preflight
        }
        moved[i] = 1;
    }
    return Status::success();
}

Status Simulation::decay_items() {
    auto decay_one = [this](ItemId id) -> Status {
        const Item* item = world_.item(id);
        if (item == nullptr) {
            return Status::success();
        }
        const ItemValue& value = item->value;
        if (value.category != ItemCategory::Food) {
            return Status::success();
        }
        const std::uint16_t decay = value.decay_per_tick;
        if (decay == 0 || value.freshness == 0) {
            return Status::success();
        }
        ItemValue updated = value;
        updated.freshness =
            value.freshness > decay
                ? static_cast<std::uint16_t>(value.freshness - decay)
                : static_cast<std::uint16_t>(0);
        return world_.update_item(id, updated);
    };

    // Ground items first, ascending world slot. Carried items are skipped here
    // and handled once through their owner's inventory.
    for (std::uint32_t slot = 0; slot < nw::kMaxItems; ++slot) {
        ItemId id{};
        if (!world_.item_id_at_slot(slot, id) || world_.item_is_carried(id)) {
            continue;
        }
        const Status status = decay_one(id);
        if (!status.ok()) {
            return status;
        }
    }

    // Carried items, ascending organism slot then inventory order.
    for (std::uint32_t organism_slot = 0; organism_slot < nw::kMaxOrganisms;
         ++organism_slot) {
        const OrganismSlot& slot = organism_slots_[organism_slot];
        if (slot.state != SlotState::Active) {
            continue;
        }
        for (std::size_t index = 0; index < slot.organism.inventory.capacity();
             ++index) {
            const ItemId id = slot.organism.inventory.at(index);
            if (!id.is_valid()) {
                continue;
            }
            const Status status = decay_one(id);
            if (!status.ok()) {
                return status;
            }
        }
    }
    return Status::success();
}

Status Simulation::update_flora(const Environment& environment) {
    const bool suitable = environment_is_suitable(
        environment.temperature_milli, environment.humidity_milli);
    bool occupancy_changed = false;

    for (std::uint32_t slot = 0; slot < nw::kMaxPlants; ++slot) {
        Plant& active = plant_slots_[slot];
        if (active.state != PlantState::Active) {
            continue;
        }

        const std::uint32_t generation = active.generation;
        Plant plant = active;
        clear_plant_overlay(slot, plant);

        std::uint8_t write_index = 0;
        bool removed_segment = false;
        for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
            const PlantSegment& segment = plant.segments[i];
            if (segment.kind == PlantSegmentKind::Root ||
                segment.remaining_tissue_milli != 0) {
                plant.segments[write_index++] = segment;
            } else {
                removed_segment = true;
            }
        }
        plant.segment_count = write_index;
        if (removed_segment) {
            occupancy_changed = true;
        }

        if (!plant_has_root(plant) || !plant_has_stem(plant)) {
            Plant cleared{};
            cleared.state = PlantState::Free;
            cleared.generation = generation;
            active = cleared;
            --active_plants_;
            occupancy_changed = true;
            continue;
        }

        if (plant.age_ticks != std::numeric_limits<std::uint32_t>::max()) {
            ++plant.age_ticks;
        }

        const FloraSpeciesTuning& species = flora_tuning_.species[plant.species];
        const std::int64_t max_tissue = species.max_segment_tissue_milli;
        const std::int64_t max_biomass = plant.max_biomass_milli;

        if (suitable) {
            if (plant_has_damage(plant, species)) {
                std::int64_t budget = species.regen_rate_milli;
                bool stopped = false;
                for (int pass = 0; pass < 2 && !stopped; ++pass) {
                    const PlantSegmentKind kind =
                        pass == 0 ? PlantSegmentKind::Stem
                                  : PlantSegmentKind::Leaf;
                    for (std::uint8_t i = 0;
                         i < plant.segment_count && !stopped; ++i) {
                        PlantSegment& segment = plant.segments[i];
                        if (segment.kind != kind ||
                            segment.remaining_tissue_milli >=
                                species.max_segment_tissue_milli) {
                            continue;
                        }
                        const std::int64_t segment_headroom =
                            max_tissue - segment.remaining_tissue_milli;
                        const std::int64_t biomass_headroom =
                            max_biomass - plant.biomass_milli;
                        std::int64_t add = budget;
                        if (segment_headroom < add) {
                            add = segment_headroom;
                        }
                        if (biomass_headroom < add) {
                            add = biomass_headroom;
                        }
                        if (add > 0) {
                            segment.remaining_tissue_milli =
                                static_cast<std::uint16_t>(
                                    segment.remaining_tissue_milli + add);
                            plant.biomass_milli = static_cast<Milli>(
                                plant.biomass_milli + add);
                            budget -= add;
                        }
                        if (segment.remaining_tissue_milli <
                            species.max_segment_tissue_milli) {
                            stopped = true;
                        }
                    }
                }
            } else {
                const std::int64_t growth_headroom =
                    max_biomass - plant.biomass_milli;
                std::int64_t new_biomass = species.growth_rate_milli;
                if (growth_headroom < new_biomass) {
                    new_biomass = growth_headroom;
                }
                if (new_biomass > 0) {
                    plant.biomass_milli =
                        static_cast<Milli>(plant.biomass_milli + new_biomass);
                }

                const std::int64_t reserve =
                    static_cast<std::int64_t>(plant.biomass_milli) -
                    static_cast<std::int64_t>(plant_tissue_sum(plant));
                if (plant.segment_count < nw::kMaxPlantSegments &&
                    reserve >= max_tissue) {
                    std::array<std::uint32_t,
                               nw::kMaxPlantSegments * 8> candidates{};
                    std::size_t candidate_count = 0;
                    for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
                        int x = 0;
                        int y = 0;
                        world_.coords_of(plant.segments[i].cell_index, x, y);
                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                if (dx == 0 && dy == 0) {
                                    continue;
                                }
                                const int nx = x + dx;
                                const int ny = y + dy;
                                if (!world_.in_bounds(nx, ny)) {
                                    continue;
                                }
                                const std::uint32_t cell =
                                    static_cast<std::uint32_t>(
                                        world_.index_of(nx, ny));
                                bool duplicate = false;
                                for (std::size_t j = 0; j < candidate_count;
                                     ++j) {
                                    if (candidates[j] == cell) {
                                        duplicate = true;
                                        break;
                                    }
                                }
                                if (!duplicate) {
                                    candidates[candidate_count++] = cell;
                                }
                            }
                        }
                    }
                    std::sort(candidates.begin(),
                              candidates.begin() + static_cast<std::ptrdiff_t>(
                                                       candidate_count));
                    std::uint32_t chosen = 0;
                    bool found = false;
                    for (std::size_t i = 0; i < candidate_count; ++i) {
                        const std::uint32_t cell = candidates[i];
                        if (i != 0 && cell == candidates[i - 1]) {
                            continue;
                        }
                        bool is_own = false;
                        for (std::uint8_t s = 0; s < plant.segment_count; ++s) {
                            if (plant.segments[s].cell_index == cell) {
                                is_own = true;
                                break;
                            }
                        }
                        if (is_own) {
                            continue;
                        }
                        int x = 0;
                        int y = 0;
                        world_.coords_of(cell, x, y);
                        if (world_.cell(x, y) != CellType::Empty ||
                            world_.body_at(x, y, nullptr) ||
                            world_.item_at(x, y, nullptr) ||
                            world_.flora_ref(x, y) != 0xFFFFU) {
                            continue;
                        }
                        chosen = cell;
                        found = true;
                        break;
                    }
                    if (found) {
                        std::uint8_t stem_count = 0;
                        std::uint8_t leaf_count = 0;
                        for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
                            if (plant.segments[i].kind ==
                                PlantSegmentKind::Stem) {
                                ++stem_count;
                            } else if (plant.segments[i].kind ==
                                       PlantSegmentKind::Leaf) {
                                ++leaf_count;
                            }
                        }
                        const PlantSegmentKind kind =
                            (stem_count < 2 && leaf_count >= 2)
                                ? PlantSegmentKind::Stem
                                : PlantSegmentKind::Leaf;
                        plant.segments[plant.segment_count] = PlantSegment{
                            chosen, kind, 0,
                            static_cast<std::uint16_t>(max_tissue)};
                        ++plant.segment_count;
                        occupancy_changed = true;
                    }
                }
            }
        }

        const Status install_status = install_plant_overlay(slot, plant);
        if (!install_status.ok()) {
            return install_status;
        }
        active = plant;
    }

    if (occupancy_changed) {
        return world_.stabilize();
    }
    return Status::success();
}

Status Simulation::gravity_phase() {
    struct FallEntry {
        std::uint8_t slot;
        int y;
    };
    std::array<FallEntry, nw::kMaxOrganisms> entries{};
    std::uint32_t count = 0;

    for (std::uint32_t slot = 0; slot < nw::kMaxOrganisms; ++slot) {
        OrganismSlot& organism_slot = organism_slots_[slot];
        if (organism_slot.state != SlotState::Active ||
            !organism_slot.organism.phys.alive) {
            continue;
        }
        const Body* body = world_.body(organism_slot.organism.body);
        if (body == nullptr) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid or stale organism body id");
        }
        if (body->width != 3 || body->height != 3) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "organism body must be 3x3");
        }
        entries[count++] = FallEntry{
            static_cast<std::uint8_t>(slot), body->y};
    }

    auto before = [](const FallEntry& a, const FallEntry& b) {
        return (a.y > b.y) || (a.y == b.y && a.slot < b.slot);
    };
    for (std::uint32_t i = 1; i < count; ++i) {
        const FallEntry key = entries[i];
        std::uint32_t j = i;
        while (j > 0 && before(key, entries[j - 1])) {
            entries[j] = entries[j - 1];
            --j;
        }
        entries[j] = key;
    }

    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint8_t slot = entries[i].slot;
        OrganismSlot& organism_slot = organism_slots_[slot];
        if (organism_slot.state != SlotState::Active ||
            !organism_slot.organism.phys.alive) {
            continue;
        }
        const Body* body = world_.body(organism_slot.organism.body);
        if (body == nullptr) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid or stale organism body id");
        }
        const Body candidate{body->x, body->y + 1, 3, 3};
        bool fell = false;
        if (world_.can_place_body(candidate, organism_slot.organism.body)) {
            const Status move_status = world_.move_body(
                organism_slot.organism.body, candidate.x, candidate.y);
            if (!move_status.ok()) {
                return move_status;
            }
            fell = true;
        }
        GravityDiagnosticSlot& diagnostic = gravity_diagnostics_[slot];
        diagnostic.organism = organism_slot.organism.id;
        diagnostic.result.valid = true;
        diagnostic.result.fell = fell;
    }
    return Status::success();
}

Status Simulation::tick(Controller& controller) {
    for (ActionDiagnosticSlot& diagnostic : action_diagnostics_) {
        diagnostic = ActionDiagnosticSlot{};
    }
    for (GravityDiagnosticSlot& diagnostic : gravity_diagnostics_) {
        diagnostic = GravityDiagnosticSlot{};
    }
    if (world_.width() == 0) {
        return Status::error(ErrorCode::InvalidArgument,
                             "simulation is not initialized");
    }

    // Preflight validation (read-only, includes dead organisms). Check global
    // item ownership before any organism or World mutation.
    if (!inventory_ownership_is_consistent()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "inconsistent item ownership");
    }
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        const OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active) {
            if (slot.organism.uniform_attempt_counter != 0) {
                return Status::error(
                    ErrorCode::InvalidArgument,
                    "inactive organism counter must be zero");
            }
            continue;
        }
        const Organism& organism = slot.organism;
        if (organism.id.slot != i ||
            organism.id.generation != slot.generation) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "organism id does not match registry slot");
        }
        if (!physiology_is_valid(organism.phys)) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid organism physiology");
        }
        if (!inventory_is_consistent(organism.id)) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid or inconsistent organism inventory");
        }
        const Body* body = world_.body(organism.body);
        if (body == nullptr) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid or stale organism body id");
        }
        if (body->width != 3 || body->height != 3) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "organism body must be 3x3");
        }
    }
    const Status plant_preflight = validate_plants();
    if (!plant_preflight.ok()) {
        return plant_preflight;
    }
    const Environment current_environment = environment();

    std::array<Sensors, nw::kMaxOrganisms> sensors{};
    std::array<ActionCommand, nw::kMaxOrganisms> commands{};
    std::array<std::uint8_t, nw::kMaxOrganisms> present{};
    std::array<std::uint8_t, nw::kMaxOrganisms> moved{};

    // Sense: all living organisms before the first Controller call.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active || !slot.organism.phys.alive) {
            continue;
        }
        if (!gather_sensors(*this, slot.organism, sensors[i], tuning_)) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "failed to gather sensors");
        }
    }

    // Decide: all living organisms before any movement.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active || !slot.organism.phys.alive) {
            continue;
        }
        commands[i] = controller.decide(sensors[i], slot.organism);
        present[i] = 1;
    }

    // Validate every decision after Decide and before the first mutation.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        const OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active || !slot.organism.phys.alive) {
            continue;
        }
        if (!valid_action_kind(commands[i].action)) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid action kind");
        }
        int dx = 0;
        int dy = 0;
        if (!direction_vector(commands[i].move, dx, dy)) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid move direction");
        }
    }

    // Move (existing validated two-pass helper).
    const Status move_status = move_phase(commands, present, moved);
    if (!move_status.ok()) {
        return move_status;
    }

    // Interaction: Eat, Pickup and Drop in ascending organism-slot order.
    // The first successful organism wins; later organisms see mutated state and
    // become no-ops. Move was already applied by move_phase.
    std::array<std::uint8_t, nw::kMaxOrganisms> ate{};
    std::array<std::uint8_t, nw::kMaxOrganisms> picked{};
    std::array<std::uint8_t, nw::kMaxOrganisms> dropped{};
    std::array<std::uint8_t, nw::kMaxOrganisms> rested{};
    bool ground_occupancy_changed = false;
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active || !slot.organism.phys.alive) {
            continue;
        }
        const ActionKind action = commands[i].action;
        if (action == ActionKind::Rest) {
            // Rest is a successful action only when there is fatigue to recover;
            // it never mutates the world. Physiology applies cost/recovery.
            if (slot.organism.phys.fatigue > 0) {
                rested[i] = 1;
            }
            continue;
        }
        if (action != ActionKind::Eat && action != ActionKind::Pickup &&
            action != ActionKind::Drop) {
            continue;
        }
        Organism& organism = slot.organism;
        const Body* body = world_.body(organism.body);
        if (body == nullptr) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "invalid or stale organism body id");
        }

        const bool has_direction = commands[i].move != MoveDir::None;
        int dx = 0;
        int dy = 0;
        (void)direction_vector(commands[i].move, dx, dy);
        const int tx = has_direction ? body->x + 1 + 2 * dx : 0;
        const int ty = has_direction ? body->y + 1 + 2 * dy : 0;

        if (action == ActionKind::Eat) {
            const std::uint32_t counter_before =
                organism.uniform_attempt_counter;
            bool consumed = false;

            // Ground Food has priority over carried Food.
            ItemId item_target{};
            bool carried_food = false;
            if (has_direction && world_.item_at(tx, ty, &item_target)) {
                const Item* item = world_.item(item_target);
                if (item == nullptr || !is_food(*item)) {
                    item_target = ItemId{};
                }
            }
            if (!item_target.is_valid()) {
                for (const ItemId& id : organism.inventory.slots()) {
                    if (!id.is_valid()) {
                        continue;
                    }
                    const Item* item = world_.item(id);
                    if (item != nullptr && is_food(*item) &&
                        world_.item_is_carried(id)) {
                        item_target = id;
                        carried_food = true;
                        break;
                    }
                }
            }

            if (item_target.is_valid()) {
                const Item* item = world_.item(item_target);
                if (item != nullptr && is_food(*item)) {
                    const std::int64_t nutrition =
                        static_cast<std::int64_t>(item->value.unit_nutrition) *
                        static_cast<std::int64_t>(item->value.freshness) /
                        1000;
                    const std::int64_t energy =
                        static_cast<std::int64_t>(organism.phys.energy) +
                        nutrition;
                    organism.phys.energy =
                        static_cast<Milli>(std::min<std::int64_t>(
                            energy, organism.phys.max_energy));

                    ItemValue value = item->value;
                    if (value.quantity > 0) {
                        --value.quantity;
                    }
                    if (value.quantity == 0) {
                        if (carried_food) {
                            (void)organism.inventory.remove(item_target);
                        } else {
                            ground_occupancy_changed = true;
                        }
                        const Status remove_status =
                            world_.remove_item_deferred(item_target);
                        if (!remove_status.ok()) {
                            return remove_status;
                        }
                    } else {
                        const Status update_status =
                            world_.update_item(item_target, value);
                        if (!update_status.ok()) {
                            return update_status;
                        }
                    }
                    consumed = true;
                }
            }

            // Plant Eat is attempted only if no Item-food was consumed.
            if (!consumed && has_direction && world_.in_bounds(tx, ty)) {
                const std::uint32_t probe_cell = static_cast<std::uint32_t>(
                    world_.index_of(tx, ty));
                const Plant* probe_plant = plant_at_cell(probe_cell);
                if (probe_plant != nullptr) {
                    std::array<std::uint8_t, nw::kMaxPlantSegments> edible{};
                    std::uint8_t edible_count = 0;
                    const std::int64_t plant_biomass =
                        static_cast<std::int64_t>(probe_plant->biomass_milli);
                    for (std::uint8_t segment_index = 0;
                         segment_index < probe_plant->segment_count;
                         ++segment_index) {
                        const PlantSegment& segment =
                            probe_plant->segments[segment_index];
                        if (segment.kind == PlantSegmentKind::Root ||
                            segment.remaining_tissue_milli == 0) {
                            continue;
                        }
                        const std::int64_t available = std::min<std::int64_t>(
                            plant_biomass,
                            static_cast<std::int64_t>(
                                segment.remaining_tissue_milli));
                        if (available <= 0) {
                            continue;
                        }
                        edible[edible_count++] = segment_index;
                    }

                    if (edible_count != 0) {
                        const std::uint64_t target_index =
                            (static_cast<std::uint64_t>(counter_before) +
                             static_cast<std::uint64_t>(organism.id.slot)) %
                            static_cast<std::uint64_t>(edible_count);
                        const std::uint8_t segment_index =
                            edible[static_cast<std::size_t>(target_index)];

                        // Re-resolve the overlay reference immediately before
                        // mutating the Plant.
                        const std::uint16_t ref =
                            world_.flora_ref(tx, ty);
                        if (ref <= 0x00FFU) {
                            const std::uint32_t plant_slot =
                                ref / nw::kMaxPlantSegments;
                            Plant* plant = &plant_slots_[plant_slot];
                            if (plant != nullptr &&
                                plant->state == PlantState::Active &&
                                segment_index < plant->segment_count) {
                                PlantSegment& segment =
                                    plant->segments[segment_index];
                                const std::int64_t available =
                                    std::min<std::int64_t>(
                                        plant->biomass_milli,
                                        segment.remaining_tissue_milli);
                                if (segment.kind != PlantSegmentKind::Root &&
                                    segment.remaining_tissue_milli != 0 &&
                                    available > 0) {
                                    const std::int64_t bite =
                                        std::min<std::int64_t>(
                                            kPlantBiteBiomassMilli,
                                            available);
                                    plant->biomass_milli =
                                        static_cast<Milli>(
                                            plant->biomass_milli - bite);
                                    segment.remaining_tissue_milli =
                                        static_cast<std::uint16_t>(
                                            segment.remaining_tissue_milli -
                                            bite);
                                    const FloraSpeciesTuning& species =
                                        flora_tuning_.species[plant->species];
                                    const Milli nutrition = milli_mul_div(
                                        static_cast<Milli>(bite),
                                        species
                                            .nutrition_per_1000_biomass_milli,
                                        1000);
                                    const std::int64_t energy =
                                        static_cast<std::int64_t>(
                                            organism.phys.energy) +
                                        nutrition;
                                    organism.phys.energy =
                                        static_cast<Milli>(
                                            std::min<std::int64_t>(
                                                energy,
                                                organism.phys.max_energy));
                                    consumed = true;
                                }
                            }
                        }
                    }
                }
            }

            organism.uniform_attempt_counter = counter_before + 1U;
            if (consumed) {
                ate[i] = 1;
            }
            continue;
        } else if (action == ActionKind::Pickup) {

            if (!has_direction) {
                continue;
            }
            ItemId target{};
            if (!world_.item_at(tx, ty, &target)) {
                continue;
            }
            const Item* item = world_.item(target);
            if (item == nullptr || world_.item_is_carried(target)) {
                continue;
            }
            if (organism.inventory.full() ||
                organism.inventory.contains(target)) {
                continue;
            }
            std::int64_t item_mass = 0;
            if (!item_total_mass(item->value, item_mass)) {
                continue;
            }
            const std::int64_t current_mass = inventory_mass(organism.id);
            const std::int64_t capacity = tuning_.base_carry_mass;
            if (item_mass > capacity ||
                current_mass > capacity - item_mass) {
                continue; // overload: normal no-op
            }
            if (!organism.inventory.add(target)) {
                continue;
            }
            const Status carried_status = world_.set_item_carried(target);
            if (!carried_status.ok()) {
                (void)organism.inventory.remove(target);
                return carried_status;
            }
            picked[i] = 1;
            ground_occupancy_changed = true;
        } else { // ActionKind::Drop
            if (!has_direction) {
                continue;
            }
            ItemId target{};
            bool found = false;
            for (const ItemId& id : organism.inventory.slots()) {
                if (id.is_valid()) {
                    target = id;
                    found = true;
                    break;
                }
            }
            if (!found) {
                continue;
            }
            const Status place_status = world_.place_item(target, tx, ty);
            if (!place_status.ok()) {
                continue; // unavailable target: normal no-op
            }
            if (!organism.inventory.remove(target)) {
                return Status::error(
                    ErrorCode::InvalidArgument,
                    "inventory lost carried item during drop");
            }
            dropped[i] = 1;
            ground_occupancy_changed = true;
        }
    }
    if (ground_occupancy_changed) {
        const Status stabilize_status = world_.stabilize();
        if (!stabilize_status.ok()) {
            return stabilize_status;
        }
    }

    // Food Decay: one deterministic freshness step for every remaining Food,
    // after all interactions and before physiology.
    const Status decay_status = decay_items();
    if (!decay_status.ok()) {
        return decay_status;
    }

    // Flora update: structural cleanup, death, Environment-gated
    // Regeneration/Growth. Environment is derived once for this tick and is not
    // stored in mutable state.
    const Status flora_status = update_flora(current_environment);
    if (!flora_status.ok()) {
        return flora_status;
    }

    // Gravity: deterministic one-cell vertical fall for living organisms,
    // after interactions/decay/flora and before physiology/death/removal.
    const Status gravity_status = gravity_phase();
    if (!gravity_status.ok()) {
        return gravity_status;
    }

    // Physiology: basal cost for every living organism; movement/action cost
    // only for an actual successful displacement or successful interaction.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active || !slot.organism.phys.alive) {
            continue;
        }
        Milli action_cost = 0;
        if (moved[i] == 0) {
            if (ate[i] != 0) {
                action_cost = tuning_.eat_action_cost;
            } else if (picked[i] != 0) {
                action_cost = tuning_.pickup_action_cost;
            } else if (dropped[i] != 0) {
                action_cost = tuning_.drop_action_cost;
            } else if (rested[i] != 0) {
                action_cost = tuning_.rest_energy_cost_per_tick;
            }
        }
        const std::int64_t mass = inventory_mass(slot.organism.id);
        const Milli carried_mass = static_cast<Milli>(std::min<std::int64_t>(
            mass, static_cast<std::int64_t>(kMaxPhysiologyMilli)));
        advance_physiology(slot.organism.phys, tuning_, action_cost,
                           carried_mass, moved[i] != 0, rested[i] != 0);
    }

    // Death marking: no removal in this pass.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state == SlotState::Active && !slot.organism.phys.alive) {
            slot.organism.intent = MoveDir::None;
        }
    }

    // Removal: ascending slot, after all physiology updates. Dead-at-start is
    // removed here too.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active || slot.organism.phys.alive) {
            continue;
        }
        const OrganismId id = slot.organism.id;
        const Status remove_status = remove_organism(id);
        if (!remove_status.ok()) {
            return remove_status;
        }
    }

    // Read-only action/execution diagnostics for hosts. Fixed capacity, not
    // serialized, and deliberately excluded from every state hash.
    for (std::uint32_t i = 0; i < nw::kMaxOrganisms; ++i) {
        const OrganismSlot& slot = organism_slots_[i];
        if (slot.state != SlotState::Active || !slot.organism.phys.alive ||
            present[i] != 1) {
            continue;
        }
        ActionDiagnosticSlot& diagnostic = action_diagnostics_[i];
        diagnostic.organism = slot.organism.id;
        diagnostic.result.valid = true;
        diagnostic.result.command = commands[i];
        diagnostic.result.moved = moved[i] != 0;
        diagnostic.result.ate = ate[i] != 0;
        diagnostic.result.picked = picked[i] != 0;
        diagnostic.result.dropped = dropped[i] != 0;
        diagnostic.result.rested = rested[i] != 0;
    }

    if (tick_count_ != std::numeric_limits<std::uint64_t>::max()) {
        ++tick_count_;
    }
    return Status::success();
}

ActionExecutionDiagnostics Simulation::last_action_diagnostics(
    OrganismId id) const noexcept {
    if (id.slot >= nw::kMaxOrganisms || id.generation == 0) {
        return ActionExecutionDiagnostics{};
    }
    const ActionDiagnosticSlot& diagnostic = action_diagnostics_[id.slot];
    if (!diagnostic.result.valid ||
        diagnostic.organism.slot != id.slot ||
        diagnostic.organism.generation != id.generation) {
        return ActionExecutionDiagnostics{};
    }
    return diagnostic.result;
}

GravityExecutionDiagnostics Simulation::last_gravity_diagnostics(
    OrganismId id) const noexcept {
    if (id.slot >= nw::kMaxOrganisms || id.generation == 0) {
        return GravityExecutionDiagnostics{};
    }
    const GravityDiagnosticSlot& diagnostic = gravity_diagnostics_[id.slot];
    if (!diagnostic.result.valid ||
        diagnostic.organism.slot != id.slot ||
        diagnostic.organism.generation != id.generation) {
        return GravityExecutionDiagnostics{};
    }
    return diagnostic.result;
}

std::uint64_t Simulation::state_hash() const noexcept {
    std::uint64_t hash = kFnvOffsetBasis;
    mix_u64(hash, world_.state_hash());
    mix_u64(hash, tick_count_);
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.default_max_energy));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.default_max_health));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.initial_energy));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.initial_health));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.basal_cost_per_tick));
    mix_u32(hash,
            static_cast<std::uint32_t>(tuning_.starvation_damage_per_tick));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.regeneration_per_tick));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.move_cost_per_tick));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.max_fatigue));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.initial_fatigue));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.fatigue_per_move));
    mix_u32(hash,
            static_cast<std::uint32_t>(tuning_.fatigue_per_carried_mass));
    mix_u32(hash,
            static_cast<std::uint32_t>(tuning_.fatigue_recovery_per_tick));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.carry_cost_per_mass));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.eat_action_cost));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.base_carry_mass));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.pickup_action_cost));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.drop_action_cost));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.fatigue_cost_at_max));
    mix_u32(hash,
            static_cast<std::uint32_t>(tuning_.rest_energy_cost_per_tick));
    mix_u32(hash, static_cast<std::uint32_t>(tuning_.rest_recovery_per_tick));
    for (const OrganismSlot& slot : organism_slots_) {
        mix_byte(hash, static_cast<std::uint8_t>(slot.state));
        mix_u32(hash, slot.generation);
        if (slot.state != SlotState::Active) {
            continue;
        }
        mix_u32(hash, slot.organism.id.slot);
        mix_u32(hash, slot.organism.id.generation);
        mix_u32(hash, slot.organism.body.slot);
        mix_u32(hash, slot.organism.body.generation);
        mix_u32(hash, static_cast<std::uint32_t>(slot.organism.phys.energy));
        mix_u32(hash, static_cast<std::uint32_t>(slot.organism.phys.max_energy));
        mix_u32(hash, static_cast<std::uint32_t>(slot.organism.phys.health));
        mix_u32(hash, static_cast<std::uint32_t>(slot.organism.phys.max_health));
        mix_u32(hash, static_cast<std::uint32_t>(slot.organism.phys.fatigue));
        mix_u32(hash,
                static_cast<std::uint32_t>(slot.organism.phys.max_fatigue));
        mix_u64(hash, slot.organism.phys.age_ticks);
        mix_byte(hash, slot.organism.phys.alive ? 1U : 0U);
        mix_byte(hash, static_cast<std::uint8_t>(slot.organism.intent));
        for (const ItemId& item : slot.organism.inventory.slots()) {
            mix_u32(hash, item.slot);
            mix_u32(hash, item.generation);
        }
    }
    return hash;
}

std::uint64_t Simulation::state_hash_v3() const noexcept {
    // Private Phase 1.2 scaffolding. Public state_hash() remains the historical
    // v2-compatible hash until the Snapshot v3 cutover.
    std::uint64_t hash = state_hash();
    for (const OrganismSlot& slot : organism_slots_) {
        if (slot.state == SlotState::Active) {
            mix_u32(hash, slot.organism.uniform_attempt_counter);
        }
    }
    // Derived Plant overlay is excluded from state_hash_v3 (owner decision); it
    // is reconstructed from the Plant Registry.
    mix_u64(hash, seed_);
    mix_u32(hash, static_cast<std::uint32_t>(flora_tuning_.bite_biomass_milli));
    mix_u32(hash, static_cast<std::uint32_t>(
                      flora_tuning_.seed_viability_loss_per_tick_milli));
    mix_u16(hash, flora_tuning_.seed_germination_rate_q8);
    mix_byte(hash, flora_tuning_.species_count);
    mix_byte(hash, flora_tuning_.reserved);
    for (const FloraSpeciesTuning& species : flora_tuning_.species) {
        mix_u32(hash, static_cast<std::uint32_t>(species.max_biomass_milli));
        mix_u32(hash, static_cast<std::uint32_t>(
                          species.max_segment_tissue_milli));
        mix_u32(hash, static_cast<std::uint32_t>(species.growth_rate_milli));
        mix_u32(hash, static_cast<std::uint32_t>(species.regen_rate_milli));
        mix_u32(hash, static_cast<std::uint32_t>(
                          species.nutrition_per_1000_biomass_milli));
        mix_u32(hash, species.flags);
    }
    mix_u32(hash, environment_tuning_.day_cycle_ticks);
    mix_u32(hash, static_cast<std::uint32_t>(
                      environment_tuning_.temperature_base_milli));
    mix_u32(hash, static_cast<std::uint32_t>(
                      environment_tuning_.temperature_amplitude_milli));
    mix_u32(hash, static_cast<std::uint32_t>(
                      environment_tuning_.humidity_base_milli));
    mix_u32(hash, static_cast<std::uint32_t>(
                      environment_tuning_.humidity_amplitude_milli));
    mix_u32(hash, environment_tuning_.precipitation_period_ticks);
    mix_u16(hash, environment_tuning_.precipitation_intensity_milli);
    mix_u16(hash, environment_tuning_.reserved);
    for (const Plant& plant : plant_slots_) {
        mix_byte(hash, static_cast<std::uint8_t>(plant.state));
        mix_u32(hash, plant.generation);
        if (plant.state != PlantState::Active) {
            continue;
        }
        mix_byte(hash, plant.species);
        mix_byte(hash, plant.flags);
        mix_u32(hash, plant.age_ticks);
        mix_u32(hash, static_cast<std::uint32_t>(plant.biomass_milli));
        mix_u32(hash, static_cast<std::uint32_t>(plant.max_biomass_milli));
        mix_byte(hash, plant.segment_count);
        for (std::uint8_t i = 0; i < plant.segment_count; ++i) {
            const PlantSegment& segment = plant.segments[i];
            mix_u32(hash, segment.cell_index);
            mix_byte(hash, static_cast<std::uint8_t>(segment.kind));
            mix_byte(hash, segment.flags);
            mix_u16(hash, segment.remaining_tissue_milli);
        }
    }
    return hash;
}

} // namespace nw
