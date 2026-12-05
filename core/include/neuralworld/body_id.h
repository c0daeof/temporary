#ifndef NEURALWORLD_BODY_ID_H
#define NEURALWORLD_BODY_ID_H

#include <cstdint>

namespace nw {

// Stable physical-body handle. A slot may be reused after removal, but the
// generation changes so old handles can never address the new body.
// Declared separately from World so biological types can hold a BodyId value
// without depending on World.
struct BodyId {
    static constexpr std::uint32_t kInvalidSlot = 0xFFFFFFFFu;

    std::uint32_t slot = kInvalidSlot;
    std::uint32_t generation = 0;

    bool is_valid() const { return slot != kInvalidSlot; }
};

} // namespace nw

#endif // NEURALWORLD_BODY_ID_H
