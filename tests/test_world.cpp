#include "test_framework.h"

#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "neuralworld/config.h"
#include "neuralworld/world.h"

namespace nw {
// Test-only access seam declared as a friend in World; used solely to force
// the generation-wrap retirement path without billions of allocations.
struct WorldTestAccess {
    static void set_generation(World& w, std::uint32_t slot, std::uint32_t generation) {
        w.body_slots_[slot].generation = generation;
    }
};
} // namespace nw

namespace {

using nw::World;

std::uint64_t count_soil(const World& w) {
    std::uint64_t n = 0;
    for (std::uint32_t y = 0; y < w.height(); ++y) {
        for (std::uint32_t x = 0; x < w.width(); ++x) {
            if (w.cell(static_cast<int>(x), static_cast<int>(y)) == nw::CellType::Soil) {
                ++n;
            }
        }
    }
    return n;
}

bool no_body_soil_overlap(const World& w) {
    for (std::uint32_t y = 0; y < w.height(); ++y) {
        for (std::uint32_t x = 0; x < w.width(); ++x) {
            const int xi = static_cast<int>(x);
            const int yi = static_cast<int>(y);
            nw::BodyId id;
            if (!w.body_at(xi, yi, &id)) {
                continue;
            }
            if (!id.is_valid()) {
                return false;
            }
            if (w.cell(xi, yi) != nw::CellType::Empty) {
                return false;
            }
        }
    }
    return true;
}

void expect_stable(const World& w) {
    World copy = w;
    const std::uint64_t before = copy.state_hash();
    copy.stabilize();
    CHECK_EQ(copy.state_hash(), before);
}

} // namespace

bool collect_free_cells(const World& w, std::size_t limit,
                         std::vector<std::pair<int, int>>& out) {
    out.clear();
    for (std::uint32_t y = 0; y < w.height(); ++y) {
        for (std::uint32_t x = 0; x < w.width(); ++x) {
            const int xi = static_cast<int>(x);
            const int yi = static_cast<int>(y);
            if (w.cell(xi, yi) != nw::CellType::Empty) {
                continue;
            }
            nw::BodyId occupied;
            if (w.body_at(xi, yi, &occupied)) {
                continue;
            }
            out.emplace_back(xi, yi);
            if (out.size() >= limit) {
                return true;
            }
        }
    }
    return out.size() >= limit;
}

TEST(world_create_default_dimensions) {
    World w;
    CHECK(nw::World::create(256, 128, 1, w).ok());
    CHECK_EQ(w.width(), 256u);
    CHECK_EQ(w.height(), 128u);
    CHECK_EQ(w.cell_count(), 256u * 128u);
}

TEST(world_create_custom_dimensions) {
    World w;
    CHECK(nw::World::create(10, 5, 7, w).ok());
    CHECK_EQ(w.width(), 10u);
    CHECK_EQ(w.height(), 5u);
    CHECK_EQ(w.cell_count(), 50u);
}

TEST(world_create_invalid_dimensions) {
    World w;
    CHECK(!nw::World::create(0, 10, 1, w).ok());
    CHECK(!nw::World::create(10, 0, 1, w).ok());
    CHECK(!nw::World::create(0, 0, 1, w).ok());
    // overflow-ish
    CHECK(!nw::World::create(1u << 16, 1u << 16, 1, w).ok());
}

TEST(world_coords_roundtrip) {
    World w;
    CHECK(nw::World::create(7, 9, 3, w).ok());
    for (int y = 0; y < 9; ++y) {
        for (int x = 0; x < 7; ++x) {
            std::size_t idx = 0;
            CHECK(w.try_index(x, y, idx));
            int rx = -1, ry = -1;
            w.coords_of(idx, rx, ry);
            CHECK_EQ(rx, x);
            CHECK_EQ(ry, y);
            CHECK_EQ(w.index_of(x, y), idx);
        }
    }
}

TEST(world_bounds_checks) {
    World w;
    CHECK(nw::World::create(4, 4, 1, w).ok());
    CHECK(w.in_bounds(0, 0));
    CHECK(w.in_bounds(3, 3));
    CHECK(!w.in_bounds(-1, 0));
    CHECK(!w.in_bounds(0, -1));
    CHECK(!w.in_bounds(4, 0));
    CHECK(!w.in_bounds(0, 4));
    std::size_t idx = 0;
    CHECK(!w.try_index(-1, 0, idx));
    CHECK(!w.try_index(0, -1, idx));
    CHECK(!w.try_index(4, 0, idx));
    CHECK(!w.try_index(0, 4, idx));
}

TEST(world_cell_access_oob_returns_empty) {
    World w;
    CHECK(nw::World::create(4, 4, 1, w).ok());
    CHECK(w.cell(-1, 0) == nw::CellType::Empty);
    CHECK(w.cell(0, -1) == nw::CellType::Empty);
    CHECK(w.cell(4, 0) == nw::CellType::Empty);
    CHECK(w.is_solid(-1, 0));
    CHECK(w.is_solid(4, 0));
    CHECK(!w.is_empty(-1, 0));
}

TEST(world_generation_repeatable) {
    World a, b;
    CHECK(nw::World::create(32, 16, 999, a).ok());
    CHECK(nw::World::create(32, 16, 999, b).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());
}

TEST(world_generation_differs_by_seed) {
    World a, b;
    CHECK(nw::World::create(32, 16, 1, a).ok());
    CHECK(nw::World::create(32, 16, 2, b).ok());
    CHECK_NE(a.state_hash(), b.state_hash());
}

TEST(world_generation_mostly_soil) {
    World w;
    CHECK(nw::World::create(256, 128, 42, w).ok());
    const std::uint64_t soil = count_soil(w);
    CHECK(soil > w.cell_count() / 2);
}

