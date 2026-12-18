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
#include "Pannels.hpp"
#include "functions.hpp"

/**
 * @brief Struktura wierzchołka interfejsu HUD/UI.
 */
struct Vertex_hud {
    glm::vec2 pos;   ///< Pozycja wierzchołka na ekranie (w pikselach)
    hvec2 uv;        ///< Spakowane współrzędne UV (half-float)
    glm::vec4 color; ///< Kolor RGBA [0.0 .. 1.0]
};

/**
 * @brief Struktura pomocnicza dla pojedynczego prostokąta (Quad).
 */
struct HudQuadData {
    std::vector<Vertex_hud> vertices;
    std::vector<uint16_t> indices;
};

namespace BPP {
namespace PWidgetRenderer {

    /**
     * @brief Delegat / Callback do generowania geometrii tekstu.
     * Umożliwia wyrenderowanie tekstu przez Engine bez tworzenia zależności w PWidgetRenderer.dll.
     * 
     * @param text Ciąg znaków UTF-8
     * @param font Informacje o czcionce (ścieżka, rozmiar, outline)
     * @param pos Pozycja lewego górnego rogu tekstu
     * @param color Kolor tekstu RGBA
     * @param outVertices Bufor wyjściowy wierzchołków
     * @param outIndices Bufor wyjściowy indeksów
     * @param userData Opcjonalny wskaźnik kontekstu (np. silnik)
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
     * @brief Główna funkcja budująca geometrię HUD ze struktur widgetów w buforze CPU.
     * 
     * @param hud Drzewo widgetów
     * @param screenSize Aktualny rozmiar okna/ekranu
     * @param textCallback Opcjonalna funkcja generująca geometrię tekstu
     * @param userData Wskaźnik kontekstu przekazywany do textCallback
     */
    PWIDGET_RENDERER_API void BuildHudGeometry(
        const BPP::HudDraw& hud,
        FVector2D screenSize,
        FTextRenderCallback textCallback = nullptr,
        void* userData = nullptr
    );

    /** @brief Zwraca wskaźnik do bufora wierzchołków na CPU. */
    PWIDGET_RENDERER_API const Vertex_hud* GetVertexData();

    /** @brief Zwraca liczbę wierzchołków na CPU. */
    PWIDGET_RENDERER_API size_t GetVertexCount();

    /** @brief Zwraca rozmiar bufora wierzchołków w bajtach. */
    PWIDGET_RENDERER_API size_t GetVertexDataSizeBytes();

    /** @brief Zwraca wskaźnik do bufora indeksów na CPU. */
    PWIDGET_RENDERER_API const uint16_t* GetIndexData();

    /** @brief Zwraca liczbę indeksów na CPU. */
    PWIDGET_RENDERER_API size_t GetIndexCount();

    /** @brief Zwraca rozmiar bufora indeksów w bajtach. */
    PWIDGET_RENDERER_API size_t GetIndexDataSizeBytes();

    /** @brief Sprawdza, czy wygenerowano geometrię. */
    PWIDGET_RENDERER_API bool HasData();

    /** @brief Zwalnia i czyści bufory CPU po skopiowaniu danych na GPU. */
    PWIDGET_RENDERER_API void ClearCpuBuffers();

    /**
     * @brief Generuje pojedynczy prostokąt (quad) o podanych wymiarach i kolorze.
     * @param pos Pozycja lewego górnego rogu
     * @param size Wymiary (szerokość, wysokość)
     * @param color Kolor RGBA
     * @param baseIndex Bazowy indeks wierzchołków
     */
    PWIDGET_RENDERER_API HudQuadData AppendQuad(
        const glm::vec2& pos,
        const glm::vec2& size,
        const glm::vec4& color,
        uint16_t baseIndex
    );

} // namespace PWidgetRenderer
} // namespace BPP