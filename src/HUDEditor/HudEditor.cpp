// ============================================================================
// HudEditor.cpp
// Interactive Vulkan HUD Editor built on Core.dll (Win32 + ibox + Events),
// PWidget.dll (all 12 widget types + OnRightClicked), and Engine.dll.
// ============================================================================

#define VK_USE_PLATFORM_WIN32_KHR
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE

#include "Core/Files.hpp"
#include "Core/Core.h"
#include "App/LegacyHud.hpp"
#include "App/ScriptFiles.hpp"
#include "HUDEditor/Functions.hpp"
#include "PWidget/WidgetClass.hpp"
#include "Slate/Application.hpp"
#include "Slate/Icons.hpp"
#include "Slate/Keyboard.hpp"
#include <tuple>
#include "Core/Events/Events.hpp"
#include "Engine/Engine.hpp"
#include "Engine/Hud/hud.hpp"
#include "Engine/Hud/HudInstance.hpp"
#include "Engine/Hud/ProjectHud.hpp"
#include "PWidget/Pannels.hpp"

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <functional>
#include <filesystem>
#include <iomanip>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

constexpr uint32_t kInitialWidth = 1280;
constexpr uint32_t kInitialHeight = 720;
constexpr uint32_t kMinWindowWidth = 800;
constexpr uint32_t kMinWindowHeight = 520;
constexpr uint32_t kFramesInFlight = 3;

// Design viewport shared with the runtime HUD.
constexpr float kDesignWidth = 1920.0f;
constexpr float kDesignHeight = 1080.0f;

// Leave room for both sidebars when fitting small windows.
constexpr float kMinZoom = 0.10f;
constexpr float kMaxZoom = 4.0f;

// Extra space for panning around the canvas.
constexpr float kPanMargin = 150.0f;

constexpr int16_t kCaptionHeight = 36;
constexpr int16_t kTitleBarHeight = 60;
constexpr int16_t kCloseButtonWidth = 48;
constexpr int16_t kSaveButtonWidth = 64;
constexpr float kMenuCloseDistancePx = 30.0f;
constexpr const char* kDefaultHudSavePath = "Engine/assets/hud/hud.hud";

// Win32 WM_NCHITTEST return value used by iboxImpl in event.asm (ONLY for top drag bar!)
constexpr int8_t kHitCaption = 2; // HTCAPTION (drag window)

/**
 * @brief Handle reflected save and close actions for the editor.
 * Bound to the PWidget Close button to clean up editor state and alarm Event::WindowClose.
 */
class HudEditorController {
public:
    BPP_CLASS(HudEditorController)
    BppEngine* EnginePtr = nullptr;

    void OnCloseEditor();
    void OnSaveEditor();
};
BPP_IMPLEMENT_CLASS(HudEditorController)
BPP_FUNCTION(HudEditorController, OnCloseEditor)
BPP_FUNCTION(HudEditorController, OnSaveEditor)

HudEditorController GController;
FunctionLibrary GFunctions;

enum class WidgetType : uint8_t {
    CanvasPanel = 0,
    HorizontalBox,
    GridPanel,
    ScrollBox,
    Button,
    TextBlock,
    Image,
    CheckBox,
    ComboBoxString,
    EditableTextBox,
    Slider,
    ProgressBar,
    WidgetSwitcher,
    InvalidationBox,
    RetainerBox,
    UserWidget,
    Border,
    // The remaining values follow the markers in PWidget/WidgetClass.cpp.
    VerticalBox,
    Overlay,
    SizeBox,
    ScaleBox,
    WrapBox,
    UniformGridPanel
};

uint8_t WidgetTypeToMarker(WidgetType type) {
    return static_cast<uint8_t>(static_cast<uint8_t>(type) + 1);
}
// Names, child limits and events come from the table shared with the loader.
const char* WidgetTypeName(WidgetType type) {
    const auto* info = BPP::FindWidgetClass(WidgetTypeToMarker(type));
    return info ? info->Name.c_str() : "Widget";
}
bool CanHaveChildren(WidgetType type) {
    const auto* info = BPP::FindWidgetClass(WidgetTypeToMarker(type));
    return info && info->IsPanel();
}

enum class ColorFormatMode : uint8_t {
    RgbaFloat = 0, // RGBA 0.0 - 1.0
    Rgba255   = 1, // RGBA 0 - 255
    Rgb255    = 2, // RGB 0 - 255
    Hex       = 3  // HEX #RRGGBB
};

const char* ColorFormatName(ColorFormatMode m) {
    switch (m) {
        case ColorFormatMode::RgbaFloat: return "RGBA (0-1)";
        case ColorFormatMode::Rgba255:   return "RGBA (0-255)";
        case ColorFormatMode::Rgb255:    return "RGB (0-255)";
        case ColorFormatMode::Hex:       return "HEX (#000000)";
        default:                         return "RGBA (0-1)";
    }
}

ColorFormatMode NextColorFormat(ColorFormatMode m) {
    return static_cast<ColorFormatMode>((static_cast<uint8_t>(m) + 1) % 4);
}

// Convert sRGB bytes to linear color for the swapchain.
BPP::FLinearColor UiCol(uint8_t r, uint8_t g, uint8_t b, float a = 1.0f) {
    auto toLin = [](uint8_t c) -> float {
        const float s = static_cast<float>(c) / 255.0f;
        return std::pow(s, 2.2f);
    };
    return BPP::FLinearColor{toLin(r), toLin(g), toLin(b), a};
}

// Format a property without trailing zeroes.
std::string FormatFloat(float v, int maxDecimals = 4) {
    if (std::fabs(v) < 1e-6f) return "0";
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(maxDecimals) << v;
    std::string s = oss.str();
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    if (s == "-0" || s.empty()) return "0";
    return s;
}

float DistanceToRect(const FRect& r, float x, float y) {
    const float dx = std::max({0.0f, r.X - x, x - (r.X + r.Width)});
    const float dy = std::max({0.0f, r.Y - y, y - (r.Y + r.Height)});
    return std::sqrt(dx * dx + dy * dy);
}

struct EditorNode {
    uint32_t id = 0;
    uint32_t parentId = 0; // 0 = root design viewport (1920x1080)
    WidgetType type = WidgetType::Button;
    std::string name; // Stored in the .names file. The .hud file gets it only when C++ code uses it, see data.bIsVariable.

    BPP::FAnchors anchors{0.0f, 0.0f, 0.0f, 0.0f};
    FVector2D pos{100.0f, 100.0f};
    FVector2D size{160.0f, 48.0f};
    FVector2D alignment{0.0f, 0.0f};
    int32_t zOrder = 0;

    BPP::FLinearColor color{0.24f, 0.48f, 0.78f, 1.0f};
    float opacity = 1.0f;
    BPP::Visibility visibility = BPP::Visibility::Visible;
    bool enabled = true;

    // Border
    float borderThickness = 0.0f;
    BPP::FLinearColor borderColor{0.85f, 0.88f, 0.94f, 1.0f};

    // Data fields
    std::string text, resourceName;
    std::string fontPath = "segoeui/segoeui.ttf"; // relative to Engine/assets/Fonts/
    float fontSize = 16.0f;
    int32_t letterSpacing = 0;
    uint8_t clickMethod = 0;
    float percent = 0.6f;
    float sliderValue = 0.5f;
    float sliderMin = 0.0f;
    float sliderMax = 1.0f;
    int32_t activeIndex=0;
    uint32_t phaseCount=3;
    bool canCache=true;
    BPP::FMargin padding{};
    BPP::FLinearColor foreground{};
    BPP::EHorizontalAlignment slotH{},contentH{};
    BPP::EVerticalAlignment slotV{};
    BPP::FSlateBrush brush{};
    FVector2D desiredScale{1,1};
    bool showDisabled=true;
    bool checked = false;
    std::vector<std::string> comboOptions;

    // Event bindings by delegate slot.
    std::unordered_map<uint8_t, BPP::FHudEventBinding> eventBindings;

    // Slot, transform, tooltip and named properties. Also keeps loaded fields that the editor does not show.
    BPP::FHudSaveRecord data;