TEST(world_has_starting_cave) {
    World w;
    CHECK(nw::World::create(256, 128, 42, w).ok());
    // center region should contain empty cells
    int empty_center = 0;
    for (int y = 56; y < 72; ++y) {
        for (int x = 120; x < 136; ++x) {
            if (w.cell(x, y) == nw::CellType::Empty) {
                ++empty_center;
            }
        }
    }
    CHECK(empty_center > 20);
}

TEST(world_has_natural_pockets) {
    World w;
    CHECK(nw::World::create(256, 128, 42, w).ok());
    // empty cells beyond the central cave
    std::uint64_t empty_total = 0;
    for (std::uint32_t y = 0; y < w.height(); ++y) {
        for (std::uint32_t x = 0; x < w.width(); ++x) {
            if (w.cell(static_cast<int>(x), static_cast<int>(y)) == nw::CellType::Empty) {
                ++empty_total;
            }
        }
    }
    // cave ~ 16*8=128 plus pockets; require more than cave alone
    CHECK(empty_total > 150);
}

TEST(world_generation_various_sizes) {
    for (const std::pair<std::uint32_t, std::uint32_t>& sz :
         {std::pair<std::uint32_t, std::uint32_t>{8, 8},
          {16, 16}, {1, 1}, {256, 128}}) {
        World w;
        CHECK(nw::World::create(sz.first, sz.second, 5, w).ok());
        CHECK_EQ(w.width(), sz.first);
        CHECK_EQ(w.height(), sz.second);
    }
}

TEST(world_dig_success) {
    World w;
    CHECK(nw::World::create(8, 8, 1, w).ok());
    // find a soil cell
    int sx = -1, sy = -1;
    for (int y = 0; y < 8 && sx < 0; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (w.cell(x, y) == nw::CellType::Soil &&
                (y == 0 || w.cell(x, y - 1) == nw::CellType::Empty)) {
                sx = x; sy = y; break;
            }
        }
    }
    CHECK(sx >= 0);
    const std::uint64_t before = w.state_hash();
    CHECK(w.dig(sx, sy).ok());
    CHECK(w.cell(sx, sy) == nw::CellType::Empty);
    CHECK_NE(w.state_hash(), before);
}

TEST(world_dig_empty_fails) {
    World w;
    CHECK(nw::World::create(8, 8, 1, w).ok());
    // center cave is empty
    World w2;
    CHECK(nw::World::create(8, 8, 1, w2).ok());
    // find empty
    int ex = -1, ey = -1;
    for (int y = 0; y < 8 && ex < 0; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (w2.cell(x, y) == nw::CellType::Empty) {
                ex = x; ey = y; break;
            }
        }
    }
    const std::uint64_t before = w2.state_hash();
    CHECK(!w2.dig(ex, ey).ok());
    CHECK(w2.cell(ex, ey) == nw::CellType::Empty);
    CHECK_EQ(w2.state_hash(), before);
}

TEST(world_dig_oob_fails) {
    World w;
    CHECK(nw::World::create(4, 4, 1, w).ok());
    const std::uint64_t before = w.state_hash();
    CHECK(!w.dig(-1, 0).ok());
    CHECK(!w.dig(0, -1).ok());
    CHECK(!w.dig(4, 0).ok());
    CHECK(!w.dig(0, 4).ok());
    CHECK_EQ(w.state_hash(), before);
}

TEST(world_dig_repeat_fails) {
    World w;
    CHECK(nw::World::create(8, 8, 1, w).ok());
    int sx = -1, sy = -1;
    for (int y = 0; y < 8 && sx < 0; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (w.cell(x, y) == nw::CellType::Soil &&
                (y == 0 || w.cell(x, y - 1) == nw::CellType::Empty)) {
                sx = x; sy = y; break;
            }
        }
    }
    CHECK(w.dig(sx, sy).ok());
    CHECK(!w.dig(sx, sy).ok());
}

TEST(world_move_soil_all_directions) {
    // Each entry is a verified configuration in which the moved soil remains
    // at the target after stabilization. This proves an actual transfer, not
    // just a successful return, for all eight directions.
    struct Case {
        const char* name;
        std::uint32_t size;
        std::uint64_t seed;
        int fx, fy, tx, ty;
    };
    const Case cases[] = {
        {"N", 32, 18, 17, 17, 17, 16},
        {"NE", 64, 0, 30, 10, 31, 9},
        {"E", 64, 0, 30, 12, 31, 12},
        {"SE", 64, 0, 30, 8, 31, 9},
        {"S", 64, 1, 32, 1, 32, 2},
        {"SW", 64, 0, 32, 8, 31, 9},
        {"W", 64, 0, 37, 12, 36, 12},
        {"NW", 64, 0, 37, 10, 36, 9},
    };
    for (const Case& c : cases) {
        World w;
        CHECK(nw::World::create(c.size, c.size, c.seed, w).ok());
        CHECK_EQ(w.cell(c.fx, c.fy), nw::CellType::Soil);
        CHECK_EQ(w.cell(c.tx, c.ty), nw::CellType::Empty);
        const std::uint64_t before = count_soil(w);
        CHECK(w.move_soil(c.fx, c.fy, c.tx, c.ty).ok());
        CHECK_EQ(w.cell(c.fx, c.fy), nw::CellType::Empty);
        CHECK_EQ(w.cell(c.tx, c.ty), nw::CellType::Soil);
        CHECK_EQ(count_soil(w), before);
        expect_stable(w);
    }
}

TEST(world_move_soil_blocked_target) {
    World w;
    CHECK(nw::World::create(8, 8, 1, w).ok());
    // find adjacent soil/soil pair
    int fx = -1, fy = -1;
    for (int y = 0; y < 7 && fx < 0; ++y) {
        for (int x = 0; x < 7; ++x) {
            if (w.cell(x, y) == nw::CellType::Soil &&
                w.cell(x + 1, y) == nw::CellType::Soil) {
                fx = x; fy = y; break;
            }
        }
    }
    CHECK(fx >= 0);
    const std::uint64_t before = w.state_hash();
    CHECK(!w.move_soil(fx, fy, fx + 1, fy).ok());
    CHECK_EQ(w.state_hash(), before);
}

