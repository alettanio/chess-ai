#pragma once

#ifdef _WIN32
    #if defined(BPP_SLATE_EXPORTS) || defined(BUILD_SLATE_DLL)
        #define SLATE_API __declspec(dllexport)
    #else
        #define SLATE_API __declspec(dllimport)
    #endif
#else
    #define SLATE_API
#endif

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>
#include <memory>
#include "PWidget/Pannels.hpp"
#include "Slate/Types.hpp"
#include "Core/Core.h"

namespace BPP {
namespace Slate {

    /**
     * @brief Callback used to generate text geometry.
     * The engine supplies the font atlas and glyph metrics.
     * 
     * @param text UTF-8 text to render.
     * @param font Font path, size, and outline information.
     * @param pos Top-left position of the text.
     * @param color RGBA text color.
     * @param outVertices Output vertex buffer.
     * @param outIndices Output index buffer.
     * @param userData Optional context pointer, such as the engine instance.
     */
    using FTextRenderCallback = void(*)(
        const std::string& text,
        const FSlateFontInfo& font,
        glm::vec2 pos,
        glm::vec4 color,
        std::vector<Vertex_hud>& outVertices,
        std::vector<uint16_t>& outIndices,
        void* userData
    );

    /**
     * @brief Samples the active font atlas at normalized UV coordinates.
     * @return Coverage in the range [0, 1], where 0 is transparent.
     */
    using FFontAlphaCallback = float(*)(float u, float v, void* userData);

    /**
     * @brief Builds HUD geometry from the widget tree in CPU memory.
     * 
     * @param hud Widget tree to convert into geometry.
     * @param screenSize Current window or screen dimensions.
     * @param textCallback Optional callback used to generate text geometry.
     * @param userData Context pointer forwarded to textCallback.
     */
    struct RenderTargets {
        uint64_t frame=0;
        FFontAlphaCallback alpha=nullptr;
        uint32_t (*upload)(const uint32_t*,uint32_t,uint32_t,uint32_t,void*)=nullptr;
    };
    /** @brief Size of every widget of the program on the screen. Pages of a running game keep their own pixels. */
    SLATE_API void SetInterfaceScale(float scale);
    SLATE_API float InterfaceScale();
    SLATE_API void BuildHudGeometry(
        const BPP::HudDraw& hud,
        FVector2D screenSize,
        FTextRenderCallback textCallback = nullptr,
        void* userData = nullptr,const RenderTargets* targets=nullptr
    );

    /**
     * @brief Appends HUD geometry using a custom root viewport.
     * Existing CPU buffers are retained so several HUD layers can be composed.
     */
    SLATE_API void AppendHudGeometry(
        const BPP::HudDraw& hud,
        FRect rootRect,
        FTextRenderCallback textCallback = nullptr,
        void* userData = nullptr
    );

    /**
     * @brief Rasterizes the current CPU HUD buffers into a 32-bit BGRA framebuffer.
     * Pixels are packed as 0x00RRGGBB for a top-down 32-bit DIB.
     */
    SLATE_API void RenderCpuHud(
        uint32_t* outPixels,
        uint32_t width,
        uint32_t height,
        FFontAlphaCallback fontAlphaCallback = nullptr,
        void* userData = nullptr
    );

    /** @brief Returns the CPU vertex buffer pointer. */
    SLATE_API const Vertex_hud* GetVertexData();

    /** @brief Returns the CPU vertex count. */
    SLATE_API size_t GetVertexCount();

    /** @brief Returns the CPU vertex buffer size in bytes. */
    SLATE_API size_t GetVertexDataSizeBytes();

    /** @brief Returns the CPU index buffer pointer. */
    SLATE_API const uint16_t* GetIndexData();

    /** @brief Returns the CPU index count. */
    SLATE_API size_t GetIndexCount();

    /** @brief Returns the CPU index buffer size in bytes. */
    SLATE_API size_t GetIndexDataSizeBytes();

    /** @brief Returns whether geometry has been generated. */
    SLATE_API bool HasData();

    /** @brief Clears CPU buffers after their data has been copied to the GPU. */
    SLATE_API void ClearCpuBuffers();

    /**
     * @brief Generates one quad with the specified dimensions and color.
     * @param pos Top-left position of the quad.
     * @param size Quad width and height.
     * @param color RGBA quad color.
     * @param baseIndex Base vertex index used by the quad.
     */
    SLATE_API HudQuadData AppendQuad(
        const glm::vec2& pos,
        const glm::vec2& size,
        const glm::vec4& color,
        uint16_t baseIndex
    );

} // namespace Slate
} // namespace BPP