#ifndef NEURALWORLD_HASH_H
#define NEURALWORLD_HASH_H

#include <cstddef>
#include <cstdint>

namespace nw {

inline constexpr std::uint64_t kFnv1a64OffsetBasis = 14695981039346656037ULL;
inline constexpr std::uint64_t kFnv1a64Prime = 1099511628211ULL;

class Fnv1a64 {
public:
    constexpr Fnv1a64() noexcept = default;

    void update_byte(std::uint8_t byte) noexcept {
        state_ ^= static_cast<std::uint64_t>(byte);
        state_ *= kFnv1a64Prime;
    }

    void update_bytes(const std::uint8_t* data, std::size_t size) noexcept {
        for (std::size_t i = 0; i < size; ++i) {
            update_byte(data[i]);
        }
    }

    void update_u8(std::uint8_t value) noexcept {
        update_byte(value);
    }

    void update_u16(std::uint16_t value) noexcept {
        update_byte(static_cast<std::uint8_t>(value & 0xFFU));
        update_byte(static_cast<std::uint8_t>((value >> 8) & 0xFFU));
    }

    void update_u32(std::uint32_t value) noexcept {
        for (int shift = 0; shift < 32; shift += 8) {
            update_byte(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
        }
    }

    void update_u64(std::uint64_t value) noexcept {
        for (int shift = 0; shift < 64; shift += 8) {
            update_byte(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
        }
    }

    void update_i16(std::int16_t value) noexcept {
        update_u16(static_cast<std::uint16_t>(value));
    }

    void update_bool(bool value) noexcept {
        update_byte(value ? 1U : 0U);
    }

    std::uint64_t value() const noexcept {
        return state_;
    }

private:
    std::uint64_t state_ = kFnv1a64OffsetBasis;
};

} // namespace nw

#endif // NEURALWORLD_HASH_H