TEST(world_move_soil_empty_source) {
    World w;
    CHECK(nw::World::create(8, 8, 1, w).ok());
    int ex = -1, ey = -1;
    for (int y = 0; y < 8 && ex < 0; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (w.cell(x, y) == nw::CellType::Empty) {
                ex = x; ey = y; break;
            }
        }
    }
    CHECK(ex >= 0);
    const std::uint64_t before = w.state_hash();
    CHECK(!w.move_soil(ex, ey, ex, ey == 0 ? 1 : ey - 1).ok());
    CHECK_EQ(w.state_hash(), before);
}

TEST(world_move_soil_oob) {
    World w;
    CHECK(nw::World::create(4, 4, 1, w).ok());
    const std::uint64_t before = w.state_hash();
    CHECK(!w.move_soil(-1, 0, 0, 0).ok());
    CHECK(!w.move_soil(0, 0, 4, 0).ok());
    CHECK(!w.move_soil(0, 0, 0, 4).ok());
    CHECK_EQ(w.state_hash(), before);
}

TEST(world_move_soil_non_adjacent) {
    World w;
    CHECK(nw::World::create(6, 6, 1, w).ok());
    // find soil at (1,1) and empty at (3,3) (non-adjacent)
    // ensure (1,1) soil
    const std::uint64_t before = w.state_hash();
    CHECK(!w.move_soil(1, 1, 3, 3).ok());
    CHECK_EQ(w.state_hash(), before);
}

TEST(world_body_place_1x1_and_3x3) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    nw::Body b1{10, 10, 1, 1};
    if (w.cell(10, 10) == nw::CellType::Soil) {
        (void)w.dig(10, 10);
    }
    CHECK(w.can_place_body(b1));
    nw::BodyId id1{};
    CHECK(w.add_body(b1, id1).ok());
    CHECK(id1.is_valid());
    CHECK_EQ(w.body_count(), 1u);
    const nw::Body* p1 = w.body(id1);
    CHECK(p1 != nullptr);
    if (p1 != nullptr) {
        CHECK_EQ(p1->x, 10);
        CHECK_EQ(p1->y, 10);
    }

    nw::Body b3{2, 2, 3, 3};
    CHECK(w.can_place_body(b3));
    nw::BodyId id3{};
    CHECK(w.add_body(b3, id3).ok());
    CHECK(id3.is_valid());
    CHECK_EQ(w.body_count(), 2u);
    CHECK(w.body(id3) != nullptr);
    CHECK(no_body_soil_overlap(w));
}

TEST(world_body_overlap_soil_fails) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    int sx = -1, sy = -1;
    for (int y = 0; y < 16 && sx < 0; ++y) {
        for (int x = 0; x < 16; ++x) {
            if (w.cell(x, y) == nw::CellType::Soil) {
                sx = x; sy = y; break;
            }
        }
    }
    CHECK(sx >= 0);
    nw::Body b{sx, sy, 1, 1};
    CHECK(!w.can_place_body(b));
    nw::BodyId id{};
    CHECK(!w.add_body(b, id).ok());
    CHECK(!id.is_valid());
    CHECK_EQ(w.body_count(), 0u);
}

TEST(world_body_overlap_body_fails) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    nw::Body b1{6, 6, 2, 2};
    for (int y = 6; y < 8; ++y) {
        for (int x = 6; x < 8; ++x) {
            if (w.cell(x, y) == nw::CellType::Soil) {
                (void)w.dig(x, y);
            }
        }
    }
    nw::BodyId id1{};
    CHECK(w.add_body(b1, id1).ok());
    nw::Body b2{7, 7, 2, 2};
    CHECK(!w.can_place_body(b2));
    nw::BodyId id2{};
    CHECK(!w.add_body(b2, id2).ok());
    CHECK(!id2.is_valid());
    CHECK_EQ(w.body_count(), 1u);
}

TEST(world_body_oob_fails) {
    World w;
    CHECK(nw::World::create(8, 8, 1, w).ok());
    nw::Body b{7, 7, 2, 2};
    CHECK(!w.can_place_body(b));
    nw::BodyId id{};
    CHECK(!w.add_body(b, id).ok());
    CHECK(!id.is_valid());
    CHECK_EQ(w.body_count(), 0u);
}

TEST(world_body_move_success_and_blocked) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    for (int y = 4; y < 7; ++y) {
        for (int x = 4; x < 7; ++x) {
            if (w.cell(x, y) == nw::CellType::Soil) {
                (void)w.dig(x, y);
            }
        }
    }
    nw::Body b{4, 4, 1, 1};
    nw::BodyId id{};
    CHECK(w.add_body(b, id).ok());
    CHECK(w.move_body(id, 5, 4).ok());
    const nw::Body* p = w.body(id);
    CHECK(p != nullptr);
    if (p != nullptr) {
        CHECK_EQ(p->x, 5);
        CHECK_EQ(p->y, 4);
    }

    int sx = -1, sy = -1;
    for (int dy = -1; dy <= 1 && sx < 0; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const int tx = 5 + dx;
            const int ty = 4 + dy;
            if (!w.in_bounds(tx, ty)) continue;
            if (w.cell(tx, ty) == nw::CellType::Soil) { sx = tx; sy = ty; break; }
        }
    }
    if (sx < 0) {
        for (int y = 0; y < 16 && sx < 0; ++y)
            for (int x = 0; x < 16; ++x)
                if (w.cell(x, y) == nw::CellType::Soil) { sx = x; sy = y; break; }
    }
    CHECK(sx >= 0);
    CHECK(sx < 16);
    CHECK(sy < 16);
    const std::uint64_t before = w.state_hash();
    CHECK(!w.move_body(id, sx, sy).ok());
    p = w.body(id);
    CHECK(p != nullptr);
    if (p != nullptr) {
        CHECK_EQ(p->x, 5);
        CHECK_EQ(p->y, 4);
    }
    CHECK_EQ(w.state_hash(), before);
    CHECK(no_body_soil_overlap(w));
}