    // Protection against accidental changes. Not stored in the file.
    bool locked = false, hidden = false;

    // Cached rect in Design Viewport space (0..1920, 0..1080)
    FRect designRect{};
    FVector2D layoutScale{1, 1};
};

enum class SubMenuKind : uint8_t {
    None = 0,
    AddRoot,     // opens to the right of "Add"
    AddChildren, // opens to the left of "Add Children"
    WrapWith     // panels only
};

struct ContextMenuItem {
    std::string label;
    bool isProperties = false;
    bool isAdd = false;
    bool isAddChildren = false;
    bool isWrap = false;
    std::string shortcut;
    std::optional<BPP::FHudEventBinding> preview;
    std::function<void()> run;
    uint32_t targetNodeId = 0;
    FRect rect{};
};

struct EditorState;
extern EditorState GEditor;

struct EditorState {
    float leftWidth=248, rightWidth=300, paletteHeight=306;
    int paletteScroll=0, paletteMax=0, paletteDrag=-1, splitter=0;
    FVector2D palettePointer{};
    std::vector<std::pair<uint32_t,FRect>> treeRows;
    float TreeTop() const { return kTitleBarHeight+std::clamp(paletteHeight,152.f,std::max(152.f,float(windowH)-kTitleBarHeight-144)); }
    void StartPanelDrag(int split, int type=-1, std::string ref={}) {
        dragClass=std::move(ref);
        CommitInlineEdit();
        CloseMenu();
        splitter=split;
        paletteDrag=type;
        auto [x,y]=GetMousePosition();
        palettePointer={float(x),float(y)};
        if(GController.EnginePtr) SetCapture(GController.EnginePtr->window);
        hudDirty=true;
    }
    uint32_t windowW = kInitialWidth;
    uint32_t windowH = kInitialHeight;

    // Camera (zoom & middle-mouse pan over the 1920x1080 design viewport)
    float camZoom = 0.65f;
    float camPanX = 0.0f;
    float camPanY = 0.0f;
    bool isPanning = false;
    float panStartMouseX = 0.0f;
    float panStartMouseY = 0.0f;
    float panStartCamX = 0.0f;
    float panStartCamY = 0.0f;


    std::vector<EditorNode> nodes;
    uint32_t nextNodeId = 2;
    uint32_t selectedNodeId = 0;
    std::vector<uint32_t> selection;
    std::unordered_set<uint32_t> collapsed;
    int treeScroll=0,treeMax=0;
    std::vector<uint32_t> dragRoots;
    unsigned namingPage=0;
    bool previewHidden = false;

    ColorFormatMode colorFormat = ColorFormatMode::RgbaFloat;
    float propScrollY = 0.0f;
    float propMaxScrollY = 0.0f;

    // Context menu
    bool menuOpen = false;
    float menuX = 0.0f;
    float menuY = 0.0f;
    float spawnDesignX = 0.0f;
    float spawnDesignY = 0.0f;
    FRect menuRect{};
    std::vector<ContextMenuItem> menuItems;
    SubMenuKind subMenuKind = SubMenuKind::None;
    uint32_t addChildrenTargetId = 0;
    FRect subMenuRect{};
    std::vector<std::pair<WidgetType, FRect>> subMenuItems;
    std::vector<std::pair<std::string, FRect>> subMenuHeaders;

    // Left-button widget dragging
    bool isDragging = false;
    uint32_t dragNodeId = 0;
    float dragStartMouseX = 0.0f;
    float dragStartMouseY = 0.0f;


    std::string statusMessage;
    bool hudDirty = true;

    #include "Instances.inl"
    #include "Windows.inl"
    #include "Selection.inl"
    #include "TreeDrag.inl"
    #include "History.inl"
    #include "Records.inl"
    #include "Canvas.inl"
    #include "Arrange.inl"
    #include "Files.inl"
    #include "Editing.inl"
    #include "Menus.inl"
    #include "WidgetNames.inl"

    EditorNode* FindNode(uint32_t id) {
        for (auto& n : nodes) {
            if (n.id == id) return &n;
        }
        return nullptr;
    }

    const EditorNode* FindNode(uint32_t id) const {
        for (const auto& n : nodes) {
            if (n.id == id) return &n;
        }
        return nullptr;
    }

    float GetPropertiesPanelWidth() const {

        return std::clamp(rightWidth,210.f,std::max(210.f,float(windowW)-TreeWidth()-200));
    }

    FRect GetWorkspaceRect() const {
        const float propW = GetPropertiesPanelWidth();
        return FRect(
            TreeWidth(),
            static_cast<float>(kTitleBarHeight),
            std::max(1.0f, static_cast<float>(windowW) - propW - TreeWidth()),
            std::max(1.0f, static_cast<float>(windowH) - static_cast<float>(kTitleBarHeight))
        );
    }

    void ClampCamera() {
        camZoom = std::clamp(camZoom, kMinZoom, kMaxZoom);
        const FRect ws = GetWorkspaceRect();
        const float visW = ws.Width / camZoom;
        const float visH = ws.Height / camZoom;

        // Keep a fixed margin around the design viewport.
        const float minX = -kPanMargin;
        const float maxX = FrameSize().X + kPanMargin - visW;
        if (minX <= maxX) {
            camPanX = std::clamp(camPanX, minX, maxX);
        } else {
            camPanX = std::clamp(camPanX, maxX, minX);
        }

        const float minY = -kPanMargin;
        const float maxY = FrameSize().Y + kPanMargin - visH;
        if (minY <= maxY) {
            camPanY = std::clamp(camPanY, minY, maxY);
        } else {
            camPanY = std::clamp(camPanY, maxY, minY);
        }
    }

    FVector2D DesignToScreen(FVector2D p) const {
        const FRect ws = GetWorkspaceRect();
        return FVector2D(
            ws.X + (p.X - camPanX) * camZoom,
            ws.Y + (p.Y - camPanY) * camZoom
        );
    }

    FRect DesignToScreenRect(const FRect& r) const {
        const FVector2D tl = DesignToScreen(FVector2D(r.X, r.Y));
        return FRect(tl.X, tl.Y, r.Width * camZoom, r.Height * camZoom);
    }

    FVector2D ScreenToDesign(float sx, float sy) const {
        const FRect ws = GetWorkspaceRect();
        return FVector2D(
            camPanX + (sx - ws.X) / camZoom,
            camPanY + (sy - ws.Y) / camZoom
        );
    }

    void ZoomAt(float sx, float sy, float factor) {
        const FRect ws = GetWorkspaceRect();
        const float newZoom = std::clamp(camZoom * factor, kMinZoom, kMaxZoom);
        if (std::fabs(newZoom - camZoom) < 1e-4f) return;

        // Keep the design point under the cursor stationary while zooming
        const FVector2D before = ScreenToDesign(sx, sy);
        camZoom = newZoom;
        camPanX = before.X - (sx - ws.X) / camZoom;
        camPanY = before.Y - (sy - ws.Y) / camZoom;
        ClampCamera();
        hudDirty = true;
    }

    FRect GetParentDesignRectFor(const EditorNode& node) const {
        if (const auto* parent = FindNode(node.parentId)) return ContentRect(*parent);
        return FRect(0.0f, 0.0f, layoutSize.X, layoutSize.Y);
    }

    /** @brief Resize the widget while preserving its anchor mode. */
    void SetWidgetSize(EditorNode& node, float newW, float newH) {
        ComputeAllNodeRects();
        const FRect parentRect = GetParentDesignRectFor(node);
        const float parentW = std::max(1.0f, parentRect.Width);
        const float parentH = std::max(1.0f, parentRect.Height);

        const float clampedW = std::clamp(std::round(newW),1.f,parentW);
        const float clampedH = std::clamp(std::round(newH),1.f,parentH);
        node.size.X = node.anchors.Maximum.X > node.anchors.Minimum.X
            ? parentW*(node.anchors.Maximum.X-node.anchors.Minimum.X)-node.pos.X-clampedW : clampedW;
        node.size.Y = node.anchors.Maximum.Y > node.anchors.Minimum.Y
            ? parentH*(node.anchors.Maximum.Y-node.anchors.Minimum.Y)-node.pos.Y-clampedH : clampedH;
        hudDirty = true;
    }

