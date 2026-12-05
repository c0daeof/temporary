#ifndef NEURALWORLD_RNG_H
#define NEURALWORLD_RNG_H

#include <array>
#include <cstdint>

namespace nw {

// Deterministic pseudo-random generator with explicit, saveable state.
//
// Algorithm: xoshiro256** (Blackman & Vigna), seeded through SplitMix64.
// Both algorithms are fully specified integer algorithms, so the same state
// and the same call sequence produce the same sequence on every conforming
// C++17 implementation. No <random> distributions and no system time are
// used. The generator has no hidden global state: all state lives in the
// instance and can be read and restored with state()/set_state().
class Rng {
public:
    static constexpr std::size_t kStateWords = 4;

    using State = std::array<std::uint64_t, kStateWords>;

    explicit Rng(std::uint64_t seed = 0);

    void seed(std::uint64_t seed);

    std::uint64_t next_u64();

    std::uint32_t next_u32();

    // Uniform integer in [0, bound). Unbiased (rejection sampling).
    // Returns 0 when bound == 0.
    std::uint64_t uniform_below(std::uint64_t bound);

    // Uniform floating-point value in [0, 1), using the top 53 bits.
    double next_double();

    const State& state() const { return state_; }

    // Restores a previously captured state. xoshiro256** must not be fully
    // zero, so an all-zero state is rejected and the current state is left
    // unchanged. Returns true on success, false on rejection.
    bool set_state(const State& state) {
        bool all_zero = true;
        for (std::uint64_t word : state) {
            if (word != 0) {
                all_zero = false;
                break;
            }
        }
        if (all_zero) {
            return false;
        }
        state_ = state;
        return true;
    }

    // SplitMix64 step used only for seeding. Exposed for tests and audits.
    static std::uint64_t splitmix64_next(std::uint64_t& x);

private:
    State state_{};
};

} // namespace nw

#endif // NEURALWORLD_RNG_H
