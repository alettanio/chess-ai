#pragma once
#include "Core/DelegateCombinations.h"
#include <cstdint>

namespace BPP {
/** Delegate slot identifiers serialized in .hud files. Never renumber existing entries. */
enum class EHudEventSlot : uint8_t {
    None = 0,
    OnClicked = 1,
    OnPressed = 2,
    OnReleased = 3,
    OnHovered = 4,
    OnUnhovered = 5,
    OnCheckStateChanged = 6,    ///< Payload: bool, true when checked.
    OnValueChanged = 7,         ///< Payload: float, or the text of a color.
    OnTextChanged = 8,          ///< Payload: string.
    OnTextCommitted = 9,        ///< Payload: string.
    OnSelectionChanged = 10,    ///< Payload: string or index of the selected item.
    OnOpening = 11,
    OnExpansionChanged = 12,    ///< Payload: bool, true when expanded.
    OnMenuOpenChanged = 13,     ///< Payload: bool, true when open.
    OnScrolled = 14,            ///< Payload: float scroll offset.
    OnItemActivated = 15,       ///< Payload: item text. Double click or Enter.
    Count
};
inline const char* EventSlotName(EHudEventSlot slot) {
    static constexpr const char* names[] = {"None", "OnClicked", "OnPressed", "OnReleased", "OnHovered", "OnUnhovered",
        "OnCheckStateChanged", "OnValueChanged", "OnTextChanged", "OnTextCommitted", "OnSelectionChanged", "OnOpening",
        "OnExpansionChanged", "OnMenuOpenChanged", "OnScrolled", "OnItemActivated"};
    return slot < EHudEventSlot::Count ? names[size_t(slot)] : "None";
}
}