    /**
     * @brief Snap anchors to the current widget bounds.
     * Reset the temporary offsets after computing normalized coordinates.
     */
    void SnapAnchorToCurrentPosition(EditorNode& node) {
        ComputeAllNodeRects();
        const FRect parentRect = GetParentDesignRectFor(node);
        if (parentRect.Width <= 1.0f || parentRect.Height <= 1.0f) return;

        const float localX = node.designRect.X - parentRect.X;
        const float localY = node.designRect.Y - parentRect.Y;
        const float localW = std::max(8.0f, node.designRect.Width);
        const float localH = std::max(8.0f, node.designRect.Height);

        const float minX = std::clamp(localX / parentRect.Width, 0.0f, 1.0f);
        const float minY = std::clamp(localY / parentRect.Height, 0.0f, 1.0f);
        const float maxX = std::clamp((localX + localW) / parentRect.Width, minX, 1.0f);
        const float maxY = std::clamp((localY + localH) / parentRect.Height, minY, 1.0f);

        node.alignment = FVector2D(0.0f, 0.0f);
        node.pos = FVector2D(0.0f, 0.0f);
        node.size = FVector2D(0.0f, 0.0f);
        node.anchors = BPP::FAnchors(minX, minY, maxX, maxY);
        hudDirty = true;
    }

    /** @brief Measure UTF-8 labels with the same font used by the inspector. */
    static FVector2D TextSize(const EditorNode& node) {
        const std::string& txt = node.text.empty() ? std::string("A") : node.text;
        const float fontSize = std::max(8.0f, node.fontSize);

        float maxLineW = 0.0f;
        int lineCount = 1;

        HDC hdc = CreateCompatibleDC(nullptr);
        if (hdc) {
            LOGFONTW lf{};
            lf.lfHeight = -static_cast<int>(std::round(fontSize));
            lf.lfWeight = FW_NORMAL;
            lf.lfCharSet = DEFAULT_CHARSET;
            lf.lfQuality = ANTIALIASED_QUALITY;
            if (node.fontPath.find("consola") != std::string::npos) {
                std::wcsncpy(lf.lfFaceName, L"Consolas", LF_FACESIZE - 1);
            } else if (node.fontPath.find("arial") != std::string::npos || node.fontPath.find("ARIAL") != std::string::npos) {
                std::wcsncpy(lf.lfFaceName, L"Arial", LF_FACESIZE - 1);
            } else {
                std::wcsncpy(lf.lfFaceName, L"Segoe UI", LF_FACESIZE - 1);
            }

            HFONT hFont = CreateFontIndirectW(&lf);
            HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;

            size_t start = 0;
            lineCount = 0;
            while (start <= txt.size()) {
                size_t nl = txt.find('\n', start);
                std::string line = (nl == std::string::npos) ? txt.substr(start) : txt.substr(start, nl - start);
                ++lineCount;

                int wLen = MultiByteToWideChar(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), nullptr, 0);
                std::wstring wline(static_cast<size_t>(std::max(0, wLen)), L'\0');
                if (wLen > 0) {
                    MultiByteToWideChar(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), wline.data(), wLen);
                }

                SIZE sz{0, 0};
                if (!wline.empty()) {
                    GetTextExtentPoint32W(hdc, wline.c_str(), static_cast<int>(wline.size()), &sz);
                }
                const float spacingExtra = (wline.size() > 1)
                    ? static_cast<float>(node.letterSpacing) * static_cast<float>(wline.size() - 1)
                    : 0.0f;
                maxLineW = std::max(maxLineW, static_cast<float>(sz.cx) + spacingExtra);

                if (nl == std::string::npos) break;
                start = nl + 1;
            }

