// ============================================================================
// hudeditor.cpp
// Small Win32 HUD editor. PWidget supplies widgets and font rasterization,
// PWidgetRenderer supplies CPU HUD rendering, and Core supplies input events.
// ============================================================================

#include "Core/winApi32.hpp"
#include "Core/inputs.hpp"
#include "Core/Logger.hpp"
#include "PWidget/Pannels.hpp"
#include "PWidget/TextEngine.hpp"
#include "PWidgetRenderer/PWidgetRenderer.hpp"
#include "Engine/Hud/hud.hpp"

#include <windows.h>
#include <commdlg.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

constexpr int kInitialWidth = 800;
constexpr int kInitialHeight = 600;
constexpr int kToolbarHeight = 30;
constexpr int kStatusHeight = 20;
constexpr float kUiFontSize = 10.0f;
constexpr float kMenuRowHeight = 18.0f;
constexpr float kDropdownOptionHeight = kMenuRowHeight;
constexpr const char* kFontPath = "Engine\\assets\\Fonts\\arial\\ARIAL.TTF";
constexpr const char* kSystemFontPath = "C:\\Windows\\Fonts\\arial.ttf";
constexpr const char* kHudPath = "Engine\\assets\\hud\\hud.hud";
constexpr UINT_PTR kPropertyOkId = 1001;
constexpr UINT_PTR kPropertyCancelId = 1002;
constexpr UINT_PTR kPropertyAddArgumentId = 1003;
constexpr UINT_PTR kPropertyAutoAnchorId = 1004;
constexpr UINT_PTR kContextPropertiesId = 1100;
constexpr UINT_PTR kContextDeleteId = 1101;
constexpr UINT_PTR kContextAddBaseId = 1200;
constexpr UINT_PTR kContextAddChildBaseId = 1300;
constexpr UINT_PTR kContextPropertiesBaseId = 1400;
constexpr UINT_PTR kPropertyRemoveArgumentBaseId = 2000;
constexpr UINT_PTR kPropertyToggleSectionBaseId = 2100;
constexpr UINT_PTR kPropertyRefreshTimer = 41;
constexpr UINT kOpenPropertiesMessage = WM_APP + 1;
constexpr const wchar_t* kPropertyContentClassName = L"BppHudPropertyContentWindow";
constexpr size_t kMaxContextProperties = 8;
constexpr int kPropertyWindowWidth = 620;
constexpr int kPropertyWindowHeight = 640;

// ============================================================================
// BINARY WRITER - mirrors the read order of ChekV1500() byte by byte
// ============================================================================

class HudBinaryWriter
{
public:
    std::vector<uint8_t> buffer;

    void U8(uint8_t v)  { buffer.push_back(v); }
    void U16(uint16_t v){ U8(v & 0xFF); U8((v >> 8) & 0xFF); }
    void U32(uint32_t v){ U16(v & 0xFFFF); U16((v >> 16) & 0xFFFF); }
    void I32(int32_t v) { U32(static_cast<uint32_t>(v)); }

    void F32(float v) {
        uint32_t bits;
        std::memcpy(&bits, &v, sizeof(float));
        U32(bits);
    }

    void Str(const std::string& s) {
        U16(static_cast<uint16_t>(s.size()));
        buffer.insert(buffer.end(), s.begin(), s.end());
    }

    void Vec2(float x, float y)  { F32(x); F32(y); }
    void Margin(float l, float t, float r, float b) { F32(l); F32(t); F32(r); F32(b); }
    void Color(const float c[4]) { F32(c[0]); F32(c[1]); F32(c[2]); F32(c[3]); }

    bool SaveToFile(const std::string& path) const {
        std::ofstream file(path, std::ios::binary);
        if (!file) return false;
        file.write(reinterpret_cast<const char*>(buffer.data()),
                   static_cast<std::streamsize>(buffer.size()));
        return file.good();
    }
};

// Type markers matching ChekV1500().
enum WidgetType : uint8_t {
    T_CanvasPanel = 1, T_HorizontalBox = 2, T_GridPanel = 3, T_ScrollBox = 4,
    T_Button = 5, T_TextBlock = 6, T_Image = 7, T_CheckBox = 8,
    T_ComboBox = 9, T_EditableTextBox = 10, T_Slider = 11, T_ProgressBar = 12
};

enum class PropertyKind { Text, Number, Boolean, Multiline, Choice };

struct PropertyField {
    std::string key;
    std::string label;
    std::string value;
    PropertyKind kind = PropertyKind::Text;
    bool fullWidth = false;
    std::string section = "Dane";
    std::vector<std::string> options;
    // Child-list choices use 0 for the placeholder and a widget ID otherwise.
    std::vector<uint32_t> childIds;
};

struct PropertyControlPlacement {
    HWND handle = nullptr;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    bool fixedToBottom = false;
};

struct EventArgument {
    std::string type;
    std::string name;
    std::string defaultValue;
};

struct EventBinding {
    std::string eventName;
    std::string functionSignature;
    std::string functionName;
    std::vector<EventArgument> eventArguments;
};

struct WidgetNode {
    uint32_t id = 0;
    uint32_t parentId = 0;
    uint8_t type = 0;

    uint8_t visibility = 0;
    float opacity = 1.0f;
    bool enabled = true;
    float translation[2] = {0, 0};
    float scale[2] = {1, 1};
    float angle = 0.0f;

    uint8_t orientation = 0;
    float scrollOffset = 0.0f;
    float colorAndOpacity[4] = {1, 1, 1, 1};
    float backgroundColor[4] = {0.20f, 0.45f, 0.70f, 1.0f};
    uint8_t clickMethod = 0;
    std::string text;
    float fontSize = kUiFontSize;
    std::string resourceName;
    float imageSize[2] = {48, 48};
    uint8_t checkedState = 0;
    std::vector<std::string> options;
    int32_t selectedIndex = -1;
    std::string hintText;
    bool readOnly = false;
    bool password = false;
    float minValue = 0.0f, maxValue = 100.0f, value = 50.0f, stepSize = 1.0f;
    float percent = 0.5f;
    bool marquee = false;

    float offsets[4] = {0, 0, 0, 0};
    float anchorMin[2] = {0, 0};
    float anchorMax[2] = {0, 0};
    float alignment[2] = {0, 0};
    bool autoSize = false;
    int32_t zOrder = 0;
    int32_t row = 0, col = 0, rowSpan = 1, colSpan = 1;
    float padding[4] = {0, 0, 0, 0};
    uint8_t hAlign = 0, vAlign = 0;
    uint8_t sizeRule = 0;
    float sizeValue = 1.0f;

    // Editor-only event binding metadata. The HUD v1500 payload remains unchanged.
    std::string eventName;
    std::string functionName;
    std::string functionSignature;
    std::vector<EventArgument> eventArguments;
    // Additional editor-only bindings keep a separate function for every event.
    std::vector<EventBinding> eventBindings;
};

