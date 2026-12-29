#pragma once
/*
 * Input structures passed to widgets by FSlateApplication (Unreal FPointerEvent, FKeyEvent, FReply).
 * Included by Pannels.hpp after FRect is defined.
 */
#include <cstddef>
#include <cstdint>
#include <string>

namespace BPP {
class Widget;

/** @brief Mouse event with the rectangle of the widget that receives it. */
struct FPointerEvent {
    FVector2D Position;         ///< Window pixels.
    FRect Geometry;             ///< Painted rectangle of the receiving widget.
    int Button = 0;             ///< 0 left, 1 right, 2 middle.
    int ClickCount = 1;         ///< 2 for a double click.
    float WheelDelta = 0;       ///< Positive away from the user, one unit per notch.
    bool Shift = false, Ctrl = false, Alt = false;
    FVector2D Local() const { return {Position.X - Geometry.X, Position.Y - Geometry.Y}; }
};
struct FKeyEvent {
    uint32_t Key = 0;           ///< Windows virtual key code.
    bool Shift = false, Ctrl = false, Alt = false, Repeat = false;
};
/** @brief Tells FSlateApplication what happened to an event. */
struct FReply {
    bool IsHandled = false, WantsCapture = false, WantsFocus = false, WantsDrag = false;
    static FReply Handled() { FReply reply; reply.IsHandled = true; return reply; }
    static FReply Unhandled() { return {}; }
    FReply& CaptureMouse() { WantsCapture = true; return *this; }
    FReply& SetFocus() { WantsFocus = true; return *this; }
    FReply& BeginDrag() { WantsDrag = true; return *this; }
};

/** @brief Caret and selection as byte offsets on UTF-8 character boundaries. */
struct FTextCursor {
    size_t Caret = 0, Anchor = 0;       ///< The selection spans both positions in either order.
    bool HasSelection() const { return Caret != Anchor; }
    size_t First() const { return Caret < Anchor ? Caret : Anchor; }
    size_t Last() const { return Caret < Anchor ? Anchor : Caret; }
    void Clamp(const std::string& text) {
        for (auto* position : {&Caret, &Anchor}) {
            if (*position > text.size()) *position = text.size();
            while (*position && *position < text.size() && (static_cast<unsigned char>(text[*position]) & 0xC0) == 0x80) --*position;
        }
    }
};
/** @brief Text exposed by a widget to the shared keyboard editor. */
struct FTextEditTarget {
    std::string* Text = nullptr;
    FTextCursor* Cursor = nullptr;
    bool Multiline = false, ReadOnly = false, Password = false;
    size_t MaxLength = 0;               ///< Characters, 0 without a limit.
};
/** @brief Data carried between widgets by drag and drop. */
struct FDragDropOperation {
    Widget* Source = nullptr;
    std::string Type, Payload, Label;
};
}