            if (oldFont) SelectObject(hdc, oldFont);
            if (hFont) DeleteObject(hFont);
            DeleteDC(hdc);
        }

        const float padX = (node.type == WidgetType::EditableTextBox) ? 16.0f : 6.0f;
        const float padY = (node.type == WidgetType::EditableTextBox) ? 10.0f : 6.0f;
        const float targetW = std::max(16.0f, std::ceil(maxLineW + padX));
        const float targetH = std::max(16.0f, std::ceil(static_cast<float>(lineCount) * fontSize * 1.25f + padY));
        return {targetW,targetH};
    }
    void FitSizeToText(EditorNode& node){
        if(node.type!=WidgetType::TextBlock&&node.type!=WidgetType::EditableTextBox)return;
        auto size=TextSize(node);
        SetWidgetSize(node,size.X,size.Y);
    }

    void CloseMenu() {
        if (menuOpen || subMenuKind != SubMenuKind::None) {
            menuOpen = false;
            subMenuKind = SubMenuKind::None;
            menuItems.clear();
            subMenuItems.clear();
            hudDirty = true;
        }
    }

    /** @brief New widget with default values. Extra properties keep the defaults of the class. */
    static EditorNode DefaultNode(WidgetType type) {
        EditorNode node;
        node.type = type;
        const auto* info = BPP::FindWidgetClass(WidgetTypeToMarker(type));
        node.size = info->DefaultSize;
        node.data.bAutoSize = false;
        switch (type) {
            case WidgetType::Border: node.padding = BPP::FMargin(6); node.color = {.075f, .10f, .14f, 1}; break;
            case WidgetType::Button: node.color = {0.22f, 0.48f, 0.78f, 1.0f}; break;
            case WidgetType::TextBlock: node.color = {0.95f, 0.95f, 0.97f, 1.0f}; node.text = "Text"; break;
            case WidgetType::Image: node.color = {0.32f, 0.56f, 0.44f, 1.0f}; break;
            case WidgetType::CheckBox: node.size = {32, 32}; node.color = {0.90f, 0.90f, 0.90f, 1.0f}; node.checked = true; break;
            case WidgetType::ComboBoxString: node.color = {0.22f, 0.24f, 0.28f, 1.0f}; node.comboOptions = {"Option 1", "Option 2"}; break;
            case WidgetType::EditableTextBox: node.color = {0.14f, 0.16f, 0.20f, 1.0f}; break;
            case WidgetType::Slider: node.color = {0.30f, 0.65f, 0.95f, 1.0f}; break;
            case WidgetType::ProgressBar: node.color = {0.20f, 0.68f, 0.42f, 1.0f}; node.percent = 0.65f; break;
            default: node.color = {0.18f, 0.21f, 0.27f, 0.85f}; break;
        }
        // Lists and menus start with visible examples instead of an empty box.
        if (info->FindProperty("Items")) SetProperty(node, "Items", BppValue(info->Name == "TreeView" ? "Parent/Child 1\nParent/Child 2" : "Item 1\nItem 2\nItem 3"));
        if (info->IsGeneric()) if (const auto* text = info->FindProperty("Text"); text && text->Get(*info->Create()).AsString().empty()) SetProperty(node, "Text", BppValue(info->Name));
        return node;
    }

    uint32_t CreateWidget(WidgetType type, uint32_t parentId, float designX, float designY, bool drop=false, const std::string& ref={}) {
        ComputeAllNodeRects();
        EditorNode node = DefaultNode(type);
        if(type==WidgetType::UserWidget){
            if(!CanEmbed(ref)){statusMessage="Cannot insert a missing or recursive widget";hudDirty=true;return 0;}
            SetProperty(node,"@class",BppValue(ref));
            node.name=UniqueName(ref,0);
            node.color={1,1,1,1};
            node.visibility=BPP::Visibility::SelfHitTestInvisible;
        }
        // Without a chosen parent the widget appears at the mouse.
        const bool atMouse=drop||!parentId;
        if(!parentId)parentId=DefaultParent();
        if(parentId&&!CanAppend(parentId)){statusMessage="Choose a panel that accepts children";hudDirty=true;return 0;}
        node.id = AllocateId();
        for(const auto& other:nodes)if(other.parentId==parentId)node.zOrder=std::max(node.zOrder,other.zOrder+1);
        if(!node.id)return 0;
        node.parentId = parentId;
        const FRect parentRect = (parentId != 0 && FindNode(parentId))
            ? FindNode(parentId)->designRect
            : FRect(0.0f, 0.0f, layoutSize.X, layoutSize.Y);

        if(parentId&&parentId==DocumentId()){
            node.pos={0,0};node.size={0,0};node.anchors={0,0,1,1};
        }else if (parentId != 0 && !atMouse) {
            node.pos = {16.0f, 16.0f};
            node.size.X = std::min(node.size.X, std::max(32.0f, parentRect.Width - 32.0f));
            node.size.Y = std::min(node.size.Y, std::max(24.0f, parentRect.Height - 32.0f));
        } else {
            node.pos.X = std::round(std::clamp(designX - parentRect.X, 0.0f, std::max(0.0f, parentRect.Width - node.size.X)));
            node.pos.Y = std::round(std::clamp(designY - parentRect.Y, 0.0f, std::max(0.0f, parentRect.Height - node.size.Y)));
        }

        if (drop && snapping && gridSize>0 && parentId!=DocumentId()) {
            node.pos.X=std::round(node.pos.X/gridSize)*gridSize;
            node.pos.Y=std::round(node.pos.Y/gridSize)*gridSize;
        }
        if(auto* p=FindNode(parentId);p&&p->type==WidgetType::WidgetSwitcher)
            p->activeIndex=int(std::count_if(nodes.begin(),nodes.end(),[&](auto& child){return child.parentId==parentId;}));
        nodes.push_back(std::move(node));
        Select(nodes.back().id,false);
        collapsed.erase(parentId);
        hudDirty = true;
        return selectedNodeId;
    }

    void AdjustSwitcherOnRemoval(uint32_t id) {
        if(auto* child=FindNode(id)){
            auto* p=FindNode(child->parentId);
            if(p&&p->type==WidgetType::WidgetSwitcher){
                int index=0,count=0;
                for(auto& sibling:nodes)if(sibling.parentId==p->id){
                    if(sibling.id==id)index=count;
                    ++count;
                }
                p->activeIndex=std::clamp(p->activeIndex-int(index<p->activeIndex),0,std::max(0,count-2));
            }
        }
    }
    void DeleteNodeRecursive(uint32_t id) {
        if(IsPageRoot(id)){DeleteWindow();return;}
        AdjustSwitcherOnRemoval(id);
        std::vector<uint32_t> toDelete{id};
        for (size_t i = 0; i < toDelete.size(); ++i) {
            for (const auto& n : nodes) {
                if (n.parentId == toDelete[i]) toDelete.push_back(n.id);
            }
        }
        nodes.erase(
            std::remove_if(nodes.begin(), nodes.end(), [&](const EditorNode& n) {
                return std::find(toDelete.begin(), toDelete.end(), n.id) != toDelete.end();
            }),
            nodes.end()
        );
        if (std::find(toDelete.begin(), toDelete.end(), selectedNodeId) != toDelete.end()) {
            Select(0,false);
        }
        CancelInlineEdit();
        hudDirty = true;
    }

    std::vector<uint32_t> HitTestNodesScreen(float sx, float sy) const {
        const FVector2D dp = ScreenToDesign(sx, sy);
        std::vector<uint32_t> hits;
        for (int i = static_cast<int>(nodes.size()) - 1; i >= 0; --i) {
            if (nodes[i].locked||nodes[i].hidden||!PreviewVisible(nodes[i]))continue;
            if(!previewHidden&&(nodes[i].visibility==BPP::Visibility::Hidden||
               nodes[i].visibility==BPP::Visibility::Collapsed))continue;
            if (nodes[i].designRect.Contains(dp)) {
                hits.push_back(nodes[i].id);
            }
        }
        return hits;
    }

    /** @brief Scroll complete tabs without changing the current selection. */
    void ScrollTabs(int delta){
        if(delta>0&&firstTab)--firstTab;
        if(delta<0&&moreTabs)++firstTab;
        revealTab=false;hudDirty=true;
    }
    void HandleMouseWheel(int delta) {
        auto [lastMouseX,lastMouseY]=GetMousePosition();
        if (delta == 0) return;
        if(picker.open){picker.scroll=std::max(0,picker.scroll+(delta>0?-3:3));hudDirty=true;return;}

        if(lastMouseY>=kCaptionHeight&&lastMouseY<kTitleBarHeight){
            ScrollTabs(delta);return;
        }
        if(lastMouseX<TreeWidth()&&lastMouseY>=kTitleBarHeight){
            if(lastMouseY<TreeTop()) paletteScroll=std::clamp(paletteScroll+(delta>0?-2:2),0,paletteMax);
            else treeScroll=std::clamp(treeScroll+(delta>0?-3:3),0,treeMax);hudDirty=true;return;
        }
        const float propW = GetPropertiesPanelWidth();
        if (propW > 0.0f && lastMouseX >= windowW-propW && lastMouseY >= static_cast<float>(kTitleBarHeight)) {
            const float step = (delta > 0) ? -32.0f : 32.0f;
            propScrollY = std::clamp(propScrollY + step, 0.0f, propMaxScrollY);
            hudDirty = true;
            return;
        }

        // Otherwise zoom canvas toward cursor
        const float factor = (delta > 0) ? 1.12f : (1.0f / 1.12f);
        ZoomAt(lastMouseX, lastMouseY, factor);
    }

    void HandleMiddleDown(int x, int y) {
        if (!GetWorkspaceRect().Contains({float(x),float(y)})) return;
        isPanning = true;
        panStartMouseX = static_cast<float>(x);
        panStartMouseY = static_cast<float>(y);
        panStartCamX = camPanX;
        panStartCamY = camPanY;
    }

    void HandleMiddleUp(int, int) {
        isPanning = false;
    }

    void HandleMouseMove(int x, int y) {
        if(splitter||paletteDrag>=0){
            palettePointer={float(x),float(y)};
            if(splitter==1) leftWidth=std::clamp(float(x),164.f,std::max(164.f,float(windowW)-GetPropertiesPanelWidth()-200));
            if(splitter==2){rightWidth=float(windowW)-x;rightWidth=GetPropertiesPanelWidth();}
            if(splitter==3){paletteHeight=float(y)-kTitleBarHeight;paletteHeight=TreeTop()-kTitleBarHeight;}
            hudDirty=true;
            return;
        }
        if(branchId){
            branchPointer={float(x),float(y)};
            if(std::abs(x-branchStart.X)>=4||std::abs(y-branchStart.Y)>=4)branchMoving=true;
            hudDirty=true;return;
        }
        const float fx = static_cast<float>(x);
        const float fy = static_cast<float>(y);


        const bool help=SizeButton().Contains({fx,fy});
        if(help!=sizeHelp){sizeHelp=help;hudDirty=true;}
        // Close context menu if cursor moves > 30px away from all menu edges
        if (menuOpen) {
            float dist = DistanceToRect(menuRect, fx, fy);
            if (subMenuKind != SubMenuKind::None) {
                dist = std::min(dist, DistanceToRect(subMenuRect, fx, fy));
            }
            if (dist > kMenuCloseDistancePx) {
                CloseMenu();
            }
        }

        // Middle-mouse panning uses the current preview bounds.
        if (isPanning) {
            const float dxDesign = (fx - panStartMouseX) / camZoom;
            const float dyDesign = (fy - panStartMouseY) / camZoom;
            camPanX = panStartCamX - dxDesign;
            camPanY = panStartCamY - dyDesign;
            ClampCamera();
            hudDirty = true;
            return;
        }

        if (scrub) UpdateScrub(fx);
        else if (resizing != Grip::None) UpdateResize(fx, fy);
        else if (isDragging) UpdateDrag(fx, fy);
        else if (marqueePossible) UpdateMarquee(fx, fy);
    }

    void HandleLeftUp(int x, int y) {
        if(splitter||paletteDrag>=0){
            const int type=paletteDrag;
            const auto ref=std::move(dragClass);
            paletteDrag=-1;
            splitter=0;
            if(GController.EnginePtr && GetCapture()==GController.EnginePtr->window) ReleaseCapture();
            hudDirty=true;
            const FVector2D point{float(x),float(y)};
            if(type<0){if(writeCode)RememberFile(filePath);return;}
            if(GetWorkspaceRect().Contains(point)){
                ComputeAllNodeRects();
                uint32_t parent=0;
                for(auto id:HitTestNodesScreen(point.X,point.Y)) if(CanAppend(id)){parent=id;break;}
                const auto p=ScreenToDesign(point.X,point.Y);
                CreateWidget(WidgetType(type),parent,p.X,p.Y,true,ref);
            }else for(const auto& [id,rect]:treeRows) if(rect.Contains(point)){
                CreateWidget(WidgetType(type),id==1?0:id,0,0,false,ref);
                break;
            }
            Track();
            return;
        }
        if(branchId){FinishBranch(float(x),float(y));return;}
        FinishMarquee();
        EndGesture();
    }

    bool SaveToFile(const std::string& path) {
        CommitInlineEdit();
        if (BPP::IsProjectHud(path) && !SyncProjectPages()) return false;
        EnsureWidgetIds();
        const auto document = Document();
        std::error_code error;
        // Keep the previous version, so a save can always be taken back.
        if (std::filesystem::exists(std::filesystem::u8path(path), error)) {
            std::filesystem::create_directories("build/Backup", error);
            for (const auto& file : {path, BPP::HudNamesPath(path)})
                BPP::CopyFileOver(std::filesystem::u8path(file), std::filesystem::path("build/Backup") / std::filesystem::u8path(file).filename());
        }
        if (BPP::IsProjectHud(path)) {
            try { ScriptFiles::UpdateHudBindings(document); }
            catch(const std::exception& error){statusMessage=error.what();LOG_ERR(statusMessage);hudDirty=true;return false;}
        }
        const bool ok = BPP::SaveHudDocument(path, document);
        statusMessage = ok ? "Saved " + std::filesystem::u8path(path).filename().u8string() + " and " + std::filesystem::u8path(BPP::HudNamesPath(path)).filename().u8string() : "Save ERR";
        if (ok) {
            if (writeCode && !FProject::Get().IsOpen()) WriteClassFiles();
            savedNodes = nodes;
            savedPages = pages;
            RememberClasses();
            for (unsigned i = 0; i < pages.size(); ++i) for (const auto& name : MissingWidgets(i)) {
                LOG_ERR("HUD: class " + pages[i].ClassName + " needs a widget named " + name);
                statusMessage = pages[i].ClassName + " needs a widget named " + name;
            }
        }
        if (ok) LOG_OUT("Saved HUD to " + path, true);
        else LOG_ERR("Failed to save HUD to " + path);
        hudDirty = true;
        return ok;
    }

    bool LoadFromFile(const std::string& path) {
        BPP::FHudDocument document;
        if (BPP::LoadHudDocument(path, document) != BPP::HResult::SUCES || document.Records.empty()) {
            return false;
        }
        // Older files have ID ranges instead of classes.
        const bool upgraded = document.Classes.empty();
        LegacyHud::Upgrade(document);
        BPP::LoadHudNames(path, document);
        const auto& records = document.Records;
        nodes.clear();past.clear();future.clear();page=0;
        pages = document.Classes;
        nextNodeId = 2;
        selection.clear();selectedNodeId=0;collapsed.clear();treeScroll=0;
        CancelInlineEdit();

        // ID 1 belongs to the screen that contains the pages while they are edited.
        std::unordered_set<uint32_t> used{0, 1};
        for (const auto& rec : records) nextNodeId = std::max(nextNodeId, rec.WidgetId < UINT32_MAX ? rec.WidgetId + 1 : rec.WidgetId);
        Keymapfinder<uint32_t, uint32_t> savedToEditorId;
        for (const auto& rec : records) {
            if (!BPP::FindWidgetClass(rec.TypeMarker)) continue;

            EditorNode n = FromRecord(rec);
            if (!used.insert(n.id).second) {
                n.id = AllocateId();
                used.insert(n.id);
                for (auto& entry : pages) if (entry.RootId == rec.WidgetId && !rec.ParentId) entry.RootId = n.id;
            }
            if (rec.ParentId == 0) {
                n.parentId = 0;
            } else if (uint32_t* mappedParent = savedToEditorId.Find(rec.ParentId)) {
                n.parentId = *mappedParent;
            } else {
                n.parentId = 0;
            }
            savedToEditorId.Insert(rec.WidgetId, n.id);
            nodes.push_back(std::move(n));
        }

        savedNodes = nodes;
        savedPages = pages;
        RememberClasses();

        // Recompute all rectangles before fitting the camera.
        ComputeAllNodeRects();
        ZoomToFit();
        baseline=Current();
        statusMessage = upgraded ? "Old file converted: " + std::to_string(pages.size()) + " classes. Save to keep them" : "Loaded";
        hudDirty = true;
        return true;
    }

    void CleanupBeforeExit() {
        CancelInlineEdit();
        CloseMenu();
        EndGesture();
        isPanning = false;
        FUiHitTreeBuilder::ClearPublishedTree();
    }
};

