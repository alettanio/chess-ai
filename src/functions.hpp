#pragma once

#include "winApi32.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <cstdint>

using hvec2 = glm::u16vec2;

/**
 * @brief Packs floating-point UV coordinates into two half-float values.
 * @param v UV coordinates to pack.
 * @return The packed half-float coordinates.
 */
inline hvec2 PackHalf2x16Bits(glm::vec2 v) {
    const uint32_t packed = glm::packHalf2x16(v);
    return hvec2(
        static_cast<uint16_t>(packed & 0xFFFFu),
        static_cast<uint16_t>(packed >> 16)
    );
}