#pragma once
#include "Slate/Slate.hpp"
#include "PWidget/TextEdit.hpp"
#include <array>
#include <functional>

namespace BPP::Slate {
/** @brief Turns the key state of the window into key presses with repeat and typed characters. */
class SLATE_API FKeyboardPump {
public:
    /** Return true when the character was used. The key press is then not reported. */
    std::function<bool(uint32_t codepoint)> OnCharacter;
    std::function<void(const FKeyEvent& event)> OnKey;
    double RepeatDelay = 0.42, RepeatInterval = 0.033;
    /** @brief Call once per frame. WantsText is asked before every key because focus may change in between. */
    void Poll(const std::function<bool()>& wantsText);
private:
    std::array<double, 256> nextRepeat{};
    std::array<bool, 256> held{};
};
SLATE_API std::string ReadClipboard(HWND window);
SLATE_API void WriteClipboard(HWND window, const std::string& text);

enum class ETextKey : uint8_t { Ignored, Handled, Edited };
/** @brief Navigation, deletion, clipboard and undo keys shared by all text fields. */
SLATE_API ETextKey HandleTextKey(FTextEditor& editor, const FKeyEvent& event, HWND window, bool password = false);
}
