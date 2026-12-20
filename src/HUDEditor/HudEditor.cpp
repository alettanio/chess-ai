// ============================================================================
// hudeditor.cpp
// Console HUD editor. Builds widget hierarchies and saves them in the
// binary HUD format v1500 read by BPP::ChekV1500() inside Engine.dll.
// Also verifies saved files by loading them back through Engine.dll.
// ============================================================================

#ifdef BPP_HUDEDITOR_WITH_ENGINE
#include "Engine/Hud/hud.hpp" // Optional Engine.dll verification.
#endif

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#ifdef _WIN32
#include <conio.h> // _getch (Windows console input)
#endif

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

    void Str(const std::string& s) { // u16 length prefix + raw bytes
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

// ============================================================================
// EDITOR DATA MODEL
// ============================================================================

// Type markers matching ChekV1500()
enum WidgetType : uint8_t {
    T_CanvasPanel = 1, T_HorizontalBox = 2, T_GridPanel = 3, T_ScrollBox = 4,
    T_Button = 5, T_TextBlock = 6, T_Image = 7, T_CheckBox = 8,
    T_ComboBox = 9, T_EditableTextBox = 10, T_Slider = 11, T_ProgressBar = 12
};

struct WidgetNode {
    uint32_t id = 0;
    uint32_t parentId = 0;
    uint8_t type = 0;

    // ---- Base widget properties ----
    uint8_t visibility = 0;              // BPP::Visibility
    float opacity = 1.0f;
    bool enabled = true;
    float translation[2] = {0, 0};
    float scale[2] = {1, 1};
    float angle = 0.0f;

    // ---- Type payloads ----
    // ScrollBox
    uint8_t orientation = 0;
    float scrollOffset = 0.0f;
    // Button
    float colorAndOpacity[4] = {1, 1, 1, 1};
    float backgroundColor[4] = {1, 1, 1, 1};
    uint8_t clickMethod = 0;
    // TextBlock
    std::string text;
    float fontSize = 12.0f;
    // Image
    std::string resourceName;
    float imageSize[2] = {32, 32};
    // CheckBox
    uint8_t checkedState = 0;
    // ComboBoxString
    std::vector<std::string> options;
    int32_t selectedIndex = -1;
    // EditableTextBox
    std::string hintText;
    bool readOnly = false;
    bool password = false;
    // Slider
    float minValue = 0.0f, maxValue = 1.0f, value = 0.0f, stepSize = 0.01f;
    // ProgressBar
    float percent = 0.0f;
    bool marquee = false;

    // ---- Slot data (interpretation depends on the PARENT type) ----
    // CanvasPanelSlot
    float offsets[4] = {0, 0, 0, 0};
    float anchorMin[2] = {0, 0};
    float anchorMax[2] = {0, 0};
    float alignment[2] = {0, 0};
    bool autoSize = false;
    int32_t zOrder = 0;
    // GridSlot
    int32_t row = 0, col = 0, rowSpan = 1, colSpan = 1;
    // HorizontalBoxSlot / ScrollBoxSlot
    float padding[4] = {0, 0, 0, 0};
    uint8_t hAlign = 0, vAlign = 0;
    uint8_t sizeRule = 0;
    float sizeValue = 1.0f;
};

static std::vector<WidgetNode> g_nodes;
static uint32_t g_nextId = 1;

// ============================================================================
// INPUT HELPERS (Windows console)
// ============================================================================

static std::string AskStr(const std::string& prompt, const std::string& def = "") {
    std::cout << prompt;
    if (!def.empty()) std::cout << " [" << def << "]";
    std::cout << ": ";
    std::string line;
    std::getline(std::cin, line);
    return line.empty() ? def : line;
}

static int AskInt(const std::string& prompt, int def) {
    std::string s = AskStr(prompt, std::to_string(def));
    try { return std::stoi(s); } catch (...) { return def; }
}

static float AskFloat(const std::string& prompt, float def) {
    std::string s = AskStr(prompt, std::to_string(def));
    try { return std::stof(s); } catch (...) { return def; }
}

static bool AskBool(const std::string& prompt, bool def) {
    std::string s = AskStr(prompt + " (t/n)", def ? "t" : "n");
    return s == "t" || s == "T" || s == "1" || s == "y" || s == "Y";
}

static int AskEnum(const std::string& prompt, const char* names[], int count, int def) {
    std::cout << prompt << ":\n";
    for (int i = 0; i < count; ++i)
        std::cout << "  [" << i << "] " << names[i] << "\n";
    int v = AskInt("Wybor", def);
    if (v < 0 || v >= count) v = def;
    return v;
}

static void AskColor(const std::string& prompt, float out[4]) {
    std::cout << prompt << " (skladowe 0.0 - 1.0):\n";
    out[0] = AskFloat("  R", out[0]);
    out[1] = AskFloat("  G", out[1]);
    out[2] = AskFloat("  B", out[2]);
    out[3] = AskFloat("  A", out[3]);
}

static void AskVec2(const std::string& prompt, float out[2]) {
    std::cout << prompt << ":\n";
    out[0] = AskFloat("  X", out[0]);
    out[1] = AskFloat("  Y", out[1]);
}

static void AskMargin(const std::string& prompt, float out[4]) {
    std::cout << prompt << " (Left, Top, Right, Bottom):\n";
    out[0] = AskFloat("  Left",   out[0]);
    out[1] = AskFloat("  Top",    out[1]);
    out[2] = AskFloat("  Right",  out[2]);
    out[3] = AskFloat("  Bottom", out[3]);
}

static void Pause() {
    std::cout << "\nNacisnij dowolny klawisz...";
#ifdef _WIN32
    _getch();
#else
    std::cin.get();
#endif
    std::cout << "\n";
}

// ============================================================================
// EDITOR HELPERS
// ============================================================================

static const char* TypeName(uint8_t t) {
    switch (t) {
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

// Only these types accept children (Panel subclasses)
static bool CanHaveChildren(uint8_t t) {
    return t == T_CanvasPanel || t == T_HorizontalBox || t == T_GridPanel ||
           t == T_ScrollBox  || t == T_Button       || t == T_CheckBox;
}

static WidgetNode* FindNode(uint32_t id) {
    for (auto& n : g_nodes) if (n.id == id) return &n;
    return nullptr;
}

static int CountChildren(uint32_t parentId) {
    int c = 0;
    for (auto& n : g_nodes) if (n.parentId == parentId) ++c;
    return c;
}

static void PrintNodeTree(uint32_t parentId, int depth) {
    for (auto& n : g_nodes) {
        if (n.parentId != parentId) continue;
        for (int i = 0; i < depth; ++i) std::cout << "  ";
        std::cout << "[" << n.id << "] " << TypeName(n.type);
        if (n.type == T_TextBlock) std::cout << " \"" << n.text << "\"";
        std::cout << "\n";
        PrintNodeTree(n.id, depth + 1);
    }
}

// ============================================================================
// ADD WIDGET FLOW
// ============================================================================

static void AskBaseProperties(WidgetNode& n) {
    if (!AskBool("Ustawic wlasciwosci bazowe (visibility/opacity/transform)?", false))
        return;

    static const char* visNames[] = {
        "Visible", "Collapsed", "Hidden", "HitTestInvisible", "SelfHitTestInvisible"
    };
    n.visibility = (uint8_t)AskEnum("Visibility", visNames, 5, 0);
    n.opacity = AskFloat("RenderOpacity (0-1)", 1.0f);
    n.enabled = AskBool("bIsEnabled", true);
    AskVec2("RenderTransform.Translation", n.translation);
    AskVec2("RenderTransform.Scale", n.scale);
    n.angle = AskFloat("RenderTransform.Angle", 0.0f);
}

static void AskPayload(WidgetNode& n) {
    static const char* orientNames[] = {"Horizontal", "Vertical"};
    static const char* clickNames[]  = {"DownAndUp", "MouseDown", "MouseUp", "PreciseClick"};
    static const char* checkNames[]  = {"Unchecked", "Checked", "Undetermined"};

    switch (n.type) {
        case T_ScrollBox:
            n.orientation = (uint8_t)AskEnum("Orientation", orientNames, 2, 1);
            n.scrollOffset = AskFloat("ScrollOffset", 0.0f);
            break;

        case T_Button:
            AskColor("ColorAndOpacity", n.colorAndOpacity);
            AskColor("BackgroundColor", n.backgroundColor);
            n.clickMethod = (uint8_t)AskEnum("ClickMethod", clickNames, 4, 0);
            break;

        case T_TextBlock:
            n.text = AskStr("Text", "Text");
            AskColor("ColorAndOpacity", n.colorAndOpacity);
            n.fontSize = AskFloat("FontSize", 12.0f);
            break;

        case T_Image:
            n.resourceName = AskStr("ResourceName (np. icon.png)", "icon.png");
            AskVec2("ImageSize", n.imageSize);
            AskColor("ColorAndOpacity", n.colorAndOpacity);
            break;

        case T_CheckBox:
            n.checkedState = (uint8_t)AskEnum("CheckedState", checkNames, 3, 0);
            AskColor("ForegroundColor", n.colorAndOpacity);
            break;

        case T_ComboBox: {
            int count = AskInt("Liczba opcji", 3);
            for (int i = 0; i < count; ++i)
                n.options.push_back(AskStr("  Opcja " + std::to_string(i)));
            n.selectedIndex = AskInt("SelectedIndex (-1 = brak)", -1);
            break;
        }

        case T_EditableTextBox:
            n.text = AskStr("Text", "");
            n.hintText = AskStr("HintText", "Wpisz...");
            n.readOnly = AskBool("bIsReadOnly", false);
            n.password = AskBool("bIsPassword", false);
            AskColor("ForegroundColor", n.colorAndOpacity);
            break;

        case T_Slider:
            n.minValue = AskFloat("MinValue", 0.0f);
            n.maxValue = AskFloat("MaxValue", 100.0f);
            n.value    = AskFloat("Value", 50.0f);
            n.stepSize = AskFloat("StepSize", 1.0f);
            n.orientation = (uint8_t)AskEnum("Orientation", orientNames, 2, 0);
            break;

        case T_ProgressBar:
            n.percent = AskFloat("Percent (0.0 - 1.0)", 0.5f);
            AskColor("FillColorAndOpacity", n.colorAndOpacity);
            n.marquee = AskBool("bIsMarquee", false);
            break;

        default: break; // Panels have no payload
    }
}

static void AskSlotData(WidgetNode& n, const WidgetNode* parent) {
    if (!parent) return; // Root widget - no slot data

    static const char* hNames[] = {"Fill", "Left", "Center", "Right"};
    static const char* vNames[] = {"Fill", "Top", "Center", "Bottom"};
    static const char* sizeRuleNames[] = {"Automatic", "Fill"};

    switch (parent->type) {
        case T_CanvasPanel:
            std::cout << "--- Slot: CanvasPanelSlot ---\n";
            std::cout << "(Fixed anchor: Right/Bottom = Width/Height; stretched = marginesy)\n";
            AskMargin("Offsets", n.offsets);
            AskVec2("Anchors.Minimum (0-1)", n.anchorMin);
            AskVec2("Anchors.Maximum (0-1)", n.anchorMax);
            AskVec2("Alignment (0=start, 0.5=center, 1=end)", n.alignment);
            n.autoSize = AskBool("bAutoSize", false);
            n.zOrder = AskInt("ZOrder", 0);
            break;

        case T_GridPanel:
            std::cout << "--- Slot: GridSlot ---\n";
            n.row = AskInt("Row", 0);
            n.col = AskInt("Column", 0);
            n.rowSpan = AskInt("RowSpan", 1);
            n.colSpan = AskInt("ColumnSpan", 1);
            AskMargin("Padding", n.padding);
            n.hAlign = (uint8_t)AskEnum("HorizontalAlignment", hNames, 4, 0);
            n.vAlign = (uint8_t)AskEnum("VerticalAlignment", vNames, 4, 0);
            break;

        case T_HorizontalBox:
            std::cout << "--- Slot: HorizontalBoxSlot ---\n";
            AskMargin("Padding", n.padding);
            n.sizeRule = (uint8_t)AskEnum("SizeRule", sizeRuleNames, 2, 1);
            if (n.sizeRule == 1) n.sizeValue = AskFloat("Fill Weight", 1.0f);
            n.hAlign = (uint8_t)AskEnum("HorizontalAlignment", hNames, 4, 0);
            n.vAlign = (uint8_t)AskEnum("VerticalAlignment", vNames, 4, 0);
            break;

        case T_ScrollBox:
            std::cout << "--- Slot: ScrollBoxSlot ---\n";
            AskMargin("Padding", n.padding);
            n.hAlign = (uint8_t)AskEnum("HorizontalAlignment", hNames, 4, 0);
            n.vAlign = (uint8_t)AskEnum("VerticalAlignment", vNames, 4, 0);
            break;

        case T_Button:
        case T_CheckBox:
            std::cout << "(ContentWidget - brak danych slotu)\n";
            break;

        default: break;
    }
}

static void AddWidgetFlow() {
    static const char* typeNames[] = {
        "CanvasPanel", "HorizontalBox", "GridPanel", "ScrollBox",
        "Button", "TextBlock", "Image", "CheckBox",
        "ComboBoxString", "EditableTextBox", "Slider", "ProgressBar"
    };

    std::cout << "\n=== DODAJ WIDGET ===\n";
    int typeIdx = AskEnum("Typ widgetu", typeNames, 12, 0);

    WidgetNode n;
    n.id = g_nextId++;
    n.type = (uint8_t)(typeIdx + 1);

    // Parent selection (0 = root)
    std::cout << "\nIstniejace widgety (tylko panele moga byc rodzicami):\n";
    PrintNodeTree(0, 1);
    int pid = AskInt("Parent ID (0 = root)", 0);

    WidgetNode* parent = nullptr;
    if (pid != 0) {
        parent = FindNode((uint32_t)pid);
        if (!parent) {
            std::cout << "BLAD: Nie ma widgetu o ID " << pid << "!\n";
            --g_nextId;
            Pause();
            return;
        }
        if (!CanHaveChildren(parent->type)) {
            std::cout << "BLAD: " << TypeName(parent->type) << " nie moze miec dzieci!\n";
            --g_nextId;
            Pause();
            return;
        }
        if ((parent->type == T_Button || parent->type == T_CheckBox) &&
            CountChildren(parent->id) >= 1) {
            std::cout << "BLAD: ContentWidget moze miec tylko 1 dziecko!\n";
            --g_nextId;
            Pause();
            return;
        }
        n.parentId = parent->id;
    }

    std::cout << "\n--- Wlasciwosci: " << TypeName(n.type) << " ---\n";
    AskPayload(n);
    AskBaseProperties(n);
    AskSlotData(n, parent);

    g_nodes.push_back(n);
    std::cout << "\nDodano [" << n.id << "] " << TypeName(n.type) << "\n";
    Pause();
}

// ============================================================================
// REMOVE WIDGET (with descendants)
// ============================================================================

static void RemoveRecursive(uint32_t id) {
    for (size_t i = 0; i < g_nodes.size();) {
        if (g_nodes[i].parentId == id) {
            uint32_t childId = g_nodes[i].id;
            RemoveRecursive(childId);
        } else ++i;
    }
    for (size_t i = 0; i < g_nodes.size(); ++i) {
        if (g_nodes[i].id == id) {
            g_nodes.erase(g_nodes.begin() + i);
            return;
        }
    }
}

static void RemoveWidgetFlow() {
    PrintNodeTree(0, 1);
    int id = AskInt("ID widgetu do usuniecia (wraz z dziecmi)", 0);
    if (id > 0 && FindNode((uint32_t)id)) {
        RemoveRecursive((uint32_t)id);
        std::cout << "Usunieto.\n";
    } else {
        std::cout << "Nie znaleziono.\n";
    }
    Pause();
}

// ============================================================================
// SAVE TO .HUD (binary format v1500, byte-compatible with ChekV1500)
// ============================================================================

static bool SaveHud(const std::string& path) {
    HudBinaryWriter w;

    // Header: magic 'HUD\0' + version 1500
    w.U32(0x00445548u);
    w.U16(1500);

    for (const auto& n : g_nodes) {
        // Record header
        w.U32(n.id);
        w.U32(n.parentId);
        w.U8(n.type);

        // Type payload (order must match ChekV1500 exactly)
        switch (n.type) {
            case T_ScrollBox:
                w.U8(n.orientation); w.F32(n.scrollOffset);
                break;
            case T_Button:
                w.Color(n.colorAndOpacity); w.Color(n.backgroundColor); w.U8(n.clickMethod);
                break;
            case T_TextBlock:
                w.Str(n.text); w.Color(n.colorAndOpacity); w.F32(n.fontSize);
                break;
            case T_Image:
                w.Str(n.resourceName); w.Vec2(n.imageSize[0], n.imageSize[1]);
                w.Color(n.colorAndOpacity);
                break;
            case T_CheckBox:
                w.U8(n.checkedState); w.Color(n.colorAndOpacity);
                break;
            case T_ComboBox:
                w.U16((uint16_t)n.options.size());
                for (auto& o : n.options) w.Str(o);
                w.I32(n.selectedIndex);
                break;
            case T_EditableTextBox:
                w.Str(n.text); w.Str(n.hintText);
                w.U8(n.readOnly ? 1 : 0); w.U8(n.password ? 1 : 0);
                w.Color(n.colorAndOpacity);
                break;
            case T_Slider:
                w.F32(n.minValue); w.F32(n.maxValue); w.F32(n.value);
                w.F32(n.stepSize); w.U8(n.orientation);
                break;
            case T_ProgressBar:
                w.F32(n.percent); w.Color(n.colorAndOpacity); w.U8(n.marquee ? 1 : 0);
                break;
            default: break; // Panels have no payload
        }

        // Base widget properties (23 bytes, always present)
        w.U8(n.visibility);
        w.F32(n.opacity);
        w.U8(n.enabled ? 1 : 0);
        w.Vec2(n.translation[0], n.translation[1]);
        w.Vec2(n.scale[0], n.scale[1]);
        w.F32(n.angle);

        // Slot data (only when the widget has a parent)
        if (n.parentId != 0) {
            const WidgetNode* parent = FindNode(n.parentId);
            if (parent) {
                switch (parent->type) {
                    case T_CanvasPanel:
                        w.Margin(n.offsets[0], n.offsets[1], n.offsets[2], n.offsets[3]);
                        w.Vec2(n.anchorMin[0], n.anchorMin[1]);
                        w.Vec2(n.anchorMax[0], n.anchorMax[1]);
                        w.Vec2(n.alignment[0], n.alignment[1]);
                        w.U8(n.autoSize ? 1 : 0);
                        w.I32(n.zOrder);
                        break;
                    case T_GridPanel:
                        w.I32(n.row); w.I32(n.col); w.I32(n.rowSpan); w.I32(n.colSpan);
                        w.Margin(n.padding[0], n.padding[1], n.padding[2], n.padding[3]);
                        w.U8(n.hAlign); w.U8(n.vAlign);
                        break;
                    case T_HorizontalBox:
                        w.Margin(n.padding[0], n.padding[1], n.padding[2], n.padding[3]);
                        w.U8(n.sizeRule); w.F32(n.sizeValue);
                        w.U8(n.hAlign); w.U8(n.vAlign);
                        break;
                    case T_ScrollBox:
                        w.Margin(n.padding[0], n.padding[1], n.padding[2], n.padding[3]);
                        w.U8(n.hAlign); w.U8(n.vAlign);
                        break;
                    default: break; // ContentWidget parents store no slot data
                }
            }
        }
    }

    if (!w.SaveToFile(path)) return false;
    std::cout << "Zapisano " << w.buffer.size() << " bajtow -> " << path << "\n";
    return true;
}

// ============================================================================
// VERIFY VIA ENGINE.DLL (InitHud loads the file back)
// ============================================================================

#ifdef BPP_HUDEDITOR_WITH_ENGINE
static const char* LoadedTypeName(const BPP::Widget* w) {
    if (dynamic_cast<const BPP::CanvasPanel*>(w))     return "CanvasPanel";
    if (dynamic_cast<const BPP::GridPanel*>(w))       return "GridPanel";
    if (dynamic_cast<const BPP::HorizontalBox*>(w))   return "HorizontalBox";
    if (dynamic_cast<const BPP::ScrollBox*>(w))       return "ScrollBox";
    if (dynamic_cast<const BPP::Button*>(w))          return "Button";
    if (dynamic_cast<const BPP::CheckBox*>(w))        return "CheckBox";
    if (dynamic_cast<const BPP::ComboBoxString*>(w))  return "ComboBoxString";
    if (dynamic_cast<const BPP::EditableTextBox*>(w)) return "EditableTextBox";
    if (dynamic_cast<const BPP::Slider*>(w))          return "Slider";
    if (dynamic_cast<const BPP::ProgressBar*>(w))     return "ProgressBar";
    if (dynamic_cast<const BPP::TextBlock*>(w))       return "TextBlock";
    if (dynamic_cast<const BPP::Image*>(w))           return "Image";
    return "Widget";
}

static void PrintLoadedTree(const BPP::Widget* w, int depth) {
    for (int i = 0; i < depth; ++i) std::cout << "  ";
    std::cout << LoadedTypeName(w);
    if (auto* tb = dynamic_cast<const BPP::TextBlock*>(w))
        std::cout << " \"" << tb->Text << "\"";
    std::cout << "\n";
    if (auto* p = dynamic_cast<const BPP::Panel*>(w))
        for (int32_t i = 0; i < p->GetChildrenCount(); ++i)
            PrintLoadedTree(p->GetChildAt(i), depth + 1);
}

static void VerifyWithEngine() {
    std::string path = AskStr("Plik do wczytania", "hud.hud");

    BPP::HResult result;
    BPP::HudDraw hud = BPP::InitHud(path, result); // <-- Engine.dll

    if (result != BPP::HResult::SUCES) {
        std::cout << "BLAD Engine.dll: HResult = " << (int)result << "\n";
        Pause();
        return;
    }

    std::cout << "\nEngine.dll wczytal pomyslnie!\n";
    std::cout << "Wszystkich widgetow: " << hud.allWidgets.size() << "\n";
    std::cout << "Root widgetow:       " << hud.rootWidgets.size() << "\n";
    std::cout << "Drzewo:\n";
    for (auto* root : hud.rootWidgets)
        PrintLoadedTree(root, 1);
    Pause();
}

#else
// Standalone build: verify the container header without loading Engine.dll.
// The optional Engine build below performs the full widget-tree verification.
static void VerifyWithEngine() {
    const std::string path = AskStr("Plik do sprawdzenia", "hud.hud");
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cout << "BLAD: Nie mozna otworzyc pliku.\n";
        Pause();
        return;
    }

    char magic[4]{};
    uint16_t version = 0;
    file.read(magic, sizeof(magic));
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (!file || magic[0] != 'H' || magic[1] != 'U' || magic[2] != 'D' || magic[3] != '\0' || version != 1500) {
        std::cout << "BLAD: Nieprawidlowy naglowek HUD (oczekiwano formatu v1500).\n";
    } else {
        std::cout << "Naglowek HUD v1500 jest poprawny.\n";
        std::cout << "Pelna weryfikacja drzewa wymaga builda z BPP_HUDEDITOR_WITH_ENGINE.\n";
    }
    Pause();
}
#endif

// ============================================================================
// MAIN MENU
// ============================================================================

int main() {
    std::cout << "============================================\n";
    std::cout << "  HUD EDITOR  (format v1500)\n";
    std::cout << "============================================\n";

    bool running = true;
    while (running) {
        std::cout << "\n--- MENU ---\n";
        std::cout << "[1] Dodaj widget\n";
        std::cout << "[2] Lista widgetow (drzewo)\n";
        std::cout << "[3] Usun widget\n";
        std::cout << "[4] Zapisz do pliku .hud\n";
        std::cout << "[5] Sprawdz plik .hud\n";
        std::cout << "[6] Wyczysc projekt\n";
        std::cout << "[0] Wyjscie\n";

        int choice = AskInt("Wybor", 0);
        switch (choice) {
            case 1: AddWidgetFlow(); break;
            case 2:
                std::cout << "\n--- DRZEWO ---\n";
                PrintNodeTree(0, 1);
                Pause();
                break;
            case 3: RemoveWidgetFlow(); break;
            case 4: {
                std::string path = AskStr("Nazwa pliku", "hud.hud");
                if (g_nodes.empty())
                    std::cout << "Projekt pusty - nic nie zapisano.\n";
                else if (!SaveHud(path))
                    std::cout << "BLAD zapisu pliku!\n";
                Pause();
                break;
            }
            case 5: VerifyWithEngine(); break;
            case 6:
                g_nodes.clear();
                g_nextId = 1;
                std::cout << "Wyczyszczono.\n";
                break;
            case 0: running = false; break;
            default: break;
        }
    }

#ifdef BPP_HUDEDITOR_WITH_ENGINE
    BPP::DestroyHud();
#endif
    return 0;
}