TEST(world_body_3x3_moves_and_blocks_on_soil) {
    World w;
    CHECK(nw::World::create(32, 32, 0, w).ok());
    for (int y = 4; y < 8; ++y)
        for (int x = 7; x < 11; ++x) CHECK_EQ(w.cell(x, y), nw::CellType::Empty);

    nw::Body body{7, 4, 3, 3};
    CHECK(w.can_place_body(body));
    nw::BodyId id{};
    CHECK(w.add_body(body, id).ok());
    CHECK_EQ(w.body_count(), 1u);
    CHECK(no_body_soil_overlap(w));

    CHECK(w.move_body(id, 8, 4).ok());
    const nw::Body* p = w.body(id);
    CHECK(p != nullptr);
    if (p != nullptr) {
        CHECK_EQ(p->x, 8);
        CHECK_EQ(p->y, 4);
    }
    CHECK(no_body_soil_overlap(w));
    expect_stable(w);

    int bx = -1, by = -1;
    const int dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    const int dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    for (int d = 0; d < 8; ++d) {
        const int nx = 8 + dx[d];
        const int ny = 4 + dy[d];
        if (!w.can_place_body(nw::Body{nx, ny, 3, 3}, id)) { bx = nx; by = ny; break; }
    }
    CHECK(bx != -1);
    const std::uint64_t before = w.state_hash();
    CHECK(!w.move_body(id, bx, by).ok());
    p = w.body(id);
    CHECK(p != nullptr);
    if (p != nullptr) {
        CHECK_EQ(p->x, 8);
        CHECK_EQ(p->y, 4);
    }
    CHECK_EQ(w.state_hash(), before);
    CHECK(no_body_soil_overlap(w));
}

TEST(world_body_remove) {
    World w;
    CHECK(nw::World::create(8, 8, 1, w).ok());
    int ex = -1, ey = -1;
    for (int y = 0; y < 8 && ex < 0; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (w.cell(x, y) == nw::CellType::Empty) {
                ex = x; ey = y; break;
            }
        }
    }
    CHECK(ex >= 0);
    nw::Body b{ex, ey, 1, 1};
    nw::BodyId id{};
    CHECK(w.add_body(b, id).ok());
    CHECK_EQ(w.body_count(), 1u);
    CHECK(w.remove_body(id).ok());
    CHECK_EQ(w.body_count(), 0u);
    CHECK(w.body(id) == nullptr);
    const std::uint64_t after_remove = w.state_hash();
    CHECK(!w.remove_body(id).ok());
    CHECK_EQ(w.state_hash(), after_remove);
}

TEST(world_initial_cave_stable) {
    World w;
    CHECK(nw::World::create(64, 32, 7, w).ok());
    const std::uint64_t before = w.state_hash();
    CHECK(w.stabilize().ok());
    CHECK_EQ(w.state_hash(), before);
}

TEST(world_collapse_moves_unsupported_soil) {
    // Verified plug over a cavity in a deterministic 64x64, seed=1 world:
    // A=(49,21) soil with empty above, B=(49,22) supporting soil, C empty.
    World w;
    CHECK(nw::World::create(64, 64, 1, w).ok());
    CHECK_EQ(w.cell(49, 21), nw::CellType::Soil);
    CHECK_EQ(w.cell(49, 20), nw::CellType::Empty);
    CHECK_EQ(w.cell(49, 22), nw::CellType::Soil);
    CHECK_EQ(w.cell(49, 23), nw::CellType::Empty);

    const std::uint64_t before = count_soil(w);
    CHECK(w.dig(49, 22).ok()); // remove the support under A

    CHECK_EQ(w.cell(49, 21), nw::CellType::Empty); // A collapsed
    CHECK_EQ(count_soil(w), before - 1);           // only the dug cell was removed
    CHECK(no_body_soil_overlap(w));
    expect_stable(w);
}

TEST(world_collapse_does_not_touch_far_stable_region) {
    World w;
    CHECK(nw::World::create(64, 64, 2024, w).ok());
    const int rx = 0, ry = 0, rw = 6, rh = 6;
    std::vector<nw::CellType> before;
    for (int y = ry; y < ry + rh; ++y)
        for (int x = rx; x < rx + rw; ++x) before.push_back(w.cell(x, y));

    int dx = -1, dy = -1;
    for (int y = 28; y < 36 && dx < 0; ++y)
        for (int x = 28; x < 36; ++x)
            if (w.cell(x, y) == nw::CellType::Soil) { dx = x; dy = y; break; }
    CHECK(dx >= 0);
    CHECK(w.dig(dx, dy).ok());

    std::size_t i = 0;
    for (int y = ry; y < ry + rh; ++y)
        for (int x = rx; x < rx + rw; ++x) CHECK_EQ(w.cell(x, y), before[i++]);
    expect_stable(w);
}

