#pragma once
#include "TextureEngine/TextureLoader.hpp"
#include <cstdint>
#include <string>
#include <vector>

/** One size of a texture. Level 0 is the full size, every other one has half the size of the one before. */
struct FTextureLevel {
    uint32_t Width = 0, Height = 0;
    uint64_t Offset = 0;        ///< Position of the BC7 blocks in the file.
    uint64_t Bytes = 0;
};
/**
 * Description of a texture in a package or in an old .bc7 file.
 *
 * Packages have version 3. Every level is a chunk of its own, and Offset is the number of the chunk.
 * Version 1 is the width, the height (two 32-bit numbers) and the blocks of level 0.
 * Version 2 starts with "BC7M" and contains all levels down to 1x1, the smallest first.
 */
struct FTextureInfo {
    uint32_t Width = 0, Height = 0;
    uint32_t Version = 0;
    bool bTranslucent = false;  ///< Some pixels are not opaque. Unknown in version 1, where it is true.
    bool bNumbers = false;      ///< Made from numbers such as normals, so smaller levels are averaged as they are.
    bool bLight = false;        ///< Light without an upper limit in BC6H blocks, for example the surroundings of a scene.
    std::vector<FTextureLevel> Levels;
    bool IsComplete() const { return !Levels.empty() && Levels.back().Width == 1 && Levels.back().Height == 1; }
};

/** @brief Number of levels from the given size down to 1x1. */
BPP_TEXTURE_API uint32_t TextureLevelCount(uint32_t width, uint32_t height);
/** @brief Read the description of a texture: "Name.bppasset", "Name.bppasset:Part" or a .bc7 file. False if it is missing or damaged. */
BPP_TEXTURE_API bool ReadTextureInfo(const std::string& path, FTextureInfo& info);
/** @brief The same for a file in memory. */
BPP_TEXTURE_API bool ParseTextureInfo(const void* data, size_t bytes, uint64_t fileBytes, FTextureInfo& info);
/** @brief Read the blocks of some neighbouring levels, from the largest to the smallest one. */
BPP_TEXTURE_API bool ReadTextureLevels(const std::string& path, const FTextureInfo& info, uint32_t first, uint32_t count, std::vector<uint8_t>& blocks);

/**
 * @brief Halve an image. Colors are averaged as light and not as sRGB numbers, weighted by their opacity, so dark or
 * invisible pixels do not leave borders. Odd sizes are covered completely.
 */
BPP_TEXTURE_API std::vector<uint8_t> HalveImage(const uint8_t* rgba, uint32_t width, uint32_t height);
/**
 * @brief Compress an image and all smaller sizes of it.
 * @param firstLevel Blocks of level 0, if they exist already. They are used without a change.
 * @param parallel False in background tasks.
 * @return Contents of a version 2 file, empty on failure.
 */
BPP_TEXTURE_API std::vector<uint8_t> BuildTextureFile(const uint8_t* rgba, uint32_t width, uint32_t height, const uint8_t* firstLevel = nullptr, bool parallel = true, ETextureUse use = ETextureUse::Color);
/** @brief The same for light: three floating point numbers per pixel. */
BPP_TEXTURE_API std::vector<uint8_t> BuildLightFile(const float* rgb, uint32_t width, uint32_t height, bool parallel = true);
/** @brief Create the missing levels of a version 1 file. The result has the format of BuildTextureFile. */
BPP_TEXTURE_API std::vector<uint8_t> CompleteTextureFile(const void* data, size_t bytes, bool parallel = true);
/** @brief Add the levels of a version 2 file, made by BuildTextureFile or CompleteTextureFile, to a package. */
BPP_TEXTURE_API bool AddTextureFile(BPP::FPackageWriter& package, const std::string& name, const void* data, size_t bytes);
/** @brief Unpack BC6H blocks to three numbers per pixel. Only blocks of BuildLightFile. */
BPP_TEXTURE_API bool UnpackLight(const uint8_t* blocks, uint32_t width, uint32_t height, std::vector<float>& rgb);
/** @brief Unpack BC7 blocks to RGBA pixels. */
BPP_TEXTURE_API bool UnpackTexture(const uint8_t* blocks, uint32_t width, uint32_t height, std::vector<uint8_t>& rgba);
