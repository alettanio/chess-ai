#include "TextureEngine/TextureLoader.hpp"
#include "Core/winApi32.hpp"
#include "TextureEngine/BC7/BC7.hpp"
#include "Core/Logger.hpp"

// =========================================================================
#define STBI_MALLOC(sz)           nwx::NwxAlocateHeapSTB(sz)
#define STBI_REALLOC(p,newsz)     nwx::NwxReAllocHeap(p, newsz)
#define STBI_FREE(p)              nwx::NwxFreeHeap(p)

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

BPP_TEXTURE_API bool ConvertAndSaveTextureBC7(const std::string& inputPath, const std::string& outputFolder) {
    std::string fileData = nwx::NwxReadFile(inputPath);
    if (fileData.empty()) {
        LOG_ERR("Nie udalo sie odczytac pliku (jest pusty lub nie istnieje): " + inputPath);
        return false;
    }

    int width = 0, height = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(fileData.data()), 
        static_cast<int>(fileData.size()), 
        &width, &height, &channels, STBI_rgb_alpha 
    );

    if (!pixels) {
        std::string reason = stbi_failure_reason() ? stbi_failure_reason() : "Nieznany blad STB";
        LOG_ERR("stb_image nie mogl zdekodowac pliku: " + inputPath + " | Powod: " + reason);
        return false;
    }

    // BC7 encodes 4x4 blocks, so round each dimension up to a multiple of four.
    int paddedWidth = (width + 3) & ~3;
    int paddedHeight = (height + 3) & ~3;

    stbi_uc* finalPixels = pixels;
    bool needsFreePadded = false;

    // Pad non-multiple dimensions by extending the image's edge pixels.
    if (width != paddedWidth || height != paddedHeight) {
        WinResult res;
        finalPixels = static_cast<stbi_uc*>(nwx::NwxAlocateHeap(paddedWidth * paddedHeight * 4, res));
        if (!finalPixels) {
            LOG_ERR("Blad alokacji pamieci dla paddingu BC7!");
            stbi_image_free(pixels);
            return false;
        }
        needsFreePadded = true;

        // Copy each source row, then extend its final pixel to the padded width.
        for (int y = 0; y < height; ++y) {
            memcpy(finalPixels + (y * paddedWidth * 4), pixels + (y * width * 4), width * 4);
            
            // Fill the padded columns with the last pixel in this row.
            uint32_t lastPixel = reinterpret_cast<uint32_t*>(pixels + (y * width + (width - 1)) * 4)[0];
            for (int x = width; x < paddedWidth; ++x) {
                reinterpret_cast<uint32_t*>(finalPixels + (y * paddedWidth + x) * 4)[0] = lastPixel;
            }
        }
        // Fill the padded rows by duplicating the final source row.
        for (int y = height; y < paddedHeight; ++y) {
            memcpy(finalPixels + (y * paddedWidth * 4), finalPixels + ((height - 1) * paddedWidth * 4), paddedWidth * 4);
        }
    }

    size_t compressedSize = (paddedWidth / 4) * (paddedHeight / 4) * 16;
    size_t totalFileSize = sizeof(int) * 2 + compressedSize; 
    
    WinResult res;
    uint8_t* outBuffer = static_cast<uint8_t*>(nwx::NwxAlocateHeap(totalFileSize, res));
    if (!outBuffer) {
        LOG_ERR("Blad alokacji WinAPI dla pliku BC7!");
        if (needsFreePadded) nwx::NwxFreeHeap(finalPixels);
        stbi_image_free(pixels);
        return false;
    }

    // Store the padded dimensions in the file header used by the GPU loader.
    memcpy(outBuffer, &paddedWidth, sizeof(int));
    memcpy(outBuffer + sizeof(int), &paddedHeight, sizeof(int));

    Bc7Wrapper::CompressToBC7(finalPixels, paddedWidth, paddedHeight, outBuffer + sizeof(int) * 2);

    if (needsFreePadded) nwx::NwxFreeHeap(finalPixels);
    stbi_image_free(pixels);

    std::string filename = inputPath.substr(inputPath.find_last_of("/\\") + 1);
    size_t lastDot = filename.find_last_of('.');
    if (lastDot != std::string::npos) filename = filename.substr(0, lastDot);
    
    std::string outPath = outputFolder + "\\" + filename + ".bc7";
    
    bool success = nwx::NwxWriteFile(outPath, outBuffer, totalFileSize);
    if (success) {
        LOG_OUT(std::string("Skonwertowano i zapisano teksture BC7 do: " + outPath).c_str(), true);
    } else {
        LOG_ERR("Blad zapisu pliku BC7 na dysk: " + outPath);
    }

    nwx::NwxFreeHeap(outBuffer);
    return success;
}