TEST(world_stabilize_idempotent) {
    World w;
    CHECK(nw::World::create(16, 16, 5, w).ok());
    const std::uint64_t created = w.state_hash();
    CHECK(w.stabilize().ok());
    CHECK_EQ(w.state_hash(), created); // create() already produced a stable world

    // A successful dig also leaves the world stable.
    int sx = -1, sy = -1;
    for (int y = 0; y < 16 && sx < 0; ++y) {
        for (int x = 0; x < 16; ++x) {
            if (w.cell(x, y) == nw::CellType::Soil) { sx = x; sy = y; break; }
        }
    }
    CHECK(sx >= 0);
    CHECK(w.dig(sx, sy).ok());
    const std::uint64_t h1 = w.state_hash();
    CHECK(w.stabilize().ok());
    CHECK_EQ(w.state_hash(), h1);
    CHECK(w.stabilize().ok());
    CHECK_EQ(w.state_hash(), h1);
}

TEST(world_dig_sequence_is_deterministic) {
    World a, b;
    CHECK(nw::World::create(32, 32, 65, a).ok());
    CHECK(nw::World::create(32, 32, 65, b).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());

    // Same sequence of successful digs on two identical worlds.
    for (int y = 3; y < 12; ++y) {
        for (int x = 3; x < 12; ++x) {
            if (a.cell(x, y) == nw::CellType::Soil) CHECK(a.dig(x, y).ok());
            if (b.cell(x, y) == nw::CellType::Soil) CHECK(b.dig(x, y).ok());
        }
    }
    CHECK_EQ(a.state_hash(), b.state_hash());
    expect_stable(a);
}

TEST(world_hash_deterministic) {
    World a, b;
    CHECK(nw::World::create(12, 12, 77, a).ok());
    CHECK(nw::World::create(12, 12, 77, b).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());
    // add body to both
    // carve empty
    for (int y = 2; y < 4; ++y) {
        for (int x = 2; x < 4; ++x) {
            if (a.cell(x, y) == nw::CellType::Soil) {
                (void)a.dig(x, y);
            }
            if (b.cell(x, y) == nw::CellType::Soil) {
                (void)b.dig(x, y);
            }
        }
    }
    nw::Body bb{2, 2, 1, 1};
    nw::BodyId ida{}, idb{};
    CHECK(a.add_body(bb, ida).ok());
    CHECK(b.add_body(bb, idb).ok());
    CHECK_EQ(ida.slot, idb.slot);
    CHECK_EQ(ida.generation, idb.generation);
    CHECK_EQ(a.state_hash(), b.state_hash());
}

TEST(config_world_dimensions_parse) {
    const std::string text = "seed=1\nworld_width=64\nworld_height=32\n";
    const nw::ConfigParseResult r = nw::parse_config(text);
    CHECK(r.ok);
    CHECK_EQ(r.config.world_width, 64u);
    CHECK_EQ(r.config.world_height, 32u);
    CHECK_EQ(r.config.seed, 1ULL);
}

TEST(config_world_dimensions_invalid) {
    CHECK(!nw::parse_config("seed=1\nworld_width=0\n").ok);
    CHECK(!nw::parse_config("seed=1\nworld_height=0\n").ok);
    CHECK(!nw::parse_config("seed=1\nworld_width=65537\n").ok);
    CHECK(!nw::parse_config("seed=1\nworld_width=abc\n").ok);
    CHECK(!nw::parse_config("seed=1\nworld_height=\n").ok);
}

TEST(config_world_dimensions_defaults) {
    const nw::ConfigParseResult r = nw::parse_config("seed=1\n");
    CHECK(r.ok);
    CHECK_EQ(r.config.world_width, 256u);
    CHECK_EQ(r.config.world_height, 128u);
}

TEST(world_create_is_stable_for_sizes_and_seeds) {
    struct Size { std::uint32_t w, h; };
    const Size sizes[] = {{8, 8}, {16, 16}, {32, 32}, {256, 128}};
    const std::uint64_t seeds[] = {0, 1, 7, 42, 65, 128, 999, 123456789};
    for (const Size& sz : sizes) {
        for (std::uint64_t seed : seeds) {
            World w;
            CHECK(nw::World::create(sz.w, sz.h, seed, w).ok());
            const std::uint64_t h = w.state_hash();
            CHECK(w.stabilize().ok());
            CHECK_EQ(w.state_hash(), h); // create() must already be stable
        }
    }
}

TEST(world_32x32_seed65_regression) {
    World w;
    CHECK(nw::World::create(32, 32, 65, w).ok());
    const std::uint64_t h = w.state_hash();
    CHECK(w.stabilize().ok());
    CHECK_EQ(w.state_hash(), h);

    std::uint64_t soil = 0;
    std::uint64_t empty = 0;
    for (std::uint32_t y = 0; y < 32; ++y) {
        for (std::uint32_t x = 0; x < 32; ++x) {
            if (w.cell(static_cast<int>(x), static_cast<int>(y)) == nw::CellType::Soil) {
                ++soil;
            } else {
                ++empty;
            }
        }
    }
    CHECK(soil > empty);          // still mostly soil
    CHECK(empty > 0);             // cave/pockets preserved
}

TEST(world_body_overflow_is_rejected) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    const std::uint64_t before = w.state_hash();
    const int int_max = std::numeric_limits<int>::max();
    const int int_min = std::numeric_limits<int>::min();

    const nw::Body bodies[] = {
        {int_max, 0, 1, 1},
        {int_min, int_min, 1, 1},
        {0, int_min, 1, 1},
        {0, 0, int_max, 1},
        {0, 0, 1, int_max},
        {0, 0, int_max, int_max},
        {int_max - 1, 0, int_max, 1},
        {-1, 0, 1, 1},
        {0, -1, 1, 1},
        {16, 0, 1, 1},
        {0, 16, 1, 1},
        {15, 15, 2, 2},
    };
    for (const nw::Body& b : bodies) {
        nw::BodyId id{};
        CHECK(!w.can_place_body(b));
        CHECK(!w.add_body(b, id).ok());
        CHECK(!id.is_valid());
        CHECK_EQ(w.body_count(), 0u);
        CHECK_EQ(w.state_hash(), before);
    }
}

