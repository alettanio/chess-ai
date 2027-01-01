#pragma once
/* Widgets of the animation editor: keys over time, their values as curves, and the places of clips in a blend space. */
#include "PWidget/Pannels.hpp"
#include "PWidget/Widgets.hpp"
#include <functional>
#include <set>

/** One line of the time line. */
struct FTimeRow {
    enum class EKind { Event, Curve, Bone } Kind = EKind::Bone;
    std::string Name;
    int Depth = 0;
    std::vector<float> Times;
    std::vector<float> Lengths;                 ///< For events that have one.
    std::vector<std::string> Labels;            ///< Names of events.
};
class TimelineView final : public BPP::Widget {
public:
    TimelineView();
    std::vector<FTimeRow> Rows;
    float Length = 1, Time = 0, Rate = 30;
    int Selected = -1;                          ///< Row.
    std::set<std::pair<int, int>> Keys;         ///< Selected keys: row and number.
    std::function<void(float)> OnTime;
    std::function<void(int row)> OnRow;
    /** Selected keys go to other times. finished is false while the mouse moves. */
    std::function<void(float by, bool finished)> OnMove;
    std::function<void(int row, float time)> OnAdd;
    std::function<void()> OnDelete;
    std::function<void(const std::string&)> OnCommand;  ///< Copy, Paste, Undo, Redo, Save, Play.
    float Zoom = 0, Start = 0, Scroll = 0;      ///< Zoom 0 shows the whole length.

    float ToX(float time) const;
    float ToTime(float x) const;
    float RowY(int row) const;
    void Reveal(int row);
    FRect area;
    static constexpr float Names = 158, Ruler = 22, RowHeight = 19;

    bool IsInteractive() const override { return true; }
    bool SupportsKeyboardFocus() const override { return true; }
    FVector2D ComputeDesiredSize() const override { return {200, 100}; }
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseWheel(const BPP::FPointerEvent& event) override;
    BPP::FReply OnKeyDown(const BPP::FKeyEvent& event) override;
    FVector2D from, mouse;
    enum class EDrag { None, Time, Keys, Box, Pan } drag = EDrag::None;
private:
    bool moved = false;
    float last = 0;
    float Snap(float time) const;
    std::pair<int, int> KeyAt(FVector2D place) const;
};

/** One line in the curve editor. */
struct FCurveLine { std::string Name; BPP::FLinearColor Color; std::vector<float> Times, Values; std::function<float(float)> Sample; };
class CurveView final : public BPP::Widget {
public:
    CurveView();
    std::vector<FCurveLine> Lines;
    float Length = 1, Time = 0, Rate = 30;
    std::function<void(float)> OnTime;
    /** A key was dragged. finished is false while the mouse moves. */
    std::function<void(int line, int key, float time, float value, bool finished)> OnKey;
    std::function<void(int line, float time, float value)> OnAdd;
    std::function<void(int line, int key)> OnDelete;
    std::pair<int, int> Picked{-1, -1};
    float Low = -1, High = 1;                   ///< Visible values.
    bool Fit = true;

    FRect area;
    glm::vec2 At(float time, float value) const;
    bool IsInteractive() const override { return true; }
    bool SupportsKeyboardFocus() const override { return true; }
    FVector2D ComputeDesiredSize() const override { return {200, 80}; }
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseWheel(const BPP::FPointerEvent& event) override;
    BPP::FReply OnKeyDown(const BPP::FKeyEvent& event) override;
private:
    enum class EDrag { None, Key, Time, Pan } drag = EDrag::None;
    FVector2D last;
    std::pair<float, float> Values(FVector2D place) const;
};

class SpaceView final : public BPP::Widget {
public:
    SpaceView();
    struct FPoint { std::string Name; glm::vec2 Place{0}; float Weight = 0; };
    std::vector<FPoint> Points;
    glm::vec2 Low{0}, High{1}, Value{0};
    bool Line = false;                          ///< Only one variable.
    std::string X, Y;
    int Selected = -1;
    std::function<void(int point, glm::vec2 place, bool finished)> OnPoint;
    std::function<void(glm::vec2 value)> OnValue;
    std::function<void(int point)> OnSelect;

    FRect area;
    glm::vec2 At(glm::vec2 value) const;
    bool IsInteractive() const override { return true; }
    FVector2D ComputeDesiredSize() const override { return {200, 200}; }
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
private:
    int held = -1;
    bool value = false;
    glm::vec2 From(FVector2D place) const;
};
