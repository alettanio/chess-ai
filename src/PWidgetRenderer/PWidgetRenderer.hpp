#pragma once

#ifdef _WIN32
    #if defined(BPP_PWIDGET_RENDERER_EXPORTS) || defined(BUILD_PWIDGET_RENDERER_DLL)
        #define PWIDGET_RENDERER_API __declspec(dllexport)
    #else
        #define PWIDGET_RENDERER_API __declspec(dllimport)
    #endif
#else
    #define PWIDGET_RENDERER_API
#endif

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>
#include <memory>
#include "PWidget/Pannels.hpp"
#include "PWidgetRenderer/Types.hpp"
#include "Core/Functions.hpp"

namespace BPP {
namespace PWidgetRenderer {

    /**
     * @brief Callback used to generate text geometry.
     * Allows Engine to render text without adding a PWidgetRenderer.dll dependency.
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
     * @brief Builds HUD geometry from the widget tree in CPU memory.
     * 
     * @param hud Widget tree to convert into geometry.
     * @param screenSize Current window or screen dimensions.
     * @param textCallback Optional callback used to generate text geometry.
     * @param userData Context pointer forwarded to textCallback.
     */
    PWIDGET_RENDERER_API void BuildHudGeometry(
        const BPP::HudDraw& hud,
        FVector2D screenSize,
        FTextRenderCallback textCallback = nullptr,
        void* userData = nullptr
    );

    /** @brief Returns the CPU vertex buffer pointer. */
    PWIDGET_RENDERER_API const Vertex_hud* GetVertexData();

    /** @brief Returns the CPU vertex count. */
    PWIDGET_RENDERER_API size_t GetVertexCount();

    /** @brief Returns the CPU vertex buffer size in bytes. */
    PWIDGET_RENDERER_API size_t GetVertexDataSizeBytes();

    /** @brief Returns the CPU index buffer pointer. */
    PWIDGET_RENDERER_API const uint16_t* GetIndexData();

    /** @brief Returns the CPU index count. */
    PWIDGET_RENDERER_API size_t GetIndexCount();

    /** @brief Returns the CPU index buffer size in bytes. */
    PWIDGET_RENDERER_API size_t GetIndexDataSizeBytes();

    /** @brief Returns whether geometry has been generated. */
    PWIDGET_RENDERER_API bool HasData();

    /** @brief Clears CPU buffers after their data has been copied to the GPU. */
    PWIDGET_RENDERER_API void ClearCpuBuffers();

    /**
     * @brief Generates one quad with the specified dimensions and color.
     * @param pos Top-left position of the quad.
     * @param size Quad width and height.
     * @param color RGBA quad color.
     * @param baseIndex Base vertex index used by the quad.
     */
    PWIDGET_RENDERER_API HudQuadData AppendQuad(
        const glm::vec2& pos,
        const glm::vec2& size,
        const glm::vec4& color,
        uint16_t baseIndex
    );

} // namespace PWidgetRenderer
} // namespace BPP