EditorState GEditor;

void HudEditorController::OnCloseEditor() {
    if (!GEditor.ConfirmDiscard()) return;
    GEditor.CleanupBeforeExit();
    if (EnginePtr) {
        // Signal the main loop to release graphics and window resources.
        EnginePtr->flags.Set(Event::WindowClose);
    } else {
        RequestExit();
    }
}

void HudEditorController::OnSaveEditor() {
    GEditor.SaveToFile(GEditor.filePath);
}

#include "Preview.inl"

// ============================================================================
// HUD builder and input hit tree
// ============================================================================

struct HudBuilder {
    BPP::HudDraw hud;
    BPP::CanvasPanel* root = nullptr;
    FUiHitTreeBuilder hitTree;
    int16_t currentPanelIdx = -1;

    HudBuilder(uint32_t w, uint32_t h) {
        NewLayer();
        hitTree.Reset(w, h);
    }

    /** @brief Following widgets are drawn above everything added so far, whatever their order. */
    void NewLayer() {
        auto r = std::make_unique<BPP::CanvasPanel>();
        r->SetOwnsChildren(false);
        root = r.get();
        hud.rootWidgets.push_back(root);
        hud.allWidgets.push_back(std::move(r));
    }

    int16_t BeginHitPanel(const FRect& r, uint32_t zOrder, int16_t parentIdx = -1) {
        return hitTree.AddPanel(
            parentIdx,
            static_cast<int16_t>(std::round(r.X)),
            static_cast<int16_t>(std::round(r.Y)),
            static_cast<int16_t>(std::round(r.X + r.Width)),
            static_cast<int16_t>(std::round(r.Y + r.Height)),
            zOrder
        );
    }