std::wstring WideFromUtf8(const std::string& text) {
    if (text.empty()) return L"";
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return std::wstring(text.begin(), text.end());
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

std::string Utf8FromWide(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (length <= 0) return std::string(text.begin(), text.end());
    std::string result(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        result.data(), length, nullptr, nullptr);
    return result;
}

std::wstring ReadMenuItemText(ULONG_PTR itemData, HMENU menu, UINT itemId) {
    if (itemData != 0) {
        const auto* text = reinterpret_cast<const std::wstring*>(itemData);
        if (text) return *text;
    }

    // Normal menu items use the system string instead of application data.
    if (!menu) return {};
    const int length = GetMenuStringW(menu, itemId, nullptr, 0, MF_BYCOMMAND);
    if (length <= 0) return {};
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    const int copied = GetMenuStringW(menu, itemId, text.data(), length + 1, MF_BYCOMMAND);
    if (copied <= 0) return {};
    text.resize(static_cast<size_t>(copied));
    return text;
}

namespace EditorLog {

bool initialized = false;
std::string logFile = "hudeditor.log";

bool CanCreateFile(const std::string& path) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    CloseHandle(file);
    return true;
}

void Init() {
    char module[MAX_PATH]{};
    const DWORD length = GetModuleFileNameA(nullptr, module, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        const std::string path(module, length);
        const size_t separator = path.find_last_of("\\/");
        if (separator != std::string::npos)
            logFile = path.substr(0, separator + 1) + "hudeditor.log";
    }
    if (!CanCreateFile(logFile)) logFile = "hudeditor.log";
    LOG_INITLOGGER(logFile.c_str());
    initialized = true;
}

void Write(const std::string& message) {
    const std::string line = "[hudeditor] " + message + "\n";
    OutputDebugStringA(line.c_str());
#ifndef NDEBUG
    if (initialized) LOG_OUT("%s", true, message.c_str());
#endif
}

void Win32Error(const char* step) {
    const DWORD error = GetLastError();
    Write(std::string(step) + ": Win32 error=" + std::to_string(error));
}

void ShowError(const std::string& message) {
    Write("FATAL: " + message);
    const std::string fullMessage = message + "\nLog: " + logFile;
    MessageBoxA(nullptr, fullMessage.c_str(), "HUD Editor - error",
                MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

void Shutdown() {
#ifndef NDEBUG
    if (initialized) LOG_DESTROYLOGGER();
#endif
    initialized = false;
}

} // namespace EditorLog

LONG WINAPI HudEditorExceptionFilter(EXCEPTION_POINTERS* exception) {
    if (exception && exception->ExceptionRecord) {
        const EXCEPTION_RECORD* record = exception->ExceptionRecord;
        std::ostringstream message;
        message << "Unhandled exception code=0x" << std::hex << record->ExceptionCode
                << " address=0x" << reinterpret_cast<uintptr_t>(record->ExceptionAddress);
        EditorLog::Write(message.str());
    } else {
        EditorLog::Write("Unhandled exception with no exception record");
    }
    EditorLog::ShowError("HUD Editor crashed. See hudeditor.log for details.");
    return EXCEPTION_EXECUTE_HANDLER;
}

std::string Trim(const std::string& value) {
    const size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::vector<std::string> SplitString(const std::string& value, char delimiter) {
    std::vector<std::string> result;
    size_t start = 0;
    while (start <= value.size()) {
        const size_t end = value.find(delimiter, start);
        result.push_back(value.substr(start, end == std::string::npos ? end : end - start));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return result;
}

std::string NumberString(float value) {
    std::ostringstream stream;
    stream << std::setprecision(7) << value;
    return stream.str();
}

bool ParseNumber(const std::string& text, float& value) {
    const std::string trimmed = Trim(text);
    if (trimmed.empty()) return false;
    char* end = nullptr;
    value = std::strtof(trimmed.c_str(), &end);
    return end && *end == '\0';
}

bool ParseInteger(const std::string& text, int32_t& value) {
    const std::string trimmed = Trim(text);
    if (trimmed.empty()) return false;
    char* end = nullptr;
    const long parsed = std::strtol(trimmed.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    value = static_cast<int32_t>(parsed);
    return true;
}

bool ParseColor(const std::string& text, float color[4]) {
    const auto parts = SplitString(text, ',');
    if (parts.size() != 4) return false;
    for (size_t i = 0; i < 4; ++i)
        if (!ParseNumber(parts[i], color[i])) return false;
    return true;
}

std::string ColorString(const float color[4]) {
    return NumberString(color[0]) + "," + NumberString(color[1]) + "," +
           NumberString(color[2]) + "," + NumberString(color[3]);
}

std::vector<EventArgument> ParseFunctionArguments(const std::string& signature,
                                                   std::string* functionName = nullptr,
                                                   const std::vector<EventArgument>& previous = {}) {
    std::vector<EventArgument> result;
    const std::string trimmed = Trim(signature);
    const size_t open = trimmed.find('(');
    const size_t close = trimmed.rfind(')');
    if (functionName) *functionName = open == std::string::npos ? trimmed : Trim(trimmed.substr(0, open));
    if (open == std::string::npos || close == std::string::npos || close <= open) return result;

    const std::string arguments = trimmed.substr(open + 1, close - open - 1);
    if (Trim(arguments).empty()) return result;
    const auto parts = SplitString(arguments, ',');
    for (size_t i = 0; i < parts.size(); ++i) {
        std::string part = Trim(parts[i]);
        if (part.empty()) continue;
        EventArgument argument;
        bool hasExplicitDefault = false;
        const size_t equals = part.find('=');
        if (equals != std::string::npos) {
            argument.defaultValue = Trim(part.substr(equals + 1));
            hasExplicitDefault = true;
            part = Trim(part.substr(0, equals));
        }
        const size_t separator = part.find_last_of(" \t");
        if (separator == std::string::npos) {
            argument.type = part;
            argument.name = "arg" + std::to_string(i + 1);
        } else {
            argument.type = Trim(part.substr(0, separator));
            argument.name = Trim(part.substr(separator + 1));
        }
        if (argument.name.empty()) argument.name = "arg" + std::to_string(i + 1);
        const std::string key = argument.type + " " + argument.name;
        if (!hasExplicitDefault) {
            for (const auto& old : previous) {
                if (old.type + " " + old.name == key) {
                    argument.defaultValue = old.defaultValue;
                    break;
                }
            }
        }
        result.push_back(std::move(argument));
    }
    return result;
}

bool HasCompleteFunctionSignature(const std::string& signature) {
    const std::string trimmed = Trim(signature);
    const size_t open = trimmed.find('(');
    const size_t close = trimmed.rfind(')');
    return open != std::string::npos && close != std::string::npos && close > open;
}

std::string EventBindingsPath(const std::string& hudPath) {
    return hudPath + ".events";
}

std::vector<WidgetNode> g_nodes;
uint32_t g_nextId = 1;
std::unordered_map<uint32_t, BPP::Widget*> g_widgetById;
std::unordered_map<BPP::Widget*, uint32_t> g_idByWidget;

const char* TypeName(uint8_t type) {
    switch (type) {
        case T_CanvasPanel:     return "CanvasPanel";
        case T_HorizontalBox:   return "HorizontalBox";
        case T_GridPanel:       return "GridPanel";
        case T_ScrollBox:       return "ScrollBox";
        case T_Button:          return "Button";
        case T_TextBlock:       return "TextBlock";
        case T_Image:           return "Image";
        case T_CheckBox:        return "CheckBox";
        case T_ComboBox:        return "ComboBoxString";
        case T_EditableTextBox: return "EditableTextBox";
        case T_Slider:          return "Slider";
        case T_ProgressBar:     return "ProgressBar";
        default:                return "Unknown";
    }
}

const char* WidgetOptionName(uint8_t type) {
    switch (type) {
        case T_CanvasPanel:     return "Panel";
        case T_HorizontalBox:   return "Pole poziome";
        case T_GridPanel:       return "Siatka";
        case T_ScrollBox:       return "ScrollBox";
        case T_Button:          return "Przycisk";
        case T_TextBlock:       return "Tekst";
        case T_Image:           return "Obraz";
        case T_CheckBox:        return "Checkbox";
        case T_ComboBox:        return "Lista rozwijana";
        case T_EditableTextBox: return "Pole tekstowe";
        case T_Slider:          return "Suwak";
        case T_ProgressBar:     return "Pasek postep u";
        default:                return "Nieznany";
    }
}

WidgetNode* FindNode(uint32_t id) {
    for (auto& node : g_nodes) if (node.id == id) return &node;
    return nullptr;
}

EventBinding* FindEventBinding(WidgetNode& node, const std::string& eventName) {
    for (auto& binding : node.eventBindings)
        if (binding.eventName == eventName) return &binding;
    return nullptr;
}

const EventBinding* FindEventBinding(const WidgetNode& node, const std::string& eventName) {
    for (const auto& binding : node.eventBindings)
        if (binding.eventName == eventName) return &binding;
    return nullptr;
}

EventBinding ActiveEventBinding(const WidgetNode& node) {
    return EventBinding{node.eventName, node.functionSignature, node.functionName, node.eventArguments};
}

void StoreActiveEventBinding(WidgetNode& node) {
    if (node.eventName.empty()) return;
    EventBinding active = ActiveEventBinding(node);
    if (EventBinding* binding = FindEventBinding(node, node.eventName)) {
        *binding = std::move(active);
        return;
    }
    if (!node.functionSignature.empty() || !node.functionName.empty() || !node.eventArguments.empty())
        node.eventBindings.push_back(std::move(active));
}

void ActivateEventBinding(WidgetNode& node, const std::string& eventName, bool storeCurrent = true) {
    if (storeCurrent) StoreActiveEventBinding(node);
    node.eventName = eventName;
    if (const EventBinding* binding = FindEventBinding(node, eventName)) {
        node.functionSignature = binding->functionSignature;
        node.functionName = binding->functionName;
        node.eventArguments = binding->eventArguments;
    } else {
        node.functionSignature.clear();
        node.functionName.clear();
        node.eventArguments.clear();
    }
}

std::vector<EventBinding> EventBindingsForSave(const WidgetNode& node) {
    std::vector<EventBinding> result = node.eventBindings;
    if (!node.eventName.empty() || !node.functionSignature.empty() ||
        !node.functionName.empty() || !node.eventArguments.empty()) {
        EventBinding active = ActiveEventBinding(node);
        bool found = false;
        for (auto& binding : result) {
            if (binding.eventName == node.eventName) {
                binding = std::move(active);
                found = true;
                break;
            }
        }
        if (!found) result.push_back(std::move(active));
    }
    if (!node.eventName.empty()) {
        const auto active = std::find_if(result.begin(), result.end(), [&](const EventBinding& binding) {
            return binding.eventName == node.eventName;
        });
        if (active != result.end() && active != result.begin()) std::rotate(result.begin(), active, active + 1);
    }
    result.erase(std::remove_if(result.begin(), result.end(), [](const EventBinding& binding) {
        return binding.eventName.empty() && binding.functionSignature.empty() &&
               binding.functionName.empty() && binding.eventArguments.empty();
    }), result.end());
    return result;
}

std::string BuildFunctionSignature(const std::string& functionName,
                                   const std::vector<EventArgument>& arguments) {
    const std::string trimmedName = Trim(functionName);
    std::string signature = trimmedName.empty() ? "Funkcja" : trimmedName;
    signature += "(";
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (i) signature += ", ";
        const std::string type = Trim(arguments[i].type).empty() ? "int" : Trim(arguments[i].type);
        const std::string name = Trim(arguments[i].name).empty()
            ? "arg" + std::to_string(i + 1) : Trim(arguments[i].name);
        signature += type + " " + name;
        if (!Trim(arguments[i].defaultValue).empty())
            signature += " = " + Trim(arguments[i].defaultValue);
    }
    signature += ")";
    return signature;
}

void RemoveRecursive(uint32_t id) {
    // Restart after every erasure: records from external files are not
    // required to be topologically sorted.
    bool foundChild = true;
    while (foundChild) {
        foundChild = false;
        for (auto it = g_nodes.begin(); it != g_nodes.end(); ++it) {
            if (it->parentId == id && it->id != id) {
                const uint32_t childId = it->id;
                RemoveRecursive(childId);
                foundChild = true;
                break;
            }
        }
    }
    for (auto it = g_nodes.begin(); it != g_nodes.end(); ++it) {
        if (it->id == id) {
            g_nodes.erase(it);
            return;
        }
    }
}

WidgetNode MakeDefaultNode(uint8_t type) {
    WidgetNode node;
    node.type = type;
    node.options = {"Opcja 1", "Opcja 2", "Opcja 3"};
    node.selectedIndex = 0;
    node.hintText = "Wpisz...";
    node.fontSize = kUiFontSize;
    if (type == T_Button) node.eventName = "FOnButtonHoverEvent";
    else if (type == T_CheckBox) node.eventName = "FOnCheckStateChanged";
    else if (type == T_ComboBox) node.eventName = "FOnSelectionChangedEvent";
    else if (type == T_EditableTextBox) node.eventName = "FOnTextChangedEvent";
    else if (type == T_Slider) node.eventName = "FOnFloatValueChangedEvent";

    switch (type) {
        case T_TextBlock:
            node.text = "Tekst";
            break;
        case T_Image:
            node.resourceName = "icon.png";
            break;
        case T_EditableTextBox:
            node.text = "Tekst";
            break;
        default:
            break;
    }
    return node;
}

void SetNodeRect(WidgetNode& node, float x, float y, float width, float height) {
    node.offsets[0] = x;
    node.offsets[1] = y;
    node.offsets[2] = width;
    node.offsets[3] = height;
    node.anchorMin[0] = node.anchorMin[1] = 0.0f;
    node.anchorMax[0] = node.anchorMax[1] = 0.0f;
    node.alignment[0] = node.alignment[1] = 0.0f;
}

BPP::FLinearColor ToColor(const float c[4]) {
    return BPP::FLinearColor(c[0], c[1], c[2], c[3]);
}

std::unique_ptr<BPP::Widget> MakePWidget(const WidgetNode& node) {
    std::unique_ptr<BPP::Widget> result;

    switch (node.type) {
        case T_CanvasPanel:
            result = std::make_unique<BPP::CanvasPanel>();
            break;
        case T_HorizontalBox:
            result = std::make_unique<BPP::HorizontalBox>();
            break;
        case T_GridPanel:
            result = std::make_unique<BPP::GridPanel>();
            break;
        case T_ScrollBox: {
            auto widget = std::make_unique<BPP::ScrollBox>();
            widget->Orientation = static_cast<BPP::EOrientation>(node.orientation);
            widget->ScrollOffset = node.scrollOffset;
            result = std::move(widget);
            break;
        }
        case T_Button: {
            auto widget = std::make_unique<BPP::Button>();
            widget->ColorAndOpacity = ToColor(node.colorAndOpacity);
            widget->BackgroundColor = ToColor(node.backgroundColor);
            widget->ClickMethod = static_cast<BPP::EButtonClickMethod::Type>(node.clickMethod);
            result = std::move(widget);
            break;
        }
        case T_TextBlock: {
            auto widget = std::make_unique<BPP::TextBlock>();
            widget->Text = node.text;
            widget->ColorAndOpacity = ToColor(node.colorAndOpacity);
            widget->Font.FontPath = kFontPath;
            widget->Font.Size = node.fontSize;
            result = std::move(widget);
            break;
        }
        case T_Image: {
            auto widget = std::make_unique<BPP::Image>();
            widget->Brush.ResourceName = node.resourceName;
            widget->Brush.ImageSize = FVector2D(node.imageSize[0], node.imageSize[1]);
            widget->ColorAndOpacity = ToColor(node.colorAndOpacity);
            result = std::move(widget);
            break;
        }
        case T_CheckBox: {
            auto widget = std::make_unique<BPP::CheckBox>();
            widget->CheckedState = static_cast<BPP::ECheckBoxState>(node.checkedState);
            widget->ForegroundColor = ToColor(node.colorAndOpacity);
            result = std::move(widget);
            break;
        }
        case T_ComboBox: {
            auto widget = std::make_unique<BPP::ComboBoxString>();
            for (const auto& option : node.options) widget->AddOption(option);
            if (node.selectedIndex >= 0) widget->SetSelectedIndex(node.selectedIndex);
            else widget->ClearSelection();
            widget->FontSize = node.fontSize;
            widget->ForegroundColor = BPP::FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
            widget->Placeholder = "Wybierz...";
            result = std::move(widget);
            break;
        }
        case T_EditableTextBox: {
            auto widget = std::make_unique<BPP::EditableTextBox>();
            widget->Text = node.text;
            widget->HintText = node.hintText;
            widget->bIsReadOnly = node.readOnly;
            widget->bIsPassword = node.password;
            widget->ForegroundColor = ToColor(node.colorAndOpacity);
            widget->WidgetStyle.FontSize = node.fontSize;
            widget->WidgetStyle.TextStyle.Font.FontPath = kFontPath;
            widget->WidgetStyle.TextStyle.Font.Size = node.fontSize;
            result = std::move(widget);
            break;
        }
        case T_Slider: {
            auto widget = std::make_unique<BPP::Slider>();
            widget->SetMinAndMaxValues(node.minValue, node.maxValue);
            widget->SetValue(node.value);
            widget->SetStepSize(node.stepSize);
            widget->Orientation = static_cast<BPP::EOrientation>(node.orientation);
            result = std::move(widget);
            break;
        }
        case T_ProgressBar: {
            auto widget = std::make_unique<BPP::ProgressBar>();
            widget->SetPercent(node.percent);
            widget->SetFillColorAndOpacity(ToColor(node.colorAndOpacity));
            widget->SetIsMarquee(node.marquee);
            result = std::move(widget);
            break;
        }
        default:
            return nullptr;
    }

    if (auto* panel = dynamic_cast<BPP::Panel*>(result.get())) panel->SetOwnsChildren(false);
    result->VisibilityState = static_cast<BPP::Visibility>(node.visibility);
    result->RenderOpacity = node.opacity;
    result->bIsEnabled = node.enabled;
    result->RenderTransform.Translation = FVector2D(node.translation[0], node.translation[1]);
    result->RenderTransform.Scale = FVector2D(node.scale[0], node.scale[1]);
    result->RenderTransform.Angle = node.angle;
    return result;
}

void ApplySlotLayout(BPP::Widget* widget, const WidgetNode& node) {
    if (!widget || !widget->Slot) return;
    if (auto* slot = dynamic_cast<BPP::CanvasPanelSlot*>(widget->Slot)) {
        slot->LayoutData.Offsets = BPP::FMargin(node.offsets[0], node.offsets[1], node.offsets[2], node.offsets[3]);
        slot->LayoutData.Anchors.Minimum = FVector2D(node.anchorMin[0], node.anchorMin[1]);
        slot->LayoutData.Anchors.Maximum = FVector2D(node.anchorMax[0], node.anchorMax[1]);
        slot->LayoutData.Alignment = FVector2D(node.alignment[0], node.alignment[1]);
        slot->bAutoSize = node.autoSize;
        slot->ZOrder = node.zOrder;
    } else if (auto* slot = dynamic_cast<BPP::GridSlot*>(widget->Slot)) {
        slot->Row = node.row;
        slot->Column = node.col;
        slot->RowSpan = node.rowSpan;
        slot->ColumnSpan = node.colSpan;
        slot->Padding = BPP::FMargin(node.padding[0], node.padding[1], node.padding[2], node.padding[3]);
        slot->HorizontalAlignment = static_cast<BPP::EHorizontalAlignment>(node.hAlign);
        slot->VerticalAlignment = static_cast<BPP::EVerticalAlignment>(node.vAlign);
    } else if (auto* slot = dynamic_cast<BPP::HorizontalBoxSlot*>(widget->Slot)) {
        slot->Padding = BPP::FMargin(node.padding[0], node.padding[1], node.padding[2], node.padding[3]);
        slot->Size.SizeRule = static_cast<BPP::ESlateSizeRule>(node.sizeRule);
        slot->Size.Value = node.sizeValue;
        slot->HorizontalAlignment = static_cast<BPP::EHorizontalAlignment>(node.hAlign);
        slot->VerticalAlignment = static_cast<BPP::EVerticalAlignment>(node.vAlign);
    } else if (auto* slot = dynamic_cast<BPP::ScrollBoxSlot*>(widget->Slot)) {
        slot->Padding = BPP::FMargin(node.padding[0], node.padding[1], node.padding[2], node.padding[3]);
        slot->HorizontalAlignment = static_cast<BPP::EHorizontalAlignment>(node.hAlign);
        slot->VerticalAlignment = static_cast<BPP::EVerticalAlignment>(node.vAlign);
    }
}

BPP::PanelSlot* AttachWidget(BPP::Widget* child, BPP::Panel* parent, const WidgetNode* node = nullptr) {
    if (!child || !parent) return nullptr;
    BPP::PanelSlot* slot = nullptr;
    if (auto* canvas = dynamic_cast<BPP::CanvasPanel*>(parent)) {
        slot = canvas->AddChildToCanvas(child);
    } else if (auto* grid = dynamic_cast<BPP::GridPanel*>(parent)) {
        slot = grid->AddChildToGrid(child, node ? node->row : 0, node ? node->col : 0);
    } else if (auto* box = dynamic_cast<BPP::HorizontalBox*>(parent)) {
        slot = box->AddChildToHorizontalBox(child);
    } else if (auto* scroll = dynamic_cast<BPP::ScrollBox*>(parent)) {
        slot = scroll->AddChild(child);
    } else if (auto* content = dynamic_cast<BPP::ContentWidget*>(parent)) {
        slot = content->GetChildrenCount() == 0 ? content->SetContent(child) : content->AddChild(child);
    } else {
        slot = parent->AddChild(child);
    }
    if (slot && node) ApplySlotLayout(child, *node);
    return slot;
}

uint8_t WidgetTypeFrom(const BPP::Widget* widget) {
    if (!widget) return 0;
    if (dynamic_cast<const BPP::CanvasPanel*>(widget)) return T_CanvasPanel;
    if (dynamic_cast<const BPP::GridPanel*>(widget)) return T_GridPanel;
    if (dynamic_cast<const BPP::HorizontalBox*>(widget)) return T_HorizontalBox;
    if (dynamic_cast<const BPP::ScrollBox*>(widget)) return T_ScrollBox;
    if (dynamic_cast<const BPP::Button*>(widget)) return T_Button;
    if (dynamic_cast<const BPP::CheckBox*>(widget)) return T_CheckBox;
    if (dynamic_cast<const BPP::ComboBoxString*>(widget)) return T_ComboBox;
    if (dynamic_cast<const BPP::EditableTextBox*>(widget)) return T_EditableTextBox;
    if (dynamic_cast<const BPP::Slider*>(widget)) return T_Slider;
    if (dynamic_cast<const BPP::ProgressBar*>(widget)) return T_ProgressBar;
    if (dynamic_cast<const BPP::Image*>(widget)) return T_Image;
    if (dynamic_cast<const BPP::TextBlock*>(widget)) return T_TextBlock;
    return 0;
}

void CopyColor(const BPP::FLinearColor& color, float out[4]) {
    out[0] = color.R; out[1] = color.G; out[2] = color.B; out[3] = color.A;
}

bool CanHaveChildren(uint8_t type) {
    return type == T_CanvasPanel || type == T_HorizontalBox || type == T_GridPanel ||
           type == T_ScrollBox || type == T_Button || type == T_CheckBox ||
           type == T_ComboBox;
}

bool HasEventBinding(uint8_t type) {
    return type == T_Button || type == T_CheckBox || type == T_ComboBox ||
           type == T_EditableTextBox || type == T_Slider;
}

std::vector<std::string> EventNamesForType(uint8_t type) {
    switch (type) {
        case T_Button:
            return {"FOnButtonClickedEvent", "FOnButtonPressedEvent", "FOnButtonReleasedEvent",
                    "FOnButtonHoverEvent", "FOnButtonUnhoveredEvent"};
        case T_CheckBox:
            return {"FOnCheckStateChanged"};
        case T_ComboBox:
            return {"FOnSelectionChangedEvent", "FOnOpeningEvent"};
        case T_EditableTextBox:
            return {"FOnTextChangedEvent", "FOnTextCommittedEvent"};
        case T_Slider:
            return {"FOnFloatValueChangedEvent"};
        default:
            return {};
    }
}

WidgetNode NodeFromWidget(const BPP::Widget* widget, uint32_t id, uint32_t parentId) {
    WidgetNode node;
    node.id = id;
    node.parentId = parentId;
    node.type = WidgetTypeFrom(widget);
    node.fontSize = kUiFontSize;
    node.hintText = "Wpisz...";
    if (!widget) return node;

    node.visibility = static_cast<uint8_t>(widget->VisibilityState);
    node.opacity = widget->RenderOpacity;
    node.enabled = widget->bIsEnabled;
    node.translation[0] = widget->RenderTransform.Translation.X;
    node.translation[1] = widget->RenderTransform.Translation.Y;
    node.scale[0] = widget->RenderTransform.Scale.X;
    node.scale[1] = widget->RenderTransform.Scale.Y;
    node.angle = widget->RenderTransform.Angle;

    if (const auto* scroll = dynamic_cast<const BPP::ScrollBox*>(widget)) {
        node.orientation = static_cast<uint8_t>(scroll->Orientation);
        node.scrollOffset = scroll->ScrollOffset;
    } else if (const auto* button = dynamic_cast<const BPP::Button*>(widget)) {
        CopyColor(button->ColorAndOpacity, node.colorAndOpacity);
        CopyColor(button->BackgroundColor, node.backgroundColor);
        node.clickMethod = static_cast<uint8_t>(button->ClickMethod);
    } else if (const auto* text = dynamic_cast<const BPP::TextBlock*>(widget)) {
        node.text = text->Text;
        CopyColor(text->ColorAndOpacity, node.colorAndOpacity);
        node.fontSize = text->Font.Size;
    } else if (const auto* image = dynamic_cast<const BPP::Image*>(widget)) {
        node.resourceName = image->Brush.ResourceName;
        node.imageSize[0] = image->Brush.ImageSize.X;
        node.imageSize[1] = image->Brush.ImageSize.Y;
        CopyColor(image->ColorAndOpacity, node.colorAndOpacity);
    } else if (const auto* check = dynamic_cast<const BPP::CheckBox*>(widget)) {
        node.checkedState = static_cast<uint8_t>(check->CheckedState);
        CopyColor(check->ForegroundColor, node.colorAndOpacity);
    } else if (const auto* combo = dynamic_cast<const BPP::ComboBoxString*>(widget)) {
        node.fontSize = combo->FontSize;
        for (int32_t i = 0; i < combo->GetOptionCount(); ++i)
            node.options.push_back(combo->GetOptionAtIndex(i));
        node.selectedIndex = combo->GetSelectedIndex();
    } else if (const auto* edit = dynamic_cast<const BPP::EditableTextBox*>(widget)) {
        node.text = edit->Text;
        node.hintText = edit->HintText;
        node.readOnly = edit->bIsReadOnly;
        node.password = edit->bIsPassword;
        node.fontSize = edit->WidgetStyle.FontSize;
        CopyColor(edit->ForegroundColor, node.colorAndOpacity);
    } else if (const auto* slider = dynamic_cast<const BPP::Slider*>(widget)) {
        node.minValue = slider->MinValue;
        node.maxValue = slider->MaxValue;
        node.value = slider->Value;
        node.stepSize = slider->StepSize;
        node.orientation = static_cast<uint8_t>(slider->Orientation);
    } else if (const auto* progress = dynamic_cast<const BPP::ProgressBar*>(widget)) {
        node.percent = progress->Percent;
        CopyColor(progress->FillColorAndOpacity, node.colorAndOpacity);
        node.marquee = progress->bIsMarquee;
    }

    if (const auto* slot = dynamic_cast<const BPP::CanvasPanelSlot*>(widget->Slot)) {
        node.offsets[0] = slot->LayoutData.Offsets.Left;
        node.offsets[1] = slot->LayoutData.Offsets.Top;
        node.offsets[2] = slot->LayoutData.Offsets.Right;
        node.offsets[3] = slot->LayoutData.Offsets.Bottom;
        node.anchorMin[0] = slot->LayoutData.Anchors.Minimum.X;
        node.anchorMin[1] = slot->LayoutData.Anchors.Minimum.Y;
        node.anchorMax[0] = slot->LayoutData.Anchors.Maximum.X;
        node.anchorMax[1] = slot->LayoutData.Anchors.Maximum.Y;
        node.alignment[0] = slot->LayoutData.Alignment.X;
        node.alignment[1] = slot->LayoutData.Alignment.Y;
        node.autoSize = slot->bAutoSize;
        node.zOrder = slot->ZOrder;
    } else if (const auto* slot = dynamic_cast<const BPP::GridSlot*>(widget->Slot)) {
        node.row = slot->Row; node.col = slot->Column;
        node.rowSpan = slot->RowSpan; node.colSpan = slot->ColumnSpan;
        node.padding[0] = slot->Padding.Left; node.padding[1] = slot->Padding.Top;
        node.padding[2] = slot->Padding.Right; node.padding[3] = slot->Padding.Bottom;
        node.hAlign = static_cast<uint8_t>(slot->HorizontalAlignment);
        node.vAlign = static_cast<uint8_t>(slot->VerticalAlignment);
    } else if (const auto* slot = dynamic_cast<const BPP::HorizontalBoxSlot*>(widget->Slot)) {
        node.padding[0] = slot->Padding.Left; node.padding[1] = slot->Padding.Top;
        node.padding[2] = slot->Padding.Right; node.padding[3] = slot->Padding.Bottom;
        node.sizeRule = static_cast<uint8_t>(slot->Size.SizeRule);
        node.sizeValue = slot->Size.Value;
        node.hAlign = static_cast<uint8_t>(slot->HorizontalAlignment);
        node.vAlign = static_cast<uint8_t>(slot->VerticalAlignment);
    } else if (const auto* slot = dynamic_cast<const BPP::ScrollBoxSlot*>(widget->Slot)) {
        node.padding[0] = slot->Padding.Left; node.padding[1] = slot->Padding.Top;
        node.padding[2] = slot->Padding.Right; node.padding[3] = slot->Padding.Bottom;
        node.hAlign = static_cast<uint8_t>(slot->HorizontalAlignment);
        node.vAlign = static_cast<uint8_t>(slot->VerticalAlignment);
    }
    return node;
}

void SetSlotRect(BPP::Widget* widget, float x, float y, float width, float height) {
    if (!widget) return;
    if (auto* slot = dynamic_cast<BPP::CanvasPanelSlot*>(widget->Slot)) {
        slot->SetPosition(FVector2D(x, y));
        slot->SetSize(FVector2D(width, height));
    }
}

bool Contains(const FRect& rect, float x, float y) {
    return x >= rect.X && y >= rect.Y && x <= rect.X + rect.Width && y <= rect.Y + rect.Height;
}

// Save the model using exactly the same record order as Engine/Hud/hud.cpp.
bool SaveHud(const std::string& path) {
    HudBinaryWriter writer;
    writer.U32(0x00445548u);
    writer.U16(1500);

    for (const auto& node : g_nodes) {
        writer.U32(node.id);
        writer.U32(node.parentId);
        writer.U8(node.type);

        switch (node.type) {
            case T_ScrollBox:
                writer.U8(node.orientation); writer.F32(node.scrollOffset);
                break;
            case T_Button:
                writer.Color(node.colorAndOpacity); writer.Color(node.backgroundColor); writer.U8(node.clickMethod);
                break;
            case T_TextBlock:
                writer.Str(node.text); writer.Color(node.colorAndOpacity); writer.F32(node.fontSize);
                break;
            case T_Image:
                writer.Str(node.resourceName); writer.Vec2(node.imageSize[0], node.imageSize[1]);
                writer.Color(node.colorAndOpacity);
                break;
            case T_CheckBox:
                writer.U8(node.checkedState); writer.Color(node.colorAndOpacity);
                break;
            case T_ComboBox:
                writer.U16(static_cast<uint16_t>(node.options.size()));
                for (const auto& option : node.options) writer.Str(option);
                writer.I32(node.selectedIndex);
                break;
            case T_EditableTextBox:
                writer.Str(node.text); writer.Str(node.hintText);
                writer.U8(node.readOnly ? 1 : 0); writer.U8(node.password ? 1 : 0);
                writer.Color(node.colorAndOpacity);
                break;
            case T_Slider:
                writer.F32(node.minValue); writer.F32(node.maxValue); writer.F32(node.value);
                writer.F32(node.stepSize); writer.U8(node.orientation);
                break;
            case T_ProgressBar:
                writer.F32(node.percent); writer.Color(node.colorAndOpacity); writer.U8(node.marquee ? 1 : 0);
                break;
            default:
                break;
        }

        writer.U8(node.visibility);
        writer.F32(node.opacity);
        writer.U8(node.enabled ? 1 : 0);
        writer.Vec2(node.translation[0], node.translation[1]);
        writer.Vec2(node.scale[0], node.scale[1]);
        writer.F32(node.angle);

        if (node.parentId != 0) {
            const WidgetNode* parent = FindNode(node.parentId);
            if (parent) {
                switch (parent->type) {
                    case T_CanvasPanel:
                        writer.Margin(node.offsets[0], node.offsets[1], node.offsets[2], node.offsets[3]);
                        writer.Vec2(node.anchorMin[0], node.anchorMin[1]);
                        writer.Vec2(node.anchorMax[0], node.anchorMax[1]);
                        writer.Vec2(node.alignment[0], node.alignment[1]);
                        writer.U8(node.autoSize ? 1 : 0);
                        writer.I32(node.zOrder);
                        break;
                    case T_GridPanel:
                        writer.I32(node.row); writer.I32(node.col); writer.I32(node.rowSpan); writer.I32(node.colSpan);
                        writer.Margin(node.padding[0], node.padding[1], node.padding[2], node.padding[3]);
                        writer.U8(node.hAlign); writer.U8(node.vAlign);
                        break;
                    case T_HorizontalBox:
                        writer.Margin(node.padding[0], node.padding[1], node.padding[2], node.padding[3]);
                        writer.U8(node.sizeRule); writer.F32(node.sizeValue);
                        writer.U8(node.hAlign); writer.U8(node.vAlign);
                        break;
                    case T_ScrollBox:
                        writer.Margin(node.padding[0], node.padding[1], node.padding[2], node.padding[3]);
                        writer.U8(node.hAlign); writer.U8(node.vAlign);
                        break;
                    default:
                        break;
                }
            }
        }
    }
    return writer.SaveToFile(path);
}

// CPU text upload target. The atlas remains in PWidget code and is sampled by
// PWidgetRenderer code; no Vulkan device is needed by the editor.
class CpuTextEngine final : public ITextEngine {
public:
    uint32_t uploadFontTexture(const void* pixelData, uint32_t width,
                               uint32_t height, uint32_t existingTextureID) override {
        if (!pixelData || width == 0 || height == 0) return UINT32_MAX;
        return existingTextureID == UINT32_MAX ? 1u : existingTextureID;
    }
};

class HudEditorApp {
public:
    int Run(HINSTANCE instance) {
        instance_ = instance;

        nwx::Nwxinit();
        BPP::inputs::InitInput();

        uiFont_ = CreateFontW(-10, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Arial");
        if (!uiFont_) EditorLog::Win32Error("CreateFontW");

        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = &HudEditorApp::WindowProc;
        windowClass.hInstance = instance_;
        windowClass.lpszClassName = L"BppHudEditorWindow";
        windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
        if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            EditorLog::Win32Error("RegisterClassExW(window)");
            EditorLog::ShowError("Nie udalo sie zarejestrowac glownego okna edytora.");
            return 1;
        }

        WNDCLASSEXW propertyClass{};
        propertyClass.cbSize = sizeof(propertyClass);
        propertyClass.lpfnWndProc = &HudEditorApp::PropertyWindowProc;
        propertyClass.hInstance = instance_;
        propertyClass.lpszClassName = L"BppHudPropertyWindow";
        propertyClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
        propertyClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(LTGRAY_BRUSH));
        if (!RegisterClassExW(&propertyClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            EditorLog::Win32Error("RegisterClassExW(properties)");
            EditorLog::ShowError("Nie udalo sie zarejestrowac okna wlasciwosci edytora.");
            return 1;
        }

        WNDCLASSEXW propertyContentClass{};
        propertyContentClass.cbSize = sizeof(propertyContentClass);
        propertyContentClass.lpfnWndProc = &HudEditorApp::PropertyContentWindowProc;
        propertyContentClass.hInstance = instance_;
        propertyContentClass.lpszClassName = kPropertyContentClassName;
        propertyContentClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
        propertyContentClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(LTGRAY_BRUSH));
        if (!RegisterClassExW(&propertyContentClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            EditorLog::Win32Error("RegisterClassExW(property content)");
            EditorLog::ShowError("Nie udalo sie zarejestrowac okna tresci wlasciwosci.");
            return 1;
        }

        window_ = CreateWindowExW(
            0, windowClass.lpszClassName, L"HUD Editor - kliknij Dodaj widget",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            CW_USEDEFAULT, CW_USEDEFAULT, kInitialWidth, kInitialHeight,
            nullptr, nullptr, instance_, this
        );
        if (!window_) {
            EditorLog::Win32Error("CreateWindowExW");
            if (uiFont_) { DeleteObject(uiFont_); uiFont_ = nullptr; }
            EditorLog::ShowError("Nie udalo sie utworzyc glownego okna edytora.");
            return 1;
        }

        ResetDocument();
        CreateUi();
        LoadFont();
        initialized_ = true;
        LayoutUi();

        LoadHudFile(kHudPath, true);
        if (statusMessage.empty()) SetStatus(fontReady_ ? "Gotowe - kliknij Dodaj widget" : fontError_);
        ShowWindow(window_, SW_SHOW);
        UpdateWindow(window_);

        MSG message{};
        while (true) {
            const BOOL result = GetMessageW(&message, nullptr, 0, 0);
            if (result == -1) {
                EditorLog::Win32Error("GetMessageW");
                break;
            }
            if (result == 0) {
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
            ProcessInput();
        }

        if (propertyWindow_) DestroyWindow(propertyWindow_);
        if (uiFont_) { DeleteObject(uiFont_); uiFont_ = nullptr; }
        if (atlas_) {
            BPP::DestroyFontAtlas(*atlas_);
            atlas_.reset();
        }
        return 0;
    }

private:
    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    bool initialized_ = false;
    bool fontReady_ = false;
    std::string fontError_ = "Brakuje fontu ARIAL.TTF";
    std::string statusMessage;
    std::string currentHudPath_ = kHudPath;
    HFONT uiFont_ = nullptr;
    HMENU activeMenu_ = nullptr;

    CpuTextEngine textEngine_;
    std::unique_ptr<BPP::FontAtlas> atlas_;
    std::vector<uint32_t> pixels_;

    BPP::HudDraw document_;
    BPP::HudDraw ui_;
    BPP::CanvasPanel* documentRoot_ = nullptr;
    BPP::CanvasPanel* uiRoot_ = nullptr;
    uint32_t documentRootId_ = 0;
    std::vector<uint32_t> documentTopLevelIds_;
    uint32_t selectedId_ = 0;
    uint32_t contextWidgetId_ = 0;
    std::vector<uint32_t> contextPropertyNodeIds_;
    bool dragging_ = false;
    uint32_t dragId_ = 0;
    float dragLastX_ = 0.0f;
    float dragLastY_ = 0.0f;
    FRect addComboRect_{100, 5, 150, 24};

    HWND propertyWindow_ = nullptr;
    uint32_t propertyNodeId_ = 0;
    WidgetNode propertyNode_;
    std::vector<PropertyField> propertyFields_;
    std::unordered_map<HWND, size_t> propertyControlIndices_;
    std::vector<HWND> propertyChildWindows_;
    std::vector<PropertyControlPlacement> propertyControlPlacements_;
    std::vector<std::string> propertySections_;
    std::unordered_map<std::string, bool> propertySectionExpanded_;
    HWND propertyContentWindow_ = nullptr;
    HWND propertySignatureEdit_ = nullptr;
    int propertyScrollOffset_ = 0;
    int propertyContentHeight_ = 0;
    int propertyClientWidth_ = 0;
    int propertyClientHeight_ = 0;
    int propertyViewportHeight_ = 0;
    bool refreshingProperties_ = false;

    BPP::Image* toolbarBackground_ = nullptr;
    BPP::TextBlock* titleText_ = nullptr;
    BPP::ComboBoxString* addCombo_ = nullptr;
    BPP::Button* saveButton_ = nullptr;
    BPP::Button* removeButton_ = nullptr;
    BPP::Button* clearButton_ = nullptr;
    BPP::Button* loadButton_ = nullptr;
    BPP::Button* propertiesButton_ = nullptr;
    FRect saveButtonRect_{260, 5, 70, 24};
    FRect removeButtonRect_{336, 5, 70, 24};
    FRect clearButtonRect_{412, 5, 76, 24};
    FRect loadButtonRect_{492, 5, 70, 24};
    FRect propertiesButtonRect_{570, 5, 90, 24};
    BPP::Image* statusBackground_ = nullptr;
    BPP::TextBlock* statusText_ = nullptr;

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        HudEditorApp* app = reinterpret_cast<HudEditorApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            app = static_cast<HudEditorApp*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            if (app) app->window_ = hwnd;
        }
        if (!app) return DefWindowProcW(hwnd, message, wParam, lParam);

        switch (message) {
            case WM_MOUSEMOVE:
                app->UpdateMouse(lParam, wParam);
                if (app->dragging_) {
                    if (wParam & MK_LBUTTON) {
                        const int x = static_cast<int>(static_cast<short>(LOWORD(lParam)));
                        const int y = static_cast<int>(static_cast<short>(HIWORD(lParam)));
                        app->DragDocumentWidget(static_cast<float>(x), static_cast<float>(y));
                    } else {
                        app->dragging_ = false;
                        app->dragId_ = 0;
                    }
                }
                return 0;
            case WM_LBUTTONDOWN:
                app->UpdateMouse(lParam, wParam);
                SetCapture(hwnd);
                BPP::inputs::PushInput(static_cast<uint8_t>(BPP::inputs::InputValue::LBUTTON),
                                       static_cast<uint8_t>(BPP::inputs::InputType::KEY));
                app->ProcessInput();
                return 0;
            case WM_LBUTTONUP:
                app->UpdateMouse(lParam, wParam);
                app->dragging_ = false;
                app->dragId_ = 0;
                BPP::inputs::PushInput(static_cast<uint8_t>(BPP::inputs::InputValue::LBUTTON),
                                       static_cast<uint8_t>(BPP::inputs::InputType::KEY_UP));
                if (GetCapture() == hwnd) ReleaseCapture();
                app->ProcessInput();
                return 0;
            case WM_RBUTTONDOWN:
                app->UpdateMouse(lParam, wParam);
                BPP::inputs::PushInput(static_cast<uint8_t>(BPP::inputs::InputValue::RBUTTON),
                                       static_cast<uint8_t>(BPP::inputs::InputType::KEY));
                app->ProcessInput();
                return 0;
            case WM_RBUTTONUP:
                app->UpdateMouse(lParam, wParam);
                BPP::inputs::PushInput(static_cast<uint8_t>(BPP::inputs::InputValue::RBUTTON),
                                       static_cast<uint8_t>(BPP::inputs::InputType::KEY_UP));
                app->ProcessInput();
                return 0;
            case WM_KEYDOWN:
                if (wParam == VK_ESCAPE) {
                    BPP::inputs::PushInput(static_cast<uint8_t>(BPP::inputs::InputValue::ESC),
                                           static_cast<uint8_t>(BPP::inputs::InputType::KEY));
                    app->ProcessInput();
                }
                return 0;
            case WM_SIZE:
                app->LayoutUi();
                return 0;
            case WM_CAPTURECHANGED:
                app->dragging_ = false;
                app->dragId_ = 0;
                return 0;
            case WM_MEASUREITEM:
                app->MeasureMenuItem(reinterpret_cast<MEASUREITEMSTRUCT*>(lParam));
                return TRUE;
            case WM_DRAWITEM:
                app->DrawMenuItem(reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
                return TRUE;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT paint{};
                HDC dc = BeginPaint(hwnd, &paint);
                app->Render(dc);
                EndPaint(hwnd, &paint);
                return 0;
            }
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
            default:
                return DefWindowProcW(hwnd, message, wParam, lParam);
        }
    }

    void UpdateMouse(LPARAM lParam, WPARAM wParam) {
        const int x = static_cast<int>(static_cast<short>(LOWORD(lParam)));
        const int y = static_cast<int>(static_cast<short>(HIWORD(lParam)));
        BPP::inputs::SetMousePosition(x, y, static_cast<uint8_t>(wParam));
    }

    void LoadFont() {
        const auto discardAtlas = [this]() {
            if (!atlas_) return;
            if (atlas_->fontMemResource) BPP::DestroyFontAtlas(*atlas_);
            atlas_.reset();
        };
        const auto load = [this, &discardAtlas](const char* path) {
            try {
                atlas_ = std::make_unique<BPP::FontAtlas>(BPP::LoadFontAtlasWithFamily(
                    textEngine_, path, {kUiFontSize}, {}, L"Arial"));
                const bool ready = atlas_ && atlas_->fontMemResource &&
                                   atlas_->textureID != UINT32_MAX && !atlas_->glyphs.empty();
                if (!ready) discardAtlas();
                return ready;
            } catch (const std::exception& error) {
                EditorLog::Write(std::string("LoadFont: exception=") + error.what());
                discardAtlas();
                return false;
            } catch (...) {
                EditorLog::Write("LoadFont: unknown exception");
                discardAtlas();
                return false;
            }
        };

        fontReady_ = load(kFontPath);
        if (!fontReady_) {
            discardAtlas();
            fontReady_ = load(kSystemFontPath);
        }
        if (!fontReady_) {
            discardAtlas();
            fontError_ = "Nie znaleziono ARIAL.TTF; tekst bedzie niedostepny";
            EditorLog::Write("LoadFont: font unavailable; continuing with fallback text metrics");
        }
    }

    BPP::Widget* OwnDocument(std::unique_ptr<BPP::Widget> widget) {
        BPP::Widget* raw = widget.get();
        document_.allWidgets.push_back(std::move(widget));
        return raw;
    }

    BPP::Widget* OwnUi(std::unique_ptr<BPP::Widget> widget) {
        BPP::Widget* raw = widget.get();
        ui_.allWidgets.push_back(std::move(widget));
        return raw;
    }

    void DetachDocumentWidgets() {
        // HudDraw owns every widget. Detach slots first so destruction is safe
        // regardless of the order of unique_ptr elements.
        for (auto& owner : document_.allWidgets) {
            if (auto* panel = dynamic_cast<BPP::Panel*>(owner.get())) {
                panel->SetOwnsChildren(false);
                while (panel->GetChildrenCount() > 0)
                    panel->RemoveChild(panel->GetChildAt(0));
            }
        }
    }

    void ResetDocument() {
        DetachDocumentWidgets();
        selectedId_ = 0;
        dragging_ = false;
        dragId_ = 0;
        documentTopLevelIds_.clear();
        g_widgetById.clear();
        g_idByWidget.clear();
        g_nodes.clear();
        g_nextId = 1;
        document_ = BPP::HudDraw{};
        documentRoot_ = nullptr;
        documentRootId_ = 0;

        auto root = std::make_unique<BPP::CanvasPanel>();
        root->SetOwnsChildren(false);
        documentRoot_ = root.get();
        document_.allWidgets.push_back(std::move(root));
        document_.rootWidgets.push_back(documentRoot_);

        WidgetNode rootNode = MakeDefaultNode(T_CanvasPanel);
        rootNode.id = g_nextId++;
        documentRootId_ = rootNode.id;
        document_.widgetIds.push_back(rootNode.id);
        g_nodes.push_back(rootNode);
        g_widgetById[documentRootId_] = documentRoot_;
        g_idByWidget[documentRoot_] = documentRootId_;
        documentTopLevelIds_.push_back(documentRootId_);
    }

    void ImportDocumentModel() {
        g_nodes.clear();
        g_widgetById.clear();
        g_idByWidget.clear();
        documentTopLevelIds_.clear();
        documentRoot_ = nullptr;
        documentRootId_ = 0;

        std::unordered_map<BPP::Widget*, uint32_t> ids;
        std::unordered_map<uint32_t, bool> usedIds;
        uint32_t nextId = 1;
        for (size_t i = 0; i < document_.allWidgets.size(); ++i) {
            BPP::Widget* widget = document_.allWidgets[i].get();
            uint32_t id = i < document_.widgetIds.size() ? document_.widgetIds[i] : 0;
            if (id == 0 || usedIds[id]) {
                while (usedIds[nextId]) ++nextId;
                id = nextId++;
            }
            usedIds[id] = true;
            nextId = (std::max)(nextId, id + 1);
            ids[widget] = id;
        }
        g_nextId = nextId;

        for (size_t i = 0; i < document_.allWidgets.size(); ++i) {
            BPP::Widget* widget = document_.allWidgets[i].get();
            const uint32_t id = ids[widget];
            uint32_t parentId = 0;
            if (widget->Slot && widget->Slot->Parent) {
                auto parent = ids.find(widget->Slot->Parent);
                if (parent != ids.end()) parentId = parent->second;
            }
            g_nodes.push_back(NodeFromWidget(widget, id, parentId));
            g_widgetById[id] = widget;
            g_idByWidget[widget] = id;
        }

        for (BPP::Widget* root : document_.rootWidgets) {
            auto found = g_idByWidget.find(root);
            if (found != g_idByWidget.end()) documentTopLevelIds_.push_back(found->second);
        }
        if (documentTopLevelIds_.empty()) {
            for (const auto& node : g_nodes)
                if (node.parentId == 0) documentTopLevelIds_.push_back(node.id);
        }
        for (BPP::Widget* root : document_.rootWidgets) {
            if (auto* canvas = dynamic_cast<BPP::CanvasPanel*>(root)) {
                documentRoot_ = canvas;
                break;
            }
        }
        if (!documentRoot_) {
            for (auto& owner : document_.allWidgets) {
                if (auto* canvas = dynamic_cast<BPP::CanvasPanel*>(owner.get())) {
                    documentRoot_ = canvas;
                    break;
                }
            }
        }
        if (documentRoot_) documentRootId_ = g_idByWidget[documentRoot_];
        document_.widgetIds.clear();
        for (const auto& node : g_nodes) document_.widgetIds.push_back(node.id);
    }

    void RebuildDocument() {
        DetachDocumentWidgets();
        document_ = BPP::HudDraw{};
        g_widgetById.clear();
        g_idByWidget.clear();
        documentTopLevelIds_.clear();
        documentRoot_ = nullptr;
        documentRootId_ = 0;
        document_.widgetIds.clear();

        // Create every node first, then attach. This also accepts records whose
        // parent appears later in an externally produced v1500 file.
        for (auto& node : g_nodes) {
            auto widget = MakePWidget(node);
            if (!widget) continue;
            BPP::Widget* raw = OwnDocument(std::move(widget));
            g_widgetById[node.id] = raw;
            g_idByWidget[raw] = node.id;
            document_.widgetIds.push_back(node.id);
            if (node.parentId == 0) {
                document_.rootWidgets.push_back(raw);
                documentTopLevelIds_.push_back(node.id);
            }
        }
        for (auto& node : g_nodes) {
            if (node.parentId == 0) continue;
            auto childIt = g_widgetById.find(node.id);
            BPP::Widget* child = childIt == g_widgetById.end() ? nullptr : childIt->second;
            auto parentIt = g_widgetById.find(node.parentId);
            BPP::Widget* parent = parentIt == g_widgetById.end() ? nullptr : parentIt->second;
            BPP::Panel* panel = parent ? dynamic_cast<BPP::Panel*>(parent) : nullptr;
            WidgetNode* parentNode = FindNode(node.parentId);
            const bool parentCanHaveChildren = parentNode && CanHaveChildren(parentNode->type);
            if (!child || !panel || !parentCanHaveChildren) {
                node.parentId = 0;
                if (child) {
                    document_.rootWidgets.push_back(child);
                    documentTopLevelIds_.push_back(node.id);
                }
                continue;
            }
            if (!AttachWidget(child, panel, &node)) {
                node.parentId = 0;
                document_.rootWidgets.push_back(child);
                documentTopLevelIds_.push_back(node.id);
            } else {
                ApplySlotLayout(child, node);
            }
        }
        for (BPP::Widget* root : document_.rootWidgets) {
            if (auto* canvas = dynamic_cast<BPP::CanvasPanel*>(root)) {
                documentRoot_ = canvas;
                break;
            }
        }
        if (!documentRoot_) {
            for (auto& owner : document_.allWidgets) {
                if (auto* canvas = dynamic_cast<BPP::CanvasPanel*>(owner.get())) {
                    documentRoot_ = canvas;
                    break;
                }
            }
        }
        if (documentRoot_) documentRootId_ = g_idByWidget[documentRoot_];
        selectedId_ = 0;
        dragging_ = false;
        InvalidateRect(window_, nullptr, TRUE);
    }

    void SyncNodeFromWidget(uint32_t id) {
        WidgetNode* node = FindNode(id);
        auto found = g_widgetById.find(id);
        if (!node || found == g_widgetById.end()) return;
        const uint32_t parentId = node->parentId;
        const std::string eventName = node->eventName;
        const std::string functionName = node->functionName;
        const std::string functionSignature = node->functionSignature;
        const std::vector<EventArgument> eventArguments = node->eventArguments;
        const std::vector<EventBinding> eventBindings = node->eventBindings;
        *node = NodeFromWidget(found->second, id, parentId);
        node->eventName = eventName;
        node->functionName = functionName;
        node->functionSignature = functionSignature;
        node->eventArguments = eventArguments;
        node->eventBindings = eventBindings;
    }

    void SyncAllNodes() {
        for (const auto& node : g_nodes) SyncNodeFromWidget(node.id);
    }

    bool LoadHudFile(const std::string& path, bool startup = false) {
        try {
            BPP::HResult result = BPP::HResult::FILE_FAILED_TO_LOAD;
            BPP::HudDraw loaded = BPP::InitHud(path, result);
            if (result != BPP::HResult::SUCES) {
                EditorLog::Write("LoadHudFile: InitHud failed result=" +
                                 std::to_string(static_cast<int>(result)));
                if (startup && result == BPP::HResult::FILE_IS_EMPTY)
                    SetStatus("Plik hud.hud jest pusty - utworzono nowy dokument");
                else if (result == BPP::HResult::FILE_IS_EMPTY)
                    SetStatus("Plik HUD jest pusty - dokument nie zostal zmieniony");
                else
                    SetStatus("Niepoprawny lub niedostepny plik HUD: " + path);
                return false;
            }
            DetachDocumentWidgets();
            document_ = std::move(loaded);
            if (document_.allWidgets.empty()) {
                ResetDocument();
            } else {
                ImportDocumentModel();
                LoadEventBindings(path);
            }
            currentHudPath_ = path;
            selectedId_ = 0;
            SetStatus("Wczytano: " + path);
            InvalidateRect(window_, nullptr, TRUE);
            return true;
        } catch (const std::exception& error) {
            EditorLog::Write(std::string("LoadHudFile: exception=") + error.what());
            SetStatus(std::string("Blad wczytywania HUD: ") + error.what());
            return false;
        }
    }

    float MeasureText(const std::string& text, float size = kUiFontSize) {
        if (text.empty()) return 0.0f;
        if (!fontReady_ || !atlas_) return static_cast<float>(text.size()) * size * 0.60f;
        std::vector<Vertex_hud> vertices;
        std::vector<uint16_t> indices;
        BPP::FSlateFontInfo font;
        font.FontPath = kFontPath;
        font.Size = size;
        BPP::ProcessTextAndGenerateHUD(textEngine_, *atlas_, text, font,
                                       glm::vec2(0.0f, 0.0f), glm::vec4(1.0f),
                                       vertices, indices);
        float right = 0.0f;
        for (const auto& vertex : vertices) right = (std::max)(right, vertex.pos.x);
        return right > 0.0f ? right + 2.0f : static_cast<float>(text.size()) * size * 0.60f;
    }

    BPP::TextBlock* CreateUiText(const std::string& text, const FRect& rect,
                                 float size = kUiFontSize, BPP::FLinearColor color = {1, 1, 1, 1}) {
        auto widget = std::make_unique<BPP::TextBlock>();
        widget->Text = text;
        widget->Font.FontPath = kFontPath;
        widget->Font.Size = size;
        widget->ColorAndOpacity = color;
        BPP::TextBlock* raw = widget.get();
        OwnUi(std::move(widget));
        uiRoot_->AddChildToCanvas(raw);
        SetSlotRect(raw, rect.X, rect.Y, rect.Width, rect.Height);
        return raw;
    }

    BPP::Image* CreateUiImage(const FRect& rect, BPP::FLinearColor color) {
        auto widget = std::make_unique<BPP::Image>();
        widget->Brush.TintColor = color;
        widget->ColorAndOpacity = BPP::FLinearColor(1, 1, 1, 1);
        BPP::Image* raw = widget.get();
        OwnUi(std::move(widget));
        uiRoot_->AddChildToCanvas(raw);
        SetSlotRect(raw, rect.X, rect.Y, rect.Width, rect.Height);
        return raw;
    }

    BPP::Button* CreateUiButton(const std::string& label, const FRect& rect) {
        EditorLog::Write("CreateUiButton: " + label);
        auto button = std::make_unique<BPP::Button>();
        button->SetOwnsChildren(false);
        button->BackgroundColor = BPP::FLinearColor(0.20f, 0.38f, 0.58f, 1.0f);
        button->ColorAndOpacity = BPP::FLinearColor(1, 1, 1, 1);
        BPP::Button* raw = button.get();
        OwnUi(std::move(button));
        uiRoot_->AddChildToCanvas(raw);
        SetSlotRect(raw, rect.X, rect.Y, rect.Width, rect.Height);

        auto text = std::make_unique<BPP::TextBlock>();
        text->Text = label;
        text->Font.FontPath = kFontPath;
        text->Font.Size = kUiFontSize;
        text->ColorAndOpacity = BPP::FLinearColor(1, 1, 1, 1);
        text->RenderTransform.Translation = FVector2D(6.0f, 3.0f);
        BPP::TextBlock* textRaw = text.get();
        OwnUi(std::move(text));
        raw->SetContent(textRaw);
        return raw;
    }

    void CreateUi() {
        EditorLog::Write("CreateUi: root");
        auto root = std::make_unique<BPP::CanvasPanel>();
        root->SetOwnsChildren(false);
        uiRoot_ = root.get();
        ui_.allWidgets.push_back(std::move(root));
        ui_.rootWidgets.push_back(uiRoot_);

        RECT client{};
        GetClientRect(window_, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;

        EditorLog::Write("CreateUi: toolbar background");
        toolbarBackground_ = CreateUiImage(
            FRect(0, 0, static_cast<float>(width), static_cast<float>(kToolbarHeight)),
            BPP::FLinearColor(0.10f, 0.14f, 0.20f, 1.0f));
        EditorLog::Write("CreateUi: title");
        titleText_ = CreateUiText("HUD EDITOR", FRect(8, 8, 90, 18), kUiFontSize);

        EditorLog::Write("CreateUi: combo");
        auto combo = std::make_unique<BPP::ComboBoxString>();
        for (uint8_t type = T_CanvasPanel; type <= T_ProgressBar; ++type) {
            combo->AddOption(WidgetOptionName(type));
        }
        EditorLog::Write("CreateUi: combo options");
        combo->Placeholder = "Dodaj widget";
        combo->FontSize = kUiFontSize;
        combo->ForegroundColor = BPP::FLinearColor(1, 1, 1, 1);
        combo->MaxListHeight = combo->GetOptionCount() * kDropdownOptionHeight;
        combo->ContentPadding = BPP::FMargin(4.0f, 2.0f, 4.0f, 2.0f);
        addCombo_ = combo.get();
        OwnUi(std::move(combo));
        EditorLog::Write("CreateUi: combo attach");
        uiRoot_->AddChildToCanvas(addCombo_);
        float comboWidth = 150.0f;
        comboWidth = (std::max)(comboWidth, MeasureText(addCombo_->Placeholder) + 34.0f);
        for (int32_t i = 0; i < addCombo_->GetOptionCount(); ++i)
            comboWidth = (std::max)(comboWidth, MeasureText(addCombo_->GetOptionAtIndex(i)) + 34.0f);
        addComboRect_ = FRect(100, 5, comboWidth, 24);
        SetSlotRect(addCombo_, addComboRect_.X, addComboRect_.Y, addComboRect_.Width, addComboRect_.Height);
        EditorLog::Write("CreateUi: combo attached");

        const float saveX = addComboRect_.X + addComboRect_.Width + 10.0f;
        const float removeX = saveX + 80.0f;
        const float clearX = removeX + 80.0f;
        const float loadX = clearX + 86.0f;
        const float propertiesX = loadX + 80.0f;
        saveButtonRect_ = FRect(saveX, 5, 70, 24);
        removeButtonRect_ = FRect(removeX, 5, 70, 24);
        clearButtonRect_ = FRect(clearX, 5, 76, 24);
        loadButtonRect_ = FRect(loadX, 5, 70, 24);
        propertiesButtonRect_ = FRect(propertiesX, 5, 90, 24);
        saveButton_ = CreateUiButton("Zapisz", saveButtonRect_);
        removeButton_ = CreateUiButton("Usun", removeButtonRect_);
        clearButton_ = CreateUiButton("Wyczysc", clearButtonRect_);
        loadButton_ = CreateUiButton("Wczytaj", loadButtonRect_);
        propertiesButton_ = CreateUiButton("Wlasciwosci", propertiesButtonRect_);

        EditorLog::Write("CreateUi: status");
        statusBackground_ = CreateUiImage(
            FRect(0, static_cast<float>(height - kStatusHeight), static_cast<float>(width),
                       static_cast<float>(kStatusHeight)),
            BPP::FLinearColor(0.10f, 0.14f, 0.20f, 1.0f));
        statusText_ = CreateUiText("", FRect(8, static_cast<float>(height - kStatusHeight + 3),
                                                  static_cast<float>(width - 16), 16), kUiFontSize,
                                   BPP::FLinearColor(0.85f, 0.90f, 1.0f, 1.0f));
        EditorLog::Write("CreateUi: done");
    }

    void LayoutUi() {
        if (!uiRoot_ || !window_) return;
        RECT client{};
        GetClientRect(window_, &client);
        const float width = static_cast<float>(client.right - client.left);
        const float height = static_cast<float>(client.bottom - client.top);
        SetSlotRect(toolbarBackground_, 0, 0, width, static_cast<float>(kToolbarHeight));
        SetSlotRect(statusBackground_, 0, height - kStatusHeight, width, static_cast<float>(kStatusHeight));
        SetSlotRect(statusText_, 8, height - kStatusHeight + 3, width - 16, 16);
        InvalidateRect(window_, nullptr, TRUE);
    }

    FRect DocumentViewport() const {
        RECT client{};
        if (window_) GetClientRect(window_, &client);
        const float width = static_cast<float>(client.right - client.left);
        const float height = static_cast<float>(client.bottom - client.top);
        return FRect(0, static_cast<float>(kToolbarHeight), width,
                          (std::max)(0, static_cast<int>(height) - kToolbarHeight - kStatusHeight));
    }

    void SetStatus(const std::string& text) {
        statusMessage = text;
        if (statusText_) statusText_->Text = text;
        if (window_) InvalidateRect(window_, nullptr, TRUE);
    }

    void AddDocumentWidget(uint8_t type, uint32_t parentId = 0, bool childOfSelection = false) {
        if (type < T_CanvasPanel || type > T_ProgressBar) return;
        SyncAllNodes();
        if (childOfSelection && selectedId_ != 0) {
            WidgetNode* selected = FindNode(selectedId_);
            if (selected && CanHaveChildren(selected->type)) parentId = selectedId_;
        }
        if (parentId == 0 && documentRoot_) parentId = documentRootId_;
        if (parentId == 0) {
            for (const auto& node : g_nodes) {
                if (CanHaveChildren(node.type)) { parentId = node.id; break; }
            }
        }
        if (parentId == 0) {
            WidgetNode root = MakeDefaultNode(T_CanvasPanel);
            root.id = g_nextId++;
            root.parentId = 0;
            parentId = root.id;
            g_nodes.push_back(root);
        }
        WidgetNode* parent = FindNode(parentId);
        if (!parent || !CanHaveChildren(parent->type)) {
            SetStatus("Wybrany widget nie moze zawierac dzieci");
            return;
        }

        WidgetNode node = MakeDefaultNode(type);
        node.id = g_nextId++;
        node.parentId = parentId;
        FRect parentRect = NodeRectForAutoAnchor(parentId);
        if ((parentRect.Width <= 0.0f || parentRect.Height <= 0.0f) && parentId == documentRootId_)
            parentRect = DocumentViewport();
        const float parentWidth = parentRect.Width > 0.0f ? parentRect.Width : 180.0f;
        const float parentHeight = parentRect.Height > 0.0f ? parentRect.Height : 120.0f;
        if (parent->type == T_CanvasPanel) {
            // Canvas slots use explicit dimensions. Keep the new child at 60%
            // of the actual parent rectangle and center it without cascading.
            const float childWidth = parentWidth * 0.6f;
            const float childHeight = parentHeight * 0.6f;
            SetNodeRect(node, (parentWidth - childWidth) * 0.5f,
                        (parentHeight - childHeight) * 0.5f, childWidth, childHeight);
        } else {
            // Other panel slots lay out their children themselves; render
            // scale is the common way to keep the new child at 60% there.
            node.scale[0] = node.scale[1] = 0.6f;
            node.offsets[0] = node.offsets[1] = node.offsets[2] = node.offsets[3] = 0.0f;
            if (parent->type == T_HorizontalBox) node.sizeRule = 1; // ESlateSizeRule::Fill
            if (parent->type == T_Button || parent->type == T_CheckBox || parent->type == T_ComboBox) {
                node.translation[0] = parentWidth * 0.2f;
                node.translation[1] = parentHeight * 0.2f;
            }
        }
        const uint32_t newId = node.id;
        g_nodes.push_back(node);

        if (type == T_Button || type == T_CheckBox) {
            WidgetNode label = MakeDefaultNode(T_TextBlock);
            label.id = g_nextId++;
            label.parentId = newId;
            label.scale[0] = label.scale[1] = 0.6f;
            label.text = type == T_Button ? "Przycisk" : "Checkbox";
            label.fontSize = kUiFontSize;
            label.translation[0] = type == T_Button ? 6.0f : 26.0f;
            label.translation[1] = 3.0f;
            g_nodes.push_back(label);
        }
        RebuildDocument();
        selectedId_ = newId;
        SetStatus(std::string("Dodano: ") + WidgetOptionName(type) +
                  (parentId != documentRootId_ ? " jako dziecko" : ""));
        InvalidateRect(window_, nullptr, TRUE);
    }

    void CollectWidgets(BPP::Widget* widget, std::vector<BPP::Widget*>& output) {
        if (!widget) return;
        output.push_back(widget);
        if (auto* panel = dynamic_cast<BPP::Panel*>(widget)) {
            for (int32_t i = 0; i < panel->GetChildrenCount(); ++i) {
                CollectWidgets(panel->GetChildAt(i), output);
            }
        }
    }

    void EraseDocumentWidget(BPP::Widget* widget) {
        for (auto it = g_widgetById.begin(); it != g_widgetById.end();) {
            if (it->second == widget) it = g_widgetById.erase(it);
            else ++it;
        }
        g_idByWidget.erase(widget);
        for (auto it = document_.allWidgets.begin(); it != document_.allWidgets.end(); ++it) {
            if (it->get() == widget) {
                document_.allWidgets.erase(it);
                return;
            }
        }
    }

    void RemoveDocumentWidget(uint32_t id) {
        auto found = g_widgetById.find(id);
        if (found == g_widgetById.end()) return;
        BPP::Widget* target = found->second;
        std::vector<BPP::Widget*> removed;
        CollectWidgets(target, removed);

        if (target->Slot && target->Slot->Parent) {
            target->Slot->Parent->RemoveChild(target);
        } else {
            document_.rootWidgets.erase(
                std::remove(document_.rootWidgets.begin(), document_.rootWidgets.end(), target),
                document_.rootWidgets.end());
        }
        for (BPP::Widget* widget : removed) EraseDocumentWidget(widget);
        RemoveRecursive(id);
        documentTopLevelIds_.erase(
            std::remove(documentTopLevelIds_.begin(), documentTopLevelIds_.end(), id),
            documentTopLevelIds_.end());
        document_.widgetIds.clear();
        for (const auto& node : g_nodes) document_.widgetIds.push_back(node.id);
        if (documentRoot_ == target) {
            documentRoot_ = nullptr;
            documentRootId_ = 0;
            for (auto& owner : document_.allWidgets) {
                if (auto* canvas = dynamic_cast<BPP::CanvasPanel*>(owner.get())) {
                    documentRoot_ = canvas;
                    documentRootId_ = g_idByWidget[canvas];
                    break;
                }
            }
        }
    }

    FVector2D DesiredSizeFor(BPP::Widget* widget) const {
        if (auto* image = dynamic_cast<BPP::Image*>(widget)) return image->Brush.ImageSize;
        if (auto* text = dynamic_cast<BPP::TextBlock*>(widget))
            return FVector2D(text->Font.Size * text->GetText().length() * 0.6f, text->Font.Size * 1.2f);
        return FVector2D(100.0f, 32.0f);
    }

    FRect WidgetRectInParent(BPP::Widget* widget, const FRect& parentRect) const {
        if (!widget) return FRect();
        if (!widget->Slot) {
            return FRect(parentRect.X + widget->RenderTransform.Translation.X,
                         parentRect.Y + widget->RenderTransform.Translation.Y,
                         parentRect.Width * widget->RenderTransform.Scale.X,
                         parentRect.Height * widget->RenderTransform.Scale.Y);
        }
        const FRect local = BPP::CalculateChildGeometry(
            FVector2D(parentRect.Width, parentRect.Height), widget->Slot, DesiredSizeFor(widget));
        return FRect(
            parentRect.X + local.X + widget->RenderTransform.Translation.X,
            parentRect.Y + local.Y + widget->RenderTransform.Translation.Y,
            local.Width * widget->RenderTransform.Scale.X,
            local.Height * widget->RenderTransform.Scale.Y);
    }

    bool HitTestWidget(BPP::Widget* widget, const FRect& parentRect, float x, float y,
                       uint32_t& hitId, FRect& hitRect) {
        if (!widget || !widget->IsVisible()) return false;
        const FRect rect = WidgetRectInParent(widget, parentRect);
        if (!Contains(rect, x, y)) return false;
        if (auto* panel = dynamic_cast<BPP::Panel*>(widget)) {
            for (int32_t i = panel->GetChildrenCount() - 1; i >= 0; --i) {
                if (HitTestWidget(panel->GetChildAt(i), rect, x, y, hitId, hitRect)) return true;
            }
        }
        auto found = g_idByWidget.find(widget);
        if (found == g_idByWidget.end() || found->second == documentRootId_) return false;
        hitId = found->second;
        hitRect = rect;
        return true;
    }

    bool HitTestDocument(float x, float y, uint32_t& hitId, FRect& hitRect) {
        const FRect viewport = DocumentViewport();
        if (!Contains(viewport, x, y)) return false;
        for (auto it = document_.rootWidgets.rbegin(); it != document_.rootWidgets.rend(); ++it) {
            if (HitTestWidget(*it, viewport, x, y, hitId, hitRect)) return true;
        }
        return false;
    }

    void CollectHitWidgets(BPP::Widget* widget, const FRect& parentRect, float x, float y,
                           std::vector<uint32_t>& hits) {
        if (!widget || !widget->IsVisible()) return;
        const FRect rect = WidgetRectInParent(widget, parentRect);
        if (!Contains(rect, x, y)) return;
        if (auto* panel = dynamic_cast<BPP::Panel*>(widget)) {
            for (int32_t i = panel->GetChildrenCount() - 1; i >= 0; --i)
                CollectHitWidgets(panel->GetChildAt(i), rect, x, y, hits);
        }
        auto found = g_idByWidget.find(widget);
        // The root canvas is the document background and default parent, not
        // an overlapping widget in the context menu. Its children are still
        // visited above, so an empty canvas correctly produces no hit.
        if (found == g_idByWidget.end() || found->second == documentRootId_) return;
        if (std::find(hits.begin(), hits.end(), found->second) == hits.end())
            hits.push_back(found->second);
    }

    std::vector<uint32_t> DocumentHits(float x, float y) {
        std::vector<uint32_t> hits;
        const FRect viewport = DocumentViewport();
        if (!Contains(viewport, x, y)) return hits;
        for (auto it = document_.rootWidgets.rbegin(); it != document_.rootWidgets.rend(); ++it)
            CollectHitWidgets(*it, viewport, x, y, hits);
        if (hits.size() > kMaxContextProperties) hits.resize(kMaxContextProperties);
        return hits;
    }

    void DragDocumentWidget(float x, float y) {
        if (!dragging_ || dragId_ == 0) return;
        auto found = g_widgetById.find(dragId_);
        if (found == g_widgetById.end()) { dragging_ = false; return; }
        BPP::Widget* widget = found->second;
        const WidgetNode* node = FindNode(dragId_);
        float deltaX = x - dragLastX_;
        float deltaY = y - dragLastY_;
        if (node && node->parentId != 0) {
            const FRect parentRect = NodeRectForAutoAnchor(node->parentId);
            const FRect childRect = NodeRectForAutoAnchor(dragId_);
            if (parentRect.Width > 0.0f && parentRect.Height > 0.0f &&
                childRect.Width > 0.0f && childRect.Height > 0.0f) {
                const float minX = parentRect.X;
                const float minY = parentRect.Y;
                const float maxX = parentRect.X + (std::max)(0.0f, parentRect.Width - childRect.Width);
                const float maxY = parentRect.Y + (std::max)(0.0f, parentRect.Height - childRect.Height);
                const float newX = (std::max)(minX, (std::min)(childRect.X + deltaX, maxX));
                const float newY = (std::max)(minY, (std::min)(childRect.Y + deltaY, maxY));
                deltaX = newX - childRect.X;
                deltaY = newY - childRect.Y;
            }
        }
        widget->RenderTransform.Translation.X += deltaX;
        widget->RenderTransform.Translation.Y += deltaY;
        dragLastX_ = x;
        dragLastY_ = y;
        SyncNodeFromWidget(dragId_);
        InvalidateRect(window_, nullptr, TRUE);
    }

    void HandleDocumentClick(float x, float y) {
        uint32_t hitId = 0;
        FRect hitRect;
        // A click on empty canvas is intentionally a no-op.
        if (!HitTestDocument(x, y, hitId, hitRect)) return;
        selectedId_ = hitId;
        dragging_ = true;
        dragId_ = hitId;
        dragLastX_ = x;
        dragLastY_ = y;
        SetStatus(std::string("Przeciagnij lub otworz wlasciwosci: ") + TypeName(FindNode(hitId)->type));
        InvalidateRect(window_, nullptr, TRUE);
    }

    void HandleLeftClick() {
        const BPP::inputs::MouseState mouse = BPP::inputs::GetMouseState();
        const float x = static_cast<float>(mouse.x);
        const float y = static_cast<float>(mouse.y);

        if (addCombo_ && addCombo_->IsOpen()) {
            const FRect listRect(addComboRect_.X, addComboRect_.Y + addComboRect_.Height,
                                 addComboRect_.Width, addCombo_->GetOptionCount() * kDropdownOptionHeight);
            if (Contains(listRect, x, y)) {
                const int index = static_cast<int>((y - listRect.Y) / kDropdownOptionHeight);
                if (index >= 0 && index < addCombo_->GetOptionCount()) {
                    addCombo_->SetSelectedIndex(index);
                    AddDocumentWidget(static_cast<uint8_t>(index + 1));
                    addCombo_->ClearSelection();
                    addCombo_->Close();
                }
                InvalidateRect(window_, nullptr, TRUE);
                return;
            }
            addCombo_->Close();
            InvalidateRect(window_, nullptr, TRUE);
            return;
        }
        if (Contains(addComboRect_, x, y)) {
            if (addCombo_ && addCombo_->Toggle()) addCombo_->OnOpening.Broadcast();
            InvalidateRect(window_, nullptr, TRUE);
            return;
        }
        if (Contains(saveButtonRect_, x, y)) { SaveWithDialog(); return; }
        if (Contains(removeButtonRect_, x, y)) {
            if (selectedId_ != 0) {
                RemoveDocumentWidget(selectedId_);
                selectedId_ = 0;
                SetStatus("Usunieto widget");
            } else SetStatus("Najpierw wybierz widget w podgladzie");
            return;
        }
        if (Contains(clearButtonRect_, x, y)) {
            ResetDocument();
            SetStatus("Wyczyszczono podglad");
            return;
        }
        if (Contains(loadButtonRect_, x, y)) { OpenLoadDialog(); return; }
        if (Contains(propertiesButtonRect_, x, y)) {
            if (selectedId_ != 0) ShowProperties(selectedId_);
            else SetStatus("Najpierw wybierz widget w podgladzie");
            return;
        }
        HandleDocumentClick(x, y);
    }

    void HandleRightClick() {
        const BPP::inputs::MouseState mouse = BPP::inputs::GetMouseState();
        const float x = static_cast<float>(mouse.x);
        const float y = static_cast<float>(mouse.y);
        if (addCombo_) addCombo_->Close();
        dragging_ = false;
        contextPropertyNodeIds_ = DocumentHits(x, y);
        selectedId_ = contextPropertyNodeIds_.empty() ? 0 : contextPropertyNodeIds_.front();
        contextWidgetId_ = selectedId_;
        ShowContextMenu(static_cast<int>(x), static_cast<int>(y));
    }

    void HandleContextCommand(UINT command) {
        if (command >= kContextPropertiesBaseId &&
            command < kContextPropertiesBaseId + kMaxContextProperties) {
            const size_t index = static_cast<size_t>(command - kContextPropertiesBaseId);
            if (index < contextPropertyNodeIds_.size()) {
                contextWidgetId_ = contextPropertyNodeIds_[index];
                selectedId_ = contextWidgetId_;
                ShowProperties(contextWidgetId_);
            }
            return;
        }
        if (command == kContextPropertiesId) {
            if (contextWidgetId_ != 0) ShowProperties(contextWidgetId_);
            return;
        }
        if (command == kContextDeleteId) {
            if (contextWidgetId_ != 0) {
                RemoveDocumentWidget(contextWidgetId_);
                selectedId_ = 0;
                SetStatus("Usunieto widget");
            }
            return;
        }
        if (command >= kContextAddBaseId && command < kContextAddBaseId + 12) {
            AddDocumentWidget(static_cast<uint8_t>(command - kContextAddBaseId + 1));
            return;
        }
        if (command >= kContextAddChildBaseId && command < kContextAddChildBaseId + 12) {
            AddDocumentWidget(static_cast<uint8_t>(command - kContextAddChildBaseId + 1),
                              contextWidgetId_, true);
        }
    }

    void ShowContextMenu(int x, int y) {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        // Keep each string alive until TrackPopupMenu returns. Owner-drawn
        // items receive this pointer as itemData in both menu messages.
        std::vector<std::unique_ptr<std::wstring>> menuText;
        auto append = [menu, &menuText](UINT_PTR id, const std::string& text) {
            menuText.push_back(std::make_unique<std::wstring>(WideFromUtf8(text)));
            const std::wstring* wide = menuText.back().get();

            // Create a normal text item first. If changing it to owner-draw
            // fails, this normal item still remains visible.
            if (!AppendMenuW(menu, MF_STRING, id, wide->c_str())) return;
            MENUITEMINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_FTYPE | MIIM_DATA;
            info.fType = MFT_OWNERDRAW;
            info.dwItemData = reinterpret_cast<ULONG_PTR>(wide);
            SetMenuItemInfoW(menu, id, FALSE, &info);
        };
        if (contextPropertyNodeIds_.empty() && contextWidgetId_ != 0)
            contextPropertyNodeIds_.push_back(contextWidgetId_);
        if (!contextPropertyNodeIds_.empty()) {
            const size_t count = (std::min)(contextPropertyNodeIds_.size(), kMaxContextProperties);
            for (size_t i = 0; i < count; ++i) {
                WidgetNode* propertyNode = FindNode(contextPropertyNodeIds_[i]);
                if (!propertyNode) continue;
                append(kContextPropertiesBaseId + static_cast<UINT_PTR>(i),
                       std::string("Wlasciwosci: ") + TypeName(propertyNode->type) +
                       " (#" + std::to_string(propertyNode->id) + ")");
            }
            WidgetNode* node = FindNode(contextWidgetId_);
            if (node && CanHaveChildren(node->type)) {
                for (uint8_t type = T_CanvasPanel; type <= T_ProgressBar; ++type)
                    append(kContextAddChildBaseId + type - 1,
                           std::string("Dodaj dziecko: ") + WidgetOptionName(type));
            }
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            append(kContextDeleteId, "Usu\u0144");
        } else {
            for (uint8_t type = T_CanvasPanel; type <= T_ProgressBar; ++type)
                append(kContextAddBaseId + type - 1, std::string("Dodaj: ") + WidgetOptionName(type));
        }

        activeMenu_ = menu;
        POINT point{x, y};
        ClientToScreen(window_, &point);
        const UINT command = TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                            point.x, point.y, 0, window_, nullptr);
        activeMenu_ = nullptr;
        DestroyMenu(menu);
        if (command != 0) HandleContextCommand(command);
    }

    void OpenLoadDialog() {
        char path[MAX_PATH] = {0};
        const std::string initial = currentHudPath_.empty() ? kHudPath : currentHudPath_;
        std::strncpy(path, initial.c_str(), MAX_PATH - 1);
        path[MAX_PATH - 1] = '\0';
        OPENFILENAMEA dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window_;
        dialog.lpstrFile = path;
        dialog.nMaxFile = sizeof(path);
        dialog.lpstrFilter = "HUD files (*.hud)\0*.hud\0All files (*.*)\0*.*\0";
        dialog.lpstrDefExt = "hud";
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (!GetOpenFileNameA(&dialog)) { SetStatus("Anulowano wczytywanie"); return; }
        LoadHudFile(path);
    }

    void ProcessInput() {
        if (!initialized_) return;
        while (true) {
            BPP::inputs::InputMsg message{};
            BPP::inputs::GetInput(true, &message);
            if (message.value == BPP::inputs::InputValue::NONE) break;
            const uint8_t type = static_cast<uint8_t>(message.type);
            const bool down = (type & static_cast<uint8_t>(BPP::inputs::InputType::KEY)) != 0 &&
                              (type & static_cast<uint8_t>(BPP::inputs::InputType::KEY_UP)) == 0;
            if (!down) continue;

            if (message.value == BPP::inputs::InputValue::LBUTTON) HandleLeftClick();
            else if (message.value == BPP::inputs::InputValue::RBUTTON) HandleRightClick();
            else if (message.value == BPP::inputs::InputValue::ESC) {
                if (addCombo_ && addCombo_->IsOpen()) addCombo_->Close();
                else PostMessageW(window_, WM_CLOSE, 0, 0);
            }
        }
    }

    bool SaveEventBindings(const std::string& hudPath) {
        std::vector<std::pair<uint32_t, std::vector<EventBinding>>> records;
        bool needsVersion2 = false;
        for (const auto& node : g_nodes) {
            if (!HasEventBinding(node.type)) continue;
            auto bindings = EventBindingsForSave(node);
            if (bindings.size() > 1) needsVersion2 = true;
            if (!bindings.empty()) records.push_back({node.id, std::move(bindings)});
        }

        HudBinaryWriter writer;
        writer.U32(0x31505042u); // BPP1
        writer.U16(needsVersion2 ? 2 : 1);
        writer.U32(static_cast<uint32_t>(records.size()));
        for (const auto& record : records) {
            writer.U32(record.first);
            if (!needsVersion2) {
                // Keep the original v1 representation for existing single-event files.
                const EventBinding& binding = record.second.front();
                writer.Str(binding.eventName);
                writer.Str(binding.functionSignature);
                writer.U32(static_cast<uint32_t>(binding.eventArguments.size()));
                for (const auto& argument : binding.eventArguments) {
                    writer.Str(argument.type);
                    writer.Str(argument.name);
                    writer.Str(argument.defaultValue);
                }
                continue;
            }
            writer.U32(static_cast<uint32_t>(record.second.size()));
            for (const auto& binding : record.second) {
                writer.Str(binding.eventName);
                writer.Str(binding.functionSignature);
                writer.U32(static_cast<uint32_t>(binding.eventArguments.size()));
                for (const auto& argument : binding.eventArguments) {
                    writer.Str(argument.type);
                    writer.Str(argument.name);
                    writer.Str(argument.defaultValue);
                }
            }
        }
        return writer.SaveToFile(EventBindingsPath(hudPath));
    }

    void LoadEventBindings(const std::string& hudPath) {
        std::ifstream file(EventBindingsPath(hudPath), std::ios::binary);
        if (!file) return;
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        size_t offset = 0;
        bool valid = true;
        auto readPod = [&](auto& value) {
            if (!valid || offset + sizeof(value) > data.size()) { valid = false; return; }
            std::memcpy(&value, data.data() + offset, sizeof(value));
            offset += sizeof(value);
        };
        auto readString = [&]() {
            uint16_t length = 0;
            readPod(length);
            if (!valid || offset + length > data.size()) { valid = false; return std::string{}; }
            std::string result(reinterpret_cast<const char*>(data.data() + offset), length);
            offset += length;
            return result;
        };
        auto readArguments = [&]() {
            uint32_t argumentCount = 0;
            readPod(argumentCount);
            std::vector<EventArgument> arguments;
            if (!valid || argumentCount > 1000) { valid = false; return arguments; }
            for (uint32_t a = 0; a < argumentCount; ++a) {
                EventArgument argument;
                argument.type = readString();
                argument.name = readString();
                argument.defaultValue = readString();
                arguments.push_back(std::move(argument));
            }
            return arguments;
        };
        uint32_t magic = 0;
        uint16_t version = 0;
        readPod(magic); readPod(version);
        if (!valid || magic != 0x31505042u || (version != 1 && version != 2)) return;
        uint32_t count = 0;
        readPod(count);
        if (!valid || count > 100000) return;

        // Parse the complete snapshot before changing the live model. A
        // truncated file must not erase events which are already loaded.
        std::unordered_map<uint32_t, std::vector<EventBinding>> parsed;
        if (version == 1) {
            for (uint32_t i = 0; i < count && valid; ++i) {
                uint32_t id = 0;
                readPod(id);
                EventBinding binding;
                binding.eventName = readString();
                binding.functionSignature = readString();
                binding.eventArguments = readArguments();
                if (!valid) return;
                ParseFunctionArguments(binding.functionSignature, &binding.functionName,
                                       binding.eventArguments);
                if (!binding.eventName.empty() || !binding.functionSignature.empty() ||
                    !binding.eventArguments.empty())
                    parsed[id].push_back(std::move(binding));
                else
                    parsed[id]; // An explicitly empty record clears the node.
            }
        } else {
            for (uint32_t i = 0; i < count && valid; ++i) {
                uint32_t id = 0;
                uint32_t bindingCount = 0;
                readPod(id); readPod(bindingCount);
                if (!valid || bindingCount > 1000) return;
                std::vector<EventBinding> bindings;
                for (uint32_t b = 0; b < bindingCount && valid; ++b) {
                    EventBinding binding;
                    binding.eventName = readString();
                    binding.functionSignature = readString();
                    binding.eventArguments = readArguments();
                    if (!valid) return;
                    ParseFunctionArguments(binding.functionSignature, &binding.functionName,
                                           binding.eventArguments);
                    bindings.push_back(std::move(binding));
                }
                if (!valid) return;
                parsed[id] = std::move(bindings);
            }
        }
        if (!valid) return;

        std::unordered_map<uint32_t, std::string> previousEvents;
        for (const auto& node : g_nodes) previousEvents[node.id] = node.eventName;

        // The companion file is a complete snapshot, not a patch. Nodes omitted
        // from it must not retain events from the previous file.
        for (auto& node : g_nodes) {
            node.eventName.clear();
            node.functionName.clear();
            node.functionSignature.clear();
            node.eventArguments.clear();
            node.eventBindings.clear();
            auto record = parsed.find(node.id);
            if (record == parsed.end()) continue;
            node.eventBindings = std::move(record->second);
            if (node.eventBindings.empty()) continue;

            std::string activeEvent;
            const EventBinding* binding = nullptr;
            if (version == 2) {
                const auto previous = previousEvents.find(node.id);
                if (previous != previousEvents.end()) activeEvent = previous->second;
                const WidgetNode& constNode = node;
                binding = FindEventBinding(constNode, activeEvent);
            }
            if (!binding) {
                activeEvent = node.eventBindings.front().eventName;
                const WidgetNode& constNode = node;
                binding = FindEventBinding(constNode, activeEvent);
            }
            node.eventName = activeEvent;
            if (binding) {
                node.functionSignature = binding->functionSignature;
                node.functionName = binding->functionName;
                node.eventArguments = binding->eventArguments;
            }
        }
    }

    void SaveWithDialog() {
        SyncAllNodes();
        char path[MAX_PATH] = {0};
        const std::string initial = currentHudPath_.empty() ? kHudPath : currentHudPath_;
        std::strncpy(path, initial.c_str(), MAX_PATH - 1);
        path[MAX_PATH - 1] = '\0';
        OPENFILENAMEA dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window_;
        dialog.lpstrFile = path;
        dialog.nMaxFile = sizeof(path);
        dialog.lpstrFilter = "HUD files (*.hud)\0*.hud\0All files (*.*)\0*.*\0";
        dialog.lpstrDefExt = "hud";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameA(&dialog)) {
            SetStatus("Anulowano zapis");
            return;
        }
        if (!SaveHud(path)) {
            SetStatus("Blad zapisu pliku HUD");
            return;
        }
        currentHudPath_ = path;
        if (!SaveEventBindings(path)) {
            SetStatus("HUD zapisano, ale metadane zdarzen nie zostaly zapisane");
            return;
        }
        SetStatus(std::string("Zapisano: ") + path + " (oraz .events)");
    }

    PropertyField* FindPropertyField(const std::string& key) {
        for (auto& field : propertyFields_) if (field.key == key) return &field;
        return nullptr;
    }

    std::vector<PropertyField> MakePropertyFields(const WidgetNode& node) {
        std::vector<PropertyField> fields;
        auto add = [&](const std::string& key, const std::string& label, const std::string& value,
                       PropertyKind kind = PropertyKind::Text, bool fullWidth = false) {
            PropertyField field;
            field.key = key;
            field.label = label;
            field.value = value;
            field.kind = kind;
            field.fullWidth = fullWidth;
            fields.push_back(std::move(field));
        };
        auto number = [&](const std::string& key, const std::string& label, float value) {
            add(key, label, NumberString(value), PropertyKind::Number);
        };
        auto boolean = [&](const std::string& key, const std::string& label, bool value) {
            add(key, label, value ? "1" : "0", PropertyKind::Boolean);
        };

        number("x", "Pozycja X", node.translation[0]);
        number("y", "Pozycja Y", node.translation[1]);
        WidgetNode* layoutParent = FindNode(node.parentId);
        const bool canvasLayout = layoutParent && layoutParent->type == T_CanvasPanel;
        if (canvasLayout) {
            number("width", "Szerokosc", node.offsets[2]);
            number("height", "Wysokosc", node.offsets[3]);
        } else {
            number("width", "Szerokosc (skala)", node.scale[0]);
            number("height", "Wysokosc (skala)", node.scale[1]);
        }
        add("color", "Kolor RGBA", ColorString(node.colorAndOpacity), PropertyKind::Text, true);
        number("opacity", "Krycie", node.opacity);
        boolean("enabled", "Aktywny", node.enabled);
        number("visibility", "Widocznosc", node.visibility);
        if (canvasLayout)
            add("scale", "Skala XY", NumberString(node.scale[0]) + "," + NumberString(node.scale[1]));
        number("angle", "Kat", node.angle);

        if (CanHaveChildren(node.type)) {
            add("children", "Children", "", PropertyKind::Choice, true);
            PropertyField& children = fields.back();
            children.options.push_back("Wybierz dziecko...");
            children.childIds.push_back(0);
            for (const auto& child : g_nodes) {
                if (child.parentId != node.id || child.id == node.id) continue;
                children.options.push_back(std::string(WidgetOptionName(child.type)) + " #" +
                                           std::to_string(child.id));
                children.childIds.push_back(child.id);
            }
        }

        switch (node.type) {
            case T_Button:
                add("background", "Kolor tla RGBA", ColorString(node.backgroundColor), PropertyKind::Text, true);
                number("click_method", "Metoda klikniecia", node.clickMethod);
                break;
            case T_TextBlock:
                add("text", "Tekst", node.text, PropertyKind::Text, true);
                number("font_size", "Rozmiar fontu", node.fontSize);
                break;
            case T_Image:
                add("resource", "Zasob obrazu", node.resourceName, PropertyKind::Text, true);
                number("image_w", "Szerokosc obrazu", node.imageSize[0]);
                number("image_h", "Wysokosc obrazu", node.imageSize[1]);
                break;
            case T_CheckBox:
                boolean("checked", "Zaznaczony", node.checkedState != 0);
                break;
            case T_ComboBox: {
                std::string options;
                for (size_t i = 0; i < node.options.size(); ++i) {
                    if (i) options += "\r\n";
                    options += node.options[i];
                }
                add("options", "Pozycje (jedna w wierszu)", options, PropertyKind::Multiline, true);
                number("selected", "Indeks wybranej", node.selectedIndex);
                number("font_size", "Rozmiar fontu", node.fontSize);
                break;
            }
            case T_EditableTextBox:
                add("text", "Tekst", node.text, PropertyKind::Text, true);
                add("hint", "Podpowiedz", node.hintText, PropertyKind::Text, true);
                boolean("read_only", "Tylko odczyt", node.readOnly);
                boolean("password", "Haslo", node.password);
                number("font_size", "Rozmiar fontu", node.fontSize);
                break;
            case T_Slider:
                number("min", "Minimum", node.minValue);
                number("max", "Maximum", node.maxValue);
                number("value", "Wartosc", node.value);
                number("step", "Krok", node.stepSize);
                number("orientation", "Orientacja", node.orientation);
                break;
            case T_ProgressBar:
                number("percent", "Postep (0-1)", node.percent);
                boolean("marquee", "Marquee", node.marquee);
                break;
            case T_ScrollBox:
                number("orientation", "Orientacja", node.orientation);
                number("scroll_offset", "Przesuniecie scrolla", node.scrollOffset);
                break;
            default:
                break;
        }

        if (WidgetNode* parent = FindNode(node.parentId)) {
            switch (parent->type) {
                case T_CanvasPanel:
                    boolean("auto_size", "Auto-fit", node.autoSize);
                    number("z_order", "Kolejnosc Z", node.zOrder);
                    add("anchors", "Kotwice (minX,minY,maxX,maxY)",
                        NumberString(node.anchorMin[0]) + "," + NumberString(node.anchorMin[1]) + "," +
                        NumberString(node.anchorMax[0]) + "," + NumberString(node.anchorMax[1]), PropertyKind::Text, true);
                    add("alignment", "Wyrownanie XY", NumberString(node.alignment[0]) + "," + NumberString(node.alignment[1]));
                    break;
                case T_GridPanel:
                    number("row", "Wiersz", node.row);
                    number("col", "Kolumna", node.col);
                    number("row_span", "Rozpietosc wierszy", node.rowSpan);
                    number("col_span", "Rozpietosc kolumn", node.colSpan);
                    add("padding", "Margines L,T,P,D", NumberString(node.padding[0]) + "," + NumberString(node.padding[1]) + "," +
                        NumberString(node.padding[2]) + "," + NumberString(node.padding[3]), PropertyKind::Text, true);
                    number("h_align", "Wyrownanie X", node.hAlign);
                    number("v_align", "Wyrownanie Y", node.vAlign);
                    break;
                case T_HorizontalBox:
                    add("padding", "Margines L,T,P,D", NumberString(node.padding[0]) + "," + NumberString(node.padding[1]) + "," +
                        NumberString(node.padding[2]) + "," + NumberString(node.padding[3]), PropertyKind::Text, true);
                    number("size_rule", "Regula rozmiaru", node.sizeRule);
                    number("size_value", "Wartosc rozmiaru", node.sizeValue);
                    number("h_align", "Wyrownanie X", node.hAlign);
                    number("v_align", "Wyrownanie Y", node.vAlign);
                    break;
                case T_ScrollBox:
                    add("padding", "Margines L,T,P,D", NumberString(node.padding[0]) + "," + NumberString(node.padding[1]) + "," +
                        NumberString(node.padding[2]) + "," + NumberString(node.padding[3]), PropertyKind::Text, true);
                    number("h_align", "Wyrownanie X", node.hAlign);
                    number("v_align", "Wyrownanie Y", node.vAlign);
                    break;
                default:
                    break;
            }
        }

        if (HasEventBinding(node.type)) {
            add("event_name", "Zdarzenie", node.eventName, PropertyKind::Choice, true);
            add("function_signature", "Funkcja", node.functionSignature, PropertyKind::Text, true);
            for (size_t i = 0; i < node.eventArguments.size(); ++i) {
                const auto& argument = node.eventArguments[i];
                const std::string prefix = "arg_" + std::to_string(i) + "_";
                add(prefix + "type", "Typ argumentu", argument.type);
                add(prefix + "name", "Nazwa argumentu", argument.name);
                add(prefix + "default", argument.type + " " + argument.name + ":", argument.defaultValue,
                    PropertyKind::Text, true);
            }
        }

        for (auto& field : fields) {
            const std::string& key = field.key;
            if (key == "event_name") {
                field.section = "Zdarzenia";
                field.options = EventNamesForType(node.type);
                if (!node.eventName.empty() &&
                    std::find(field.options.begin(), field.options.end(), node.eventName) == field.options.end())
                    field.options.push_back(node.eventName);
            } else if (key == "function_signature") {
                field.section = "Zdarzenia";
            } else if (key.rfind("arg_", 0) == 0) {
                field.section = "Argumenty";
            } else if (key == "anchors" || key == "alignment" || key == "auto_size") {
                field.section = "Kotwice";
            } else if (key == "color" || key == "background") {
                field.section = "Wyglad";
            } else if (key == "x" || key == "y" || key == "width" || key == "height" ||
                       key == "scale" || key == "angle" || key == "opacity" ||
                       key == "visibility" || key == "enabled" || key == "z_order") {
                field.section = "Dane";
            } else if (key == "padding" || key == "row" || key == "col" ||
                       key == "row_span" || key == "col_span" || key == "size_rule" ||
                       key == "size_value" || key == "h_align" || key == "v_align") {
                field.section = "Uklad";
            } else {
                field.section = "Widget";
            }
        }
        return fields;
    }

    void ShowProperties(uint32_t id) {
        if (id == 0) return;
        SyncNodeFromWidget(id);
        WidgetNode* node = FindNode(id);
        if (!node) return;
        selectedId_ = id;
        contextWidgetId_ = id;
        propertyNodeId_ = id;
        propertyNode_ = *node;
        if (HasEventBinding(propertyNode_.type) && propertyNode_.eventName.empty())
            propertyNode_.eventName = MakeDefaultNode(propertyNode_.type).eventName;
        propertyFields_ = MakePropertyFields(propertyNode_);
        if (!propertyWindow_) {
            const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX |
                                WS_VSCROLL | WS_CLIPCHILDREN;
            propertyWindow_ = CreateWindowExW(0, L"BppHudPropertyWindow", L"Wlasciwosci widgetu",
                                              style, CW_USEDEFAULT, CW_USEDEFAULT,
                                              kPropertyWindowWidth, kPropertyWindowHeight,
                                              nullptr, nullptr, instance_, this);
            if (!propertyWindow_) return;
        }
        BuildPropertyControls();
        EnableWindow(window_, FALSE);
        ShowWindow(propertyWindow_, SW_SHOW);
        SetForegroundWindow(propertyWindow_);
        SetFocus(propertyWindow_);
    }

    HWND PropertyControlParent(bool fixedToBottom) const {
        return fixedToBottom || !propertyContentWindow_ ? propertyWindow_ : propertyContentWindow_;
    }

    void TrackPropertyControl(HWND control, int x, int y, int width, int height,
                              bool fixedToBottom = false) {
        if (!control) return;
        propertyChildWindows_.push_back(control);
        PropertyControlPlacement placement;
        placement.handle = control;
        placement.x = x;
        placement.y = y;
        placement.width = width;
        placement.height = height;
        placement.fixedToBottom = fixedToBottom;
        propertyControlPlacements_.push_back(placement);
    }

    void CreatePropertyLabel(const std::string& text, int x, int y, int width, int height,
                             bool fixedToBottom = false) {
        const std::wstring wide = WideFromUtf8(text);
        HWND label = CreateWindowExW(0, L"STATIC", wide.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     x, y, width, height, PropertyControlParent(fixedToBottom),
                                     nullptr, instance_, nullptr);
        if (label) {
            SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
            TrackPropertyControl(label, x, y, width, height, fixedToBottom);
        }
    }

    HWND CreatePropertyEditor(size_t index, int x, int y, int width, int height,
                              bool fixedToBottom = false) {
        PropertyField& field = propertyFields_[index];
        const bool isBoolean = field.kind == PropertyKind::Boolean;
        const bool isChoice = field.kind == PropertyKind::Choice;
        const wchar_t* className = isBoolean ? L"BUTTON" : (isChoice ? L"COMBOBOX" : L"EDIT");
        DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP;
        if (isBoolean) {
            style |= BS_AUTOCHECKBOX;
        } else if (isChoice) {
            style |= CBS_DROPDOWNLIST | WS_VSCROLL;
        } else {
            style |= WS_BORDER | ES_AUTOHSCROLL;
            if (field.kind == PropertyKind::Multiline) style |= ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL;
        }
        HWND editor = CreateWindowExW((isBoolean || isChoice) ? 0 : WS_EX_CLIENTEDGE, className, L"",
                                      style, x, y, width, height, PropertyControlParent(fixedToBottom),
                                      nullptr, instance_, nullptr);
        if (!editor) return nullptr;
        SendMessageW(editor, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
        if (isBoolean) {
            SendMessageW(editor, BM_SETCHECK, field.value == "1" ? BST_CHECKED : BST_UNCHECKED, 0);
        } else if (isChoice) {
            for (const auto& option : field.options) {
                const std::wstring wide = WideFromUtf8(option);
                SendMessageW(editor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide.c_str()));
            }
            LRESULT selectedIndex = CB_ERR;
            if (field.key == "children") {
                const uint32_t selectedId = static_cast<uint32_t>(std::strtoul(field.value.c_str(), nullptr, 10));
                selectedIndex = 0;
                for (size_t i = 0; i < field.childIds.size(); ++i) {
                    if (field.childIds[i] == selectedId) {
                        selectedIndex = static_cast<LRESULT>(i);
                        break;
                    }
                }
            } else {
                const std::wstring selected = WideFromUtf8(field.value);
                selectedIndex = SendMessageW(editor, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                             reinterpret_cast<LPARAM>(selected.c_str()));
                if (selectedIndex == CB_ERR && SendMessageW(editor, CB_GETCOUNT, 0, 0) > 0) selectedIndex = 0;
            }
            if (selectedIndex != CB_ERR) SendMessageW(editor, CB_SETCURSEL, selectedIndex, 0);
        } else {
            const std::wstring wide = WideFromUtf8(field.value);
            SetWindowTextW(editor, wide.c_str());
        }
        propertyControlIndices_[editor] = index;
        TrackPropertyControl(editor, x, y, width, height, fixedToBottom);
        if (field.key == "function_signature") propertySignatureEdit_ = editor;
        return editor;
    }

    void CreatePropertyButton(UINT_PTR id, const std::string& text, int x, int y, int width, int height,
                              bool fixedToBottom = false) {
        const std::wstring wide = WideFromUtf8(text);
        HWND button = CreateWindowExW(0, L"BUTTON", wide.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                      x, y, width, height, PropertyControlParent(fixedToBottom),
                                      reinterpret_cast<HMENU>(id), instance_, nullptr);
        if (button) {
            SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
            TrackPropertyControl(button, x, y, width, height, fixedToBottom);
        }
    }

    void BuildPropertyControls() {
        if (!propertyWindow_) return;
        refreshingProperties_ = true;
        KillTimer(propertyWindow_, kPropertyRefreshTimer);
        for (HWND child : propertyChildWindows_) if (child) DestroyWindow(child);
        if (propertyContentWindow_) {
            DestroyWindow(propertyContentWindow_);
            propertyContentWindow_ = nullptr;
        }
        propertyChildWindows_.clear();
        propertyControlPlacements_.clear();
        propertyControlIndices_.clear();
        propertySignatureEdit_ = nullptr;

        RECT current{};
        GetWindowRect(propertyWindow_, &current);
        if (current.right - current.left != kPropertyWindowWidth ||
            current.bottom - current.top != kPropertyWindowHeight)
            MoveWindow(propertyWindow_, current.left, current.top,
                       kPropertyWindowWidth, kPropertyWindowHeight, TRUE);
        RECT client{};
        GetClientRect(propertyWindow_, &client);
        propertyClientWidth_ = (std::max)(320, static_cast<int>(client.right - client.left));
        propertyClientHeight_ = (std::max)(240, static_cast<int>(client.bottom - client.top));
        propertyViewportHeight_ = (std::max)(80, propertyClientHeight_ - 48);
        propertyContentWindow_ = CreateWindowExW(0, kPropertyContentClassName, L"",
                                                 WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                                                 0, 0, propertyClientWidth_, propertyViewportHeight_,
                                                 propertyWindow_, nullptr, instance_, this);

        propertySections_.clear();
        auto addSection = [&](const std::string& section) {
            if (std::find(propertySections_.begin(), propertySections_.end(), section) == propertySections_.end())
                propertySections_.push_back(section);
        };
        for (const auto& field : propertyFields_) addSection(field.section);
        if (HasEventBinding(propertyNode_.type)) addSection("Argumenty");
        for (const auto& section : propertySections_)
            if (propertySectionExpanded_.find(section) == propertySectionExpanded_.end())
                propertySectionExpanded_[section] = true;

        const int margin = 12;
        const int gap = 12;
        const int contentWidth = (std::max)(200, propertyClientWidth_ - margin * 2);
        const int columnWidth = (contentWidth - gap) / 2;
        int y = margin;
        auto layoutField = [&](size_t index, int x, int rowY, int cellWidth) {
            PropertyField& field = propertyFields_[index];
            const bool full = field.fullWidth;
            const int fieldHeight = field.kind == PropertyKind::Multiline ? 54 : 22;
            const int desiredLabel = static_cast<int>(std::ceil(MeasureText(field.label))) + 10;
            const int labelWidth = (std::max)(70, (std::min)(desiredLabel, full ? 150 : 105));
            const bool isDefaultArgument = field.key.size() > 8 &&
                field.key.compare(field.key.size() - 8, 8, "_default") == 0;
            const int buttonWidth = field.key == "anchors" ? 104 : (isDefaultArgument ? 64 : 0);
            const int reserved = buttonWidth ? buttonWidth + 6 : 0;
            const int available = cellWidth - labelWidth - 8 - reserved;
            const int editorWidth = (std::max)(60, (std::min)(available, full ? 360 : cellWidth));
            const int editorX = x + labelWidth + 8;
            CreatePropertyLabel(field.label, x, rowY + 3, labelWidth, 18);
            HWND editor = CreatePropertyEditor(index, editorX, rowY, editorWidth, fieldHeight);
            if (!editor || !buttonWidth) return;
            if (field.key == "anchors") {
                CreatePropertyButton(kPropertyAutoAnchorId, "Auto kotwice",
                                     editorX + editorWidth + 6, rowY, buttonWidth, fieldHeight);
            } else if (isDefaultArgument) {
                size_t argumentIndex = 0;
                const size_t separator = field.key.find('_', 4);
                if (separator != std::string::npos)
                    argumentIndex = static_cast<size_t>(std::strtoul(
                        field.key.substr(4, separator - 4).c_str(), nullptr, 10));
                CreatePropertyButton(kPropertyRemoveArgumentBaseId + static_cast<UINT_PTR>(argumentIndex),
                                     "Usun", editorX + editorWidth + 6, rowY, buttonWidth, fieldHeight);
            }
        };

        for (size_t sectionIndex = 0; sectionIndex < propertySections_.size(); ++sectionIndex) {
            const std::string& section = propertySections_[sectionIndex];
            const bool expanded = propertySectionExpanded_[section];
            std::string title = std::string(expanded ? "v " : "> ") + section;
            if (section == "Argumenty") title += " (" + std::to_string(propertyNode_.eventArguments.size()) + ")";
            CreatePropertyButton(kPropertyToggleSectionBaseId + static_cast<UINT_PTR>(sectionIndex),
                                 title, margin, y, contentWidth, 24);
            y += 28;
            if (!expanded) {
                y += 8;
                continue;
            }

            std::vector<size_t> indices;
            for (size_t i = 0; i < propertyFields_.size(); ++i)
                if (propertyFields_[i].section == section) indices.push_back(i);
            for (size_t row = 0; row < indices.size();) {
                const size_t first = indices[row];
                int rowHeight = propertyFields_[first].kind == PropertyKind::Multiline ? 54 : 22;
                if (!propertyFields_[first].fullWidth && row + 1 < indices.size() &&
                    !propertyFields_[indices[row + 1]].fullWidth) {
                    const size_t second = indices[row + 1];
                    layoutField(first, margin, y, columnWidth);
                    layoutField(second, margin + columnWidth + gap, y, columnWidth);
                    rowHeight = (std::max)(rowHeight,
                        propertyFields_[second].kind == PropertyKind::Multiline ? 54 : 22);
                    row += 2;
                } else {
                    layoutField(first, margin, y, contentWidth);
                    ++row;
                }
                y += rowHeight + 6;
            }
            if (section == "Argumenty") {
                CreatePropertyButton(kPropertyAddArgumentId, "Dodaj argument", margin, y, 140, 24);
                y += 32;
            }
            y += 8;
        }
        propertyContentHeight_ = y + margin;
        const int buttonsY = propertyClientHeight_ - 34;
        CreatePropertyButton(kPropertyOkId, "OK", propertyClientWidth_ - 180, buttonsY, 80, 24, true);
        CreatePropertyButton(kPropertyCancelId, "Anuluj", propertyClientWidth_ - 90, buttonsY, 78, 24, true);
        LayoutPropertyControls();
        refreshingProperties_ = false;
        if (propertyWindow_) InvalidateRect(propertyWindow_, nullptr, TRUE);
        if (propertyContentWindow_) InvalidateRect(propertyContentWindow_, nullptr, TRUE);
    }

    void UpdatePropertyScrollBar() {
        if (!propertyWindow_) return;
        const int maxOffset = (std::max)(0, propertyContentHeight_ - propertyViewportHeight_);
        SCROLLINFO info{};
        info.cbSize = sizeof(info);
        info.fMask = SIF_PAGE | SIF_RANGE | SIF_POS;
        info.nMin = 0;
        info.nMax = (std::max)(0, propertyContentHeight_ - 1);
        info.nPage = (std::max)(1, propertyViewportHeight_);
        info.nPos = propertyScrollOffset_;
        SetScrollInfo(propertyWindow_, SB_VERT, &info, TRUE);
        EnableScrollBar(propertyWindow_, SB_VERT, maxOffset > 0 ? ESB_ENABLE_BOTH : ESB_DISABLE_BOTH);
    }

    void LayoutPropertyControls() {
        if (!propertyWindow_) return;
        RECT client{};
        GetClientRect(propertyWindow_, &client);
        propertyClientWidth_ = (std::max)(320, static_cast<int>(client.right - client.left));
        propertyClientHeight_ = (std::max)(240, static_cast<int>(client.bottom - client.top));
        propertyViewportHeight_ = (std::max)(80, propertyClientHeight_ - 48);
        const int maxOffset = (std::max)(0, propertyContentHeight_ - propertyViewportHeight_);
        propertyScrollOffset_ = (std::max)(0, (std::min)(propertyScrollOffset_, maxOffset));
        if (propertyContentWindow_)
            SetWindowPos(propertyContentWindow_, nullptr, 0, 0, propertyClientWidth_, propertyViewportHeight_,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        for (const auto& placement : propertyControlPlacements_) {
            if (!placement.handle) continue;
            const int y = placement.fixedToBottom ? propertyClientHeight_ - 34 : placement.y - propertyScrollOffset_;
            SetWindowPos(placement.handle, nullptr, placement.x, y, placement.width, placement.height,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        }
        if (propertyContentWindow_)
            RedrawWindow(propertyContentWindow_, nullptr, nullptr,
                         RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        UpdatePropertyScrollBar();
    }

    void OnPropertyScroll(WPARAM wParam) {
        const int maxOffset = (std::max)(0, propertyContentHeight_ - propertyViewportHeight_);
        int offset = propertyScrollOffset_;
        switch (LOWORD(wParam)) {
            case SB_LINEUP: offset -= 24; break;
            case SB_LINEDOWN: offset += 24; break;
            case SB_PAGEUP: offset -= propertyViewportHeight_; break;
            case SB_PAGEDOWN: offset += propertyViewportHeight_; break;
            case SB_TOP: offset = 0; break;
            case SB_BOTTOM: offset = maxOffset; break;
            case SB_THUMBPOSITION:
            case SB_THUMBTRACK: offset = HIWORD(wParam); break;
            default: return;
        }
        propertyScrollOffset_ = (std::max)(0, (std::min)(offset, maxOffset));
        LayoutPropertyControls();
    }

    void OnPropertyMouseWheel(WPARAM wParam) {
        const int delta = static_cast<short>(HIWORD(wParam));
        int steps = delta / 120;
        if (steps == 0) steps = delta > 0 ? 1 : -1;
        const int maxOffset = (std::max)(0, propertyContentHeight_ - propertyViewportHeight_);
        propertyScrollOffset_ = (std::max)(0, (std::min)(propertyScrollOffset_ - steps * 48, maxOffset));
        LayoutPropertyControls();
    }

    void TogglePropertySection(size_t index) {
        if (index >= propertySections_.size()) return;
        CaptureActiveEventForEditing();
        const std::string& section = propertySections_[index];
        propertySectionExpanded_[section] = !propertySectionExpanded_[section];
        // CaptureActiveEventForEditing updates the model, while the existing
        // field vector still contains the pre-edit signature. Rebuild from the
        // model so collapsing an unrelated section cannot restore stale text.
        RebuildPropertyFieldsPreservingValues();
    }

    void ChangePropertyChild(size_t index) {
        if (refreshingProperties_ || index >= propertyFields_.size()) return;
        PropertyField& field = propertyFields_[index];
        if (field.key != "children") return;
        ReadPropertyControls();
        if (field.value.empty()) return;
        const uint32_t childId = static_cast<uint32_t>(std::strtoul(field.value.c_str(), nullptr, 10));
        if (childId == 0 || childId == propertyNodeId_ || !FindNode(childId)) return;
        // Keep edits made in the parent before replacing the property window.
        if (!ApplyPropertyFieldsToNode()) return;
        PostMessageW(propertyWindow_, kOpenPropertiesMessage,
                     static_cast<WPARAM>(childId), 0);
    }

    void ChangePropertyEvent(size_t index) {
        if (refreshingProperties_ || index >= propertyFields_.size() ||
            propertyFields_[index].kind != PropertyKind::Choice) return;
        if (propertyFields_[index].key == "children") {
            ChangePropertyChild(index);
            return;
        }
        ReadPropertyControls();
        const std::string newEvent = propertyFields_[index].value;
        if (newEvent.empty() || newEvent == propertyNode_.eventName) return;
        CaptureActiveEventForEditing();
        ActivateEventBinding(propertyNode_, newEvent, false);
        RebuildPropertyFieldsPreservingValues();
    }

    void RebuildPropertyFieldsPreservingValues() {
        std::vector<PropertyField> previous = std::move(propertyFields_);
        propertyFields_ = MakePropertyFields(propertyNode_);
        for (auto& field : propertyFields_) {
            if (field.section == "Zdarzenia" || field.section == "Argumenty") continue;
            for (const auto& old : previous) {
                if (old.key == field.key) {
                    field.value = old.value;
                    break;
                }
            }
        }
        BuildPropertyControls();
    }

    void ReadPropertyControls() {
        for (const auto& entry : propertyControlIndices_) {
            const HWND control = entry.first;
            if (!control || entry.second >= propertyFields_.size()) continue;
            PropertyField& field = propertyFields_[entry.second];
            if (field.kind == PropertyKind::Boolean) {
                field.value = SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED ? "1" : "0";
            } else if (field.kind == PropertyKind::Choice) {
                const LRESULT selected = SendMessageW(control, CB_GETCURSEL, 0, 0);
                if (selected == CB_ERR) continue;
                if (field.key == "children") {
                    if (selected >= 0 && static_cast<size_t>(selected) < field.childIds.size()) {
                        const uint32_t childId = field.childIds[static_cast<size_t>(selected)];
                        field.value = childId == 0 ? "" : std::to_string(childId);
                    }
                    continue;
                }
                const int length = static_cast<int>(SendMessageW(control, CB_GETLBTEXTLEN, selected, 0));
                if (length < 0) continue;
                std::wstring value(static_cast<size_t>(length) + 1, L'\0');
                SendMessageW(control, CB_GETLBTEXT, selected, reinterpret_cast<LPARAM>(value.data()));
                value.resize(length);
                field.value = Utf8FromWide(value);
            } else {
                const int length = GetWindowTextLengthW(control);
                std::wstring value(static_cast<size_t>(length) + 1, L'\0');
                GetWindowTextW(control, value.data(), length + 1);
                value.resize(length);
                field.value = Utf8FromWide(value);
            }
        }
    }

    void ApplyEventArgumentFields(WidgetNode& node) {
        for (size_t i = 0; i < node.eventArguments.size(); ++i) {
            const std::string prefix = "arg_" + std::to_string(i) + "_";
            if (PropertyField* field = FindPropertyField(prefix + "type")) node.eventArguments[i].type = field->value;
            if (PropertyField* field = FindPropertyField(prefix + "name")) node.eventArguments[i].name = field->value;
            if (PropertyField* field = FindPropertyField(prefix + "default")) node.eventArguments[i].defaultValue = field->value;
        }
    }

    void ApplyEventArgumentFields() {
        ApplyEventArgumentFields(propertyNode_);
    }

    bool ApplyPropertyFieldsToNode() {
        WidgetNode updated = propertyNode_;
        auto text = [&](const std::string& key, std::string& target) {
            if (PropertyField* field = FindPropertyField(key)) target = field->value;
        };
        auto number = [&](const std::string& key, float& target) {
            if (PropertyField* field = FindPropertyField(key)) {
                float value = 0.0f;
                if (!ParseNumber(field->value, value)) return false;
                target = value;
            }
            return true;
        };
        auto integer = [&](const std::string& key, int32_t& target) {
            if (PropertyField* field = FindPropertyField(key)) {
                int32_t value = 0;
                if (!ParseInteger(field->value, value)) return false;
                target = value;
            }
            return true;
        };
        auto boolean = [&](const std::string& key, bool& target) {
            if (PropertyField* field = FindPropertyField(key)) target = field->value == "1";
        };
        auto byte = [&](const std::string& key, uint8_t& target) {
            if (PropertyField* field = FindPropertyField(key)) {
                int32_t value = 0;
                if (!ParseInteger(field->value, value) || value < 0 || value > 255) return false;
                target = static_cast<uint8_t>(value);
            }
            return true;
        };
        auto fail = [&]() {
            MessageBoxW(propertyWindow_, L"Nieprawidlowa wartosc liczbowa lub koloru.",
                        L"Wlasciwosci widgetu", MB_OK | MB_ICONWARNING);
            return false;
        };

        WidgetNode* layoutParent = FindNode(updated.parentId);
        const bool canvasLayout = layoutParent && layoutParent->type == T_CanvasPanel;
        if (canvasLayout) {
            if (!number("width", updated.offsets[2]) || !number("height", updated.offsets[3])) return fail();
        } else {
            if (!number("width", updated.scale[0]) || !number("height", updated.scale[1])) return fail();
        }
        if (!number("x", updated.translation[0]) || !number("y", updated.translation[1]) ||
            !number("opacity", updated.opacity) || !number("angle", updated.angle)) return fail();
        if (!byte("visibility", updated.visibility)) return fail();
        boolean("enabled", updated.enabled);
        if (PropertyField* field = FindPropertyField("color")) {
            float color[4]{};
            if (!ParseColor(field->value, color)) return fail();
            std::copy(color, color + 4, updated.colorAndOpacity);
        }
        if (PropertyField* field = FindPropertyField("scale")) {
            const auto parts = SplitString(field->value, ',');
            if (parts.size() != 2 || !ParseNumber(parts[0], updated.scale[0]) || !ParseNumber(parts[1], updated.scale[1])) return fail();
        }

        switch (updated.type) {
            case T_Button:
                if (PropertyField* field = FindPropertyField("background")) {
                    float color[4]{};
                    if (!ParseColor(field->value, color)) return fail();
                    std::copy(color, color + 4, updated.backgroundColor);
                }
                if (!byte("click_method", updated.clickMethod)) return fail();
                break;
            case T_TextBlock:
                text("text", updated.text);
                if (!number("font_size", updated.fontSize)) return fail();
                break;
            case T_Image:
                text("resource", updated.resourceName);
                if (!number("image_w", updated.imageSize[0]) || !number("image_h", updated.imageSize[1])) return fail();
                break;
            case T_CheckBox:
                if (PropertyField* field = FindPropertyField("checked")) updated.checkedState = field->value == "1" ? 1 : 0;
                break;
            case T_ComboBox: {
                if (PropertyField* field = FindPropertyField("options")) {
                    updated.options = SplitString(field->value, '\n');
                    for (auto& option : updated.options) {
                        option = Trim(option);
                        if (!option.empty() && option.back() == '\r') option.pop_back();
                    }
                    updated.options.erase(std::remove_if(updated.options.begin(), updated.options.end(),
                        [](const std::string& option) { return option.empty(); }), updated.options.end());
                }
                if (!integer("selected", updated.selectedIndex) || !number("font_size", updated.fontSize)) return fail();
                break;
            }
            case T_EditableTextBox:
                text("text", updated.text); text("hint", updated.hintText);
                boolean("read_only", updated.readOnly); boolean("password", updated.password);
                if (!number("font_size", updated.fontSize)) return fail();
                break;
            case T_Slider:
                if (!number("min", updated.minValue) || !number("max", updated.maxValue) ||
                    !number("value", updated.value) || !number("step", updated.stepSize)) return fail();
                if (!byte("orientation", updated.orientation)) return fail();
                break;
            case T_ProgressBar:
                if (!number("percent", updated.percent)) return fail();
                boolean("marquee", updated.marquee);
                break;
            case T_ScrollBox:
                if (!byte("orientation", updated.orientation)) return fail();
                if (!number("scroll_offset", updated.scrollOffset)) return fail();
                break;
            default:
                break;
        }

        if (WidgetNode* parent = FindNode(updated.parentId)) {
            auto padding = [&]() {
                if (PropertyField* field = FindPropertyField("padding")) {
                    const auto parts = SplitString(field->value, ',');
                    if (parts.size() != 4) return false;
                    for (size_t i = 0; i < 4; ++i) if (!ParseNumber(parts[i], updated.padding[i])) return false;
                }
                return true;
            };
            auto align = [&](const std::string& key, uint8_t& target) {
                return byte(key, target);
            };
            switch (parent->type) {
                case T_CanvasPanel:
                    boolean("auto_size", updated.autoSize);
                    if (!integer("z_order", updated.zOrder)) return fail();
                    if (PropertyField* field = FindPropertyField("anchors")) {
                        const auto parts = SplitString(field->value, ',');
                        if (parts.size() != 4) return fail();
                        float values[4]{};
                        for (size_t i = 0; i < 4; ++i) if (!ParseNumber(parts[i], values[i])) return fail();
                        updated.anchorMin[0] = values[0]; updated.anchorMin[1] = values[1];
                        updated.anchorMax[0] = values[2]; updated.anchorMax[1] = values[3];
                    }
                    if (PropertyField* field = FindPropertyField("alignment")) {
                        const auto parts = SplitString(field->value, ',');
                        if (parts.size() != 2 || !ParseNumber(parts[0], updated.alignment[0]) || !ParseNumber(parts[1], updated.alignment[1])) return fail();
                    }
                    break;
                case T_GridPanel:
                    if (!integer("row", updated.row) || !integer("col", updated.col) ||
                        !integer("row_span", updated.rowSpan) || !integer("col_span", updated.colSpan) || !padding()) return fail();
                    if (!align("h_align", updated.hAlign) || !align("v_align", updated.vAlign)) return fail();
                    break;
                case T_HorizontalBox:
                    if (!padding() || !number("size_value", updated.sizeValue)) return fail();
                    if (!byte("size_rule", updated.sizeRule)) return fail();
                    if (!align("h_align", updated.hAlign) || !align("v_align", updated.vAlign)) return fail();
                    break;
                case T_ScrollBox:
                    if (!padding()) return fail();
                    if (!align("h_align", updated.hAlign) || !align("v_align", updated.vAlign)) return fail();
                    break;
                default:
                    break;
            }
        }

        text("event_name", updated.eventName);
        std::string currentSignature = updated.functionSignature;
        if (PropertyField* field = FindPropertyField("function_signature")) currentSignature = field->value;
        const bool signatureChanged = Trim(currentSignature) != Trim(propertyNode_.functionSignature);
        updated.functionSignature = currentSignature;
        if (signatureChanged) {
            std::string parsedName;
            auto parsedArguments = ParseFunctionArguments(currentSignature, &parsedName, updated.eventArguments);
            updated.functionName = parsedName;
            if (HasCompleteFunctionSignature(currentSignature)) updated.eventArguments = std::move(parsedArguments);
        } else {
            ApplyEventArgumentFields(updated);
            std::string parsedName;
            ParseFunctionArguments(currentSignature, &parsedName, updated.eventArguments);
            updated.functionName = parsedName;
            if (!updated.eventArguments.empty() || HasCompleteFunctionSignature(currentSignature))
                updated.functionSignature = BuildFunctionSignature(updated.functionName, updated.eventArguments);
        }
        StoreActiveEventBinding(updated);

        if (WidgetNode* node = FindNode(propertyNodeId_)) *node = std::move(updated);
        RebuildDocument();
        selectedId_ = propertyNodeId_;
        SetStatus("Zastosowano wlasciwosci widgetu");
        return true;
    }

    void SetPropertyFieldValue(const std::string& key, const std::string& value) {
        PropertyField* field = FindPropertyField(key);
        if (!field) return;
        field->value = value;
        const size_t index = static_cast<size_t>(field - propertyFields_.data());
        const std::wstring wide = WideFromUtf8(value);
        for (const auto& entry : propertyControlIndices_) {
            if (!entry.first || entry.second != index) continue;
            if (field->kind == PropertyKind::Boolean) {
                SendMessageW(entry.first, BM_SETCHECK, value == "1" ? BST_CHECKED : BST_UNCHECKED, 0);
            } else if (field->kind == PropertyKind::Choice) {
                const LRESULT selected = SendMessageW(entry.first, CB_FINDSTRINGEXACT,
                                                      static_cast<WPARAM>(-1),
                                                      reinterpret_cast<LPARAM>(wide.c_str()));
                if (selected != CB_ERR) SendMessageW(entry.first, CB_SETCURSEL, selected, 0);
            } else {
                SetWindowTextW(entry.first, wide.c_str());
            }
        }
    }

    FRect NodeRectForAutoAnchor(uint32_t id, size_t depth = 0) const {
        if (depth > g_nodes.size()) return FRect();
        const WidgetNode* node = FindNode(id);
        auto found = g_widgetById.find(id);
        if (!node || found == g_widgetById.end()) return FRect();
        if (node->parentId == 0) return WidgetRectInParent(found->second, DocumentViewport());
        return WidgetRectInParent(found->second, NodeRectForAutoAnchor(node->parentId, depth + 1));
    }

    void AutoAnchorPropertyNode() {
        if (propertyNodeId_ == 0) return;
        ReadPropertyControls();
        WidgetNode updated = propertyNode_;
        WidgetNode* layoutParent = FindNode(updated.parentId);
        if (!layoutParent || layoutParent->type != T_CanvasPanel) {
            SetStatus("Auto kotwice jest dostepne tylko dla dzieci CanvasPanel");
            return;
        }
        auto numberField = [&](const std::string& key, float& target) {
            PropertyField* field = FindPropertyField(key);
            if (!field) return true;
            float value = 0.0f;
            if (!ParseNumber(field->value, value)) return false;
            target = value;
            return true;
        };
        bool valid = numberField("x", updated.translation[0]) && numberField("y", updated.translation[1]) &&
                     numberField("width", updated.offsets[2]) && numberField("height", updated.offsets[3]) &&
                     numberField("font_size", updated.fontSize) &&
                     numberField("image_w", updated.imageSize[0]) &&
                     numberField("image_h", updated.imageSize[1]);
        if (PropertyField* field = FindPropertyField("text")) updated.text = field->value;
        if (PropertyField* field = FindPropertyField("resource")) updated.resourceName = field->value;
        if (PropertyField* field = FindPropertyField("scale")) {
            const auto parts = SplitString(field->value, ',');
            if (parts.size() != 2 || !ParseNumber(parts[0], updated.scale[0]) ||
                !ParseNumber(parts[1], updated.scale[1])) valid = false;
        }
        if (PropertyField* field = FindPropertyField("anchors")) {
            const auto parts = SplitString(field->value, ',');
            if (parts.size() != 4) valid = false;
            else {
                float values[4]{};
                for (size_t i = 0; i < 4; ++i) if (!ParseNumber(parts[i], values[i])) valid = false;
                if (valid) {
                    updated.anchorMin[0] = values[0]; updated.anchorMin[1] = values[1];
                    updated.anchorMax[0] = values[2]; updated.anchorMax[1] = values[3];
                }
            }
        }
        if (PropertyField* field = FindPropertyField("alignment")) {
            const auto parts = SplitString(field->value, ',');
            if (parts.size() != 2) valid = false;
            else {
                float values[2]{};
                for (size_t i = 0; i < 2; ++i) if (!ParseNumber(parts[i], values[i])) valid = false;
                if (valid) {
                    updated.alignment[0] = values[0]; updated.alignment[1] = values[1];
                }
            }
        }
        if (PropertyField* field = FindPropertyField("auto_size")) {
            if (field->value != "0" && field->value != "1") valid = false;
            else updated.autoSize = field->value == "1";
        }
        if (!valid) {
            MessageBoxW(propertyWindow_, L"Nieprawidlowa wartosc pozycji, rozmiaru lub kotwic.",
                        L"Wlasciwosci widgetu", MB_OK | MB_ICONWARNING);
            return;
        }
        const FRect parentRect = NodeRectForAutoAnchor(updated.parentId);
        if (parentRect.Width <= 0.0f || parentRect.Height <= 0.0f) {
            MessageBoxW(propertyWindow_, L"Nie mozna odczytac rozmiaru rodzica.",
                        L"Wlasciwosci widgetu", MB_OK | MB_ICONWARNING);
            return;
        }
        const float parentWidth = parentRect.Width;
        const float parentHeight = parentRect.Height;
        auto currentWidget = g_widgetById.find(updated.id);
        BPP::Widget* widget = currentWidget == g_widgetById.end() ? nullptr : currentWidget->second;
        // Desired size must come from the edited node, not from the previous
        // widget instance (for example after changing text or image size).
        std::unique_ptr<BPP::Widget> editedWidget = MakePWidget(updated);
        BPP::Widget* desiredWidget = editedWidget ? editedWidget.get() : widget;
        FRect local;
        if (widget && widget->Slot) {
            // Evaluate the edited values through the same geometry code used
            // by the preview and renderer. In particular, this includes
            // bAutoSize instead of treating Offsets.Right/Bottom as a size.
            BPP::CanvasPanelSlot slot;
            slot.LayoutData.Offsets = BPP::FMargin(updated.offsets[0], updated.offsets[1],
                                                   updated.offsets[2], updated.offsets[3]);
            slot.LayoutData.Anchors.Minimum = FVector2D(updated.anchorMin[0], updated.anchorMin[1]);
            slot.LayoutData.Anchors.Maximum = FVector2D(updated.anchorMax[0], updated.anchorMax[1]);
            slot.LayoutData.Alignment = FVector2D(updated.alignment[0], updated.alignment[1]);
            slot.bAutoSize = updated.autoSize;
            local = BPP::CalculateChildGeometry(FVector2D(parentWidth, parentHeight), &slot,
                                                DesiredSizeFor(desiredWidget));
        } else {
            // A canvas child normally always has a slot. Keep a safe fallback
            // for externally assembled models without one.
            const FRect currentRect = NodeRectForAutoAnchor(updated.id);
            const float scaleX = updated.scale[0] != 0.0f ? updated.scale[0] : 1.0f;
            const float scaleY = updated.scale[1] != 0.0f ? updated.scale[1] : 1.0f;
            local = FRect(currentRect.X - parentRect.X - updated.translation[0],
                          currentRect.Y - parentRect.Y - updated.translation[1],
                          currentRect.Width / scaleX, currentRect.Height / scaleY);
        }

        // A stretched anchor ignores Alignment in the geometry formula. Use
        // a top-left pivot for that axis when converting to a fixed anchor;
        // otherwise preserve the existing pivot so the rectangle does not move.
        const bool fixedX = updated.anchorMin[0] == updated.anchorMax[0];
        const bool fixedY = updated.anchorMin[1] == updated.anchorMax[1];
        const float alignmentX = fixedX ? updated.alignment[0] : 0.0f;
        const float alignmentY = fixedY ? updated.alignment[1] : 0.0f;
        const float anchorX = (local.X + local.Width * alignmentX) / parentWidth;
        const float anchorY = (local.Y + local.Height * alignmentY) / parentHeight;

        updated.anchorMin[0] = updated.anchorMax[0] = anchorX;
        updated.anchorMin[1] = updated.anchorMax[1] = anchorY;
        updated.offsets[0] = updated.offsets[1] = 0.0f;
        updated.offsets[2] = local.Width;
        updated.offsets[3] = local.Height;
        updated.alignment[0] = alignmentX;
        updated.alignment[1] = alignmentY;
        propertyNode_.text = updated.text;
        propertyNode_.fontSize = updated.fontSize;
        propertyNode_.resourceName = updated.resourceName;
        propertyNode_.imageSize[0] = updated.imageSize[0]; propertyNode_.imageSize[1] = updated.imageSize[1];
        propertyNode_.translation[0] = updated.translation[0]; propertyNode_.translation[1] = updated.translation[1];
        propertyNode_.scale[0] = updated.scale[0]; propertyNode_.scale[1] = updated.scale[1];
        propertyNode_.autoSize = updated.autoSize;
        propertyNode_.anchorMin[0] = updated.anchorMin[0]; propertyNode_.anchorMin[1] = updated.anchorMin[1];
        propertyNode_.anchorMax[0] = updated.anchorMax[0]; propertyNode_.anchorMax[1] = updated.anchorMax[1];
        propertyNode_.offsets[0] = updated.offsets[0]; propertyNode_.offsets[1] = updated.offsets[1];
        propertyNode_.offsets[2] = updated.offsets[2]; propertyNode_.offsets[3] = updated.offsets[3];
        propertyNode_.alignment[0] = updated.alignment[0]; propertyNode_.alignment[1] = updated.alignment[1];
        SetPropertyFieldValue("x", NumberString(updated.translation[0]));
        SetPropertyFieldValue("y", NumberString(updated.translation[1]));
        SetPropertyFieldValue("scale", NumberString(updated.scale[0]) + "," + NumberString(updated.scale[1]));
        SetPropertyFieldValue("auto_size", updated.autoSize ? "1" : "0");
        SetPropertyFieldValue("anchors",
            NumberString(updated.anchorMin[0]) + "," + NumberString(updated.anchorMin[1]) + "," +
            NumberString(updated.anchorMax[0]) + "," + NumberString(updated.anchorMax[1]));
        SetPropertyFieldValue("alignment", NumberString(updated.alignment[0]) + "," + NumberString(updated.alignment[1]));
        SetPropertyFieldValue("width", NumberString(updated.offsets[2]));
        SetPropertyFieldValue("height", NumberString(updated.offsets[3]));
        SetStatus("Kotwice ustawiono automatycznie");
    }

    void ApplyProperties() {
        ReadPropertyControls();
        if (ApplyPropertyFieldsToNode() && propertyWindow_) DestroyWindow(propertyWindow_);
    }

    void CaptureActiveEventForEditing() {
        ReadPropertyControls();
        std::string signature = propertyNode_.functionSignature;
        if (PropertyField* field = FindPropertyField("function_signature")) signature = field->value;
        const bool signatureChanged = Trim(signature) != Trim(propertyNode_.functionSignature);
        if (signatureChanged) {
            std::string parsedName;
            auto parsed = ParseFunctionArguments(signature, &parsedName, propertyNode_.eventArguments);
            propertyNode_.functionSignature = signature;
            propertyNode_.functionName = parsedName;
            if (HasCompleteFunctionSignature(signature)) propertyNode_.eventArguments = std::move(parsed);
        } else {
            ApplyEventArgumentFields(propertyNode_);
            std::string parsedName;
            ParseFunctionArguments(propertyNode_.functionSignature, &parsedName, propertyNode_.eventArguments);
            propertyNode_.functionName = parsedName;
            if (!propertyNode_.eventArguments.empty() || HasCompleteFunctionSignature(propertyNode_.functionSignature))
                propertyNode_.functionSignature = BuildFunctionSignature(propertyNode_.functionName,
                                                                          propertyNode_.eventArguments);
        }
        StoreActiveEventBinding(propertyNode_);
    }

    void AddPropertyArgument() {
        CaptureActiveEventForEditing();
        const size_t index = propertyNode_.eventArguments.size();
        propertyNode_.eventArguments.push_back(EventArgument{"int", "arg" + std::to_string(index + 1), "0"});
        propertyNode_.functionSignature = BuildFunctionSignature(propertyNode_.functionName,
                                                                  propertyNode_.eventArguments);
        StoreActiveEventBinding(propertyNode_);
        RebuildPropertyFieldsPreservingValues();
    }

    void RemovePropertyArgument(size_t index) {
        if (index >= propertyNode_.eventArguments.size()) return;
        CaptureActiveEventForEditing();
        if (index >= propertyNode_.eventArguments.size()) return;
        propertyNode_.eventArguments.erase(propertyNode_.eventArguments.begin() + index);
        propertyNode_.functionSignature = BuildFunctionSignature(propertyNode_.functionName,
                                                                  propertyNode_.eventArguments);
        StoreActiveEventBinding(propertyNode_);
        RebuildPropertyFieldsPreservingValues();
    }

    void ScheduleFunctionRefresh() {
        if (!propertyWindow_ || refreshingProperties_) return;
        KillTimer(propertyWindow_, kPropertyRefreshTimer);
        SetTimer(propertyWindow_, kPropertyRefreshTimer, 250, nullptr);
    }

    void RefreshFunctionArguments() {
        if (!propertyWindow_ || refreshingProperties_) return;
        const bool hadFocus = GetFocus() == propertySignatureEdit_;
        ReadPropertyControls();
        ApplyEventArgumentFields(propertyNode_);
        std::string signature;
        if (PropertyField* field = FindPropertyField("function_signature")) signature = field->value;
        std::string functionName;
        const auto oldArguments = propertyNode_.eventArguments;
        auto parsed = ParseFunctionArguments(signature, &functionName, oldArguments);
        bool changed = false;
        if (HasCompleteFunctionSignature(signature)) {
            changed = parsed.size() != oldArguments.size();
            for (size_t i = 0; !changed && i < parsed.size(); ++i)
                changed = parsed[i].type != oldArguments[i].type || parsed[i].name != oldArguments[i].name;
        }
        propertyNode_.functionSignature = signature;
        propertyNode_.functionName = functionName;
        if (HasCompleteFunctionSignature(signature)) propertyNode_.eventArguments = std::move(parsed);
        StoreActiveEventBinding(propertyNode_);
        if (changed) {
            RebuildPropertyFieldsPreservingValues();
            if (hadFocus && propertySignatureEdit_) {
                SetFocus(propertySignatureEdit_);
                const int length = GetWindowTextLengthW(propertySignatureEdit_);
                SendMessageW(propertySignatureEdit_, EM_SETSEL, length, length);
            }
        }
    }

    void OnPropertyDestroyed(HWND hwnd) {
        if (propertyWindow_ == hwnd) {
            propertyWindow_ = nullptr;
            propertyContentWindow_ = nullptr;
            propertyChildWindows_.clear();
            propertyControlPlacements_.clear();
            propertyControlIndices_.clear();
            propertySections_.clear();
            propertySignatureEdit_ = nullptr;
            propertyScrollOffset_ = 0;
            propertyContentHeight_ = 0;
            if (window_) {
                EnableWindow(window_, TRUE);
                SetFocus(window_);
            }
        }
    }

    static LRESULT CALLBACK PropertyWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        HudEditorApp* app = reinterpret_cast<HudEditorApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            app = static_cast<HudEditorApp*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            if (app) app->propertyWindow_ = hwnd;
        }
        if (!app) return DefWindowProcW(hwnd, message, wParam, lParam);
        switch (message) {
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                app->OnPropertyDestroyed(hwnd);
                return 0;
            case WM_COMMAND: {
                if (app->refreshingProperties_) return 0;
                const UINT id = LOWORD(wParam);
                const UINT notification = HIWORD(wParam);
                if (notification == CBN_SELCHANGE || notification == CBN_CLOSEUP) {
                    HWND combo = reinterpret_cast<HWND>(lParam);
                    if (combo) SendMessageW(combo, CB_SHOWDROPDOWN, FALSE, 0);
                }
                if (notification == CBN_SELCHANGE) {
                    auto control = app->propertyControlIndices_.find(reinterpret_cast<HWND>(lParam));
                    if (control != app->propertyControlIndices_.end()) {
                        app->ChangePropertyEvent(control->second);
                        return 0;
                    }
                }
                if (id == kPropertyOkId) { app->ApplyProperties(); return 0; }
                if (id == kPropertyCancelId) { DestroyWindow(hwnd); return 0; }
                if (id == kPropertyAddArgumentId) { app->AddPropertyArgument(); return 0; }
                if (id == kPropertyAutoAnchorId) { app->AutoAnchorPropertyNode(); return 0; }
                if (id >= kPropertyToggleSectionBaseId &&
                    id < kPropertyToggleSectionBaseId + app->propertySections_.size()) {
                    app->TogglePropertySection(static_cast<size_t>(id - kPropertyToggleSectionBaseId));
                    return 0;
                }
                if (id >= kPropertyRemoveArgumentBaseId &&
                    id < kPropertyRemoveArgumentBaseId + app->propertyNode_.eventArguments.size()) {
                    app->RemovePropertyArgument(static_cast<size_t>(id - kPropertyRemoveArgumentBaseId));
                    return 0;
                }
                if (notification == EN_CHANGE && reinterpret_cast<HWND>(lParam) == app->propertySignatureEdit_)
                    app->ScheduleFunctionRefresh();
                return 0;
            }
            case kOpenPropertiesMessage: {
                const uint32_t childId = static_cast<uint32_t>(wParam);
                if (FindNode(childId)) {
                    DestroyWindow(hwnd);
                    app->ShowProperties(childId);
                }
                return 0;
            }
            case WM_TIMER:
                if (wParam == kPropertyRefreshTimer) app->RefreshFunctionArguments();
                return 0;
            case WM_VSCROLL:
                app->OnPropertyScroll(wParam);
                return 0;
            case WM_MOUSEWHEEL:
                app->OnPropertyMouseWheel(wParam);
                return 0;
            case WM_SIZE:
                if (!app->refreshingProperties_) app->LayoutPropertyControls();
                return 0;
            default:
                return DefWindowProcW(hwnd, message, wParam, lParam);
        }
    }

    static LRESULT CALLBACK PropertyContentWindowProc(HWND hwnd, UINT message,
                                                       WPARAM wParam, LPARAM lParam) {
        HudEditorApp* app = reinterpret_cast<HudEditorApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            app = static_cast<HudEditorApp*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        }
        if (!app || !app->propertyWindow_) return DefWindowProcW(hwnd, message, wParam, lParam);
        if (message == WM_COMMAND || message == WM_MOUSEWHEEL)
            return PropertyWindowProc(app->propertyWindow_, message, wParam, lParam);
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    void MeasureMenuItem(MEASUREITEMSTRUCT* item) {
        if (!item || item->CtlType != ODT_MENU) return;
        if (item->itemID == 0) { item->itemHeight = 6; item->itemWidth = 120; return; }
        const std::wstring text = ReadMenuItemText(item->itemData, activeMenu_, item->itemID);
        item->itemWidth = static_cast<UINT>(std::max(120.0f, std::ceil(MeasureText(Utf8FromWide(text)) + 24.0f)));
        item->itemHeight = static_cast<UINT>(kMenuRowHeight);
    }

    void DrawMenuItem(DRAWITEMSTRUCT* item) {
        if (!item || item->CtlType != ODT_MENU) return;
        HDC dc = item->hDC;
        const bool selected = (item->itemState & ODS_SELECTED) != 0;
        HBRUSH background = CreateSolidBrush(selected ? RGB(55, 95, 145) : RGB(245, 245, 245));
        FillRect(dc, &item->rcItem, background);
        DeleteObject(background);
        if (item->itemID == 0) return;
        HMENU menu = item->hwndItem ? reinterpret_cast<HMENU>(item->hwndItem) : activeMenu_;
        const std::wstring text = ReadMenuItemText(item->itemData, menu, item->itemID);
        SetBkMode(dc, TRANSPARENT);
        HFONT oldFont = static_cast<HFONT>(SelectObject(dc, uiFont_));
        const COLORREF oldColor = SetTextColor(dc, (item->itemState & ODS_DISABLED) ? RGB(130, 130, 130) :
                                                (selected ? RGB(255, 255, 255) : RGB(20, 20, 20)));
        TextOutW(dc, item->rcItem.left + 8, item->rcItem.top + 3, text.c_str(), static_cast<int>(text.size()));
        SetTextColor(dc, oldColor);
        SelectObject(dc, oldFont);
    }

    static void TextCallback(const std::string& text, const BPP::FSlateFontInfo& font,
                             glm::vec2 pos, glm::vec4 color,
                             std::vector<Vertex_hud>& outVertices,
                             std::vector<uint16_t>& outIndices, void* userData) {
        auto* app = static_cast<HudEditorApp*>(userData);
        if (app && app->fontReady_ && app->atlas_) {
            BPP::FSlateFontInfo editorFont = font;
            editorFont.FontPath = kFontPath;
            BPP::ProcessTextAndGenerateHUD(app->textEngine_, *app->atlas_, text, editorFont, pos, color,
                                           outVertices, outIndices);
        }
    }

    static float FontAlphaCallback(float u, float v, void* userData) {
        auto* app = static_cast<HudEditorApp*>(userData);
        if (!app || !app->fontReady_ || !app->atlas_ || app->atlas_->pixels.empty()) return 0.0f;
        const BPP::FontAtlas& atlas = *app->atlas_;
        const int x = (std::clamp)(static_cast<int>(u * atlas.width), 0,
                                   static_cast<int>(atlas.width) - 1);
        const int y = (std::clamp)(static_cast<int>(v * atlas.height), 0,
                                   static_cast<int>(atlas.height) - 1);
        return static_cast<float>(atlas.pixels[static_cast<size_t>(y) * atlas.width + x]) / 255.0f;
    }

    void Render(HDC dc) {
        if (!initialized_ || !dc) return;
        RECT client{};
        GetClientRect(window_, &client);
        const uint32_t width = static_cast<uint32_t>(client.right - client.left);
        const uint32_t height = static_cast<uint32_t>(client.bottom - client.top);
        if (width == 0 || height == 0) return;

        pixels_.resize(static_cast<size_t>(width) * height);
        BPP::PWidgetRenderer::ClearCpuBuffers();
        BPP::PWidgetRenderer::AppendHudGeometry(document_, DocumentViewport(),
                                                &HudEditorApp::TextCallback, this);
        BPP::PWidgetRenderer::AppendHudGeometry(
            ui_, FRect(0, 0, static_cast<float>(width), static_cast<float>(height)),
            &HudEditorApp::TextCallback, this);
        BPP::PWidgetRenderer::RenderCpuHud(pixels_.data(), width, height,
                                           &HudEditorApp::FontAlphaCallback, this);

        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(width);
        info.bmiHeader.biHeight = -static_cast<LONG>(height);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        SetDIBitsToDevice(dc, 0, 0, static_cast<int>(width), static_cast<int>(height),
                          0, 0, 0, static_cast<int>(height), pixels_.data(), &info, DIB_RGB_COLORS);
    }
};

} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    SetUnhandledExceptionFilter(&HudEditorExceptionFilter);
    try {
        EditorLog::Init();
        EditorLog::Write("HUD Editor starting");
        int result = 1;
        {
            HudEditorApp app;
            result = app.Run(instance);
        }
        EditorLog::Shutdown();
        return result;
    } catch (const std::exception& error) {
        EditorLog::ShowError(std::string("HUD Editor startup failed: ") + error.what());
        EditorLog::Shutdown();
        return 1;
    } catch (...) {
        EditorLog::ShowError("HUD Editor startup failed with an unknown exception.");
        EditorLog::Shutdown();
        return 1;
    }
}
