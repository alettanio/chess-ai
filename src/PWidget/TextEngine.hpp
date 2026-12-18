#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include <map>
#include <cstdint>
#include <glm/glm.hpp>
#include "PWidget/Pannels.hpp"
#include "PWidgetRenderer/Types.hpp"
#include "Core/Functions.hpp"

#ifdef _WIN32
    #ifdef BUILD_PANNELS_DLL
        #define TEXT_ENGINE_API __declspec(dllexport)
    #else
        #define TEXT_ENGINE_API __declspec(dllimport)
    #endif
#else
    #define TEXT_ENGINE_API
#endif

class TEXT_ENGINE_API ITextEngine {
public:
    virtual ~ITextEngine() = default;

    virtual uint32_t uploadFontTexture(const void* pixelData, uint32_t width,
                                   uint32_t height,
                                   uint32_t existingTextureID);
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
    std::vector<uint8_t> pixels; // 1 bajt na piksel (Maska szarości/alfy R8)

    uint32_t cursorX = 2;
    uint32_t cursorY = 2;
    uint32_t rowHeight = 0;
    const uint32_t padding = 2;

    uint32_t textureID = 0xFFFFFFFFu;

    std::map<std::pair<uint32_t, uint32_t>, DynamicGlyph> glyphs;
};

TEXT_ENGINE_API  uint32_t DecodeNextUTF8(const char*& src, const char* end);

// FUNKCJA 1: Wczytuje font przez WinAPI, inicjalizuje atlas 1024x1024 (1 bajt na piksel), ładuje bazowe znaki i tworzy teksturę w Engine.
TEXT_ENGINE_API  FontAtlas LoadFontAtlas(
    ITextEngine& engine,
    const std::string& fontPath,
    const std::vector<float>& requiredSizes = { 12.0f, 16.0f, 24.0f },
    const std::vector<uint32_t>& initialChars = {}
);

// FUNKCJA 2: Sprawdza obecność znaków wg FSlateFontInfo, dorysowuje brakujące, powiększa atlas o +1024x+1024 i generuje geometrię Vertex_hud.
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

TEXT_ENGINE_API void DestroyFontAtlas(FontAtlas& atlas);

} // namespace BPP