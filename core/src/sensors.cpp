#include "neuralworld/sensors.h"

#include <algorithm>
#include <cstdint>
#include <limits>

#include "neuralworld/simulation.h"
#include "neuralworld/world.h"

namespace nw {
namespace {

struct DirectionVector {
    int dx;
    int dy;
};

// Same order as kSensorDirections.
constexpr DirectionVector kDirectionVectors[8] = {
    {0, -1},  // N
    {1, -1},  // NE
    {1, 0},   // E
    {1, 1},   // SE
    {0, 1},   // S
    {-1, 1},  // SW
    {-1, 0},  // W
    {-1, -1}, // NW
};

bool same_body(const BodyId& a, const BodyId& b) {
    return a.slot == b.slot && a.generation == b.generation;
}

} // namespace

bool gather_sensors(const World& world, const Organism& self, Sensors& out,
                    const PhysiologyTuning& tuning) {
    out = Sensors{};
    const Body* body = world.body(self.body);
    if (body == nullptr || body->width != 3 || body->height != 3) {
        return false;
    }

    const int bx = body->x;
    const int by = body->y;
    const int cx = bx + 1;
    const int cy = by + 1;

    out.body_x = static_cast<std::int32_t>(bx);
    out.body_y = static_cast<std::int32_t>(by);
    out.last_intent = self.intent;
    out.energy = self.phys.energy;
    out.max_energy = self.phys.max_energy;
    out.health = self.phys.health;
    out.max_health = self.phys.max_health;
    out.fatigue = self.phys.fatigue;
    out.max_fatigue = self.phys.max_fatigue;
    out.age_ticks = self.phys.age_ticks;
    out.alive = self.phys.alive ? 1U : 0U;

    std::int64_t carried_mass = 0;
    for (const ItemId& item_id : self.inventory.slots()) {
        if (!item_id.is_valid()) {
            continue;
        }
        const Item* item = world.item(item_id);
        if (item == nullptr) {
            continue;
        }
        ++out.carried_items;
        std::int64_t item_mass = 0;
        if (!item_total_mass(item->value, item_mass)) {
            carried_mass = std::numeric_limits<std::int64_t>::max();
            break;
        }
        if (carried_mass >
            std::numeric_limits<std::int64_t>::max() - item_mass) {
            carried_mass = std::numeric_limits<std::int64_t>::max();
            break;
        }
        carried_mass += item_mass;
    }
    out.carried_mass = static_cast<Milli>(std::min<std::int64_t>(
        carried_mass, static_cast<std::int64_t>(kMaxPhysiologyMilli)));
    out.max_carry_mass = tuning.base_carry_mass;

    for (std::size_t i = 0; i < kSensorDirections.size(); ++i) {
        const DirectionVector vector = kDirectionVectors[i];
        const int px = cx + 2 * vector.dx;
        const int py = cy + 2 * vector.dy;

        if (!world.in_bounds(px, py)) {
            out.terrain[i] = -1;
            out.neighbour_body[i] = 0;
            continue;
        }

        out.terrain[i] = world.cell(px, py) == CellType::Soil
                             ? static_cast<std::int8_t>(1)
                             : static_cast<std::int8_t>(0);

        BodyId other{};
        if (world.body_at(px, py, &other) && !same_body(other, self.body)) {
            out.neighbour_body[i] = 1;
        }

        ItemId item_id{};
        if (world.item_at(px, py, &item_id)) {
            const Item* item = world.item(item_id);
            if (item != nullptr) {
                out.item_present[i] = 1;
                out.item_is_food[i] =
                    item->value.category == ItemCategory::Food ? 1U : 0U;
                const std::uint32_t freshness = item->value.freshness;
                const std::uint32_t normalized =
                    (freshness * 255U + 500U) / 1000U;
                out.item_freshness[i] =
                    static_cast<std::uint8_t>(std::min(normalized, 255U));
            }
        }
    }

    const bool below_left = world.is_solid(bx, by + 3);
    const bool below_mid = world.is_solid(bx + 1, by + 3);
    const bool below_right = world.is_solid(bx + 2, by + 3);
    out.supported =
        (below_left && below_mid && below_right) ? static_cast<std::uint8_t>(1)
                                                 : static_cast<std::uint8_t>(0);
    return true;
}

bool gather_sensors(const Simulation& simulation, const Organism& self,
                    Sensors& out, const PhysiologyTuning& tuning) {
    if (!gather_sensors(simulation.world(), self, out, tuning)) {
        return false;
    }
    const World& world = simulation.world();
    const Body* body = world.body(self.body);
    if (body == nullptr) {
        return false;
    }
    const int cx = body->x + 1;
    const int cy = body->y + 1;
    const FloraTuning& flora = simulation.flora_tuning();
    for (std::size_t i = 0; i < kSensorDirections.size(); ++i) {
        const DirectionVector vector = kDirectionVectors[i];
        const int px = cx + 2 * vector.dx;
        const int py = cy + 2 * vector.dy;
        if (!world.in_bounds(px, py)) {
            continue;
        }
        const std::uint32_t cell = static_cast<std::uint32_t>(
            world.index_of(px, py));
        const Plant* plant = simulation.plant_at_cell(cell);
        if (plant == nullptr) {
            continue;
        }
        const std::uint16_t ref = world.flora_ref(px, py);
        if (ref > 0x00FFU) {
            continue;
        }
        const std::uint8_t segment_index =
            static_cast<std::uint8_t>(ref % nw::kMaxPlantSegments);
        if (segment_index >= plant->segment_count) {
            continue;
        }
        const PlantSegment& segment = plant->segments[segment_index];
        if (segment.cell_index != cell) {
            continue;
        }
        out.plant_present[i] = 1;
        if (plant->species >= flora.species_count) {
            continue;
        }
        const FloraSpeciesTuning& species = flora.species[plant->species];
        const std::int32_t max_available =
            species.max_segment_tissue_milli;
        if (segment.kind == PlantSegmentKind::Root ||
            segment.remaining_tissue_milli == 0 ||
            max_available <= 0) {
            continue;
        }
        const std::int64_t available = std::min<std::int64_t>(
            plant->biomass_milli, segment.remaining_tissue_milli);
        if (available <= 0) {
            continue;
        }
        const std::uint64_t max_u =
            static_cast<std::uint64_t>(max_available);
        const std::uint64_t rounded =
            static_cast<std::uint64_t>(available) * 255U + max_u / 2U;
        const std::uint64_t value = rounded / max_u;
        out.plant_edible[i] = static_cast<std::uint8_t>(
            value > 255ULL ? 255ULL : value);
    }
    return true;
}

} // namespace nw
