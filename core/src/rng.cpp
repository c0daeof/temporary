#include "neuralworld/rng.h"

namespace nw {
namespace {

constexpr std::uint64_t kSplitMixIncrement = 0x9E3779B97F4A7C15ULL;

std::uint64_t rotl(std::uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

} // namespace

Rng::Rng(std::uint64_t seed_value) {
    seed(seed_value);
}

std::uint64_t Rng::splitmix64_next(std::uint64_t& x) {
    x += kSplitMixIncrement;
    std::uint64_t z = x;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void Rng::seed(std::uint64_t seed_value) {
    std::uint64_t x = seed_value;
    for (std::size_t i = 0; i < kStateWords; ++i) {
        state_[i] = splitmix64_next(x);
    }
}

std::uint64_t Rng::next_u64() {
    const std::uint64_t result = rotl(state_[1] * 5ULL, 7) * 9ULL;
    const std::uint64_t t = state_[1] << 17;

    state_[2] ^= state_[0];
    state_[3] ^= state_[1];
    state_[1] ^= state_[2];
    state_[0] ^= state_[3];
    state_[2] ^= t;
    state_[3] = rotl(state_[3], 45);

    return result;
}

std::uint32_t Rng::next_u32() {
    return static_cast<std::uint32_t>(next_u64() >> 32);
}

std::uint64_t Rng::uniform_below(std::uint64_t bound) {
    if (bound == 0) {
        return 0;
    }
    // 2^64 mod bound, computed without 128-bit arithmetic.
    const std::uint64_t threshold = (0ULL - bound) % bound;
    std::uint64_t value = 0;
    do {
        value = next_u64();
    } while (value < threshold);
    return value % bound;
}

double Rng::next_double() {
    constexpr double kScale = 1.0 / 9007199254740992.0; // 2^53
    return static_cast<double>(next_u64() >> 11) * kScale;
}

} // namespace nw
