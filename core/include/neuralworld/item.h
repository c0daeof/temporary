#ifndef NEURALWORLD_ITEM_H
#define NEURALWORLD_ITEM_H

#include <cstdint>

#include "neuralworld/item_id.h"
#include "neuralworld/milli.h"

namespace nw {

enum class ItemCategory : std::uint8_t {
    Food = 0,
    Material = 1,
};

enum class ItemKind : std::uint8_t {
    TestFood = 0,
    TestMaterial = 1,
};

struct ItemValue {
    ItemCategory category = ItemCategory::Food;
    ItemKind kind = ItemKind::TestFood;
    std::uint16_t quantity = 0;
    Milli unit_mass = 0;
    Milli unit_nutrition = 0;
    std::uint16_t freshness = 0;
    std::uint16_t decay_per_tick = 0;
};

struct Item {
    ItemId id{};
    ItemValue value{};
    int x = 0;
    int y = 0;
};

// Validates a ground item value. Deterministic, integer-only and allocation
// free. Free/retired registry slots are canonical `Item{}` values and are not
// expected to pass this validation.
bool item_value_is_valid(const ItemValue& value) noexcept;

} // namespace nw

#endif // NEURALWORLD_ITEM_H