    template<typename T>
    T* Add(const FRect& rect, int32_t zOrder) {
        auto w = std::make_unique<T>();
        T* ptr = w.get();
        if (BPP::CanvasPanelSlot* slot = root->AddChildToCanvas(ptr)) {
            slot->SetAnchors(BPP::FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
            slot->SetPosition(FVector2D(rect.X, rect.Y));
            slot->SetSize(FVector2D(rect.Width, rect.Height));
            slot->SetZOrder(zOrder);
        }
        hud.allWidgets.push_back(std::move(w));
        return ptr;
    }

    /**
     * @brief Add an invisible right-click target to the hit tree.
     * @param r Screen bounds of the target.
     */
    void InvisibleRightClickButton(const FRect& r, int32_t z, int16_t panelIdx,std::function<void()> custom={}) {
        if (r.Width <= 0.0f || r.Height <= 0.0f) return;
        auto* btn = Add<BPP::Button>(r, z);
        btn->RenderOpacity = 0.0f; // Input only.
        btn->BackgroundColor = {0.0f, 0.0f, 0.0f, 0.0f};
        hitTree.AddWidget(
            panelIdx,
            static_cast<int16_t>(std::round(r.X)),
            static_cast<int16_t>(std::round(r.Y)),
            static_cast<int16_t>(std::round(r.X + r.Width)),
            static_cast<int16_t>(std::round(r.Y + r.Height)),
            static_cast<uint32_t>(std::max(0, z + 100)),
            EUiHitFlags::RightClick,
            btn,
            [custom](uint32_t evType, uint32_t button, int32_t x, int32_t y) -> bool {
                if (evType == MouseDOWN && button == 2) {
                    if(custom){custom();return true;}
                    GEditor.OpenContextMenu(static_cast<float>(x), static_cast<float>(y));
                    return true;
                }
                return false;
            }
        );
    }

    void RectFill(const FRect& r, const BPP::FLinearColor& col, int32_t z) {
        if (r.Width <= 0.0f || r.Height <= 0.0f) return;
        auto* img = Add<BPP::Image>(r, z);
        img->Brush.TintColor = col;
        img->ColorAndOpacity = {1.0f, 1.0f, 1.0f, 1.0f};
    }

    void RectOutline(const FRect& r, float t, const BPP::FLinearColor& col, int32_t z) {
        if (t <= 0.0f || r.Width <= 0.0f || r.Height <= 0.0f) return;
        RectFill(FRect(r.X, r.Y, r.Width, t), col, z);
        RectFill(FRect(r.X, r.Y + r.Height - t, r.Width, t), col, z);
        RectFill(FRect(r.X, r.Y, t, r.Height), col, z);
        RectFill(FRect(r.X + r.Width - t, r.Y, t, r.Height), col, z);
    }

    void Label(const FRect& r, const std::string& text, float size,
               const BPP::FLinearColor& col, int32_t z) {
        if (text.empty()) return;
        auto* tb = Add<BPP::TextBlock>(r, z);
        tb->SetText(text);
        tb->Font.Size = size;
        tb->ColorAndOpacity = col;
    }

    void UiButton(const FRect& r, const std::string& text, const BPP::FLinearColor& bg,
                  int32_t z, std::function<void()> onClick, float fontSize = 12.0f,
                  bool centered = false, const BPP::FLinearColor* borderCol = nullptr) {
        auto* btn = Add<BPP::Button>(r, z);
        btn->BackgroundColor = bg;
        if (borderCol) {
            RectOutline(r, 1.0f, *borderCol, z + 1);
        }
        if (!text.empty()) {
            const float padY = std::max(1.0f, (r.Height - fontSize) * 0.30f);
            float padX = 6.0f;
            if (centered) {
                const float approxW = static_cast<float>(text.size()) * fontSize * 0.52f;
                padX = std::max(2.0f, (r.Width - approxW) * 0.5f);
            }
            Label(FRect(r.X + padX, r.Y + padY, std::max(1.0f, r.Width - padX - 2.0f), r.Height),
                  text, fontSize, UiCol(236, 240, 248), z + 1);
        }
        if (onClick) {
            hitTree.AddWidget(
                currentPanelIdx,
                static_cast<int16_t>(std::round(r.X)),
                static_cast<int16_t>(std::round(r.Y)),
                static_cast<int16_t>(std::round(r.X + r.Width)),
                static_cast<int16_t>(std::round(r.Y + r.Height)),
                static_cast<uint32_t>(std::max(0, z + 100)),
                EUiHitFlags::LeftClick,
                btn,
                [fn = std::move(onClick)](uint32_t evType, uint32_t button, int32_t, int32_t) -> bool {
                    if (evType == MouseDOWN && button == 1) {
                        fn();
                        GEditor.Track();
                        return true;
                    }
                    return false;
                }
            );
        }
    }
};

#include "Inspector.inl"
#include "Overlays.inl"
#include "Sidebars.inl"

BPP::HudDraw BuildEditorHud() {
    GEditor.ClampCamera();
    GEditor.ComputeAllNodeRects();

    HudBuilder b(GEditor.windowW, GEditor.windowH);

    const float w = static_cast<float>(GEditor.windowW);
    const float h = static_cast<float>(GEditor.windowH);
    const FRect ws = GEditor.GetWorkspaceRect();

    // 1. Outer editor workspace background (deep dark slate)
    b.RectFill(FRect(0.0f, static_cast<float>(kTitleBarHeight), w,
                     std::max(1.0f, h - static_cast<float>(kTitleBarHeight))),
               UiCol(15, 17, 22), -20);

    // Design viewport frame.
    const FRect designFrame = GEditor.DesignToScreenRect(FRect(0.0f, 0.0f, GEditor.FrameSize().X, GEditor.FrameSize().Y));
    b.RectFill(designFrame, BPP::FLinearColor{0.012f,0.016f,0.023f,1.f}, -10);
    b.RectOutline(designFrame, 2.0f, UiCol(66, 76, 96), -9);

    // Canvas and right-click targets.
    const int16_t workspacePanelIdx = b.BeginHitPanel(ws, 10);
    b.InvisibleRightClickButton(ws, 1, workspacePanelIdx);
    for (const auto& node : GEditor.nodes) {
        if(!GEditor.PreviewVisible(node))continue;
        b.InvisibleRightClickButton(GEditor.DesignToScreenRect(node.designRect), 12 + std::clamp(node.zOrder, -100, 100), workspacePanelIdx);
    }
    b.NewLayer();
    BuildLivePage(b);
    b.NewLayer();
    BuildCanvasOverlay(b);

    BuildSidebars(b,w,h);
    BuildSizeControls(b,ws);

    // 5. Title bar + Save button + Close button (always on top, synced with ibox)
    b.currentPanelIdx = b.BeginHitPanel(FRect(0.0f, 0.0f, w, static_cast<float>(kTitleBarHeight)), 500);
    b.RectFill(FRect(0.0f, 0.0f, w, static_cast<float>(kTitleBarHeight)),
               UiCol(22, 25, 32), 400);
    b.RectFill(FRect(0.0f, static_cast<float>(kTitleBarHeight) - 1.0f, w, 1.0f),
               UiCol(52, 58, 72), 401);

    const auto pages=GEditor.Pages();
    const unsigned activePage=GEditor.page;
    auto& first=GEditor.firstTab;
    first=std::min(first,unsigned(std::max<size_t>(pages.size(),1)-1));
    const bool project=FProject::Get().IsOpen();
    float right=w-(project?56.f:81.f);
    auto width=[&](unsigned index){
        EditorNode label;label.type=WidgetType::TextBlock;label.fontSize=11.f;
        label.text=GEditor.Title(pages[index]);
        return std::min(right-6.f,EditorState::TextSize(label).X+6.f);
    };
    if(GEditor.revealTab){
        unsigned index=unsigned(std::find(pages.begin(),pages.end(),activePage)-pages.begin());
        if(index<pages.size()){
            first=std::min(first,index);
            float space=right-6.f-width(index);
            while(index>first&&space>=width(index-1)+2.f){space-=width(--index)+2.f;}
            first=index;
        }
        GEditor.revealTab=false;
    }
    float x=6;
    GEditor.moreTabs=false;
    for(unsigned i=first;i<pages.size();++i){
        float size=width(i);
        if(x+size>right){GEditor.moreTabs=true;break;}
        auto page=pages[i];
        b.UiButton(FRect(x,37,size,20),GEditor.Title(page),
            page==activePage?UiCol(32,112,119):UiCol(42,49,62),404,
            [page]{GEditor.SwitchPage(page);},11.f);
        if(!project)b.InvisibleRightClickButton({x,37,size,20},406,b.currentPanelIdx,[page]{
            GEditor.SwitchPage(page);GEditor.namingPage=page;
            GEditor.StartInlineEdit("renameTab",GEditor.Title(page),false);
        });
        x+=size+2;
    }
    b.UiButton({right+2,37,22,20},"<",UiCol(42,49,62),404,[]{GEditor.ScrollTabs(120);},11,true);
    b.UiButton({right+27,37,22,20},">",UiCol(42,49,62),404,[]{GEditor.ScrollTabs(-120);},11,true);
    if(!project)b.UiButton({right+52,37,22,20},"-",!GEditor.page?UiCol(42,49,62):UiCol(133,57,62),404,[]{GEditor.DeleteWindow();},13,true);
    if(GEditor.activeEditKey=="renameTab"){
        b.RectFill({0,36,right,23},UiCol(26,60,78),408);
        b.Label({10,39,right-12,19},std::string("Rename: ")+GEditor.EditDisplay(60)+"    [Enter / Esc]",12,UiCol(235,240,245),409);
    }
    const int zoomPct = static_cast<int>(std::round(GEditor.camZoom * 100.0f));
    std::string titleText = std::filesystem::u8path(GEditor.filePath).filename().u8string() + (GEditor.IsModified() ? " *" : "") + "   " + std::to_string(zoomPct) + "%";
    if (!GEditor.statusMessage.empty()) titleText += "   " + GEditor.statusMessage;
    const float saveX = std::max(0.0f, w - static_cast<float>(kCloseButtonWidth + kSaveButtonWidth + 10));
    const float titleWidth = std::max(1.0f, ToolbarLeft(w) - 16.0f);
    b.Label(FRect(12.0f, 9.0f, titleWidth, 20.0f),
            Inspector::Fit(titleText, titleWidth, 13.0f), 13.0f, UiCol(228, 234, 244), 401);

    BuildToolbar(b, w);

    // Dispatch the reflected save action.
    b.UiButton(FRect(saveX, 6.0f, static_cast<float>(kSaveButtonWidth), 24.0f),
               "Save", UiCol(38, 128, 78), 402, [] {
                   if (BppClass* cls = BppClassRegistry::Get().FindClass("HudEditorController")) {
                       if (BppFunction* fn = cls->FindFunction("OnSaveEditor")) {
                           fn->Invoke(&GController);
                       }
                   }
               }, 12.5f, true);

    // Bind the close button to the controller.

    const float closeX = std::max(0.0f, w - static_cast<float>(kCloseButtonWidth));
    const FRect closeRect(closeX, 0.0f, static_cast<float>(kCloseButtonWidth), static_cast<float>(kCaptionHeight));
    auto* closeBtn = b.Add<BPP::Button>(closeRect, 402);
    closeBtn->BackgroundColor = UiCol(192, 46, 54);
    closeBtn->OnClicked.AddDynamic(&GController, &HudEditorController::OnCloseEditor);
    b.Label(FRect(closeX + 18.0f, 7.0f, 16.0f, 20.0f),
            "X", 17.0f, UiCol(248, 248, 252), 403);
    b.hitTree.AddWidget(
        b.currentPanelIdx,
        static_cast<int16_t>(std::round(closeRect.X)),
        static_cast<int16_t>(std::round(closeRect.Y)),
        static_cast<int16_t>(std::round(closeRect.X + closeRect.Width)),
        static_cast<int16_t>(std::round(closeRect.Y + closeRect.Height)),
        510,
        EUiHitFlags::LeftClick,
        closeBtn,
        [closeBtn](uint32_t evType, uint32_t button, int32_t, int32_t) -> bool {
            if (evType == MouseDOWN && button == 1) {
                closeBtn->OnClicked.Broadcast();
                return true;
            }
            return false;
        }
    );
    b.currentPanelIdx = -1;

    // 6. Right-click Context Menu (+ Add / Add Children submenus)
    BuildContextMenu(b);
    BuildPicker(b);

    // Publish the hit tree for the input dispatcher.
    b.hitTree.Commit();

    return std::move(b.hud);
}

void RegisterTitleBarHitBoxes(uint32_t width) {
    // Reserve native caption dragging for the title strip.
    // Save and close are ordinary widgets.
    const int16_t captionRight = static_cast<int16_t>(std::max(0.0f, ToolbarLeft(static_cast<float>(width))));

    Rect titleBarRect{
        {0, 0},
        {0, 0},
        {captionRight, 0},
        {0, kCaptionHeight}
    };
    ibox(&titleBarRect, kHitCaption);
}

void RunRenderLoop(BppEngine& engine, BPP::HudDraw& hud) {
    // Listen for close and resize events.
    engine.flags.Bind(Event::WindowClose);
    engine.flags.Bind(Event::WindowSize);
    engine.flags.Bind(Event::WindowExitResize);

    // While the preview runs, all input belongs to the previewed widgets.
    std::unique_ptr<PreviewSession> preview;
    FInputComponent input;
    // The hit tree handles right-clicks before canvas input.
    input.BindMouseButton(EKeys::LeftMouseButton, IE_Pressed, [&](int32_t x, int32_t y) {
        if (preview) preview->Input().OnMouseDown({float(x), float(y)});
        else GEditor.HandleLeftDown(x, y);
    });
    input.BindMouseButton(EKeys::LeftMouseButton, IE_Released, [&](int32_t x, int32_t y) {
        if (preview) preview->Input().OnMouseUp({float(x), float(y)});
        else GEditor.HandleLeftUp(x, y);
    });
    input.BindMouseButton(EKeys::MiddleMouseButton, IE_Pressed, [&](int32_t x, int32_t y) { if (!preview) GEditor.HandleMiddleDown(x, y); });
    input.BindMouseButton(EKeys::MiddleMouseButton, IE_Released, [&](int32_t x, int32_t y) { GEditor.HandleMiddleUp(x, y); });
    input.BindMouseButton(EKeys::RightMouseButton, IE_Pressed, [&](int32_t, int32_t) { if (!preview && GEditor.picker.open) GEditor.ClosePicker(); });
    input.BindMouseMove([&](int x, int y) {
        if (preview) preview->Input().OnMouseMove({float(x), float(y)});
        else GEditor.HandleMouseMove(x, y);
    });
    input.BindMouseWheel([&](int32_t delta) {
        const auto [x, y] = GetMousePosition();
        if (preview) preview->Input().OnMouseWheel({float(x), float(y)}, float(delta) / 120.0f);
        else GEditor.HandleMouseWheel(delta);
    });
    BPP::Slate::FKeyboardPump keyboard;
    keyboard.OnCharacter = [](uint32_t c) { return GEditor.HandleCharacter(c); };
    keyboard.OnKey = [](const BPP::FKeyEvent& event) { GEditor.HandleKey(event); };
    auto nextLibraryCheck = std::chrono::steady_clock::now();

    uint32_t frame = 0;
    std::vector<VkFence> imageFences;

    while (engine.flags != Event::WindowClose && !windowshuldclose) {
        NwxPollEvents();
        if(!preview && !GEditor.InGesture() && !GEditor.branchId && FProject::Get().IsOpen()){
            const auto request=reinterpret_cast<uintptr_t>(RemovePropW(engine.window,L"BPP.RequestHudPage"));
            if(request && BPP::IsProjectHud(GEditor.filePath) && GEditor.SyncProjectPages() && request<=GEditor.pages.size())
                GEditor.SwitchPage(unsigned(request-1));
        }

        if (minimalized) {
            Sleep(10);
            continue;
        }

        if (engine.flags == Event::WindowSize || engine.flags == Event::WindowExitResize) {
            uint32_t width = 0, height = 0;
            GetWindowSize(engine.window, &width, &height);
            if (width == 0 || height == 0) {
                Sleep(10);
                continue;
            }
            vkDeviceWaitIdle(engine.device);
            engine.recswapchain();

            GEditor.windowW = engine.swapChainExtent.width;
            GEditor.windowH = engine.swapChainExtent.height;
            iboxClear();
            if (!preview) RegisterTitleBarHitBoxes(GEditor.windowW);
            else preview->Input().Invalidate();
            GEditor.CloseMenu();
            GEditor.ClampCamera();
            GEditor.hudDirty = true;

            engine.flags.Clear(Event::WindowSize);
            engine.flags.Clear(Event::WindowExitResize);
            continue;
        }

        if(GEditor.branchId&&GetCapture()!=engine.window)GEditor.CancelBranch();
        if(GEditor.InGesture()&&GetCapture()!=engine.window)GEditor.HandleLeftUp(0,0);
        if (!preview) keyboard.Poll([] { return !GEditor.activeEditKey.empty(); });
        if (const auto now = std::chrono::steady_clock::now(); now >= nextLibraryCheck) {
            nextLibraryCheck = now + std::chrono::seconds(1);
            if (GFunctions.Refresh()) GEditor.hudDirty = true;
            // A PNG in Engine/assets/icons was added or replaced.
            static uint64_t icons = BPP::Slate::FIconAtlas::Get().Refresh();
            if (const auto now = BPP::Slate::FIconAtlas::Get().Refresh(); now != icons) { icons = now; GEditor.hudDirty = true; }
        }
        if (GEditor.previewRequested) {
            GEditor.previewRequested = false;
            GEditor.CommitInlineEdit();
            GEditor.CloseMenu();
            GEditor.Track();
            preview = std::make_unique<PreviewSession>(GEditor, engine.window);
            FUiHitTreeBuilder::ClearPublishedTree();
            iboxClear();
        }
        if (preview) {
            const bool changed = preview->Tick();
            if (preview->IsFinished()) {
                preview.reset();
                RegisterTitleBarHitBoxes(GEditor.windowW);
                GEditor.hudDirty = true;
            } else if (changed) engine.updateHud(preview->Draw());
        }
        if (!preview && GEditor.hudDirty) {
            GEditor.Track();
            // Building may ask for another pass, for example after a scroll limit changed.
            GEditor.hudDirty = false;
            hud = BuildEditorHud();
            engine.updateHud(hud);
        }

        vkWaitForFences(engine.device, 1, &engine.inFlightFences[frame], VK_TRUE, UINT64_MAX);

        uint32_t imageIndex = 0;
        const VkResult acquired = vkAcquireNextImageKHR(
            engine.device,
            engine.swapChain,
            UINT64_MAX,
            engine.imageAvailableSemaphores[frame],
            VK_NULL_HANDLE,
            &imageIndex
        );

        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            engine.flags.Set(Event::WindowSize);
            continue;
        }
        if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
            LOG_ERR("HudEditor: vkAcquireNextImageKHR failed");
            break;
        }

