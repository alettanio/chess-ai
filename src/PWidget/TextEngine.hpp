#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>
#include <glm/glm.hpp>
#include "PWidget/Pannels.hpp"
#include "Slate/Types.hpp"
#include "Core/Core.h"

#ifdef _WIN32
    #ifdef BUILD_PANNELS_DLL
        #define TEXT_ENGINE_API __declspec(dllexport)
    #else
        #define TEXT_ENGINE_API __declspec(dllimport)
    #endif
#else
    #define TEXT_ENGINE_API
#endif

// This is an interface, not a DLL-exported class. Exporting/importing the
// class also imports its vtable, which can prevent the editor from loading
// when the interface has no out-of-line key function.
class ITextEngine {
public:
    virtual ~ITextEngine() = default;

    virtual uint32_t uploadFontTexture(const void* pixelData, uint32_t width,
                                       uint32_t height,
                                       uint32_t existingTextureID) {
        (void)pixelData;
        (void)width;
        (void)height;
        (void)existingTextureID;
        return UINT32_MAX;
    }
};

namespace BPP {

struct DynamicGlyph {
    uint32_t codepoint = 0;
    float fontSize = 0.0f;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float xoffset = 0.0f;
    float yoffset = 0.0f;
    float xadvance = 0.0f;
    float u0 = 0.0f, v0 = 0.0f;
    float u1 = 0.0f, v1 = 0.0f;
};

struct FontAtlas {
    std::string fontPath;
    std::string fontRawData;
    HANDLE fontMemResource = NULL;

    uint32_t width = 1024;
    uint32_t height = 1024;
    std::vector<uint8_t> pixels; // One byte per pixel: an R8 grayscale/alpha mask.

    uint32_t cursorX = 2;
    uint32_t cursorY = 2;
    uint32_t rowHeight = 0;
    uint32_t padding = 2;

    uint32_t textureID = 0xFFFFFFFFu;

    struct KeyHash {
        size_t operator()(const std::pair<uint32_t, uint32_t>& key) const { return (size_t(key.second) << 21 ^ key.first) * 0x9E3779B97F4A7C15ull >> 7; }
    };
    /** Character and size (in tenths of a pixel) of every rasterized glyph. */
    std::unordered_map<std::pair<uint32_t, uint32_t>, DynamicGlyph, KeyHash> glyphs;
    // Keep the optional GDI family at the end to preserve existing field offsets.
    std::wstring fontFamily;
};

TEXT_ENGINE_API  uint32_t DecodeNextUTF8(const char*& src, const char* end);

// Loads a font through WinAPI, initializes a 1024x1024 atlas, rasterizes basic glyphs, and uploads the texture to Engine.
TEXT_ENGINE_API  FontAtlas LoadFontAtlas(
    ITextEngine& engine,
    const std::string& fontPath,
    const std::vector<float>& requiredSizes = { 12.0f, 16.0f, 24.0f },
    const std::vector<uint32_t>& initialChars = {}
);

/** Loads a font atlas and selects a specific family for GDI rasterization. */
TEXT_ENGINE_API  FontAtlas LoadFontAtlasWithFamily(
    ITextEngine& engine,
    const std::string& fontPath,
    const std::vector<float>& requiredSizes,
    const std::vector<uint32_t>& initialChars,
    const std::wstring& fontFamily
);

// Finds missing glyphs for FSlateFontInfo, rasterizes them, grows the atlas, and generates Vertex_hud geometry.
TEXT_ENGINE_API void ProcessTextAndGenerateHUD(
    ITextEngine& engine,
    FontAtlas& atlas,
    const std::string& textUtf8,
    const FSlateFontInfo& fontInfo,
    glm::vec2 pos,
    glm::vec4 color,
    std::vector<Vertex_hud>& outVertices,
    std::vector<uint16_t>& outIndices
);

/** @brief Width of the longest line in pixels, using the same advances as ProcessTextAndGenerateHUD. */
TEXT_ENGINE_API float MeasureAtlasText(ITextEngine& engine, FontAtlas& atlas, const char* text, size_t length, const FSlateFontInfo& font);

TEXT_ENGINE_API void DestroyFontAtlas(FontAtlas& atlas);

} // namespace BPP