#include "TextureEngine/BC7/BC7.hpp"
#include "Core/Core.h"
#include "bc7enc.h" 
#include <algorithm>
#include <atomic>

namespace Bc7Wrapper {


    size_t CompressToBC7(const uint8_t* rgbaPixels, int width, int height, uint8_t* outBuffer, bool parallel) {
        static const bool initialized=[](){bc7enc_compress_block_init();return true;}();
        (void)initialized;

        bc7enc_compress_block_params params;
        bc7enc_compress_block_params_init(&params);

        // BC7 encodes pixels in fixed 4x4 blocks.
        int blocksX = (width + 3) / 4;
        int blocksY = (height + 3) / 4;
        const auto row=[&](unsigned by){
        size_t outOffset=size_t(by)*blocksX*16;

        uint32_t block[16]; // Temporary 4x4 RGBA block (64 bytes).


            for (int bx = 0; bx < blocksX; ++bx) {
                
                // Gather one 4x4 block from the source image.
                for (int y = 0; y < 4; ++y) {
                    for (int x = 0; x < 4; ++x) {
                        int px = std::min(bx * 4 + x, width - 1);
                        int py = std::min(int(by) * 4 + y, height - 1);
                        size_t srcIdx = (size_t(py) * width + px) * 4;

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
        };
        if(parallel)NwxFor(unsigned(blocksY),row);
        else for(int by=0;by<blocksY;++by)row(unsigned(by));

        return size_t(blocksX)*blocksY*16; // Return the total number of bytes written.
    }

    bool DecompressBC7(const uint8_t* blocks, int width, int height, uint8_t* rgbaPixels, bool parallel) {
        const int blocksX = (width + 3) / 4, blocksY = (height + 3) / 4;
        std::atomic<bool> valid{true};
        const auto row=[&](unsigned by){
            uint32_t pixels[16];
            for (int bx = 0; bx < blocksX; ++bx) {
                if (!bc7enc_decompress_block(pixels, blocks + (size_t(by) * blocksX + bx) * 16)) valid = false;
                const int columns = std::min(4, width - bx * 4), rows = std::min(4, height - int(by) * 4);
                for (int y = 0; y < rows; ++y) memcpy(rgbaPixels + ((size_t(by) * 4 + y) * width + bx * 4) * 4, pixels + y * 4, size_t(columns) * 4);
            }
        };
        if(parallel)NwxFor(unsigned(blocksY),row);
        else for(int by=0;by<blocksY;++by)row(unsigned(by));
        return valid;
    }
}