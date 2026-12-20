// ============================================================================
// hudeditor.cpp
// Small Win32 HUD editor. PWidget supplies widgets and font rasterization,
// PWidgetRenderer supplies CPU HUD rendering, and Core supplies input events.
// ============================================================================

#include "Core/winApi32.hpp"
#include "Core/inputs.hpp"
#include "PWidget/Pannels.hpp"
#include "PWidget/TextEngine.hpp"
#include "PWidgetRenderer/PWidgetRenderer.hpp"

#include <windows.h>
#include <commdlg.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

constexpr int kInitialWidth = 560;
constexpr int kInitialHeight = 440;
constexpr int kToolbarHeight = 34;
constexpr int kStatusHeight = 20;
constexpr float kDropdownOptionHeight = 18.0f;
constexpr const char* kFontPath = "Engine\\assets\\Fonts\\arial\\ARIAL.TTF";
constexpr const char* kSystemFontPath = "C:\\Windows\\Fonts\\arial.ttf";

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
    float fontSize = 12.0f;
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
};

std::vector<WidgetNode> g_nodes;
uint32_t g_nextId = 1;
std::unordered_map<uint32_t, BPP::Widget*> g_widgetById;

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

void RemoveRecursive(uint32_t id) {
    for (size_t i = 0; i < g_nodes.size();) {
        if (g_nodes[i].parentId == id) {
            const uint32_t childId = g_nodes[i].id;
            RemoveRecursive(childId);
        } else {
            ++i;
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
            widget->SetSelectedIndex(node.selectedIndex);
            widget->FontSize = 12.0f;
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

void AttachWidget(BPP::Widget* child, BPP::Panel* parent) {
    if (!child || !parent) return;
    if (auto* canvas = dynamic_cast<BPP::CanvasPanel*>(parent)) {
        canvas->AddChildToCanvas(child);
    } else if (auto* content = dynamic_cast<BPP::ContentWidget*>(parent)) {
        content->SetContent(child);
    } else {
        parent->AddChild(child);
    }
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

// CPU text upload target. The atlas remains in PWidget.dll and is sampled by
// PWidgetRenderer.dll; no Vulkan device is needed by the editor.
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
        LoadFont();

        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = &HudEditorApp::WindowProc;
        windowClass.hInstance = instance_;
        windowClass.lpszClassName = L"BppHudEditorWindow";
        windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
        if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 1;

        window_ = CreateWindowExW(
            0, windowClass.lpszClassName, L"HUD Editor - kliknij Dodaj widget",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            CW_USEDEFAULT, CW_USEDEFAULT, kInitialWidth, kInitialHeight,
            nullptr, nullptr, instance_, this
        );
        if (!window_) {
            if (atlas_) DestroyFontAtlas(*atlas_);
            return 1;
        }

        ResetDocument();
        CreateUi();
        initialized_ = true;
        LayoutUi();
        SetStatus(fontReady_ ? "Gotowe - kliknij Dodaj widget" : fontError_);
        ShowWindow(window_, SW_SHOW);
        UpdateWindow(window_);

        MSG message{};
        while (true) {
            const BOOL result = GetMessageW(&message, nullptr, 0, 0);
            if (result == -1) break;
            if (result == 0) break;
            TranslateMessage(&message);
            DispatchMessageW(&message);
            ProcessInput();
        }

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

    BPP::Image* toolbarBackground_ = nullptr;
    BPP::TextBlock* titleText_ = nullptr;
    BPP::ComboBoxString* addCombo_ = nullptr;
    BPP::Button* saveButton_ = nullptr;
    BPP::Button* removeButton_ = nullptr;
    BPP::Button* clearButton_ = nullptr;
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
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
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
        const auto load = [this](const char* path) {
            atlas_ = std::make_unique<BPP::FontAtlas>(BPP::LoadFontAtlasWithFamily(
                textEngine_, path, {11.0f, 12.0f}, {}, L"Arial"));
            return atlas_ && atlas_->fontMemResource && atlas_->textureID != UINT32_MAX &&
                   !atlas_->glyphs.empty();
        };

        fontReady_ = load(kFontPath);
        if (!fontReady_) {
            if (atlas_ && atlas_->fontMemResource) BPP::DestroyFontAtlas(*atlas_);
            fontReady_ = load(kSystemFontPath);
        }
        if (!fontReady_) fontError_ = "Nie znaleziono ARIAL.TTF; tekst bedzie niedostepny";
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

    void ResetDocument() {
        selectedId_ = 0;
        documentTopLevelIds_.clear();
        g_widgetById.clear();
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
        g_nodes.push_back(rootNode);
        g_widgetById[documentRootId_] = documentRoot_;
    }

    void CreateDocumentRootIfNeeded() {
        if (!documentRoot_) ResetDocument();
    }

    BPP::TextBlock* CreateUiText(const std::string& text, const FRect& rect,
                                 float size = 12.0f, BPP::FLinearColor color = {1, 1, 1, 1}) {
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
        text->Font.Size = 11.0f;
        text->ColorAndOpacity = BPP::FLinearColor(1, 1, 1, 1);
        text->RenderTransform.Translation = FVector2D(6.0f, 4.0f);
        BPP::TextBlock* textRaw = text.get();
        OwnUi(std::move(text));
        AttachWidget(textRaw, raw);
        return raw;
    }

    void CreateUi() {
        auto root = std::make_unique<BPP::CanvasPanel>();
        root->SetOwnsChildren(false);
        uiRoot_ = root.get();
        ui_.allWidgets.push_back(std::move(root));
        ui_.rootWidgets.push_back(uiRoot_);

        RECT client{};
        GetClientRect(window_, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;

        toolbarBackground_ = CreateUiImage(
            FRect(0, 0, static_cast<float>(width), static_cast<float>(kToolbarHeight)),
            BPP::FLinearColor(0.10f, 0.14f, 0.20f, 1.0f));
        titleText_ = CreateUiText("HUD EDITOR", FRect(8, 8, 90, 18), 12.0f);

        auto combo = std::make_unique<BPP::ComboBoxString>();
        for (uint8_t type = T_CanvasPanel; type <= T_ProgressBar; ++type) {
            combo->AddOption(WidgetOptionName(type));
        }
        combo->Placeholder = "Dodaj widget";
        combo->FontSize = 12.0f;
        combo->ForegroundColor = BPP::FLinearColor(1, 1, 1, 1);
        combo->MaxListHeight = 12.0f * kDropdownOptionHeight;
        combo->ContentPadding = BPP::FMargin(4.0f, 2.0f, 4.0f, 2.0f);
        addCombo_ = combo.get();
        OwnUi(std::move(combo));
        uiRoot_->AddChildToCanvas(addCombo_);
        SetSlotRect(addCombo_, 100, 5, 150, 24);

        saveButton_ = CreateUiButton("Zapisz", FRect(260, 5, 70, 24));
        removeButton_ = CreateUiButton("Usun", FRect(336, 5, 70, 24));
        clearButton_ = CreateUiButton("Wyczysc", FRect(412, 5, 76, 24));

        statusBackground_ = CreateUiImage(
            FRect(0, static_cast<float>(height - kStatusHeight), static_cast<float>(width),
                       static_cast<float>(kStatusHeight)),
            BPP::FLinearColor(0.10f, 0.14f, 0.20f, 1.0f));
        statusText_ = CreateUiText("", FRect(8, static_cast<float>(height - kStatusHeight + 3),
                                                  static_cast<float>(width - 16), 16), 11.0f,
                                   BPP::FLinearColor(0.85f, 0.90f, 1.0f, 1.0f));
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

    void AddDocumentWidget(uint8_t type) {
        CreateDocumentRootIfNeeded();
        if (type < T_CanvasPanel || type > T_ProgressBar) return;

        WidgetNode node = MakeDefaultNode(type);
        node.id = g_nextId++;
        node.parentId = documentRootId_;
        const size_t index = documentTopLevelIds_.size();
        float width = 130.0f;
        float height = 28.0f;
        switch (type) {
            case T_CanvasPanel: width = 130.0f; height = 90.0f; break;
            case T_HorizontalBox:
            case T_GridPanel:
            case T_ScrollBox: width = 130.0f; height = 80.0f; break;
            case T_Image: width = 48.0f; height = 48.0f; break;
            case T_TextBlock: width = 120.0f; height = 20.0f; break;
            case T_ProgressBar: height = 20.0f; break;
            default: break;
        }
        SetNodeRect(node, 12.0f + (index % 3) * 150.0f,
                    12.0f + (index / 3) * 52.0f, width, height);

        auto widget = MakePWidget(node);
        if (!widget) return;
        BPP::Widget* raw = OwnDocument(std::move(widget));
        AttachWidget(raw, documentRoot_);
        SetSlotRect(raw, node.offsets[0], node.offsets[1], node.offsets[2], node.offsets[3]);
        g_widgetById[node.id] = raw;
        g_nodes.push_back(node);
        documentTopLevelIds_.push_back(node.id);

        if (type == T_Button || type == T_CheckBox) {
            WidgetNode label = MakeDefaultNode(T_TextBlock);
            label.id = g_nextId++;
            label.parentId = node.id;
            label.text = type == T_Button ? "Przycisk" : "Checkbox";
            label.fontSize = 11.0f;
            label.translation[0] = type == T_Button ? 6.0f : 26.0f;
            label.translation[1] = 4.0f;
            auto labelWidget = MakePWidget(label);
            if (labelWidget) {
                BPP::Widget* labelRaw = OwnDocument(std::move(labelWidget));
                AttachWidget(labelRaw, dynamic_cast<BPP::ContentWidget*>(raw));
                g_widgetById[label.id] = labelRaw;
                g_nodes.push_back(label);
            }
        }

        SetStatus(std::string("Dodano: ") + WidgetOptionName(type));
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
    }

    FRect DocumentWidgetRect(BPP::Widget* widget) const {
        const FRect viewport = DocumentViewport();
        if (!widget || !widget->Slot) return FRect();
        const FRect local = BPP::CalculateChildGeometry(
            FVector2D(viewport.Width, viewport.Height), widget->Slot);
        return FRect(
            viewport.X + local.X + widget->RenderTransform.Translation.X,
            viewport.Y + local.Y + widget->RenderTransform.Translation.Y,
            local.Width * widget->RenderTransform.Scale.X,
            local.Height * widget->RenderTransform.Scale.Y);
    }

    void HandleDocumentClick(float x, float y) {
        const FRect viewport = DocumentViewport();
        if (!Contains(viewport, x, y)) {
            selectedId_ = 0;
            return;
        }
        for (auto it = documentTopLevelIds_.rbegin(); it != documentTopLevelIds_.rend(); ++it) {
            auto found = g_widgetById.find(*it);
            if (found == g_widgetById.end()) continue;
            BPP::Widget* widget = found->second;
            if (!Contains(DocumentWidgetRect(widget), x, y)) continue;

            selectedId_ = *it;
            if (auto* check = dynamic_cast<BPP::CheckBox*>(widget)) {
                check->ToggleCheckedState();
                if (WidgetNode* node = FindNode(selectedId_)) {
                    node->checkedState = static_cast<uint8_t>(check->GetCheckedState());
                }
                SetStatus(std::string("Checkbox: ") +
                          (check->IsChecked() ? "zaznaczony" : "odznaczony"));
            } else if (auto* button = dynamic_cast<BPP::Button*>(widget)) {
                button->OnClicked.Broadcast();
                SetStatus("Kliknieto przycisk");
            } else if (WidgetNode* node = FindNode(selectedId_)) {
                SetStatus(std::string("Wybrano: ") + TypeName(node->type));
            }
            InvalidateRect(window_, nullptr, TRUE);
            return;
        }
        selectedId_ = 0;
        SetStatus("Kliknij widget lub wybierz typ z listy");
    }

    void HandleLeftClick() {
        const BPP::inputs::MouseState mouse = BPP::inputs::GetMouseState();
        const float x = static_cast<float>(mouse.x);
        const float y = static_cast<float>(mouse.y);
        const FRect comboRect(100, 5, 150, 24);

        if (addCombo_ && addCombo_->IsOpen()) {
            const FRect listRect(100, 29, 150,
                                      addCombo_->GetOptionCount() * kDropdownOptionHeight);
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
        if (Contains(comboRect, x, y)) {
            if (addCombo_->Toggle()) addCombo_->OnOpening.Broadcast();
            InvalidateRect(window_, nullptr, TRUE);
            return;
        }
        if (Contains(FRect(260, 5, 70, 24), x, y)) {
            SaveWithDialog();
            return;
        }
        if (Contains(FRect(336, 5, 70, 24), x, y)) {
            if (selectedId_ != 0) {
                RemoveDocumentWidget(selectedId_);
                selectedId_ = 0;
                SetStatus("Usunieto widget");
            } else {
                SetStatus("Najpierw kliknij widget w podgladzie");
            }
            return;
        }
        if (Contains(FRect(412, 5, 76, 24), x, y)) {
            ResetDocument();
            SetStatus("Wyczyszczono podglad");
            return;
        }
        HandleDocumentClick(x, y);
    }

    void HandleRightClick() {
        if (addCombo_) addCombo_->Close();
        selectedId_ = 0;
        SetStatus("Anulowano zaznaczenie");
        InvalidateRect(window_, nullptr, TRUE);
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

    void SaveWithDialog() {
        char path[MAX_PATH] = "hud.hud";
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
        SetStatus(SaveHud(path) ? std::string("Zapisano: ") + path : "Blad zapisu pliku HUD");
    }

    static void TextCallback(const std::string& text, const BPP::FSlateFontInfo& font,
                             glm::vec2 pos, glm::vec4 color,
                             std::vector<Vertex_hud>& outVertices,
                             std::vector<uint16_t>& outIndices, void* userData) {
        auto* app = static_cast<HudEditorApp*>(userData);
        if (app && app->fontReady_) {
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
    HudEditorApp app;
    return app.Run(instance);
}
