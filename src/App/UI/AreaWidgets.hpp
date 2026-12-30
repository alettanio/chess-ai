#pragma once
/* Widgets that exist only while the editor runs: the canvas of all areas, borders, corners and the preview of a drag. */
#include "PWidget/Widgets.hpp"
#include <string>
#include <vector>

class AreaManager;

/** @brief Places its children at the rectangles chosen by AreaManager and paints the space between them. */
class AreaCanvas final : public BPP::ArrangedPanel {
public:
    std::vector<FRect> Places;      ///< One for each child, relative to this widget.
    std::vector<FRect> Lines;       ///< Space between areas.
    AreaCanvas();
    void Arrange(FVector2D, std::vector<FRect>& out) const override { out = Places; }
    bool ClipsChildren() const override { return true; }
};
/** @brief Cuts everything that does not fit into the area. */
class AreaClip final : public BPP::ArrangedPanel {
public:
    bool Floating = false;
    bool Background = true;         ///< False for the viewport, where the scene is visible.
    AreaClip();
    int32_t MaxChildren() const override { return 1; }
    void Arrange(FVector2D size, std::vector<FRect>& out) const override { out.assign(size_t(GetChildrenCount()), {0, 0, size.X, size.Y}); }
    bool ClipsChildren() const override { return true; }
};
/** @brief Border or corner that can be dragged. */
class AreaHandle final : public BPP::Widget {
public:
    enum class EKind : uint8_t { Border, Corner, FloatEdge };
    enum EEdge : uint8_t { Left = 1, Right = 2, Top = 4, Bottom = 8 };
    AreaManager* Manager = nullptr;
    EKind Kind = EKind::Border;
    int Id = 0;                 ///< Split for a border, area for the others.
    int Edges = 0;              ///< Edges that belong to a corner. Border: Left for a vertical line, Top for a horizontal one.

    AreaHandle();
    void Setup(AreaManager& manager, EKind kind, int id, int edges);
    bool IsInteractive() const override { return true; }
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
};
/** @brief Shows what happens when the mouse button is released. */
class AreaPreview final : public BPP::Widget {
public:
    struct Shape { FRect Rect; bool Accent = true, Filled = true; std::string Text, Icon; };
    std::vector<Shape> Shapes;      ///< In window pixels.
    AreaPreview();
};
