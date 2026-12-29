#include "Slate/Keyboard.hpp"
#include "Slate/Painter.hpp"
#include "Core/Events/Events.hpp"

namespace BPP::Slate {
void FKeyboardPump::Poll(const std::function<bool()>& wantsText) {
    const double now = AnimationTime();
    auto down = [](int key) { return IsInputKeyDown(FKey{static_cast<InputValue>(key)}); };
    const bool shift = down(VK_SHIFT), ctrl = down(VK_CONTROL), alt = down(VK_MENU);
    BYTE state[256]{};
    GetKeyboardState(state);
    for (int key = 8; key < 255; ++key) {
        if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || (key >= VK_LSHIFT && key <= VK_RMENU) || key == VK_CAPITAL) continue;
        const auto index = size_t(key);
        const bool pressed = WasInputKeyJustPressed(FKey{static_cast<InputValue>(key)}), isDown = down(key);
        const bool repeat = !pressed && isDown && held[index] && now >= nextRepeat[index];
        if (pressed) nextRepeat[index] = now + RepeatDelay;
        if (repeat) nextRepeat[index] = now + RepeatInterval;
        held[index] = isDown;
        if (!pressed && !repeat) continue;
        // AltGr arrives as Ctrl+Alt and must keep typing national characters.
        if (OnCharacter && (!ctrl || alt) && wantsText()) {
            wchar_t text[8]{};
            // Flag 4 leaves the dead key state of the system unchanged.
            const int count = ToUnicodeEx(UINT(key), MapVirtualKeyW(UINT(key), MAPVK_VK_TO_VSC), state, text, 8, 4, GetKeyboardLayout(0));
            bool typed = false;
            for (int i = 0; i < std::abs(count); ++i) {
                uint32_t c = text[i];
                if (c >= 0xD800 && c < 0xDC00 && i + 1 < count) c = 0x10000 + ((c - 0xD800) << 10) + (uint32_t(text[++i]) - 0xDC00);
                typed |= OnCharacter(c);
            }
            if (typed) continue;
        }
        if (OnKey) OnKey({uint32_t(key), shift, ctrl, alt, repeat});
    }
}

std::string ReadClipboard(HWND window) {
    std::string text;
    if (!OpenClipboard(window)) return text;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) if (const auto* value = static_cast<const wchar_t*>(GlobalLock(data))) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
        if (size > 1) {
            text.resize(size_t(size));
            WideCharToMultiByte(CP_UTF8, 0, value, -1, text.data(), size, nullptr, nullptr);
            text.pop_back(); // Terminating zero.
        }
        GlobalUnlock(data);
    }
    CloseClipboard();
    return text;
}
void WriteClipboard(HWND window, const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    const HGLOBAL memory = size > 0 ? GlobalAlloc(GMEM_MOVEABLE, size_t(size) * sizeof(wchar_t)) : nullptr;
    if (!memory) return;
    if (auto* target = static_cast<wchar_t*>(GlobalLock(memory))) {
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, target, size);
        GlobalUnlock(memory);
    }
    bool given = false;
    if (OpenClipboard(window)) {
        EmptyClipboard();
        given = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
        CloseClipboard();
    }
    // After success the clipboard owns the memory.
    if (!given) GlobalFree(memory);
}

ETextKey HandleTextKey(FTextEditor& editor, const FKeyEvent& event, HWND window, bool password) {
    bool edited = false;
    switch (event.Key) {
        case VK_LEFT: editor.Left(event.Shift, event.Ctrl); break;
        case VK_RIGHT: editor.Right(event.Shift, event.Ctrl); break;
        case VK_HOME: editor.Home(event.Shift, event.Ctrl); break;
        case VK_END: editor.End(event.Shift, event.Ctrl); break;
        case VK_BACK: edited = editor.Backspace(event.Ctrl); break;
        case VK_DELETE: edited = editor.Delete(event.Ctrl); break;
        default:
            if (!event.Ctrl || event.Alt) return ETextKey::Ignored;
            switch (event.Key) {
                case 'A': editor.SelectAll(); break;
                case 'C': case 'X': {
                    const auto selected = editor.Selected();
                    if (password || selected.empty()) break;
                    WriteClipboard(window, selected);
                    if (event.Key == 'X') edited = editor.DeleteSelection();
                    break;
                }
                case 'V': edited = editor.Insert(ReadClipboard(window)); break;
                case 'Z': edited = event.Shift ? editor.Redo() : editor.Undo(); break;
                case 'Y': edited = editor.Redo(); break;
                default: return ETextKey::Ignored;
            }
    }
    return edited ? ETextKey::Edited : ETextKey::Handled;
}
}
