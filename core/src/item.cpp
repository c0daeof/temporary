#include "neuralworld/item.h"

#include <cstdint>
#include <limits>

namespace nw {

bool item_total_mass(const ItemValue& value, std::int64_t& out) noexcept {
    out = 0;
    if (value.quantity == 0 || value.unit_mass <= 0) {
        return false;
    }
    const std::int64_t quantity = static_cast<std::int64_t>(value.quantity);
    const std::int64_t mass = static_cast<std::int64_t>(value.unit_mass);
    if (quantity > std::numeric_limits<std::int64_t>::max() / mass) {
        return false;
    }
    out = quantity * mass;
    return true;
}

bool item_value_is_valid(const ItemValue& value) noexcept {
    switch (value.category) {
    case ItemCategory::Food:
    case ItemCategory::Material:
        break;
    default:
        return false;
    }

    switch (value.kind) {
    case ItemKind::TestFood:
        if (value.category != ItemCategory::Food) {
            return false;
        }
        break;
    case ItemKind::TestMaterial:
        if (value.category != ItemCategory::Material) {
            return false;
        }
        break;
    default:
        return false;
    }

    if (value.quantity == 0) {
        return false;
    }
    if (value.unit_mass <= 0 || !is_valid_milli(value.unit_mass)) {
        return false;
    }
    if (!is_valid_milli(value.unit_nutrition)) {
        return false;
    }
    if (value.category == ItemCategory::Food) {
        if (value.unit_nutrition <= 0) {
            return false;
        }
    } else if (value.unit_nutrition != 0) {
        return false;
    }

    if (value.freshness > kMilliPerUnit ||
        value.decay_per_tick > kMilliPerUnit) {
        return false;
    }
    if (value.category == ItemCategory::Material &&
        (value.freshness != kMilliPerUnit ||
         value.decay_per_tick != 0)) {
        return false;
    }

    const std::int64_t total_mass =
        static_cast<std::int64_t>(value.quantity) *
        static_cast<std::int64_t>(value.unit_mass);
    return total_mass > 0;
}

} // namespace nw
