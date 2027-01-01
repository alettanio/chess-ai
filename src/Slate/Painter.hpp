#pragma once
/*
 * Drawing primitives for widgets (Unreal FSlateDrawElement).
 * Shapes get a one pixel transparent fringe, so curves and slanted lines stay smooth without MSAA.
 */
#include "Slate/Slate.hpp"
#include <typeindex>
#include <vector>

namespace BPP::Slate {
struct SWidget;

inline glm::vec4 ToColor(const FLinearColor& c, float opacity = 1.0f) { return {c.R, c.G, c.B, c.A * opacity}; }
inline glm::vec4 Shade(glm::vec4 c, float factor) { return {glm::vec3(c) * factor, c.a}; }
inline glm::vec4 Fade(glm::vec4 c, float alpha) { return {glm::vec3(c), c.a * alpha}; }
inline FRect Inset(FRect r, float x, float y) { return {r.X + x, r.Y + y, std::max(0.0f, r.Width - 2 * x), std::max(0.0f, r.Height - 2 * y)}; }
inline FRect Intersect(const FRect& a, const FRect& b) {
    const float x = std::max(a.X, b.X), y = std::max(a.Y, b.Y);
    return {x, y, std::max(0.0f, std::min(a.X + a.Width, b.X + b.Width) - x), std::max(0.0f, std::min(a.Y + a.Height, b.Y + b.Height) - y)};
}

class SLATE_API FPainter {
public:
    struct Mark { size_t vertices, indices; };

    FPainter(std::vector<Vertex_hud>& vertices, std::vector<uint16_t>& indices, FTextRenderCallback text, void* userData)
        : vertices(vertices), indices(indices), text(text), userData(userData) {}

    void Rect(FRect r, glm::vec4 color);
    /** @brief Colors in the order top left, top right, bottom right, bottom left. */
    void Gradient(FRect r, glm::vec4 a, glm::vec4 b, glm::vec4 c, glm::vec4 d);
    void RoundedRect(FRect r, float radius, glm::vec4 color);
    void Outline(FRect r, float radius, float thickness, glm::vec4 color);
    void Shadow(FRect r, float radius, float spread, glm::vec4 color);
    void Line(glm::vec2 from, glm::vec2 to, float thickness, glm::vec4 color);
    void Polyline(const std::vector<glm::vec2>& points, float thickness, glm::vec4 color, bool closed = false);
    /** @brief Cubic Bezier curve, used for node connections and previews. */
    void Spline(glm::vec2 from, glm::vec2 fromTangent, glm::vec2 toTangent, glm::vec2 to, float thickness, glm::vec4 color);
    void Arc(glm::vec2 center, float radius, float startDegrees, float sweepDegrees, float thickness, glm::vec4 color);
    void Circle(glm::vec2 center, float radius, glm::vec4 color);
    /** @brief Filled convex polygon with vertices in either order. */
    void Polygon(const std::vector<glm::vec2>& points, glm::vec4 color);
    /** @brief Arrow used by combo boxes, trees and menus. Direction 0 right, 1 down, 2 left, 3 up. */
    void Chevron(glm::vec2 center, float size, int direction, glm::vec4 color);
    /** @brief Picture from Engine/assets/icons in the middle of the rectangle, as large as fits and aligned to pixels. */
    void Icon(FRect r, const std::string& name, glm::vec4 color);
    /** @brief Nine patch: corners keep their size while edges stretch. Texture is a bindless index. */
    void TexturedBox(FRect r, uint32_t texture, glm::vec4 color);

    void Text(const std::string& value, const FSlateFontInfo& font, glm::vec2 position, glm::vec4 color);
    /** @brief Vertically centered text cut to the rectangle. Justification 0 left, 1 center, 2 right. */
    void TextIn(FRect r, const std::string& value, const FSlateFontInfo& font, glm::vec4 color, int justification = 0, bool ellipsis = true);

    Mark Position() const { return {vertices.size(), indices.size()}; }
    /** @brief Cut everything drawn after the mark to a rectangle. */
    void Clip(Mark from, FRect area);
    void Transform(Mark from, glm::vec2 origin, glm::vec2 scale);
    void Rotate(Mark from, glm::vec2 center, float degrees);

    std::vector<Vertex_hud>& vertices;
    std::vector<uint16_t>& indices;
    FTextRenderCallback text;
    void* userData;
    float opacity = 1.0f;
    /** Everything drawn now is enlarged by this factor afterwards. Lines, texts and icons are aligned to the pixels of the result. */
    float pixelScale = 1.0f;
private:
    bool Reserve(size_t count) const { return vertices.size() + count <= 65536; }
    void FilledShape(const std::vector<glm::vec2>& outline, glm::vec4 color);
};
std::vector<glm::vec2> RoundedPath(FRect r, float radius);

/** @brief Draws one widget type. Children are painted by the caller. */
using FWidgetPainter = void(*)(FPainter& painter, SWidget& node, FRect rect);
/** @brief Add or replace the look of a widget class. Subclasses may register their own painter. */
SLATE_API void RegisterWidgetPainter(std::type_index type, FWidgetPainter painter);
FWidgetPainter ResolvePainter(SWidget& node);

/** @brief Seconds since the program started. Shared by all animated widgets. */
SLATE_API double AnimationTime();
/** @brief Called by painters of animated widgets: paint again after a delay even without input. */
SLATE_API void RequestRepaint(double delaySeconds = 0.0);
void ResetRepaint();
/** @brief True when a widget painted last time asked for another frame by now. */
SLATE_API bool IsRepaintDue();
/** @brief Focus outlines appear only after keyboard navigation, as in Unreal. */
SLATE_API void SetFocusOutlineVisible(bool visible);
bool IsFocusOutlineVisible();
/** @brief Extra content above every widget, such as tooltips and dragged items. */
using FOverlayPainter = void(*)(FPainter& painter, FVector2D screen, void* userData);
SLATE_API void SetOverlayPainter(FOverlayPainter painter, void* userData);
/** @brief Returns the GPU index of a texture file, loading it on first use, or UINT32_MAX. */
using FTextureResolver = uint32_t(*)(const std::string& path, void* userData);
SLATE_API void SetTextureResolver(FTextureResolver resolver, void* userData);

/** @brief Popup list placed during the last paint. */
struct FPopup { Widget* owner; FRect anchor, area; uint32_t id; };
SLATE_API const std::vector<FPopup>& PaintedPopups();
SLATE_API FRect PlacePopup(const Widget& owner, FRect anchor, FVector2D screen);
void PaintPopup(FPainter& painter, const FPopup& popup);
/** @brief Draws text with selection and caret. Shared by all text fields. */
void PaintTextLine(FPainter& painter, FVector2D position, const std::string& text, size_t offset, const FSlateFontInfo& font,
                   glm::vec4 color, const FTextCursor* cursor, bool caret);
SLATE_API uint64_t CurrentPaintPass();
}
