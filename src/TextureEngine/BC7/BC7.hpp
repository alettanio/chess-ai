#pragma once
#include <cstdint>
#include <stddef.h>

namespace Bc7Wrapper {
    // Return the actual size of the compressed output in bytes.
    size_t CompressToBC7(const uint8_t* rgbaPixels, int width, int height, uint8_t* outBuffer);
}