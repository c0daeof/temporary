#ifndef NEURALWORLD_WORLD_H
#define NEURALWORLD_WORLD_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "neuralworld/rng.h"
#include "neuralworld/status.h"

namespace nw {

// Base cell states for Stage 01. Only two states are defined; future cell
// kinds may be added as new enum values without changing the storage model.
enum class CellType : std::uint8_t {
    Empty = 0,
    Soil = 1,
};

struct Body {
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
};

class World {
public:
    World() = default;

    // Factories. Dimensions are validated (non-zero, no overflow, sane upper
    // bound). Generation is deterministic for a given seed/RNG.
    static Status create(std::uint32_t width, std::uint32_t height,
                         std::uint64_t seed, World& out);
    static Status create(std::uint32_t width, std::uint32_t height,
                         Rng& rng, World& out);

    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    std::size_t cell_count() const { return cells_.size(); }

    bool in_bounds(int x, int y) const;

    // Linear index for an in-bounds coordinate. Returns false if out of bounds.
    bool try_index(int x, int y, std::size_t& out) const;
    std::size_t index_of(int x, int y) const; // precondition: in_bounds
    void coords_of(std::size_t index, int& x, int& y) const;

    CellType cell(int x, int y) const; // Empty if out of bounds
    bool is_empty(int x, int y) const;
    bool is_solid(int x, int y) const; // Soil or out of bounds (wall)

    // Remove soil at (x, y). Triggers a local stability pass.
    Status dig(int x, int y);

    // Move soil from an adjacent source cell into an empty target cell.
    // The target must be one of the 8 neighbours. Triggers a stability pass.
    Status move_soil(int from_x, int from_y, int to_x, int to_y);

    // Run a full-map stability pass to fixpoint.
    Status stabilize();

    // Physical bodies.
    std::size_t body_count() const { return bodies_.size(); }
    const Body& body(std::size_t index) const;
    bool can_place_body(const Body& body,
                        std::size_t ignore_index = static_cast<std::size_t>(-1)) const;
    Status add_body(const Body& body);
    Status remove_body(std::size_t index);
    Status move_body(std::size_t index, int new_x, int new_y);

    // Deterministic 64-bit byte-wise FNV-1a hash of the whole world state
    // (dimensions, cells, bodies) in fixed little-endian byte order. No
    // pointers or addresses are used. Diagnostic/test aid only, not a save
    // format.
    std::uint64_t state_hash() const;

private:
    static constexpr std::size_t kMaxCells = 1ULL << 20; // 1,048,576

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::vector<CellType> cells_;
    std::vector<Body> bodies_;

    static bool dimensions_valid(std::uint32_t width, std::uint32_t height);
    static void generate(World& world, Rng& rng);

    // True if (x, y) is covered by a registered body (optionally ignoring one
    // body index, used when validating a move of that body).
    bool body_at(int x, int y,
                 std::size_t ignore_index = static_cast<std::size_t>(-1)) const;

    // True if falling soil cannot enter (x, y): out of bounds, Soil, or a
    // registered body. Used by the stability pass.
    bool blocks_soil(int x, int y) const;

    bool unstable(int x, int y) const;
};

} // namespace nw

#endif // NEURALWORLD_WORLD_H
