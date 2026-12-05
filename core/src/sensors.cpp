#include "neuralworld/sensors.h"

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

bool gather_sensors(const World& world, const Organism& self, Sensors& out) {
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
    out.age_ticks = self.phys.age_ticks;
    out.alive = self.phys.alive ? 1U : 0U;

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
    }

    const bool below_left = world.is_solid(bx, by + 3);
    const bool below_mid = world.is_solid(bx + 1, by + 3);
    const bool below_right = world.is_solid(bx + 2, by + 3);
    out.supported =
        (below_left && below_mid && below_right) ? static_cast<std::uint8_t>(1)
                                                 : static_cast<std::uint8_t>(0);
    return true;
}

} // namespace nw
