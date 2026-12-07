#include "test_framework.h"

#include <array>
#include <cstdint>

#include "neuralworld/hash.h"

TEST(fnv1a64_known_vectors) {
    nw::Fnv1a64 empty;
    CHECK_EQ(empty.value(), 0xCBF29CE484222325ULL);

    const std::array<std::uint8_t, 1> a{{static_cast<std::uint8_t>('a')}};
    nw::Fnv1a64 a_hash;
    a_hash.update_bytes(a.data(), a.size());
    CHECK_EQ(a_hash.value(), 0xAF63DC4C8601EC8CULL);

    const std::array<std::uint8_t, 6> foobar{{
        static_cast<std::uint8_t>('f'), static_cast<std::uint8_t>('o'),
        static_cast<std::uint8_t>('o'), static_cast<std::uint8_t>('b'),
        static_cast<std::uint8_t>('a'), static_cast<std::uint8_t>('r'),
    }};
    nw::Fnv1a64 foobar_hash;
    foobar_hash.update_bytes(foobar.data(), foobar.size());
    CHECK_EQ(foobar_hash.value(), 0x85944171F73967E8ULL);
}

TEST(fnv1a64_streaming_matches_block) {
    const std::array<std::uint8_t, 6> bytes{{
        static_cast<std::uint8_t>('f'), static_cast<std::uint8_t>('o'),
        static_cast<std::uint8_t>('o'), static_cast<std::uint8_t>('b'),
        static_cast<std::uint8_t>('a'), static_cast<std::uint8_t>('r'),
    }};
    nw::Fnv1a64 block;
    block.update_bytes(bytes.data(), bytes.size());

    nw::Fnv1a64 stream;
    for (const std::uint8_t byte : bytes) {
        stream.update_byte(byte);
    }
    CHECK_EQ(block.value(), stream.value());
}

TEST(fnv1a64_integer_encoding_is_little_endian) {
    nw::Fnv1a64 value16;
    value16.update_u16(0x1234U);
    nw::Fnv1a64 bytes16;
    const std::array<std::uint8_t, 2> expected16{{0x34U, 0x12U}};
    bytes16.update_bytes(expected16.data(), expected16.size());
    CHECK_EQ(value16.value(), bytes16.value());

    nw::Fnv1a64 value32;
    value32.update_u32(0x01020304U);
    nw::Fnv1a64 bytes32;
    const std::array<std::uint8_t, 4> expected32{{0x04U, 0x03U, 0x02U,
                                                  0x01U}};
    bytes32.update_bytes(expected32.data(), expected32.size());
    CHECK_EQ(value32.value(), bytes32.value());

    nw::Fnv1a64 value64;
    value64.update_u64(0x0102030405060708ULL);
    nw::Fnv1a64 bytes64;
    const std::array<std::uint8_t, 8> expected64{{0x08U, 0x07U, 0x06U, 0x05U,
                                                   0x04U, 0x03U, 0x02U,
                                                   0x01U}};
    bytes64.update_bytes(expected64.data(), expected64.size());
    CHECK_EQ(value64.value(), bytes64.value());

    nw::Fnv1a64 signed_value;
    signed_value.update_i16(-1);
    nw::Fnv1a64 signed_bytes;
    const std::array<std::uint8_t, 2> expected_signed{{0xFFU, 0xFFU}};
    signed_bytes.update_bytes(expected_signed.data(), expected_signed.size());
    CHECK_EQ(signed_value.value(), signed_bytes.value());
}
