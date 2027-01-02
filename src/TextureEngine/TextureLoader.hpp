#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Select the appropriate import/export annotation for this DLL build.
#ifdef BPP_TEXTURE_API_EXPORTS
    #define BPP_TEXTURE_API __declspec(dllexport)
#else
    #define BPP_TEXTURE_API __declspec(dllimport)
#endif

namespace BPP { class FPackageWriter; }

/** Pixels with 8 bits for red, green, blue and opacity, from the top left. */
struct FImage {
    uint32_t Width = 0, Height = 0;
    std::vector<uint8_t> Pixels;
    bool IsValid() const { return Width && Height && Pixels.size() == size_t(Width) * Height * 4; }
};
/** What the pixels of a picture mean. */
enum class ETextureUse : uint8_t {
    Color,      ///< As the eye sees it. Smaller levels are averaged as light.
    Numbers,    ///< Roughness, metal, height and others. Averaged as they are.
    Normal      ///< Directions. They keep their length in smaller levels.
};
/** Light without an upper limit, three numbers per pixel. */
struct FLightImage {
    uint32_t Width = 0, Height = 0;
    std::vector<float> Pixels;
    bool IsValid() const { return Width && Height && Pixels.size() == size_t(Width) * Height * 3; }
};
/** @brief Read a .hdr file without cutting off its bright places. */
BPP_TEXTURE_API bool LoadLightFile(const std::string& path, FLightImage& image, std::string* error = nullptr);
/** @brief Compress light with all smaller sizes and add it to a package. */
BPP_TEXTURE_API bool AddLightTexture(BPP::FPackageWriter& package, const std::string& name, const FLightImage& image);
/** @brief Unpack a PNG, JPG, BMP, TGA, GIF, PSD or HDR file that is in memory. */
BPP_TEXTURE_API bool DecodeImage(const void* data, size_t bytes, FImage& image, std::string* error = nullptr);
/** @brief The same for a file. The path is UTF-8. */
BPP_TEXTURE_API bool LoadImageFile(const std::string& path, FImage& image, std::string* error = nullptr);
/** @brief Numbers of a picture with one channel, for example heights. Pictures with 8 bits are widened. */
struct FGrayImage { uint32_t Width = 0, Height = 0; std::vector<uint16_t> Values; };
BPP_TEXTURE_API bool LoadGrayFile(const std::string& path, FGrayImage& image, std::string* error = nullptr);
/** @brief PNG with 16 bits. */
BPP_TEXTURE_API std::vector<uint8_t> EncodeGrayPng(const FGrayImage& image);
/** @brief Pack an image without losses. */
BPP_TEXTURE_API std::vector<uint8_t> EncodePng(const FImage& image);
/** @brief Compress an image with all smaller sizes and add it to a package. Sides grow to multiples of four. */
BPP_TEXTURE_API bool AddTexture(BPP::FPackageWriter& package, const std::string& name, const FImage& image, bool parallel = true, ETextureUse use = ETextureUse::Color);
/** @brief Unpack a texture of a package or of an old .bc7 file. */
BPP_TEXTURE_API bool LoadTextureImage(const std::string& path, FImage& image);
