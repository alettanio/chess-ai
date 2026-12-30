#include "PWidget/KeyChord.hpp"
#include "PWidget/Widgets.hpp"
#include <cctype>

namespace BPP {
namespace {
struct KeyName { const char* name; uint32_t key; };
constexpr KeyName KeyNames[]{
    {"Escape", VK_ESCAPE}, {"Enter", VK_RETURN}, {"Tab", VK_TAB}, {"Space", VK_SPACE}, {"Backspace", VK_BACK}, {"Delete", VK_DELETE}, {"Insert", VK_INSERT},
    {"Home", VK_HOME}, {"End", VK_END}, {"PageUp", VK_PRIOR}, {"PageDown", VK_NEXT}, {"Left", VK_LEFT}, {"Right", VK_RIGHT}, {"Up", VK_UP}, {"Down", VK_DOWN},
    {"Plus", VK_OEM_PLUS}, {"Minus", VK_OEM_MINUS}, {"Comma", VK_OEM_COMMA}, {"Period", VK_OEM_PERIOD}, {"Tilde", VK_OEM_3},
    {"Slash", VK_OEM_2}, {"Backslash", VK_OEM_5}, {"Semicolon", VK_OEM_1}, {"Quote", VK_OEM_7}, {"LeftBracket", VK_OEM_4}, {"RightBracket", VK_OEM_6},
    {"NumDecimal", VK_DECIMAL}, {"NumAdd", VK_ADD}, {"NumSubtract", VK_SUBTRACT}, {"NumMultiply", VK_MULTIPLY}, {"NumDivide", VK_DIVIDE},
    {"Pause", VK_PAUSE}, {"ScrollLock", VK_SCROLL}, {"LeftMouse", VK_LBUTTON}, {"RightMouse", VK_RBUTTON}, {"MiddleMouse", VK_MBUTTON},
    {"Mouse4", VK_XBUTTON1}, {"Mouse5", VK_XBUTTON2}, {"CapsLock", VK_CAPITAL}, {"Shift", VK_SHIFT}, {"Ctrl", VK_CONTROL}, {"Alt", VK_MENU}};
std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
bool IsModifier(uint32_t key) { return key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || (key >= VK_LSHIFT && key <= VK_RMENU) || key == VK_LWIN || key == VK_RWIN; }
}
std::string FKeyChord::ToString() const {
    if (!Key) return {};
    const std::string text = std::string(Ctrl ? "Ctrl+" : "") + (Shift ? "Shift+" : "") + (Alt ? "Alt+" : "");
    if ((Key >= 'A' && Key <= 'Z') || (Key >= '0' && Key <= '9')) return text + char(Key);
    if (Key >= VK_F1 && Key <= VK_F24) return text + "F" + std::to_string(Key - VK_F1 + 1);
    if (Key >= VK_NUMPAD0 && Key <= VK_NUMPAD9) return text + "Num" + std::to_string(Key - VK_NUMPAD0);
    for (const auto& k : KeyNames) if (k.key == Key) return text + k.name;
    return text + "Key" + std::to_string(Key);
}
FKeyChord FKeyChord::Parse(const std::string& text) {
    FKeyChord chord;
    for (size_t begin = 0; begin <= text.size();) {
        const auto end = std::min(text.find('+', begin), text.size());
        const auto part = Lower(text.substr(begin, end - begin));
        begin = end + 1;
        if (part == "ctrl") { chord.Ctrl = true; continue; }
        if (part == "shift") { chord.Shift = true; continue; }
        if (part == "alt") { chord.Alt = true; continue; }
        if (chord.Key || part.empty()) return {};
        const auto number = [&](size_t from) { return part.size() > from && part.size() < from + 4 && part.find_first_not_of("0123456789", from) == std::string::npos ? std::stoi(part.substr(from)) : -1; };
        if (part.size() == 1 && std::isalnum(static_cast<unsigned char>(part[0]))) chord.Key = uint32_t(std::toupper(static_cast<unsigned char>(part[0])));
        else if (part[0] == 'f' && number(1) >= 1 && number(1) <= 24) chord.Key = uint32_t(VK_F1 + number(1) - 1);
        else if (part.rfind("num", 0) == 0 && number(3) >= 0 && number(3) <= 9) chord.Key = uint32_t(VK_NUMPAD0 + number(3));
        else if (part.rfind("key", 0) == 0 && number(3) > 0 && number(3) < 256) chord.Key = uint32_t(number(3));
        else for (const auto& k : KeyNames) if (Lower(k.name) == part) chord.Key = k.key;
        if (!chord.Key) return {};
    }
    // A modifier alone is a key as well, for example to run in a game.
    if (!chord.Key && chord.Ctrl + chord.Shift + chord.Alt == 1) chord = {uint32_t(chord.Ctrl ? VK_CONTROL : chord.Shift ? VK_SHIFT : VK_MENU)};
    return chord.Key ? chord : FKeyChord{};
}

// ---- InputKeySelector --------------------------------------------------------
std::string InputKeySelector::DisplayText() const {
    if (bIsSelectingKey) return KeySelectionText;
    return SelectedKey.empty() ? NoKeySpecifiedText : SelectedKey;
}
void InputKeySelector::SetSelectedKey(const std::string& chord) {
    if (chord == SelectedKey) return;
    SelectedKey = chord;
    OnKeySelected.Broadcast();
}
void InputKeySelector::SetIsSelecting(bool selecting) {
    if (selecting == bIsSelectingKey) return;
    bIsSelectingKey = selecting;
    OnIsSelectingKeyChanged.Broadcast();
}
FVector2D InputKeySelector::ComputeDesiredSize() const {
    FSlateFontInfo font;
    font.Size = FontSize;
    return {std::max(120.0f, MeasureTextWidth(DisplayText(), font) + 24.0f), FontSize + 13.0f};
}
FReply InputKeySelector::OnMouseButtonDown(const FPointerEvent& event) {
    if (bIsSelectingKey && bGameKeys) {
        constexpr uint32_t buttons[] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON};
        if (event.Button < 0 || event.Button > 2) return FReply::Handled();
        SetIsSelecting(false);
        FKeyChord chord;
        chord.Key = buttons[event.Button];
        SetSelectedKey(chord.ToString());
        return FReply::Handled();
    }
    if (event.Button != 0) return FReply::Unhandled();
    SetIsSelecting(!bIsSelectingKey);
    return FReply::Handled().SetFocus();
}
FReply InputKeySelector::OnKeyDown(const FKeyEvent& event) {
    if (!bIsSelectingKey) {
        if (event.Repeat) return FReply::Unhandled();
        if (event.Key == VK_RETURN || event.Key == VK_SPACE) { SetIsSelecting(true); return FReply::Handled(); }
        if (event.Key == VK_DELETE || event.Key == VK_BACK) { SetSelectedKey({}); return FReply::Handled(); }
        return FReply::Unhandled();
    }
    // Wait for a real key while modifiers are held.
    if (event.Repeat) return FReply::Handled();
    if (IsModifier(event.Key) && !bGameKeys) return FReply::Handled();
    SetIsSelecting(false);
    if (event.Key == VK_ESCAPE) return FReply::Handled();
    FKeyChord chord;
    chord.Key = event.Key;
    if (bAllowModifierKeys && !IsModifier(event.Key)) { chord.Ctrl = event.Ctrl; chord.Shift = event.Shift; chord.Alt = event.Alt; }
    SetSelectedKey(chord.ToString());
    return FReply::Handled();
}
}