TEST(world_body_soils_interaction) {
    World w;
    CHECK(nw::World::create(64, 64, 1, w).ok());

    // Place a body in C=(49,23), under a soil plug A/B over a cavity.
    CHECK_EQ(w.cell(49, 21), nw::CellType::Soil);
    CHECK_EQ(w.cell(49, 22), nw::CellType::Soil);
    CHECK_EQ(w.cell(49, 23), nw::CellType::Empty);
    nw::Body blocker{49, 23, 1, 1};
    nw::BodyId blocker_id{};
    CHECK(w.add_body(blocker, blocker_id).ok());
    CHECK(no_body_soil_overlap(w));

    // move_soil into the body cell must be rejected without changes.
    // (48,23) or (50,23) should be soil neighbours; find one.
    int sx = -1, sy = -1;
    for (int x = 48; x <= 50; ++x) {
        for (int y = 22; y <= 24; ++y) {
            if ((x == 49 && y == 23) || !w.in_bounds(x, y)) continue;
            if (w.cell(x, y) == nw::CellType::Soil) { sx = x; sy = y; break; }
        }
        if (sx >= 0) break;
    }
    CHECK(sx >= 0);
    const std::uint64_t before_move = w.state_hash();
    CHECK(!w.move_soil(sx, sy, 49, 23).ok());
    CHECK_EQ(w.state_hash(), before_move);
    CHECK(no_body_soil_overlap(w));

    // Remove support B; A falls but the body blocks it from entering C.
    const std::uint64_t before_dig = count_soil(w);
    CHECK(w.dig(49, 22).ok());
    CHECK_EQ(w.cell(49, 21), nw::CellType::Empty);
    CHECK_EQ(w.cell(49, 22), nw::CellType::Soil);
    CHECK_EQ(w.cell(49, 23), nw::CellType::Empty);
    CHECK_EQ(count_soil(w), before_dig - 1);
    CHECK(no_body_soil_overlap(w));
    expect_stable(w);

    // Removing the body frees C; the soil above can fall through it.
    const std::uint64_t before_remove = count_soil(w);
    CHECK(w.remove_body(blocker_id).ok());
    CHECK_EQ(w.cell(49, 22), nw::CellType::Empty);
    CHECK_EQ(count_soil(w), before_remove); // no material lost
    CHECK(no_body_soil_overlap(w));
    expect_stable(w);
}

TEST(world_move_body_from_under_soil) {
    World w;
    CHECK(nw::World::create(64, 64, 1, w).ok());
    nw::BodyId id{};
    CHECK(w.add_body(nw::Body{49, 23, 1, 1}, id).ok());
    CHECK(w.dig(49, 22).ok()); // A falls onto the body at C
    CHECK_EQ(w.cell(49, 22), nw::CellType::Soil);
    CHECK_EQ(w.cell(49, 23), nw::CellType::Empty);

    int nx = -1, ny = -1;
    for (int y = 22; y <= 24 && nx < 0; ++y) {
        for (int x = 48; x <= 50; ++x) {
            if (x == 49 && y == 23) continue;
            if (w.can_place_body(nw::Body{x, y, 1, 1}, id)) { nx = x; ny = y; break; }
        }
    }
    CHECK(nx >= 0);
    const std::uint64_t before = count_soil(w);
    CHECK(w.move_body(id, nx, ny).ok());
    const nw::Body* p = w.body(id);
    CHECK(p != nullptr);
    if (p != nullptr) {
        CHECK_EQ(p->x, nx);
        CHECK_EQ(p->y, ny);
    }
    CHECK_EQ(w.cell(49, 22), nw::CellType::Empty); // freed soil fell away
    CHECK_EQ(count_soil(w), before);               // material preserved
    CHECK(no_body_soil_overlap(w));
    expect_stable(w);
}

TEST(world_move_body_all_directions_and_teleport) {
    World w;
    CHECK(nw::World::create(32, 32, 65, w).ok());

    // Find a 3x3 empty region and place a 1x1 body at its centre.
    int cx = -1, cy = -1;
    for (int y = 1; y < 31 && cx < 0; ++y) {
        for (int x = 1; x < 31; ++x) {
            bool ok = true;
            for (int yy = y - 1; yy <= y + 1 && ok; ++yy)
                for (int xx = x - 1; xx <= x + 1; ++xx)
                    if (w.cell(xx, yy) != nw::CellType::Empty) { ok = false; break; }
            if (ok) { cx = x; cy = y; break; }
        }
    }
    CHECK(cx >= 0);
    nw::BodyId id{};
    CHECK(w.add_body(nw::Body{cx, cy, 1, 1}, id).ok());

    const int dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    const int dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    for (int d = 0; d < 8; ++d) {
        CHECK(w.move_body(id, cx + dx[d], cy + dy[d]).ok());
        const nw::Body* p = w.body(id);
        CHECK(p != nullptr);
        if (p != nullptr) {
            CHECK_EQ(p->x, cx + dx[d]);
            CHECK_EQ(p->y, cy + dy[d]);
        }
        CHECK(no_body_soil_overlap(w));
        CHECK(w.move_body(id, cx, cy).ok()); // return to centre
        p = w.body(id);
        CHECK(p != nullptr);
        if (p != nullptr) {
            CHECK_EQ(p->x, cx);
            CHECK_EQ(p->y, cy);
        }
    }

    // Teleportation and no-op are rejected without changes.
    const std::uint64_t before = w.state_hash();
    CHECK(!w.move_body(id, cx + 2, cy).ok());
    CHECK(!w.move_body(id, cx, cy + 2).ok());
    CHECK(!w.move_body(id, cx + 2, cy + 2).ok());
    CHECK(!w.move_body(id, cx, cy).ok());
    const nw::Body* p = w.body(id);
    CHECK(p != nullptr);
    if (p != nullptr) {
        CHECK_EQ(p->x, cx);
        CHECK_EQ(p->y, cy);
    }
    CHECK_EQ(w.state_hash(), before);
}

