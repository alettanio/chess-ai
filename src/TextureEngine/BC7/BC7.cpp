#include "TextureEngine/BC7/BC7.hpp"
#include "bc7enc.h" 

namespace Bc7Wrapper {
    bool isInit = false;

    size_t CompressToBC7(const uint8_t* rgbaPixels, int width, int height, uint8_t* outBuffer) {
        if (!isInit) {
            bc7enc_compress_block_init();
            isInit = true;
        }

        bc7enc_compress_block_params params;
        bc7enc_compress_block_params_init(&params);

        // BC7 encodes pixels in fixed 4x4 blocks.
        int blocksX = width / 4;
        int blocksY = height / 4;
        size_t outOffset = 0;

        uint32_t block[16]; // Temporary 4x4 RGBA block (64 bytes).

        for (int by = 0; by < blocksY; ++by) {
            for (int bx = 0; bx < blocksX; ++bx) {
                
                // Gather one 4x4 block from the source image.
                for (int y = 0; y < 4; ++y) {
                    for (int x = 0; x < 4; ++x) {
                        int px = bx * 4 + x;
                        int py = by * 4 + y;
                        int srcIdx = (py * width + px) * 4;

                        uint8_t r = rgbaPixels[srcIdx];
                        uint8_t g = rgbaPixels[srcIdx + 1];
                        uint8_t b = rgbaPixels[srcIdx + 2];
                        uint8_t a = rgbaPixels[srcIdx + 3];

                        // bc7enc expects each 32-bit pixel in byte-ordered RGBA form.
                        block[y * 4 + x] = (a << 24) | (b << 16) | (g << 8) | r;
                    }
                }

                // Compress the block directly into the output buffer.
                bc7enc_compress_block(outBuffer + outOffset, block, &params);
                
                outOffset += 16; // Every BC7-compressed block occupies 16 bytes.
            }
        }

        return outOffset; // Return the total number of bytes written.
    }
}