#ifndef NEURALWORLD_LIMITS_H
#define NEURALWORLD_LIMITS_H

#include <cstddef>
#include <cstdint>

namespace nw {

// Single source of truth for the maximum number of cells in a world.
// Used by both World::create validation and configuration validation.
inline constexpr std::size_t kMaxWorldCells = 1ULL << 20; // 1,048,576

// Fixed physical-body capacity. Distinct from organism capacity.
inline constexpr std::uint32_t kMaxBodies = 64;

// Fixed biological-organism capacity.
inline constexpr std::uint32_t kMaxOrganisms = 32;

static_assert(kMaxOrganisms <= kMaxBodies,
              "organism capacity must not exceed body capacity");

} // namespace nw

#endif // NEURALWORLD_LIMITS_H
