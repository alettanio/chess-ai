#pragma once
#include <cstdint>
#include <stddef.h>

namespace Bc7Wrapper {
    // Return the actual size of the compressed output in bytes. Incomplete blocks at the edges repeat the last pixels.
    // Background work passes false for parallel, so loops of the main thread do not wait for it.
    size_t CompressToBC7(const uint8_t* rgbaPixels, int width, int height, uint8_t* outBuffer, bool parallel = true);
    // Unpack all blocks to RGBA pixels. False if a block is damaged.
    bool DecompressBC7(const uint8_t* blocks, int width, int height, uint8_t* rgbaPixels, bool parallel = true);
}
