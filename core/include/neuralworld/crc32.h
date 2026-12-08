#ifndef NEURALWORLD_CRC32_H
#define NEURALWORLD_CRC32_H

#include <cstddef>
#include <cstdint>

namespace nw {

class Crc32IsoHdlc {
public:
    constexpr Crc32IsoHdlc() noexcept = default;

    void update_byte(std::uint8_t byte) noexcept {
        state_ ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            state_ = (state_ & 1U) != 0U
                         ? (state_ >> 1) ^ 0xEDB88320U
                         : state_ >> 1;
        }
    }

    void update_bytes(const std::uint8_t* data, std::size_t size) noexcept {
        for (std::size_t i = 0; i < size; ++i) {
            update_byte(data[i]);
        }
    }

    std::uint32_t value() const noexcept {
        return state_ ^ 0xFFFFFFFFU;
    }

private:
    std::uint32_t state_ = 0xFFFFFFFFU;
};

} // namespace nw

#endif // NEURALWORLD_CRC32_H
