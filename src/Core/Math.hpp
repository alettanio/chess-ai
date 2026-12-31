#pragma once

#include <cstring>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>

// Packed half-float UV coordinates shared by world and HUD geometry.
using hvec2 = glm::u16vec2;

inline hvec2 PackHalf2x16Bits(glm::vec2 value) {
    const uint32_t packed = glm::packHalf2x16(value);
    return hvec2(
        static_cast<uint16_t>(packed & 0xFFFFu),
        static_cast<uint16_t>(packed >> 16)
    );
}
inline glm::vec2 UnpackHalf2x16Bits(hvec2 value) {
    uint32_t bits;
    static_assert(sizeof bits == sizeof value);
    std::memcpy(&bits, &value, sizeof bits);
    return glm::unpackHalf2x16(bits);
}