TEST(config_world_area_limit) {
    // Allowed combination and exactly the maximum area.
    CHECK(nw::parse_config("seed=1\nworld_width=256\nworld_height=128\n").ok);
    const nw::ConfigParseResult at_limit =
        nw::parse_config("seed=1\nworld_width=1024\nworld_height=1024\n");
    CHECK(at_limit.ok);
    CHECK_EQ(at_limit.config.world_width, 1024u);
    CHECK_EQ(at_limit.config.world_height, 1024u);

    // Maximum width with an allowed height: 65536 * 16 == kMaxWorldCells.
    CHECK(nw::parse_config("seed=1\nworld_width=65536\nworld_height=16\n").ok);

    // Exceeds the shared total-cell limit.
    const nw::ConfigParseResult over =
        nw::parse_config("seed=1\nworld_width=2048\nworld_height=1024\n");
    CHECK(!over.ok);
    CHECK(!over.error.empty());
    CHECK(over.error.find("exceeds") != std::string::npos);
    CHECK(over.error.find("2097152") != std::string::npos);
    CHECK(over.error.find("1048576") != std::string::npos);

    const nw::ConfigParseResult over2 =
        nw::parse_config("seed=1\nworld_width=65536\nworld_height=17\n");
    CHECK(!over2.ok);
    CHECK(over2.error.find("exceeds") != std::string::npos);
}

TEST(world_body_id_registration_and_allocation_order) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    std::vector<std::pair<int, int>> cells;
    CHECK(collect_free_cells(w, 4, cells));
    CHECK_EQ(w.body_capacity(), nw::kMaxBodies);

    nw::BodyId a{}, b{}, c{};
    CHECK(w.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, a).ok());
    CHECK(w.add_body(nw::Body{cells[1].first, cells[1].second, 1, 1}, b).ok());
    CHECK(w.add_body(nw::Body{cells[2].first, cells[2].second, 1, 1}, c).ok());
    CHECK(a.is_valid());
    CHECK(b.is_valid());
    CHECK(c.is_valid());
    CHECK_EQ(a.slot, 0u);
    CHECK_EQ(b.slot, 1u);
    CHECK_EQ(c.slot, 2u);
    CHECK_EQ(a.generation, 1u);
    CHECK_EQ(w.body_count(), 3u);

    const nw::Body* pa = w.body(a);
    CHECK(pa != nullptr);
    if (pa != nullptr) {
        CHECK_EQ(pa->x, cells[0].first);
        CHECK_EQ(pa->y, cells[0].second);
    }

    nw::BodyId at{};
    CHECK(w.body_at(cells[0].first, cells[0].second, &at));
    CHECK_EQ(at.slot, a.slot);
    CHECK_EQ(at.generation, a.generation);
    CHECK(!w.body_at(cells[3].first, cells[3].second, &at));
    CHECK(!at.is_valid());
}

TEST(world_body_removal_reuse_and_stale_id) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    std::vector<std::pair<int, int>> cells;
    CHECK(collect_free_cells(w, 2, cells));

    nw::BodyId first{};
    CHECK(w.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, first).ok());
    CHECK_EQ(first.slot, 0u);
    CHECK_EQ(first.generation, 1u);
    CHECK(w.remove_body(first).ok());
    CHECK_EQ(w.body_count(), 0u);
    CHECK(w.body(first) == nullptr);

    const std::uint64_t after_remove = w.state_hash();
    CHECK(!w.remove_body(first).ok()); // repeated removal of a stale id
    CHECK_EQ(w.state_hash(), after_remove);

    std::vector<std::pair<int, int>> reuse_cells;
    CHECK(collect_free_cells(w, 1, reuse_cells));
    nw::BodyId second{};
    CHECK(w.add_body(nw::Body{reuse_cells[0].first, reuse_cells[0].second, 1, 1},
                     second).ok());
    CHECK_EQ(second.slot, 0u);        // first-fit reuses the freed slot
    CHECK_EQ(second.generation, 2u);  // generation increments on reuse
    CHECK(w.body(first) == nullptr);  // old id no longer addresses the slot

    const std::uint64_t before_stale_ops = w.state_hash();
    CHECK(!w.remove_body(first).ok());
    CHECK(!w.move_body(first, reuse_cells[0].first + 1, reuse_cells[0].second).ok());
    CHECK_EQ(w.state_hash(), before_stale_ops);
}

TEST(world_body_invalid_handles_rejected) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    std::vector<std::pair<int, int>> cells;
    CHECK(collect_free_cells(w, 2, cells));
    nw::BodyId id{};
    CHECK(w.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, id).ok());

    const std::uint64_t before = w.state_hash();
    const nw::BodyId wrong_generation{id.slot, id.generation + 1};
    const nw::BodyId invalid_slot{nw::kMaxBodies, 1};
    CHECK(w.body(wrong_generation) == nullptr);
    CHECK(w.body(invalid_slot) == nullptr);
    CHECK(!w.remove_body(wrong_generation).ok());
    CHECK(!w.remove_body(invalid_slot).ok());
    CHECK(!w.move_body(wrong_generation, cells[1].first, cells[1].second).ok());
    CHECK(!w.can_place_body(nw::Body{0, 0, 1, 1}, wrong_generation));
    CHECK_EQ(w.state_hash(), before);
}

