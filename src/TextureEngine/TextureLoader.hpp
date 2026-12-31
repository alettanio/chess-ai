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
/** @brief Unpack a PNG, JPG, BMP, TGA, GIF, PSD or HDR file that is in memory. */
BPP_TEXTURE_API bool DecodeImage(const void* data, size_t bytes, FImage& image, std::string* error = nullptr);
/** @brief The same for a file. The path is UTF-8. */
BPP_TEXTURE_API bool LoadImageFile(const std::string& path, FImage& image, std::string* error = nullptr);
/** @brief Pack an image without losses. */
BPP_TEXTURE_API std::vector<uint8_t> EncodePng(const FImage& image);
/** @brief Compress an image with all smaller sizes and add it to a package. Sides grow to multiples of four. */
BPP_TEXTURE_API bool AddTexture(BPP::FPackageWriter& package, const std::string& name, const FImage& image, bool parallel = true);
/** @brief Unpack a texture of a package or of an old .bc7 file. */
BPP_TEXTURE_API bool LoadTextureImage(const std::string& path, FImage& image);
