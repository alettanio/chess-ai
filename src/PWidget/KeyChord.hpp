#pragma once
#include "PWidget/Pannels.hpp"
#include <string>

namespace BPP {
/** @brief Key with modifiers (Unreal FInputChord). */
struct PANNELS_API FKeyChord {
    uint32_t Key = 0;
    bool Ctrl = false, Shift = false, Alt = false;

    bool IsValid() const { return Key != 0; }
    bool Matches(const FKeyEvent& e) const { return Key && e.Key == Key && e.Ctrl == Ctrl && e.Shift == Shift && e.Alt == Alt; }
    bool operator==(const FKeyChord& o) const { return Key == o.Key && Ctrl == o.Ctrl && Shift == o.Shift && Alt == o.Alt; }
    bool operator!=(const FKeyChord& o) const { return !(*this == o); }
    /** @brief For example "Ctrl+Shift+S". */
    std::string ToString() const;
    /** @brief Invalid when the text names no known key. */
    static FKeyChord Parse(const std::string& text);
};
}