        // The commands of this image may still belong to an earlier frame.
        imageFences.resize(engine.swapChainImages.size(), VK_NULL_HANDLE);
        if (imageFences[imageIndex] != VK_NULL_HANDLE) vkWaitForFences(engine.device, 1, &imageFences[imageIndex], VK_TRUE, UINT64_MAX);
        imageFences[imageIndex] = engine.inFlightFences[frame];
        vkResetFences(engine.device, 1, &engine.inFlightFences[frame]);

        VkCommandBuffer gfxCmd = engine.commandBuffers[imageIndex];
        vkResetCommandBuffer(gfxCmd, 0);
        engine.recordCommandBuffer(gfxCmd, imageIndex, frame);

        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &engine.imageAvailableSemaphores[frame];
        submit.pWaitDstStageMask = &waitStage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &gfxCmd;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &engine.renderFinishedSemaphores[imageIndex];

        if (vkQueueSubmit(engine.graphicsQueue, 1, &submit, engine.inFlightFences[frame]) != VK_SUCCESS) {
            LOG_ERR("HudEditor: vkQueueSubmit failed");
            break;
        }

        VkPresentInfoKHR present{};
        present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &engine.renderFinishedSemaphores[imageIndex];
        present.swapchainCount = 1;
        present.pSwapchains = &engine.swapChain;
        present.pImageIndices = &imageIndex;

