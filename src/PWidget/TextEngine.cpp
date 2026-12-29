#include "PWidget/TextEngine.hpp"
#include "Core/Core.h"
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <cstring>
#include <limits>
#include <cwchar>

namespace BPP {

uint32_t DecodeNextUTF8(const char*& src, const char* end) {
    if (src >= end) return 0;
    uint8_t lead = static_cast<uint8_t>(*src++);
    if (lead < 0x80) return lead;

    uint32_t cp = 0;
    int extra = 0;
    if ((lead & 0xE0) == 0xC0) { cp = lead & 0x1F; extra = 1; }
    else if ((lead & 0xF0) == 0xE0) { cp = lead & 0x0F; extra = 2; }
    else if ((lead & 0xF8) == 0xF0) { cp = lead & 0x07; extra = 3; }
    else return 0xFFFD;

    for (int i = 0; i < extra; ++i) {
        if (src >= end) return 0xFFFD;
        uint8_t next = static_cast<uint8_t>(*src++);
        if ((next & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (next & 0x3F);
    }
    return cp;
}

/** Bold letters are separate glyphs of the same atlas. */
static inline uint32_t MakeSizeKey(float fontSize, bool bold = false) {
    return static_cast<uint32_t>(fontSize * 10.0f) | (bold ? 0x80000000u : 0u);
}

static HFONT CreateAtlasFont(const FontAtlas& atlas, float fontSize, bool bold = false) {
    LOGFONTW lf{};
    lf.lfHeight = -static_cast<int>(fontSize);
    lf.lfWeight = bold ? FW_SEMIBOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = ANTIALIASED_QUALITY;
    if (!atlas.fontFamily.empty()) {
        std::wcsncpy(lf.lfFaceName, atlas.fontFamily.c_str(), LF_FACESIZE - 1);
    }
    return CreateFontIndirectW(&lf);
}

static void ExpandAtlas1Byte(FontAtlas& atlas) {
    uint32_t oldWidth = atlas.width;
    uint32_t oldHeight = atlas.height;
    uint32_t newWidth = oldWidth + 1024;
    uint32_t newHeight = oldHeight + 1024;

    std::vector<uint8_t> newPixels(newWidth * newHeight, 0x00);

    for (uint32_t y = 0; y < oldHeight; ++y) {
        memcpy(&newPixels[y * newWidth], &atlas.pixels[y * oldWidth], oldWidth);
    }

    atlas.pixels = std::move(newPixels);
    atlas.width = newWidth;
    atlas.height = newHeight;

    for (auto& [key, g] : atlas.glyphs) {
        g.u0 = g.x / static_cast<float>(newWidth);
        g.v0 = g.y / static_cast<float>(newHeight);
        g.u1 = (g.x + g.width) / static_cast<float>(newWidth);
        g.v1 = (g.y + g.height) / static_cast<float>(newHeight);
    }

    LOG_OUT("Atlas fontu powiekszony do: " + std::to_string(newWidth) + "x" + std::to_string(newHeight), true);
}

static bool RasterizeGlyphToAtlas(FontAtlas& atlas, HDC hdc, uint32_t codepoint, float fontSize, bool bold = false) {
    uint32_t sizeKey = MakeSizeKey(fontSize, bold);
    if (atlas.glyphs.find({ codepoint, sizeKey }) != atlas.glyphs.end()) {
        return true;
    }
    if (!hdc) return false;

    GLYPHMETRICS gm{};
    MAT2 mat = { {0,1}, {0,0}, {0,0}, {0,1} };

    DWORD bufSize = GetGlyphOutlineW(hdc, codepoint, GGO_GRAY8_BITMAP, &gm, 0, NULL, &mat);
    // Whitespace can have no bitmap even when GDI reports nonzero black-box
    // metrics. Cache only its advance instead of indexing a zero-sized buffer.
    if (bufSize == GDI_ERROR || bufSize == 0) {
        if (GetGlyphOutlineW(hdc, codepoint, GGO_METRICS, &gm, 0, NULL, &mat) != GDI_ERROR) {
            DynamicGlyph g{};
            g.codepoint = codepoint;
            g.fontSize = fontSize;
            g.xadvance = static_cast<float>(gm.gmCellIncX);
            atlas.glyphs[{ codepoint, sizeKey }] = g;
            return true;
        }
        return false;
    }

    std::vector<uint8_t> grayBuffer(bufSize, 0);
    const DWORD outlineResult = GetGlyphOutlineW(
        hdc, codepoint, GGO_GRAY8_BITMAP, &gm, bufSize, grayBuffer.data(), &mat);
    if (outlineResult == GDI_ERROR || outlineResult == 0) return false;

    uint32_t glyphW = gm.gmBlackBoxX;
    uint32_t glyphH = gm.gmBlackBoxY;
    const size_t pitch = (static_cast<size_t>(glyphW) + 3) & ~static_cast<size_t>(3);
    const size_t requiredSize = static_cast<size_t>(glyphH) * pitch;
    if (requiredSize > grayBuffer.size()) return false;
    if (glyphW > atlas.width - atlas.padding) return false;

    if (atlas.cursorX + glyphW + atlas.padding >= atlas.width) {
        atlas.cursorX = atlas.padding;
        atlas.cursorY += atlas.rowHeight + atlas.padding;
        atlas.rowHeight = 0;
    }

    while (atlas.cursorY + glyphH + atlas.padding >= atlas.height) {
        ExpandAtlas1Byte(atlas);
    }

    uint32_t destX = atlas.cursorX;
    uint32_t destY = atlas.cursorY;
    if (glyphW > atlas.width || glyphH > atlas.height ||
        destX > atlas.width - glyphW || destY > atlas.height - glyphH) return false;

    for (uint32_t y = 0; y < glyphH; ++y) {
        for (uint32_t x = 0; x < glyphW; ++x) {
            uint8_t val64 = grayBuffer[y * pitch + x];
            uint8_t mask = static_cast<uint8_t>(std::min(255, (val64 * 255) / 64));
            atlas.pixels[(destY + y) * atlas.width + (destX + x)] = mask;
        }
    }

    DynamicGlyph g{};
    g.codepoint = codepoint;
    g.fontSize = fontSize;
    g.x = static_cast<float>(destX);
    g.y = static_cast<float>(destY);
    g.width = static_cast<float>(glyphW);
    g.height = static_cast<float>(glyphH);
    g.xoffset = static_cast<float>(gm.gmptGlyphOrigin.x);
    g.yoffset = static_cast<float>(-gm.gmptGlyphOrigin.y);
    g.xadvance = static_cast<float>(gm.gmCellIncX);

    g.u0 = g.x / static_cast<float>(atlas.width);
    g.v0 = g.y / static_cast<float>(atlas.height);
    g.u1 = (g.x + g.width) / static_cast<float>(atlas.width);
    g.v1 = (g.y + g.height) / static_cast<float>(atlas.height);

    atlas.glyphs[{ codepoint, sizeKey }] = g;

    atlas.cursorX += glyphW + atlas.padding;
    atlas.rowHeight = std::max(atlas.rowHeight, glyphH);

    return true;
}

// Load the font atlas and upload it to the engine.
FontAtlas LoadFontAtlasWithFamily(
    ITextEngine& engine,
    const std::string& fontPath,
    const std::vector<float>& requiredSizes,
    const std::vector<uint32_t>& initialChars,
    const std::wstring& fontFamily)
{
    FontAtlas atlas{};
    atlas.fontPath = fontPath;
    atlas.fontFamily = fontFamily;
    atlas.width = 1024;
    atlas.height = 1024;
    atlas.pixels.resize(atlas.width * atlas.height, 0x00);

    atlas.fontRawData = NwxReadFile(fontPath);
    if (atlas.fontRawData.empty()) {
        LOG_WARN("Nie udalo sie wczytac pliku fontu: " + fontPath, true);
        return atlas;
    }

    DWORD numFonts = 0;
    atlas.fontMemResource = AddFontMemResourceEx(
        (void*)atlas.fontRawData.data(),
        static_cast<DWORD>(atlas.fontRawData.size()),
        nullptr,
        &numFonts
    );

    if (!atlas.fontMemResource) {
        LOG_WARN("AddFontMemResourceEx nie powiodlo sie dla fontu: " + fontPath, true);
        return atlas;
    }

    std::vector<uint32_t> charsToLoad = initialChars;
    if (charsToLoad.empty()) {
        for (uint32_t c = 'a'; c <= 'z'; ++c) charsToLoad.push_back(c);
        for (uint32_t c = 'A'; c <= 'Z'; ++c) charsToLoad.push_back(c);
        for (uint32_t c = '0'; c <= '9'; ++c) charsToLoad.push_back(c);
        const char* punct = " .,!?:;-+*=/\\()[]{}<>\"'_#@$%^&|~`";
        while (*punct) charsToLoad.push_back(static_cast<uint8_t>(*punct++));
        const uint32_t plChars[] = {
            0x0105, 0x0104, 0x0107, 0x0106, 0x0119, 0x0118, 0x0142, 0x0141,
            0x0144, 0x0143, 0x00F3, 0x00D3, 0x015B, 0x015A, 0x017A, 0x0179,
            0x017C, 0x017B
        };
        for (uint32_t pl : plChars) charsToLoad.push_back(pl);
    }

    std::vector<float> sizes = requiredSizes;
    if (sizes.empty()) sizes = { 12.0f, 16.0f, 24.0f };

    HDC hdc = CreateCompatibleDC(NULL);
    if (!hdc) {
        LOG_WARN("Nie udalo sie utworzyc kontekstu GDI dla fontu: " + fontPath, true);
        if (atlas.fontMemResource) {
            RemoveFontMemResourceEx(atlas.fontMemResource);
            atlas.fontMemResource = nullptr;
        }
        return atlas;
    }

    for (float fSize : sizes) {
        HFONT hFont = CreateAtlasFont(atlas, fSize);
        HGDIOBJ oldFont = SelectObject(hdc, hFont);

        for (uint32_t cp : charsToLoad) {
            RasterizeGlyphToAtlas(atlas, hdc, cp, fSize);
        }

        SelectObject(hdc, oldFont);
        DeleteObject(hFont);
    }

    DeleteDC(hdc);

    // Upload the new font texture to the engine.
    atlas.textureID = engine.uploadFontTexture(
        atlas.pixels.data(),
        atlas.width,
        atlas.height,
        UINT32_MAX
    );

    return atlas;
}

FontAtlas LoadFontAtlas(
    ITextEngine& engine,
    const std::string& fontPath,
    const std::vector<float>& requiredSizes,
    const std::vector<uint32_t>& initialChars)
{
    return LoadFontAtlasWithFamily(engine, fontPath, requiredSizes, initialChars, L"");
}

/** @brief Rasterize characters that are used for the first time and refresh the GPU texture once. */
static void EnsureGlyphs(ITextEngine& engine, FontAtlas& atlas, const char* ptr, const char* end, float fontSize, bool bold) {
    const uint32_t sizeKey = MakeSizeKey(fontSize, bold);
    std::vector<uint32_t> missing;
    while (ptr < end) {
        const uint32_t cp = DecodeNextUTF8(ptr, end);
        if (cp == 0) break;
        if (cp != '\n' && atlas.glyphs.find({ cp, sizeKey }) == atlas.glyphs.end() &&
            std::find(missing.begin(), missing.end(), cp) == missing.end()) missing.push_back(cp);
    }
    if (missing.empty()) return;
    HDC hdc = CreateCompatibleDC(NULL);
    bool changed = false;
    HFONT hFont = CreateAtlasFont(atlas, fontSize, bold);
    HGDIOBJ oldFont = SelectObject(hdc, hFont);
    for (const uint32_t cp : missing) {
        // A full atlas gets an empty glyph so that the same character is not rasterized every frame.
        if (RasterizeGlyphToAtlas(atlas, hdc, cp, fontSize, bold)) changed = true;
        else atlas.glyphs[{ cp, sizeKey }].xadvance = fontSize * 0.5f;
    }
    SelectObject(hdc, oldFont);
    DeleteObject(hFont);
    DeleteDC(hdc);
    // Update the existing GPU texture using its current texture ID.
    if (changed) atlas.textureID = engine.uploadFontTexture(atlas.pixels.data(), atlas.width, atlas.height, atlas.textureID);
}

float MeasureAtlasText(ITextEngine& engine, FontAtlas& atlas, const char* text, size_t length, const FSlateFontInfo& font) {
    const float size = font.Size > 0.0f ? font.Size : 12.0f;
    if (!atlas.fontMemResource) return size * 0.5f * static_cast<float>(length);
    const char *ptr = text, *end = text + length;
    EnsureGlyphs(engine, atlas, ptr, end, size, font.IsBold());
    const uint32_t sizeKey = MakeSizeKey(size, font.IsBold());
    float width = 0.0f, widest = 0.0f;
    while (ptr < end) {
        const uint32_t cp = DecodeNextUTF8(ptr, end);
        if (cp == 0) break;
        if (cp == '\n') { widest = std::max(widest, width); width = 0.0f; continue; }
        const auto it = atlas.glyphs.find({ cp, sizeKey });
        if (it != atlas.glyphs.end()) width += it->second.xadvance + static_cast<float>(font.LetterSpacing);
    }
    return std::max(widest, width);
}

// Rasterize missing glyphs and generate HUD vertices.
void ProcessTextAndGenerateHUD(
    ITextEngine& engine,
    FontAtlas& atlas,
    const std::string& textUtf8,
    const FSlateFontInfo& fontInfo,
    glm::vec2 pos,
    glm::vec4 color,
    std::vector<Vertex_hud>& outVertices,
    std::vector<uint16_t>& outIndices)
{
    if (textUtf8.empty() || !atlas.fontMemResource) return;

    float fontSize = fontInfo.Size > 0.0f ? fontInfo.Size : 12.0f;
    uint32_t sizeKey = MakeSizeKey(fontSize, fontInfo.IsBold());

    const char* ptr = textUtf8.c_str();
    const char* end = ptr + textUtf8.size();
    EnsureGlyphs(engine, atlas, ptr, end, fontSize, fontInfo.IsBold());

    // Generate Vertex_hud vertices and indices.
    float penX = pos.x;
    float penY = pos.y + fontSize;

    ptr = textUtf8.c_str();
    while (ptr < end) {
        uint32_t cp = DecodeNextUTF8(ptr, end);
        if (cp == 0) break;

        if (cp == '\n') {
            penX = pos.x;
            penY += fontSize * 1.2f;
            continue;
        }

        auto it = atlas.glyphs.find({ cp, sizeKey });
        if (it == atlas.glyphs.end()) continue;

        const DynamicGlyph& g = it->second;

        if (g.width > 0.0f && g.height > 0.0f) {
            // Pixel-snap glyph origins so text renders razor-sharp without subpixel blur.
            float x0 = std::round(penX + g.xoffset);
            float y0 = std::round(penY + g.yoffset);
            float x1 = x0 + g.width;
            float y1 = y0 + g.height;

            if (outVertices.size() > static_cast<size_t>(std::numeric_limits<uint16_t>::max() - 3)) {
                break; // 16-bit HUD indices cannot address another glyph quad.
            }
            const uint16_t baseIdx = static_cast<uint16_t>(outVertices.size());

            // Pack UV coordinates into hvec2 values.
            hvec2 uv0 = PackHalf2x16Bits(glm::vec2(g.u0, g.v0));
            hvec2 uv1 = PackHalf2x16Bits(glm::vec2(g.u1, g.v0));
            hvec2 uv2 = PackHalf2x16Bits(glm::vec2(g.u1, g.v1));
            hvec2 uv3 = PackHalf2x16Bits(glm::vec2(g.u0, g.v1));

            outVertices.push_back({ glm::vec2(x0, y0), uv0, color });
            outVertices.push_back({ glm::vec2(x1, y0), uv1, color });
            outVertices.push_back({ glm::vec2(x1, y1), uv2, color });
            outVertices.push_back({ glm::vec2(x0, y1), uv3, color });

            outIndices.push_back(baseIdx + 0);
            outIndices.push_back(baseIdx + 1);
            outIndices.push_back(baseIdx + 2);
            outIndices.push_back(baseIdx + 2);
            outIndices.push_back(baseIdx + 3);
            outIndices.push_back(baseIdx + 0);
        }

        penX += g.xadvance + static_cast<float>(fontInfo.LetterSpacing);
    }
}

void DestroyFontAtlas(FontAtlas& atlas) {
    if (atlas.fontMemResource) {
        RemoveFontMemResourceEx(atlas.fontMemResource);
        atlas.fontMemResource = NULL;
    }
    atlas.glyphs.clear();
    atlas.pixels.clear();
}

} // namespace BPP