TEST(world_body_capacity_and_exhaustion) {
    World w;
    CHECK(nw::World::create(256, 128, 1, w).ok());
    std::vector<std::pair<int, int>> cells;
    CHECK(collect_free_cells(w, nw::kMaxBodies + 1, cells));
    CHECK_EQ(cells.size(), static_cast<std::size_t>(nw::kMaxBodies) + 1);

    std::array<nw::BodyId, nw::kMaxBodies> ids{};
    for (std::uint32_t i = 0; i < nw::kMaxBodies; ++i) {
        CHECK(w.add_body(nw::Body{cells[i].first, cells[i].second, 1, 1},
                         ids[i]).ok());
    }
    CHECK_EQ(w.body_count(), static_cast<std::size_t>(nw::kMaxBodies));

    nw::BodyId extra{};
    const nw::Status exhausted =
        w.add_body(nw::Body{cells[nw::kMaxBodies].first,
                            cells[nw::kMaxBodies].second, 1, 1}, extra);
    CHECK(!exhausted.ok());
    CHECK(exhausted.code == nw::ErrorCode::CapacityExhausted);
    CHECK(!extra.is_valid());

    CHECK(w.remove_body(ids[10]).ok());
    CHECK_EQ(w.body_count(), static_cast<std::size_t>(nw::kMaxBodies) - 1);
    std::vector<std::pair<int, int>> free_cell;
    CHECK(collect_free_cells(w, 1, free_cell));
    nw::BodyId reused{};
    CHECK(w.add_body(nw::Body{free_cell[0].first, free_cell[0].second, 1, 1},
                     reused).ok());
    CHECK_EQ(reused.slot, 10u);
    CHECK_EQ(reused.generation, 2u);
    CHECK_EQ(w.body_count(), static_cast<std::size_t>(nw::kMaxBodies));
}

TEST(world_body_generation_wrap_retires_slot) {
    World w;
    CHECK(nw::World::create(16, 16, 1, w).ok());
    std::vector<std::pair<int, int>> cells;
    CHECK(collect_free_cells(w, 1, cells));

    nw::BodyId first{};
    CHECK(w.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, first).ok());
    CHECK_EQ(first.slot, 0u);
    CHECK(w.remove_body(first).ok());
    nw::WorldTestAccess::set_generation(w, 0, UINT32_MAX);

    std::vector<std::pair<int, int>> cells2;
    CHECK(collect_free_cells(w, 1, cells2));
    nw::BodyId second{};
    CHECK(w.add_body(nw::Body{cells2[0].first, cells2[0].second, 1, 1}, second).ok());
    CHECK_EQ(second.slot, 1u); // slot 0 was retired on wrap
    CHECK_EQ(second.generation, 1u);

    CHECK(w.remove_body(second).ok());
    std::vector<std::pair<int, int>> cells3;
    CHECK(collect_free_cells(w, 1, cells3));
    nw::BodyId third{};
    CHECK(w.add_body(nw::Body{cells3[0].first, cells3[0].second, 1, 1}, third).ok());
    CHECK_EQ(third.slot, 1u); // retired slot 0 is never reused
    CHECK_EQ(third.generation, 2u);

    const nw::BodyId retired_handle{0, UINT32_MAX};
    CHECK(w.body(retired_handle) == nullptr);
    CHECK(!w.remove_body(retired_handle).ok());
}

TEST(world_body_registry_hash_sensitivity) {
    World a, b;
    CHECK(nw::World::create(16, 16, 1, a).ok());
    CHECK(nw::World::create(16, 16, 1, b).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());

    std::vector<std::pair<int, int>> cells;
    CHECK(collect_free_cells(a, 1, cells));
    nw::BodyId ida{}, idb{};
    CHECK(a.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, ida).ok());
    CHECK(b.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, idb).ok());
    CHECK_EQ(ida.slot, idb.slot);
    CHECK_EQ(ida.generation, idb.generation);
    CHECK_EQ(a.state_hash(), b.state_hash());

    CHECK(a.remove_body(ida).ok());
    CHECK_NE(a.state_hash(), b.state_hash());

    std::vector<std::pair<int, int>> reuse;
    CHECK(collect_free_cells(a, 1, reuse));
    nw::BodyId reused{};
    CHECK(a.add_body(nw::Body{reuse[0].first, reuse[0].second, 1, 1}, reused).ok());
    CHECK_EQ(reused.slot, ida.slot);
    CHECK_EQ(reused.generation, ida.generation + 1);
    CHECK_NE(a.state_hash(), b.state_hash());
}

TEST(world_body_slot_reuse_deterministic) {
    World a, b;
    CHECK(nw::World::create(16, 16, 1, a).ok());
    CHECK(nw::World::create(16, 16, 1, b).ok());

    std::vector<std::pair<int, int>> cells;
    CHECK(collect_free_cells(a, 1, cells));
    nw::BodyId ida{}, idb{};
    CHECK(a.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, ida).ok());
    CHECK(b.add_body(nw::Body{cells[0].first, cells[0].second, 1, 1}, idb).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());

    CHECK(a.remove_body(ida).ok());
    CHECK(b.remove_body(idb).ok());
    CHECK_EQ(a.state_hash(), b.state_hash());

    std::vector<std::pair<int, int>> reuse_a, reuse_b;
    CHECK(collect_free_cells(a, 1, reuse_a));
    CHECK(collect_free_cells(b, 1, reuse_b));
    CHECK_EQ(reuse_a[0], reuse_b[0]);
    const nw::BodyId ida2 = [&]() {
        nw::BodyId id{};
        CHECK(a.add_body(nw::Body{reuse_a[0].first, reuse_a[0].second, 1, 1}, id).ok());
        return id;
    }();
    const nw::BodyId idb2 = [&]() {
        nw::BodyId id{};
        CHECK(b.add_body(nw::Body{reuse_b[0].first, reuse_b[0].second, 1, 1}, id).ok());
        return id;
    }();
    CHECK_EQ(ida2.slot, idb2.slot);
    CHECK_EQ(ida2.generation, idb2.generation);
    CHECK_EQ(a.state_hash(), b.state_hash());
}
