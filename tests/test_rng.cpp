#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neuralworld/rng.h"

namespace {

using nw::Rng;

std::array<std::uint64_t, 5> take_five(Rng& rng) {
    std::array<std::uint64_t, 5> values{};
    for (std::size_t i = 0; i < values.size(); ++i) {
        values[i] = rng.next_u64();
    }
    return values;
}

} // namespace

// Known-answer vectors generated independently from the published
// xoshiro256** / SplitMix64 algorithms. They pin behaviour across compilers
// and standard libraries: any conforming C++17 build must produce them.
TEST(rng_known_answer_seed_zero) {
    Rng rng(0);
    const std::array<std::uint64_t, 5> expected{
        0x99EC5F36CB75F2B4ULL,
        0xBF6E1F784956452AULL,
        0x1A5F849D4933E6E0ULL,
        0x6AA594F1262D2D2CULL,
        0xBBA5AD4A1F842E59ULL,
    };
    CHECK_EQ(take_five(rng), expected);
}

TEST(rng_known_answer_seed_42) {
    Rng rng(42);
    const std::array<std::uint64_t, 5> expected{
        0x15780B2E0C2EC716ULL,
        0x6104D9866D113A7EULL,
        0xAE17533239E499A1ULL,
        0xECB8AD4703B360A1ULL,
        0xFDE6DC7FE2EC5E64ULL,
    };
    CHECK_EQ(take_five(rng), expected);
}

TEST(rng_known_answer_seed_max) {
    Rng rng(UINT64_MAX);
    const std::array<std::uint64_t, 5> expected{
        0x8F5520D52A7EAD08ULL,
        0xC476A018CAA1802DULL,
        0x81DE31C0D260469EULL,
        0xBF658D7E065F3C2FULL,
        0x913593FDA1BCA32AULL,
    };
    CHECK_EQ(take_five(rng), expected);
}

TEST(rng_same_seed_same_sequence) {
    Rng first(123456789);
    Rng second(123456789);
    CHECK_EQ(take_five(first), take_five(second));
}

TEST(rng_different_seed_differs) {
    Rng first(1);
    Rng second(2);
    CHECK_NE(take_five(first), take_five(second));
}

TEST(rng_instances_do_not_share_state) {
    Rng reference(0xA5A5A5A5ULL);
    const std::array<std::uint64_t, 5> expected = take_five(reference);

    Rng a(0xA5A5A5A5ULL);
    Rng b(0xA5A5A5A5ULL);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const std::uint64_t va = a.next_u64();
        const std::uint64_t vb = b.next_u64();
        CHECK_EQ(va, expected[i]);
        CHECK_EQ(vb, expected[i]);
    }
}

TEST(rng_state_round_trip_continues_sequence) {
    Rng rng(777);
    for (int i = 0; i < 10; ++i) {
        (void)rng.next_u64();
    }
    const Rng::State saved = rng.state();
    const std::array<std::uint64_t, 8> expected = [&]() {
        std::array<std::uint64_t, 8> values{};
        for (std::size_t i = 0; i < values.size(); ++i) {
            values[i] = rng.next_u64();
        }
        return values;
    }();

    Rng restored;
    CHECK(restored.set_state(saved));
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK_EQ(restored.next_u64(), expected[i]);
    }
}

TEST(rng_zero_state_is_rejected) {
    Rng rng(20240605);
    const Rng::State zero{};
    CHECK(!rng.set_state(zero));
}

TEST(rng_rejected_state_leaves_current_state_unchanged) {
    Rng rng(13579);
    for (int i = 0; i < 10; ++i) {
        (void)rng.next_u64();
    }
    const Rng::State before = rng.state();

    Rng reference;
    CHECK(reference.set_state(before));
    const std::array<std::uint64_t, 8> expected = [&]() {
        std::array<std::uint64_t, 8> values{};
        for (std::size_t i = 0; i < values.size(); ++i) {
            values[i] = reference.next_u64();
        }
        return values;
    }();

    const Rng::State zero{};
    CHECK(!rng.set_state(zero));
    CHECK_EQ(rng.state(), before);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK_EQ(rng.next_u64(), expected[i]);
    }
}

TEST(rng_valid_state_restores_any_nonzero_state) {
    const std::array<Rng::State, 2> states{
        Rng::State{1, 0, 0, 0},
        Rng::State{0, 0, 0, 1},
    };
    for (const Rng::State& state : states) {
        Rng first;
        Rng second;
        CHECK(first.set_state(state));
        CHECK(second.set_state(state));
        CHECK_EQ(first.state(), state);
        for (int i = 0; i < 8; ++i) {
            CHECK_EQ(first.next_u64(), second.next_u64());
        }
    }
}

TEST(rng_uniform_below_stays_in_range) {
    Rng rng(2024);
    for (int i = 0; i < 5000; ++i) {
        const std::uint64_t value = rng.uniform_below(10);
        CHECK(value < 10);
    }
    CHECK_EQ(rng.uniform_below(0), 0);
    CHECK_EQ(rng.uniform_below(1), 0);
}

TEST(rng_u32_is_high_half_of_u64) {
    Rng full(999);
    Rng half(999);
    for (int i = 0; i < 16; ++i) {
        const std::uint64_t value = full.next_u64();
        CHECK_EQ(half.next_u32(), static_cast<std::uint32_t>(value >> 32));
    }
}

TEST(rng_double_in_unit_interval) {
    Rng rng(31415);
    for (int i = 0; i < 5000; ++i) {
        const double value = rng.next_double();
        CHECK(value >= 0.0);
        CHECK(value < 1.0);
    }
}