        const VkResult presented = vkQueuePresentKHR(engine.presentQueue, &present);
        if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
            engine.flags.Set(Event::WindowSize);
        } else if (presented != VK_SUCCESS) {
            LOG_ERR("HudEditor: vkQueuePresentKHR failed");
            break;
        }

        frame = (frame + 1) % kFramesInFlight;
    }

    vkDeviceWaitIdle(engine.device);
}

} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // hudeditor.exe [game.bppproject] [page.hud]. Pages of a game are kept in Content/UI of its project.
    std::string startFile, requestedClass;
    int argumentCount = 0;
    if (auto** arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount)) {
        std::error_code ignored;
        for (int i = 1; i < argumentCount; ++i) {
            if (std::wstring(arguments[i]) == L"--class" && i+1<argumentCount) {
                requestedClass=std::filesystem::path(arguments[++i]).u8string();
                continue;
            }
            const auto file = std::filesystem::absolute(arguments[i], ignored);
            if (std::string error; file.extension() != FProject::Extension) startFile = file.u8string();
            else if (!FProject::Get().Open(file.u8string(), error)) MessageBoxW(nullptr, std::filesystem::u8path(error).c_str(), L"BPP HUD Editor", MB_ICONWARNING);
        }
        LocalFree(arguments);
    }
    if (startFile.empty() && FProject::Get().IsOpen()) {
        startFile=FProject::Get().Content("UI/ProjectHUD.hud");
    } else if (startFile.empty()) startFile = kDefaultHudSavePath;
    wchar_t exePath[32768]{};
    if(GetModuleFileNameW(nullptr,exePath,32768)) { std::error_code ec; std::filesystem::current_path(std::filesystem::path(exePath).parent_path(),ec); }
    Nwxinit();
    LOG_INITLOGGER("hudeditorlogs.txt");
    LOG_OUT("HudEditor initialized", true);

    BppEngine engine{};
    engine.aaMode = EAntiAliasingMode::MSAA; // Smooth editor edges.
    engine.objectscount = 0;
    GController.EnginePtr = &engine;
    BPP::FHudReflection::BindInstance("HudEditorController", &GController);
    // The game code is not part of this program, so its functions are listed but never resolved.
    BPP::FHudReflection::SetReportMissing(false);
    GFunctions.Refresh();

    engine.window = NwxCreateWindow(kInitialWidth, kInitialHeight, L"BPP HUD Editor");
    if (!engine.window) {
        LOG_ERR("HudEditor: NwxCreateWindow failed");
        NwxDestroy();
        return 1;
    }

    // Minimum editor dimensions.
    NwxSetMinWindowSize(kMinWindowWidth, kMinWindowHeight);

    // Keep caption dragging separate from the close button.
    RegisterTitleBarHitBoxes(kInitialWidth);

    // The editor draws widgets only.
    std::vector<Object> objects;
    GEditor.windowW = kInitialWidth;
    GEditor.windowH = kInitialHeight;
    GEditor.ClampCamera();

    // Restore the previous layout.
    GEditor.writeCode = true;
    GEditor.LoadRecentFiles();
    if (startFile.empty() || !GEditor.Open(EditorState::ProjectPath(std::filesystem::u8path(startFile)))) {
        if(FProject::Get().IsOpen()) {
            MessageBoxW(engine.window,L"Open or create a HUD in Content Browser.",L"BPP HUD Editor",MB_ICONWARNING);
            NwxDestroyWindow(engine.window);
            NwxDestroy();
            return 1;
        }
        GEditor.NewDocument();
        if (!FProject::Get().IsOpen() && !std::filesystem::exists(kDefaultHudSavePath)) GEditor.filePath = kDefaultHudSavePath;
    }

    if(BPP::IsProjectHud(startFile)){
        const auto title=L"BPP HUD Editor - "+std::filesystem::u8path(BPP::ProjectHudFile()).wstring();
        SetWindowTextW(engine.window,title.c_str());
    }
    if(!requestedClass.empty()){
        const auto target=GEditor.FindPage(requestedClass);
        if(target!=UINT32_MAX) GEditor.SwitchPage(target);
        else GEditor.statusMessage="Unknown HUD class: "+requestedClass;
    }
    BPP::HudDraw hud = BuildEditorHud();
    GEditor.hudDirty = false;

    try {
        engine.initEngine(objects, hud);
        RunRenderLoop(engine, hud);
        GEditor.CleanupBeforeExit();
        BPP::FHudReflection::UnbindInstance("HudEditorController");
        engine.cleanup(); // Also destroys the native window.
    } catch (const std::exception& e) {
        LOG_ERR("HudEditor error: %s", e.what());
        GEditor.CleanupBeforeExit();
        BPP::FHudReflection::UnbindInstance("HudEditorController");
        NwxDestroyWindow(engine.window);
        NwxDestroy();
        return 1;
    }

    NwxDestroy();
    return 0;
}
