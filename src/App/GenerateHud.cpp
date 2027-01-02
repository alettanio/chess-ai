/*
 * Writes the default interface of the editor to Engine/assets/hud/hud.hud. Start Binaries/build_hud.exe to restore it.
 * Each page below is one tab of HudEditor and one class derived from UserWidget (src/App/UI).
 * Parts that appear many times are templates, see Templates() and src/App/UI/Templates.hpp. Menus, toolbars and headers only contain
 * instances of them with their own icon, text and action.
 * Pages that the user added stay in the file. The replaced file is copied to build/Backup.
 */
#include "Core/Files.hpp"
#include "App/EditorHud.hpp"
#include "App/LegacyHud.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
#include "Engine/Hud/HudInstance.hpp"
#include "Core/Core.h"
#include "PWidget/Widgets.hpp"
#include "PWidget/WidgetClass.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
using namespace BPP;
using namespace EditorHud;
using Slot = EHudEventSlot;

namespace {
/** @brief One widget with its children. Functions return the object, so a page reads like a tree. */
struct Node {
    FHudSaveRecord Data;
    std::vector<Node> Children;
    /** Text of a plain button. Without a name it becomes an instance of TextButton. */
    std::string Label;

    Node(const char* type, std::string name = {}) {
        const auto* info = FindWidgetClass(std::string(type));
        if (!info) throw std::runtime_error(std::string("Unknown widget ") + type);
        Data.TypeMarker = info->Marker;
        Data.Name = std::move(name);
        Data.bAutoSize = true;
        Data.Offsets = {0, 0, 0, 0};
        Data.Color = Data.ForegroundColor = Colors::Ink;
        Data.BackgroundColor = Colors::None;
        // Labels and pictures never cover the control below them.
        if (Data.TypeMarker == 6 || Data.TypeMarker == 7) Data.VisibilityState = Visibility::HitTestInvisible;
        if (info->MaxChildren < 0) Data.VisibilityState = Visibility::SelfHitTestInvisible;
        if (Data.TypeMarker == 2 || Data.TypeMarker == 3 || Data.TypeMarker == 4) Set("BackgroundColor", Colors::None);
        if (Data.TypeMarker == 4) Data.VisibilityState = Visibility::Visible;
        if (Data.TypeMarker == 4) Data.Orientation = 1;
    }
    Node& Set(const char* name, BppValue value) { Data.Props.emplace_back(name, std::move(value)); return *this; }
    Node& Set(const char* name, const FLinearColor& c) { return Set(name, BppValue(FormatNumbers({c.R, c.G, c.B, c.A}))); }
    Node& Set(const char* name, const FMargin& m) { return Set(name, BppValue(FormatNumbers({m.Left, m.Top, m.Right, m.Bottom}))); }
    Node& Color(const FLinearColor& color) { Data.Color = color; return *this; }
    Node& Back(const FLinearColor& color) { Data.BackgroundColor = color; return *this; }
    Node& Tip(std::string text) { Data.ToolTip = std::move(text); return *this; }
    Node& Collapsed() { Data.VisibilityState = Visibility::Collapsed; return *this; }
    // ---- Place inside a box
    Node& Pad(FMargin margin) { Data.BoxSlot.Padding = margin; return *this; }
    Node& Fill(float weight = 1) { Data.BoxSlot.Fill = true; Data.BoxSlot.Weight = weight; return *this; }
    /** A zero component is measured. */
    Node& Size(float width, float height) { Data.bAutoSize = false; Data.Offsets.Right = width; Data.Offsets.Bottom = height; return *this; }
    Node& Align(EHorizontalAlignment h, EVerticalAlignment v) { Data.SlotHorizontal = h; Data.SlotVertical = v; return *this; }
    Node& Middle() { Data.SlotVertical = EVerticalAlignment::VAlign_Center; return *this; }
    // ---- Place on a canvas
    Node& At(FAnchors anchors, FMargin offsets, FVector2D alignment = {0, 0}) {
        Data.bAutoSize = false; Data.AnchorMin = anchors.Minimum; Data.AnchorMax = anchors.Maximum; Data.Offsets = offsets; Data.Alignment = alignment;
        return *this;
    }
    Node& Auto(FVector2D position) { Data.bAutoSize = true; Data.Offsets = {position.X, position.Y, 0, 0}; return *this; }
    // ---- Behavior
    Node& On(Slot event, const char* className, const char* function, std::vector<BppValue> arguments = {}) { Data.Events.emplace_back(event, className, function, std::move(arguments)); return *this; }
    Node& Click(const char* function) { return On(Slot::OnClicked, "StudioUI", function); }
    Node& Add(std::vector<Node> nodes) { for (auto& node : nodes) Children.push_back(std::move(node)); return *this; }
};
using H = EHorizontalAlignment;
using V = EVerticalAlignment;

FHudDocument document;
uint32_t nextId = 2; // HudEditor uses 1 for the screen.
Node ButtonInstance(const Node& button);
void Write(const Node& node, uint32_t parent, int order) {
    if (!node.Label.empty() && node.Data.Name.empty() && node.Data.Events.size() == 1) { Write(ButtonInstance(node), parent, order); return; }
    auto record = node.Data;
    record.WidgetId = nextId++;
    record.ParentId = parent;
    record.ZOrder = order;
    const auto id = record.WidgetId;
    document.Records.push_back(std::move(record));
    for (size_t i = 0; i < node.Children.size(); ++i) Write(node.Children[i], id, int(i));
}
/** Widgets of the templates by "Class.Name", so an instance can be given values for them. */
std::map<std::string, uint32_t> parts;
/** @brief Instance of a template. With() fills its variables. */
struct Use : Node {
    std::string Class;
    explicit Use(const char* className, std::string name = {}) : Node("UserWidget", std::move(name)), Class(className) {
        Set("@class", BppValue(Class));
        Data.Color = Data.ForegroundColor = {1, 1, 1, 1};
    }
    Use& With(const char* part, const char* property, BppValue value) {
        const auto found = parts.find(Class + "." + part);
        if (found == parts.end()) throw std::runtime_error(Class + " has no variable " + part);
        Set((HudOverridePrefix(found->second) + property).c_str(), std::move(value));
        return *this;
    }
    Use& Text(const char* part, const std::string& text) { if (!text.empty()) With(part, "Text", BppValue(text)); return *this; }
    Use& Tint(const char* part, const FLinearColor& c) { return With(part, "ColorAndOpacity", BppValue(FormatColor(c))); }
};
Node ButtonInstance(const Node& button) {
    Use use("TextButton");
    use.Text("Label", button.Label);
    for (const auto& [name, value] : button.Data.Props) if (name == "Icon" || name == "ContentPadding" || name == "ContentHorizontal") use.With("Press", name.c_str(), value);
    const auto& back = button.Data.BackgroundColor;
    if (back.R != Colors::Raised.R || back.G != Colors::Raised.G) use.With("Press", "BackgroundColor", BppValue(FormatColor(back)));
    const auto& event = button.Data.Events[0];
    auto action = event.ClassName + "." + event.FunctionName;
    for (size_t i = 0; i < event.Args.size(); ++i) action += (i ? "," : "(") + event.Args[i].AsString();
    use.Text("Action", action + (event.Args.empty() ? "" : ")"));
    use.Data.BoxSlot = button.Data.BoxSlot; use.Data.bAutoSize = button.Data.bAutoSize; use.Data.Offsets = button.Data.Offsets; use.Data.ToolTip = button.Data.ToolTip;
    use.Data.SlotHorizontal = button.Data.SlotHorizontal; use.Data.SlotVertical = button.Data.SlotVertical;
    return use;
}
/** @brief Add a tab. The class derives from the given parent, which is UserWidget or one of its children. */
void Page(const char* className, const char* title, const char* parent, Node content) {
    Node root("UserWidget");
    root.At({0, 0, 1, 1}, {0, 0, 0, 0});
    document.Classes.push_back({nextId, title, className, parent});
    // The only child of a class fills it.
    root.Add({std::move(content.At({0, 0, 1, 1}, {0, 0, 0, 0}))});
    Write(root, 0, 0);
}

/** @brief Pages inside of other pages keep their own colors. Otherwise every level would make them darker. */
void PlainColors(const char* className) {
    const auto id = document.FindClass(className)->RootId;
    for (auto& record : document.Records) if (record.WidgetId == id) record.Color = record.ForegroundColor = {1, 1, 1, 1};
}

// ---- Parts -----------------------------------------------------------------
Node Text(const char* name, std::string text, float size, const FLinearColor& color, bool bold = false) {
    Node node("TextBlock", name);
    node.Data.Text = std::move(text);
    node.Data.FontSize = size;
    node.Color(color).Middle();
    if (bold) node.Set("Bold", BppValue(true));
    return node;
}
/** Picture from Engine/assets/icons. */
Node Picture(const char* name, const char* icon, float size, const FLinearColor& color) {
    Node node("Image", name);
    node.Set("Icon", BppValue(icon)).Color(color).Size(size, size).Align(EHorizontalAlignment::HAlign_Center, EVerticalAlignment::VAlign_Center);
    node.Data.ImageSize = {size, size};
    return node;
}
Node Box() { return Node("HorizontalBox"); }
Node Column(const char* name = "") { return Node("VerticalBox", name); }
Node Panel(const char* name, const FLinearColor& color, FMargin padding = {}, float radius = 0) {
    Node node("Border", name);
    node.Color(color);
    node.Data.Padding = padding;
    if (radius > 0) node.Set("CornerRadius", BppValue(radius));
    return node;
}
Node Line(bool vertical = false) {
    Node node("Separator");
    node.Set("Thickness", BppValue(1.0f)).Set("Color", Colors::Line);
    if (vertical) node.Set("Orientation", BppValue(1)).Pad({7, 9, 7, 9});
    return node;
}
Node Space() { return Node("Spacer").Fill(); }
/** Button without a background until the mouse is over it. */
Node Flat(const char* name, Node content) {
    Node node("Button", name);
    node.Set("Flat", BppValue(true)).Set("IsFocusable", BppValue(false)).Set("CornerRadius", BppValue(5.0f));
    node.Add({std::move(content)});
    return node;
}
/** Button with a visible background. */
Node Action(const char* name, const char* textName, const char* icon, const char* text, bool primary = false) {
    Node node("Button", name);
    node.Back(primary ? Colors::Rgb(0x23796C) : Colors::Raised).Set("CornerRadius", BppValue(5.0f)).Set("IsFocusable", BppValue(false)).Set("ContentPadding", FMargin(12, 4, 12, 4));
    if (*icon) node.Set("Icon", BppValue(icon));
    node.Add({Text(textName, text, 13, Colors::Ink).Set("Ellipsis", BppValue(true))});
    if (!*textName) node.Label = text;
    return node;
}
/** Toolbar button. Its name connects it to a command, see StudioWidget::RefreshCommands. */
/** "Tool_Scene_Save" and "Shortcut_Scene_Save" are the command Scene.Save. */
std::string CommandOf(const std::string& name) {
    const auto at = name.find('_');
    auto command = at == std::string::npos ? std::string() : name.substr(at + 1);
    std::replace(command.begin(), command.end(), '_', '.');
    return command;
}
Node Tool(const char* name, const char* icon, const char* function, const FLinearColor& color = Colors::Soft, const char* iconName = "") {
    // A picture that the program changes belongs to the page itself.
    if (*iconName) return Flat(name, Picture(iconName, icon, 20, color)).Set("ContentPadding", FMargin(0)).Click(function).Size(36, 32).Pad({1, 5, 1, 5});
    Use tool("ToolButton", name);
    tool.With("Icon", "Icon", BppValue(icon)).Text("Action", std::string("StudioUI.") + function).Text("Command", CommandOf(name));
    if (color.R != Colors::Soft.R || color.G != Colors::Soft.G) tool.Tint("Icon", color);
    return tool.Size(36, 32).Pad({1, 5, 1, 5});
}
/** Row of a menu. A function without a class belongs to StudioUI. */
Node Item(const char* name, const char* icon, const char* text, const std::string& function, const char* shortcut = "", const char* submenu = "") {
    Use item("MenuItem", name);
    item.With("Icon", "Icon", BppValue(icon)).Text("Label", text).Text("Command", CommandOf(shortcut)).Text("Submenu", submenu);
    if (!function.empty()) item.Text("Action", function.find('.') == std::string::npos ? "StudioUI." + function : function);
    return item.Size(0, 30);
}
/** Row that opens another menu beside it. */
Node Sub(const char* icon, const char* text, const char* menu, const char* name = "") { return Item(name, icon, text, "", "", menu); }
Node Group() { return Line().Pad({6, 5, 6, 5}); }
void Menu(const char* className, const char* title, FVector2D position, std::vector<Node> items) {
    auto list = Column();
    list.Add(std::move(items));
    Node canvas("CanvasPanel");
    canvas.Add({Panel("Panel", Colors::Raised, {6, 6, 6, 6}, 7).Set("OutlineThickness", BppValue(1.0f)).Set("OutlineColor", Colors::Line).Auto(position).Add({
        Node("SizeBox", "ListSize").Set("MinDesiredWidth", BppValue(218.0f)).Add({Node("ScrollBox").Add({std::move(list)})})})});
    Page(className, title, "StudioMenu", std::move(canvas));
}
Node Search(const char* name, const char* hint, const char* className, const char* function) {
    Node node("EditableTextBox", name);
    node.Data.HintText = hint;
    return node.Set("Icon", BppValue(Icon::Search)).Set("BackgroundColor", Colors::Field).Set("ClearOnEscape", BppValue(true)).On(Slot::OnTextChanged, className, function).Size(0, 28);
}
/** Window in front of a darker editor. The upper part moves it. */
void Window(const char* className, const char* title, const char* icon, FVector2D size, Node body, const char* titleName = "") {
    Node canvas("CanvasPanel");
    canvas.Add({
        Panel("Dim", Colors::Dim).At({0, 0, 1, 1}, {0, 0, 0, 0}),
        Panel("Frame", Colors::Panel, {1, 1, 1, 1}, 9).Set("OutlineThickness", BppValue(1.0f)).Set("OutlineColor", Colors::Line).At({.5f, .5f, .5f, .5f}, {0, 0, size.X, size.Y}, {.5f, .5f}).Add({
            Column().Add({
                *titleName ? Box().Size(0, 44).Add({
                    Picture("", icon, 20, Colors::Accent).Pad({16, 0, 10, 0}),
                    Text(titleName, title, 15, Colors::Ink, true).Fill(),
                    Flat("CloseButton", Picture("", Icon::Close, 16, Colors::Soft)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, className, "Close").Tip("Close  (Escape)").Size(38, 30).Pad({0, 7, 7, 7})})
                    : Node(Use("WindowTitle", "TitleBar").With("Icon", "Icon", BppValue(icon)).Text("Title", title)).Size(0, 44),
                Line(),
                std::move(body.Fill())})})});
    Page(className, title, "StudioWindow", std::move(canvas));
}
Node Number(const char* name, double low, double high, double step, int digits, const char* function, std::vector<BppValue> arguments = {}) {
    Node node("SpinBox", name);
    node.Set("MinValue", BppValue(low)).Set("MaxValue", BppValue(high)).Set("Delta", BppValue(step)).Set("FractionalDigits", BppValue(digits)).Set("BackgroundColor", Colors::Field).Set("ForegroundColor", Colors::Ink);
    if (function) node.On(Slot::OnValueChanged, "DetailsPanel", function, std::move(arguments));
    return node;
}
Node Row(const char* label, Node control) {
    return Box().Size(0, 26).Pad({0, 3, 0, 3}).Add({Text("", label, 12, Colors::Muted).Size(104, 0), std::move(control.Fill())});
}
Node Check(const char* name, const char* label, const char* className, const char* function) {
    Node node("CheckBox", name);
    if (*label) node.Add({Text("", label, 12, Colors::Soft)});
    return node.On(Slot::OnCheckStateChanged, className, function);
}
Node List(const char* name, const char* className, const char* changed, const char* activated, float height = 26) {
    Node node("ListView", name);
    node.Set("Items", BppValue(std::string())).Set("ItemHeight", BppValue(height)).Set("AlternateRows", BppValue(false)).Set("BackgroundColor", Colors::Field).Set("ForegroundColor", Colors::Ink).Set("SelectedColor", Colors::AccentDark);
    if (changed) node.On(Slot::OnSelectionChanged, className, changed);
    if (activated) node.On(Slot::OnItemActivated, className, activated);
    return node;
}
Node Heading(const char* text) { return Text("", text, 11, Colors::Muted, true); }

// ---- Templates -------------------------------------------------------------
void Template(const char* className, const char* title, const char* parent, Node content) {
    Page(className, title, parent, std::move(content));
    PlainColors(className);
    for (const auto& record : document.PageRecords(document.FindClass(className)->RootId)) if (!record.Name.empty()) parts[std::string(className) + "." + record.Name] = record.WidgetId;
}
/** Made before all other pages, because their instances refer to the widgets in here. */
void Templates() {
    // Texts that only carry data are never visible.
    const auto data = [](const char* name) { return Text(name, "", 11, Colors::Muted).Collapsed(); };
    const auto press = [](Node content, const char* className = "ActionWidget") { return Flat("Press", std::move(content)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, className, "Run"); };
    const auto whole = [&](Node button, std::vector<Node> more = {}) { return Node("Overlay").Add({std::move(button), data("Action"), data("Command")}).Add(std::move(more)); };
    Template("MenuItem", "Template: menu row", "ActionWidget", whole(press(Box().Add({
        Picture("Icon", Icon::File, 16, Colors::Accent).Pad({0, 0, 11, 0}), Text("Label", "Command", 13, Colors::Ink).Fill(),
        Text("Shortcut", "", 12, Colors::Muted).Pad({18, 0, 0, 0}), Picture("Arrow", Icon::Right, 14, Colors::Muted).Pad({18, 0, 0, 0})}))
        .Set("ContentHorizontal", BppValue(0)).Set("ContentPadding", FMargin(10, 3, 10, 3)).On(Slot::OnHovered, "MenuItem", "Hover"), {data("Submenu")}));
    Template("ToolButton", "Template: toolbar", "ActionWidget", whole(press(Picture("Icon", Icon::File, 20, Colors::Soft))));
    Template("HeaderButton", "Template: header icon", "ActionWidget", whole(press(Picture("Icon", Icon::File, 16, Colors::Soft))));
    Template("HeaderWord", "Template: header word", "ActionWidget", whole(press(Text("Label", "Word", 12, Colors::Soft)).Set("ContentPadding", FMargin(8, 0, 8, 0))));
    Node text("Button", "Press");
    text.Back(Colors::Raised).Set("CornerRadius", BppValue(5.0f)).Set("IsFocusable", BppValue(false)).Set("ContentPadding", FMargin(12, 4, 12, 4)).On(Slot::OnClicked, "ActionWidget", "Run");
    text.Add({Text("Label", "Text", 13, Colors::Ink).Set("Ellipsis", BppValue(true))});
    Template("TextButton", "Template: button", "ActionWidget", whole(std::move(text)));
    Template("WindowTitle", "Template: window title", "StudioWidget", Box().Add({
        Picture("Icon", Icon::Settings, 20, Colors::Accent).Pad({16, 0, 10, 0}), Text("Title", "Window", 15, Colors::Ink, true).Fill(),
        Flat("CloseButton", Picture("", Icon::Close, 16, Colors::Soft)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, "WindowTitle", "CloseWindow").Tip("Close  (Escape)").Size(38, 30).Pad({0, 7, 7, 7})}));
}

// ---- Pages -----------------------------------------------------------------
Node TitleBar() {
    const auto menu = [](const char* name, const char* text, const char* function, float width) { return Flat(name, Text("", text, 13, Colors::Ink)).Set("ContentPadding", FMargin(2)).Click(function).Size(width, 26).Pad({0, 5, 0, 5}); };
    const auto button = [](const char* name, const char* icon, const char* iconName, const char* function, const char* tip) { return Flat(name, Picture(iconName, icon, 16, Colors::Soft)).Set("ContentPadding", FMargin(0)).Set("CornerRadius", BppValue(0.0f)).Click(function).Tip(tip).Size(46, 0); };
    Node tabs("SegmentedControl", "WorkspaceTabs");
    tabs.Set("Options", BppValue(std::string("Layout\nModeling\nScripting\nDebug"))).Set("FontSize", BppValue(13.0f)).Set("BackgroundColor", Colors::Title).Set("SelectedColor", Colors::Raised).Tip("Workspaces. The right button opens a menu").On(Slot::OnSelectionChanged, "MainHud", "WorkspaceChosen");
    return Panel("TitleBar", Colors::Title).At({0, 0, 1, 0}, {0, 0, 0, float(TitleHeight)}).Add({Box().Add({
        Text("", "BPP", 14, Colors::Accent, true).Size(32, 0).Pad({14, 0, 0, 0}),
        Text("", "Studio", 14, Colors::Ink, true).Size(72, 0),
        menu("FileButton", "File", "ToggleFileMenu", 52), menu("AddButton", "Add", "ToggleAddMenu", 52), menu("SettingsButton", "Settings", "OpenSettings", 76),
        Node("SizeBox", "TabsSize").Pad({8, 5, 0, 5}).Add({std::move(tabs)}),
        Flat("AddWorkspaceButton", Picture("", Icon::Add, 14, Colors::Soft)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, "AreaManager", "OpenWorkspaceMenu").Tip("Add, rename or delete a workspace").Size(28, 26).Pad({3, 5, 3, 5}),
        Space(),
        button("MinimizeButton", Icon::Minimize, "", "Minimize", "Minimize"), button("MaximizeButton", Icon::Maximize, "MaximizeIcon", "Maximize", "Maximize"), button("ExitButton", Icon::Close, "", "Exit", "Close")})});
}
Node Toolbar() {
    return Panel("Toolbar", Colors::Panel).At({0, 0, 1, 0}, {0, float(TitleHeight), 0, float(ToolbarHeight)}).Add({Column().Add({
        Box().Fill().Pad({8, 0, 8, 0}).Add({
            Tool("Tool_Scene_Save", Icon::Save, "SaveScene"), Tool("Tool_Scene_Open", Icon::Open, "LoadScene"), Line(true),
            Tool("Tool_Edit_Undo", Icon::Undo, "Undo"), Tool("Tool_Edit_Redo", Icon::Redo, "Redo"), Line(true),
            Tool("Tool_Edit_Mode", Icon::EditMode, "ToggleEditMode"), Line(true),
            Tool("Tool_Transform_Move", Icon::Move, "MoveTool"), Tool("Tool_Transform_Rotate", Icon::Rotate, "RotateTool"), Tool("Tool_Transform_Scale", Icon::Scale, "ScaleTool"), Line(true),
            Tool("Tool_Play_Toggle", Icon::Play, "TogglePlay", Colors::Rgb(0x7BD88F), "PlayIcon"), Tool("Tool_Play_Stop", Icon::Stop, "StopPlay", Colors::Danger), Tool("Tool_Play_Step", Icon::Step, "StepPlay"), Tool("Tool_Project_Play", Icon::Gamepad, "PlayGame"), Line(true),
            Tool("Tool_Camera_Preview", Icon::Camera, "TogglePreview"), Tool("Tool_View_Mode", Icon::Shading, "CycleViewMode"),
            Space(),
            Tool("Tool_View_Textures", Icon::Picture, "OpenLibrary"), Tool("Tool_View_Import", Icon::Import, "OpenImport"), Line(true),
            Tool("Tool_View_Keys", Icon::Keyboard, "OpenKeyBindings"), Tool("Tool_View_Settings", Icon::Settings, "OpenSettings"), Tool("Tool_View_Help", Icon::Help, "OpenHelp")}),
        Line()})});
}
/** Button of the Details panel with a picture, for example "eye". */
Node Small(const char* name, const char* iconName, const char* icon, const char* className, const char* function, const char* tip, const FLinearColor& color = Colors::Soft) {
    return Flat(name, Picture(iconName, icon, 16, color)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, className, function).Tip(tip).Size(22, 22).Middle();
}
/** Three numbers in one row. In narrow panels their name moves above them. */
Node Location(const char* label, const char* const names[3], double limit, double step, int digits, const char* function, double low) {
    auto row = Box().Size(0, 26);
    row.Add({Text((std::string(label) + "Side").c_str(), label, 12, Colors::Muted).Set("Ellipsis", BppValue(true)).Size(60, 0)});
    const FLinearColor colors[] = {Colors::AxisX, Colors::AxisY, Colors::AxisZ};
    for (int i = 0; i < 3; ++i) row.Add({
        Text("", std::string(1, char('X' + i)), 11, colors[i], true).Size(11, 0).Pad({i ? 4.f : 0.f, 0, 0, 0}),
        Number(names[i], low, limit, step, digits, function, {BppValue(i)}).Set("ShowFill", BppValue(false)).Fill()});
    return Column().Pad({0, 3, 0, 3}).Add({Text((std::string(label) + "Top").c_str(), label, 12, Colors::Muted).Pad({0, 1, 0, 3}).Collapsed(), std::move(row)});
}
Node Details() {
    static const char* const position[] = {"PositionX", "PositionY", "PositionZ"};
    static const char* const rotation[] = {"RotationX", "RotationY", "RotationZ"};
    static const char* const scale[] = {"ScaleX", "ScaleY", "ScaleZ"};
    // Order of DetailsPanel::ETab
    static const struct { const char *name, *icon, *tip; } tabs[] = {
        {"Object", Icon::Cube, "Object: place, size and tags"}, {"Modifiers", Icon::Modifier, "Modifiers: change the shape without changing the mesh"}, {"Physics", Icon::Physics, "Physics: add a body, so the object falls and collides"},
        {"Joints", Icon::Link, "Joints: connect bodies"}, {"Material", Icon::Material, "Material: texture, color and shine"}, {"Mesh", Icon::Mesh, "Mesh: numbers, shading and origin"}, {"Scripts", Icon::Code, "Scripts: C++ classes that run on the object"},
        {"Light", Icon::Light, "Light: kind, power, color and shadows"}, {"Camera", Icon::Camera, "Camera: field of view"}, {"Scene", Icon::World, "Scene: gravity, sun, sky, fog and contents"},
        {"Look", Icon::Texture, "Look: glow, focus, colors, reflections and fog of the picture"}, {"Ground", Icon::Plane, "Landscape: brushes, hills, layers and plants"}};
    auto strip = Column();
    for (int i = 0; i < int(std::size(tabs)); ++i) strip.Add({
        Flat((std::string("Tab_") + tabs[i].name).c_str(), Picture((std::string("Icon_") + tabs[i].name).c_str(), tabs[i].icon, 18, Colors::Muted))
            .Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, "DetailsPanel", "ChooseTab", {BppValue(i)}).Tip(tabs[i].tip).Size(28, 28).Pad({0, 1, 0, 1})});
    Node name("EditableTextBox", "ObjectName");
    name.Set("BackgroundColor", Colors::Field).On(Slot::OnTextCommitted, "DetailsPanel", "Rename");
    const auto page = [](const char* tab, std::vector<Node> content) { return Column((std::string("Page_") + tab).c_str()).Pad({0, 0, 10, 8}).Collapsed().Add(std::move(content)); };
    const auto joint = [](const char* text, const char* function, const char* tip) { return Action("", "", "", text).Set("ContentPadding", FMargin(2)).Click(function).Tip(tip).Fill().Pad({2, 0, 2, 0}); };
    const auto body = [](const char* text, const char* icon, int kind, const char* tip) {
        return Action(kind == 1 ? "AddRigidBody" : "", "", icon, text).Set("ContentHorizontal", BppValue(1)).On(Slot::OnClicked, "DetailsPanel", "AddPhysics", {BppValue(kind)}).Tip(tip).Size(0, 30).Pad({0, 2, 0, 2});
    };
    const auto texture = [](const char* text, const char* function) { return Action("", "", "", text).Set("ContentPadding", FMargin(2)).Click(function).Fill(); };
    Node scroll("ScrollBox", "DetailScroll");
    scroll.Add({
        Text("Hint", "", 12, Colors::Muted).Pad({2, 0, 8, 10}),
        page("Object", {
            Location("Location", position, 1000, .02, 3, "SetPosition", -1000), Location("Rotation", rotation, 36000, 1, 1, "SetRotation", -36000), Location("Scale", scale, 100, .01, 3, "SetScale", .01),
            Column("ObjectRows").Pad({0, 6, 0, 0})}),
        page("Modifiers", {
            Action("", "", Icon::Add, "Add modifier", true).On(Slot::OnClicked, "DetailsPanel", "OpenModifierList").Size(0, 30).Pad({0, 0, 0, 8}),
            Column("ModifierCards"),
            Column("ModifierRows").Add({Text("", "No modifiers yet", 12, Colors::Muted).Pad({2, 2, 0, 0})}),
            Action("ApplyAllButton", "", Icon::Check, "Apply all").On(Slot::OnClicked, "DetailsPanel", "ApplyModifiers").Tip("Write the result of all modifiers into the mesh").Size(0, 28).Pad({0, 2, 0, 2}),
            Action("CopyButton", "", Icon::Copy, "Copy to selected").On(Slot::OnClicked, "DetailsPanel", "CopyModifiers").Tip("Give the same modifiers to the other selected meshes").Size(0, 28).Pad({0, 2, 0, 2})}),
        page("Physics", {
            Column("PhysicsAdd").Add({
                Text("", "The object has no physics", 12, Colors::Muted).Pad({2, 0, 0, 8}),
                body("Rigid body", Icon::BodyDynamic, 1, "Falls, collides and is pushed by others"), body("Static collider", Icon::BodyStatic, 2, "Never moves. For floors and walls"),
                body("Kinematic body", Icon::Move, 3, "Moves with its velocity and pushes others, but nothing stops it"),
                body("Trigger", Icon::Trigger, 4, "Tells scripts what is inside of it and stops nothing"), body("Character", Icon::Character, 5, "Upright capsule that does not fall over")}),
            Column("PhysicsCards")}),
        page("Joints", {
            Column("JointAdd").Add({
                Text("JointTarget", "", 12, Colors::Muted).Pad({2, 0, 0, 8}),
                Box().Size(0, 28).Pad({0, 0, 0, 10}).Add({joint("Ball", "ConnectBall", "Keeps a point of both bodies together"), joint("Hinge", "ConnectHinge", "Turns around one axis, like a door or a wheel"),
                    joint("Fixed", "ConnectFixed", "No movement between the bodies"), joint("Rope", "ConnectRope", "Keeps the distance. Also for rods and springs")})}),
            Column("JointCards")}),
        page("Material", {
            Box().Pad({0, 2, 0, 8}).Add({
                Panel("", Colors::Field, {4, 4, 4, 4}, 5).Size(64, 64).Add({Node("Image", "TexturePicture")}),
                Column().Fill().Middle().Pad({12, 0, 0, 0}).Add({Text("", "Base color", 11, Colors::Muted), Text("TextureText", "None", 13, Colors::Ink).Set("Ellipsis", BppValue(true)).Pad({0, 2, 0, 0})})}),
            Box().Size(0, 28).Add({texture("Choose", "OpenLibrary").Pad({0, 0, 2, 0}), texture("Import", "OpenImport").Pad({2, 0, 2, 0}), texture("Clear", "RemoveTexture").Pad({2, 0, 0, 0})}),
            Text("", "Color", 11, Colors::Muted).Pad({2, 10, 0, 2}),
            Node("ColorPicker", "MaterialColor").Set("ShowAlpha", BppValue(false)).On(Slot::OnValueChanged, "DetailsPanel", "SetMaterialColor").Size(0, 150),
            Column("MaterialRows").Pad({0, 6, 0, 0})}),
        page("Mesh", {Column("MeshRows")}),
        page("Scripts", {
            Action("", "", Icon::Add, "Add script or component", true).On(Slot::OnClicked, "DetailsPanel", "OpenScriptList").Size(0, 30).Pad({0, 0, 0, 8}), Column("ScriptCards")}),
        page("Light", {
            Column("LightBasics").Add({
                Row("Power", Number("LightPower", 0, 50, .1, 2, "SetLightPower")), Row("Range", Number("LightRange", .1, 100, .1, 2, "SetLightRange")),
                Node("ColorPicker", "LightColor").Set("ShowAlpha", BppValue(false)).On(Slot::OnValueChanged, "DetailsPanel", "SetLightColor").Size(0, 150).Pad({0, 6, 0, 0})}),
            Column("LightRows").Pad({0, 6, 0, 0})}),
        page("Camera", {Column("CameraRows")}),
        page("Scene", {Column("SceneRows")}),
        page("Look", {Column("LookRows")}), page("Ground", {Column("GroundRows")})});
    return Box().Add({
        Panel("TabStrip", Colors::Title, {3, 3, 3, 3}, 6).Size(34, 0).Pad({0, 0, 8, 0}).Add({Node("ScrollBox", "TabScroll").Add({std::move(strip)})}),
        Column().Fill().Add({
            Node("HorizontalBox", "Header").Size(0, 28).Pad({0, 0, 0, 6}).Add({
                Picture("KindIcon", Icon::Cube, 18, Colors::Accent).Pad({2, 0, 8, 0}), name.Fill(),
                Small("VisibleButton", "VisibleIcon", Icon::Eye, "DetailsPanel", "ToggleVisible", "Hide the object").Size(26, 26).Pad({4, 0, 0, 0}),
                Small("PropertiesButton", "", Icon::More, "StudioUI", "OpenPropertyMenu", "Copy, paste or reset all properties").Size(26, 26).Pad({2, 0, 0, 0})}),
            Box().Size(0, 24).Pad({0, 0, 0, 6}).Add({Text("TabTitle", "Object", 13, Colors::Ink, true).Fill(.45f).Middle().Pad({2, 0, 6, 0}), Search("PropertySearch", "Search", "DetailsPanel", "SearchProperties").Fill(.55f)}),
            scroll.Fill()})});
}
/** Templates of the rows and cards that DetailsTabs.cpp describes, and the list with a search field. */
void DetailParts() {
    const auto label = [](const char* name) { return Text(name, "Value", 12, Colors::Muted).Set("Ellipsis", BppValue(true)); };
    const auto reset = [](const char* className) { return Small("ResetButton", "", Icon::Reset, className, "Reset", "Restore the default", Colors::Muted).Size(18, 22).Pad({3, 0, 0, 0}); };
    Page("PropertyHeading", "Property heading", "StudioWidget", Text("Title", "Group", 12, Colors::Accent, true).Pad({2, 0, 0, 0}));
    Node choice("ComboBoxString", "Choice"), field("EditableTextBox", "TextField"), info = Text("InfoText", "", 12, Colors::Ink);
    choice.Set("ForegroundColor", Colors::Ink).Set("FontSize", BppValue(12.5f)).On(Slot::OnSelectionChanged, "PropertyRow", "ChoiceChanged");
    field.Set("BackgroundColor", Colors::Field).On(Slot::OnTextCommitted, "PropertyRow", "TextChanged");
    Page("PropertyRow", "Property row", "PropertyBase", Box().Size(0, 24).Add({
        label("Label").Fill(.42f).Pad({2, 0, 6, 0}),
        Node("Overlay").Fill(.58f).Add({
            Check("Toggle", "", "PropertyRow", "ToggleChanged").Align(H::HAlign_Left, V::VAlign_Center).Size(20, 20),
            Number("Number", 0, 1, 1, 2, nullptr).On(Slot::OnValueChanged, "PropertyRow", "NumberChanged"), std::move(choice), std::move(field),
            Action("PressButton", "PressText", "", "Press").Back(Colors::Line).Set("ContentPadding", FMargin(2)).On(Slot::OnClicked, "PropertyRow", "Press"), std::move(info.Set("Ellipsis", BppValue(true)))}),
        reset("PropertyRow")}));
    auto axes = Box().Size(0, 24);
    axes.Add({label("Label").Size(60, 0).Pad({2, 0, 0, 0})});
    static const char* const numbers[] = {"X", "Y", "Z"};
    static const char* const toggles[] = {"XToggle", "YToggle", "ZToggle"};
    const FLinearColor colors[] = {Colors::AxisX, Colors::AxisY, Colors::AxisZ};
    for (int i = 0; i < 3; ++i) axes.Add({
        Text("", numbers[i], 11, colors[i], true).Size(11, 0).Pad({i ? 4.f : 0.f, 0, 0, 0}),
        Node("Overlay").Fill().Add({
            Number(numbers[i], 0, 1, 1, 2, nullptr).On(Slot::OnValueChanged, "VectorRow", "NumberChanged", {BppValue(i)}),
            Node("CheckBox", toggles[i]).On(Slot::OnCheckStateChanged, "VectorRow", "ToggleChanged", {BppValue(i)}).Align(H::HAlign_Left, V::VAlign_Center).Size(20, 20)})});
    axes.Add({reset("VectorRow")});
    Page("VectorRow", "Vector row", "PropertyBase", Column().Add({label("TopLabel").Pad({2, 1, 0, 3}).Collapsed(), std::move(axes)}));

    const auto button = [](const char* name, const char* icon, const char* function, const char* tip) { return Small(name, "", icon, "DetailsCard", function, tip); };
    Page("DetailsCard", "Details card", "StudioWidget", Panel("", Colors::Rgb(0x1E242F), {0, 0, 0, 0}, 6).Add({Column().Add({
        Box().Size(0, 28).Pad({0, 0, 4, 0}).Add({
            Flat("", Box().Add({Picture("Chevron", "chevron_down", 14, Colors::Soft).Pad({0, 0, 4, 0}), Picture("Icon", Icon::Modifier, 16, Colors::Accent).Pad({0, 0, 7, 0}), Text("Title", "Card", 12.5f, Colors::Ink, true).Set("Ellipsis", BppValue(true)).Fill()}))
                .Set("ContentHorizontal", BppValue(0)).Set("ContentPadding", FMargin(6, 0, 4, 0)).On(Slot::OnClicked, "DetailsCard", "ToggleExpanded").Fill(),
            Small("EditButton", "EditIcon", Icon::EditMode, "DetailsCard", "ToggleInEditMode", "Also show the result in Edit Mode"),
            Small("EnableButton", "EnableIcon", Icon::Eye, "DetailsCard", "ToggleEnabled", "Turn on or off"),
            button("RemoveButton", Icon::Close, "RemoveCard", "Remove")}),
        Column("Body").Pad({8, 2, 8, 8}).Add({
            Node("HorizontalBox", "MessageRow").Pad({0, 2, 0, 6}).Collapsed().Add({Picture("", Icon::Warning, 16, Colors::Rgb(0xE3B45B)).Align(H::HAlign_Center, V::VAlign_Top).Pad({0, 0, 6, 0}), Text("MessageText", "", 12, Colors::Rgb(0xE3B45B)).Fill()}),
            Node("HorizontalBox", "Actions").Size(0, 24).Pad({0, 0, 0, 5}).Add({
                Action("ApplyButton", "", Icon::Check, "Apply").Back(Colors::Line).Set("ContentPadding", FMargin(6, 0, 8, 0)).On(Slot::OnClicked, "DetailsCard", "ApplyCard"),
                Action("OpenButton", "", Icon::Code, "Open code").Back(Colors::Line).Set("ContentPadding", FMargin(6, 0, 8, 0)).On(Slot::OnClicked, "DetailsCard", "OpenCode").Tip("Open the source in your editor for .cpp files"),
                Space(), button("DuplicateButton", Icon::Copy, "DuplicateCard", "Duplicate"), button("UpButton", Icon::Up, "MoveUp", "Move up"), button("DownButton", Icon::Down, "MoveDown", "Move down")}),
            Column("Rows")})})}));

    for (const char* name : {"PropertyHeading", "PropertyRow", "VectorRow", "DetailsCard"}) PlainColors(name);

    Node canvas("CanvasPanel");
    canvas.Add({Panel("Panel", Colors::Raised, {8, 8, 8, 8}, 7).Set("OutlineThickness", BppValue(1.0f)).Set("OutlineColor", Colors::Line).Auto({200, 200}).Add({
        Node("SizeBox").Set("WidthOverride", BppValue(280.0f)).Add({Column().Add({
            Text("Caption", "Choose", 11, Colors::Muted, true).Pad({2, 0, 0, 6}),
            Search("SearchBox", "Search", "PickerMenu", "SearchChanged").On(Slot::OnTextCommitted, "PickerMenu", "ChooseFirst"),
            Node("SizeBox", "ListSize").Set("HeightOverride", BppValue(260.0f)).Pad({0, 6, 0, 6}).Add({List("List", "PickerMenu", "RowChosen", nullptr, 25).Set("BackgroundColor", Colors::None).Set("IconColor", Colors::Accent)}),
            Text("Info", "", 11.5f, Colors::Muted).Set("Ellipsis", BppValue(true)).Size(0, 16).Pad({2, 0, 0, 0})})})})});
    Page("PickerMenu", "Picker", "StudioMenu", std::move(canvas));
}
Node StatusBar() {
    return Panel("StatusBar", Colors::Title, {6, 0, 12, 0}).At({0, 1, 1, 1}, {0, -float(StatusHeight), 0, float(StatusHeight)}).Add({Box().Add({
        Flat("Tool_View_Drawer", Text("", "Content", 12, Colors::Soft)).Color(Colors::Soft).Set("Icon", BppValue(Icon::Drawer)).Set("ContentPadding", FMargin(8, 0, 8, 0)).Set("CornerRadius", BppValue(3.0f)).Click("ToggleDrawer").Pad({0, 2, 4, 2}),
        Flat("Tool_View_Console", Text("", "Console", 12, Colors::Soft)).Color(Colors::Soft).Set("Icon", BppValue(Icon::Console)).Set("ContentPadding", FMargin(8, 0, 8, 0)).Set("CornerRadius", BppValue(3.0f)).Click("ToggleConsole").Pad({0, 2, 10, 2}),
        Text("StatusText", "Ready", 12, Colors::Muted).Fill(), Text("SceneInfo", "", 12, Colors::Muted).Pad({0, 0, 18, 0}), Text("FpsText", "0 FPS", 12, Colors::Accent)})});
}
/** Button that shows the mode, tools of Edit Mode, numbers, hints and the selection rectangle. They lie over the viewport. */
std::vector<Node> EditModeWidgets() {
    const auto place = [](Node node, float y, float width, float height) { return node.At({0, 0, 0, 0}, {12, y, width, height}); };
    // Narrow buttons fit into the smallest window.
    const auto Tool = [](const char* name, const char* icon, const char* function) { return ::Tool(name, icon, function).Size(32, 32).Pad({1,1,1,1}); };
    auto stats = Text("EditStats", "", 12, Colors::Ink), hint = Text("EditHint", "", 12, Colors::Muted);
    return {
        place(Panel("ModeBar", Colors::Raised, {2, 2, 2, 2}, 6), 8, float(ModeWidth), 28).Add({
            Flat("ModeButton", Box().Add({Picture("", Icon::EditMode, 16, Colors::Accent).Pad({0, 0, 7, 0}), Text("ModeText", "Object Mode", 12, Colors::Ink).Fill()}))
                .Set("ContentHorizontal", BppValue(0)).Set("ContentPadding", FMargin(8, 0, 6, 0)).Click("ToggleEditMode").Tip("Edit Mode or Object Mode")}),
        place(Panel("EditBar", Colors::Raised, {4, 0, 4, 0}, 7), 42, float(EditWidth), 40).Collapsed().Add({Node("WrapBox", "EditTools").Set("InnerSlotPadding", BppValue(std::string("0 0"))).Add({
            Tool("Tool_Mesh_Vertices", Icon::Vertex, "SelectVertices"), Tool("Tool_Mesh_Edges", Icon::Edge, "SelectEdges"), Tool("Tool_Mesh_Faces", Icon::Face, "SelectFaces"),
            Tool("Tool_Mesh_Extrude", Icon::Extrude, "ExtrudeTool"), Tool("Tool_Mesh_Inset", Icon::Inset, "InsetTool"), Tool("Tool_Mesh_Bevel", Icon::Bevel, "BevelTool"),
            Tool("Tool_Mesh_LoopCut", Icon::LoopCut, "LoopCutTool"), Tool("Tool_Mesh_Subdivide", Icon::Subdivide, "SubdivideMesh")})}),
        place(std::move(stats), 88, 700, 18).Collapsed(), place(std::move(hint), 106, 900, 18).Collapsed(),
        place(Panel("SelectionBox", Colors::Rgb(0x35C6AA, .12f)).Set("OutlineThickness", BppValue(1.0f)).Set("OutlineColor", Colors::Accent), 0, 10, 10).Collapsed()};
}
/** Menus at the mouse, opened by keys of Edit Mode and by the right button. */
void EditModeMenus() {
    Menu("MergeMenu", "Merge", {200, 400}, {
        Item("", Icon::Merge, "At center", "MergeCenter", "Shortcut_Mesh_MergeCenter"), Item("", Icon::Merge, "At the mouse", "MergeCursor", "Shortcut_Mesh_MergeCursor"), Item("", Icon::Merge, "By distance", "MergeByDistance", "Shortcut_Mesh_MergeDistance")});
    Menu("MeshDeleteMenu", "Delete", {200, 400}, {
        Item("", Icon::Vertex, "Vertices", "DeleteVertices"), Item("", Icon::Edge, "Edges", "DeleteEdges"), Item("", Icon::Face, "Faces", "DeleteFaces"), Item("", Icon::Face, "Only faces", "DeleteOnlyFaces").Tip("The edges stay as wires"), Group(),
        Item("", Icon::Dissolve, "Dissolve", "DissolveSelection", "Shortcut_Mesh_Dissolve").Tip("Removes what is selected without a hole"), Item("", Icon::Vertex, "Dissolve vertices", "DissolveVertices"), Item("", Icon::Edge, "Dissolve edges", "DissolveEdges"), Item("", Icon::Face, "Dissolve faces", "DissolveFaces"),
        Item("", Icon::Smooth, "Dissolve flat places", "DissolveFlat").Tip("Joins everything that lies in one plane"), Group(),
        Item("", Icon::Merge, "Collapse edges", "CollapseEdges").Tip("Connected edges become one vertex")});
    Menu("VertexMenu", "Vertices", {200, 400}, {
        Item("", Icon::Extrude, "Extrude", "ExtrudeTool", "Shortcut_Mesh_Extrude"), Item("", Icon::Bevel, "Bevel corners", "BevelVerticesTool", "Shortcut_Mesh_BevelVertices"), Item("", Icon::Edge, "Connect", "ConnectVertices", "Shortcut_Mesh_Connect"),
        Item("", Icon::Fill, "Make an edge or a face", "FillFaces", "Shortcut_Mesh_Fill"), Group(),
        Sub(Icon::Merge, "Merge", "MergeMenu"), Item("", Icon::Dissolve, "Dissolve", "DissolveVertices"), Item("", Icon::Delete, "Delete", "DeleteVertices")});
    Menu("EdgeMenu", "Edges", {200, 400}, {
        Item("", Icon::Extrude, "Extrude", "ExtrudeTool", "Shortcut_Mesh_Extrude"), Item("", Icon::Bevel, "Bevel", "BevelTool", "Shortcut_Mesh_Bevel"), Item("", Icon::LoopCut, "Loop cut", "LoopCutTool", "Shortcut_Mesh_LoopCut"),
        Item("", Icon::Subdivide, "Subdivide", "SubdivideMesh", "Shortcut_Mesh_Subdivide"), Item("", Icon::Fill, "Fill", "FillFaces", "Shortcut_Mesh_Fill"), Group(),
        Item("", Icon::Merge, "Collapse", "CollapseEdges"), Item("", Icon::Dissolve, "Dissolve", "DissolveEdges"), Item("", Icon::Delete, "Delete", "DeleteEdges")});
    Menu("FaceMenu", "Faces", {200, 400}, {
        Item("", Icon::Extrude, "Extrude", "ExtrudeTool", "Shortcut_Mesh_Extrude"), Item("", Icon::Extrude, "Extrude each face", "ExtrudeFacesTool", "Shortcut_Mesh_ExtrudeFaces"), Item("", Icon::Inset, "Inset", "InsetTool", "Shortcut_Mesh_Inset"), Item("", Icon::Inset, "Inset each face", "InsetFacesTool", "Shortcut_Mesh_InsetFaces"), Group(),
        Item("", Icon::Mesh, "Triangulate", "Triangulate", "Shortcut_Mesh_Triangulate"), Item("", Icon::Mesh, "Triangles to quads", "JoinQuads", "Shortcut_Mesh_Quads"), Item("", Icon::Picture, "Place the texture again", "ProjectTexture", "Shortcut_Mesh_Texture"), Item("", Icon::Mesh, "Separate to a new object", "SeparateSelection", "Shortcut_Mesh_Separate"), Group(),
        Item("", Icon::Dissolve, "Dissolve", "DissolveFaces"), Item("", Icon::Delete, "Delete", "DeleteFaces")});
    Menu("NormalsMenu", "Normals and shading", {200, 400}, {
        Item("", Icon::FlipNormals, "Recalculate normals", "RecalculateNormals", "Shortcut_Mesh_Recalculate"), Item("", Icon::FlipNormals, "Flip normals", "FlipNormals", "Shortcut_Mesh_Flip"), Group(),
        Item("", Icon::Smooth, "Shade smooth", "ShadeSmooth", "Shortcut_Mesh_Smooth"), Item("", Icon::Face, "Shade flat", "ShadeFlat", "Shortcut_Mesh_Flat")});
    Menu("MeshSelectMenu", "Select in the mesh", {200, 400}, {
        Item("", Icon::Select, "All", "SelectAll", "Shortcut_Selection_All"), Item("", Icon::Close, "Nothing", "DeselectAll", "Shortcut_Selection_None"), Item("", Icon::Swap, "Invert", "InvertSelection", "Shortcut_Mesh_Invert"), Item("", Icon::Select, "Rectangle", "BoxSelect", "Shortcut_Selection_Box"), Group(),
        Item("", Icon::Link, "Connected", "SelectLinked", "Shortcut_Mesh_Linked"), Item("", Icon::Add, "Grow", "GrowSelection", "Shortcut_Mesh_Grow"), Item("", Icon::Minimize, "Shrink", "ShrinkSelection", "Shortcut_Mesh_Shrink")});
    Menu("ApplyMenu", "Apply", {200, 400}, {
        Item("", Icon::Move, "Location", "ApplyLocation").Tip("The origin goes to the middle of the world"), Item("", Icon::Rotate, "Rotation", "ApplyRotation"), Item("", Icon::Scale, "Scale", "ApplyScale"), Group(),
        Item("", Icon::Check, "Rotation and scale", "ApplyTransform", "Shortcut_Object_Apply"), Item("", Icon::Check, "All transforms", "ApplyAllTransforms")});
    Menu("MirrorMenu", "Mirror", {200, 400}, {
        Item("", Icon::FlipNormals, "Along X", "MirrorX", "Shortcut_Object_MirrorX"), Item("", Icon::FlipNormals, "Along Y", "MirrorY", "Shortcut_Object_MirrorY"), Item("", Icon::FlipNormals, "Along Z", "MirrorZ", "Shortcut_Object_MirrorZ")});
    {
        Node canvas("CanvasPanel");
        canvas.Add({Panel("Panel", Colors::Raised, {12, 10, 12, 12}, 7).Set("OutlineThickness", BppValue(1.0f)).Set("OutlineColor", Colors::Line).Auto({200, 200}).Add({
            Node("SizeBox", "ListSize").Set("WidthOverride", BppValue(264.0f)).Add({Column("Rows")})})});
        Page("SnapMenu", "Snapping", "StudioMenu", std::move(canvas));
    }
    // The menu of the right button. Rows with an arrow slide out more commands.
    Menu("EditMenu", "Edit mesh", {270, 570}, {
        Item("", Icon::Search, "Search a command", "OpenCommandPalette", "Shortcut_View_Commands"), Group(),
        Item("", Icon::Extrude, "Extrude", "ExtrudeTool", "Shortcut_Mesh_Extrude"), Item("", Icon::Inset, "Inset", "InsetTool", "Shortcut_Mesh_Inset"), Item("", Icon::Bevel, "Bevel", "BevelTool", "Shortcut_Mesh_Bevel"),
        Item("", Icon::LoopCut, "Loop cut", "LoopCutTool", "Shortcut_Mesh_LoopCut"), Item("", Icon::Subdivide, "Subdivide", "SubdivideMesh", "Shortcut_Mesh_Subdivide"), Item("", Icon::Fill, "Fill", "FillFaces", "Shortcut_Mesh_Fill"),
        Item("", Icon::Scale, "Move along normals", "AlongNormalsTool", "Shortcut_Mesh_AlongNormals"), Group(),
        Sub(Icon::Vertex, "Vertices", "VertexMenu"), Sub(Icon::Edge, "Edges", "EdgeMenu"), Sub(Icon::Face, "Faces", "FaceMenu"), Sub(Icon::FlipNormals, "Normals and shading", "NormalsMenu"), Sub(Icon::Select, "Select", "MeshSelectMenu"), Group(),
        Item("", Icon::Proportional, "Proportional editing", "ToggleProportional", "Shortcut_Mesh_Proportional"), Item("", Icon::XRay, "X-ray", "ToggleXRay", "Shortcut_Mesh_XRay"), Group(),
        Sub(Icon::Merge, "Merge", "MergeMenu"), Sub(Icon::Delete, "Delete", "MeshDeleteMenu")});
    Menu("ObjectMenu", "Object", {200, 400}, {
        Item("", Icon::Search, "Search a command", "OpenCommandPalette", "Shortcut_View_Commands"),
        Item("", Icon::EditMode, "Edit Mode", "ToggleEditMode", "Shortcut_Edit_Mode"), Group(),
        Item("", Icon::Add, "Duplicate", "Duplicate", "Shortcut_Selection_Duplicate"), Item("", Icon::Layout, "Copies in a row", "ArrayTool", "Shortcut_Object_Array"),
        Item("", Icon::Merge, "Join", "JoinObjects", "Shortcut_Object_Join"), Item("", Icon::Delete, "Delete", "DeleteSelection", "Shortcut_Selection_Delete"), Group(),
        Item("", Icon::List, "Attach to the active object", "ParentSelection", "Shortcut_Object_Parent"), Item("", Icon::List, "Detach from the parent", "UnparentSelection", "Shortcut_Object_Unparent"), Item("", Icon::Cube, "Save as prefab", "SavePrefab", "Shortcut_Object_Prefab"), Group(),
        Item("", Icon::Lock, "Lock or unlock", "ToggleLock", "Shortcut_Object_Lock"), Item("", Icon::Folder, "Put into a folder", "MoveToFolder", "Shortcut_Object_Folder"), Item("", Icon::Copy, "Copy properties", "CopyProperties", "Shortcut_Object_CopyProperties"), Item("", Icon::Check, "Paste properties", "PasteProperties", "Shortcut_Object_PasteProperties"), Group(),
        Sub(Icon::Scale, "Apply", "ApplyMenu"), Sub(Icon::FlipNormals, "Mirror", "MirrorMenu"), Item("", Icon::Vertex, "Origin to the middle", "OriginToGeometry", "Shortcut_Object_Origin"),
        Item("", Icon::Import, "Drop to the surface below", "DropToFloor", "Shortcut_Object_Drop"), Group(),
        Item("", Icon::Smooth, "Shade smooth", "ShadeSmooth", "Shortcut_Object_ShadeSmooth"), Item("", Icon::Face, "Shade flat", "ShadeFlat", "Shortcut_Object_ShadeFlat")});
}
// ---- Areas -----------------------------------------------------------------
/** First row of an area. AreaFrame moves it into the header beside the button for the editor. */
Node Header(std::vector<Node> items) {
    auto row = Node("HorizontalBox", "HeaderItems");
    row.Add(std::move(items));
    return row.Size(0, 26);
}
Node HeaderIcon(const char* name, const char* icon, const char* className, const char* function, const char* tip) {
    // Names are for buttons that the program enables or marks. All others are instances of the template.
    if (!*name) return Use("HeaderButton").With("Icon", "Icon", BppValue(icon)).Text("Action", std::string(className) + "." + function).Tip(tip).Size(28, 22).Pad({1, 2, 1, 2});
    return Flat(name, Picture("", icon, 16, Colors::Soft)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, className, function).Tip(tip).Size(28, 22).Pad({1, 2, 1, 2});
}
Node HeaderText(const char* name, const char* text, const char* className, const char* function) {
    if (!*name) return Use("HeaderWord").Text("Label", text).Text("Action", std::string(className) + "." + function).Pad({1, 2, 1, 2});
    return Flat(name, Text("", text, 12, Colors::Soft)).Set("ContentPadding", FMargin(8, 0, 8, 0)).On(Slot::OnClicked, className, function).Pad({1, 2, 1, 2});
}
void AreaPages() {
    Page("AreaFrame", "Area", "StudioWidget", Column().Add({
        Panel("HeaderBar", Colors::Panel, {4, 0, 0, 0}).Size(0, 28).Add({Box().Add({
            Flat("EditorButton", Box().Add({Picture("EditorIcon", Icon::Layout, 16, Colors::Accent), Text("EditorName", "Editor", 12, Colors::Ink).Pad({7, 0, 0, 0}), Picture("", Icon::Expand, 12, Colors::Muted).Pad({5, 0, 0, 0})}))
                .Set("ContentPadding", FMargin(7, 0, 5, 0)).On(Slot::OnClicked, "AreaFrame", "OpenEditorMenu").Tip("Choose what this area shows").Pad({0, 3, 4, 3}),
            Node("SizeBox", "HeaderHost").Fill(), Picture("FloatGrip", Icon::Move, 16, Colors::Muted).Pad({12, 0, 6, 0}).Collapsed(),
            Panel("", Colors::Panel, {0, 0, 4, 0}).Size(34, 0).Add({Flat("MenuButton", Picture("", Icon::More, 16, Colors::Soft)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, "AreaFrame", "OpenAreaMenu").Tip("Split, join, swap, maximize or close this area")})})}),
        Node("SizeBox", "Body").Fill()}));
    // ---- Viewport
    Node canvas("CanvasPanel");
    const auto axis = [](const char* name, const FLinearColor& color) { return Node("Image", name).Color(color).At({0, 0}, {0, 0, 10, 2}).Collapsed(); };
    auto info = Node("HorizontalBox", "ViewInfo").At({0, 0, 1, 0}, {float(ModeWidth + 24), 10, 14, 24});
    info.Data.VisibilityState = Visibility::HitTestInvisible;
    // The scene behind the text may be as bright as the sky.
    info.Add({Panel("", {.02f, .025f, .035f, .93f}, {9, 0, 10, 0}, 6).Add({Box().Add({
        Picture("ViewIcon", Icon::Camera, 16, Colors::Ink).Pad({0, 0, 8, 0}), Text("ViewTitle", "Perspective", 12, Colors::Ink).Pad({0, 0, 22, 0}), Text("ViewHint", "", 12, Colors::Soft)})})});
    canvas.Add({axis("AxisX", Colors::AxisX), axis("AxisY", Colors::AxisY), axis("AxisZ", Colors::AxisZ), std::move(info)}).Add(EditModeWidgets());
    Node tabs("SegmentedControl", "DocumentTabs");
    tabs.Set("Options", BppValue(std::string("Level\nPrefab"))).Set("FontSize", BppValue(12.0f)).Set("BackgroundColor", Colors::Field).Set("SelectedColor", Colors::AccentDark).On(Slot::OnSelectionChanged, "ViewportPanel", "DocumentChosen").At({0, 1, 0, 1}, {12, -36, 200, 24}).Collapsed();
    canvas.Add({std::move(tabs)});
    const auto menu = [](const char* name, const char* text, const char* function) { return HeaderText(name, text, "ViewportPanel", function); };
    const auto small = [](const char* name, const char* icon, const char* action, const char* command) { return Use("HeaderButton", name).With("Icon", "Icon", BppValue(icon)).Text("Action", action).Text("Command", command).Size(28, 22).Pad({1, 2, 1, 2}); };
    canvas.Add({Panel("SidePanel", Colors::Raised, {10, 8, 10, 10}, 7).Set("OutlineThickness", BppValue(1.0f)).Set("OutlineColor", Colors::Line).At({1, 0, 1, 0}, {-246, 42, 236, 240}).Collapsed().Add({Column("SideRows")})});
    Node shading("SegmentedControl", "Shading");
    shading.Set("Options", BppValue(std::string("Lit\nUnlit\nNormals"))).Set("FontSize", BppValue(12.0f)).Set("BackgroundColor", Colors::Field).Set("SelectedColor", Colors::AccentDark).On(Slot::OnSelectionChanged, "ViewportPanel", "ShadingChosen").Size(186, 22).Middle().Pad({4, 0, 4, 0});
    Page("ViewportPanel", "3D Viewport", "AreaPanel", Column().Add({
        Header({menu("ViewMenuButton", "View", "OpenViewMenu"), menu("SelectMenuButton", "Select", "OpenSelectMenu"), menu("AddMenuButton", "Add", "OpenAddMenu"), menu("HandlesButton", "Handles", "OpenHandles").Tip("Handles, axes and pivot"), Line(true).Pad({5, 6, 5, 6}),
            small("SnapSwitch", Icon::Snap, "StudioUI.ToggleSnap", "Transform.Snap"),
            Flat("SnapButton", Box().Add({Text("SnapText", "Steps", 12, Colors::Soft), Picture("", Icon::Expand, 12, Colors::Muted).Pad({4, 0, 0, 0})})).Set("ContentPadding", FMargin(5, 0, 4, 0)).Click("OpenSnapMenu").Tip("What snapping does: steps or other things, for moving, turning and scaling").Pad({0, 2, 1, 2}),
            Space(), small("SearchButton", Icon::Search, "StudioUI.OpenCommandPalette", "View.Commands"), std::move(shading), small("SideButton", Icon::Details, "StudioUI.ToggleViewPanel", "View.Side")}),
        std::move(canvas.Fill())}));
    // ---- Outliner
    Page("OutlinerPanel", "Outliner", "AreaPanel", Column().Add({
        Header({Search("OutlinerSearch", "Search objects", "OutlinerPanel", "SearchObjects").Size(0, 22).Middle().Fill(), Text("ObjectCount", "0", 11, Colors::Muted).Pad({10, 0, 4, 0}), HeaderIcon("FilterButton", Icon::Filter, "OutlinerPanel", "OpenFilter", "Filter, order and folders")}),
        Panel("", Colors::Panel, {6, 2, 6, 6}).Fill().Add({List("Outliner", "OutlinerPanel", "SelectionChanged", "ObjectActivated", 24).Set("MultiSelect", BppValue(true))})}));
    Page("DetailsPanel", "Details", "StudioWidget", Details());
    PlainColors("DetailsPanel");
    // ---- Content browser
    Node tiles("ScrollBox", "TileScroll");
    tiles.Add({Node("WrapBox", "Tiles").Set("InnerSlotPadding", BppValue(std::string("6 6")))});
    Page("ContentPanel", "Content browser", "AreaPanel", Column().Add({
        Header({HeaderIcon("", Icon::Up, "StudioUI", "ParentFolder", "Parent folder"), HeaderIcon("", Icon::Refresh, "StudioUI", "Rescan", "Read the folder again"),
            HeaderText("EngineButton", "Engine files", "StudioUI", "ToggleEngineFolder").Tip("Browse the whole Engine folder"),
            Text("PathText", "Content", 13, Colors::Ink).Fill().Pad({8, 0, 6, 0}), Text("ContentInfo", "", 12, Colors::Muted).Pad({0, 0, 12, 0}),
            Search("AssetSearch", "Search files", "ContentPanel", "SearchAssets").Size(180, 22).Middle().Pad({0, 0, 6, 0}),
            Action("NewClassButton", "", Icon::Add, "C++ class").Set("ContentPadding", FMargin(9, 0, 10, 0)).Click("NewScript").Size(0, 22).Middle().Pad({0, 0, 4, 0})}),
        Panel("", Colors::Panel, {8, 4, 8, 8}).Fill().Add({Box().Add({
            List("Folders", "ContentPanel", "FolderChosen", nullptr, 25).Set("IconColor", Colors::Rgb(0xE3B45B)).Size(198, 0).Pad({0, 0, 12, 0}), tiles.Fill()})})}));
    // ---- Text editor. Line numbers and the text are created by TextPanel.
    Node files("ComboBoxString", "Files");
    files.Set("Placeholder", BppValue("Open a file")).Set("ForegroundColor", Colors::Ink).Set("FontSize", BppValue(12.0f)).On(Slot::OnSelectionChanged, "TextPanel", "FileChosen").On(Slot::OnOpening, "TextPanel", "ListFiles").Size(0, 22).Middle().Fill();
    Page("TextPanel", "Text editor", "AreaPanel", Column().Add({
        Header({std::move(files), HeaderIcon("SaveButton", Icon::Save, "TextPanel", "Save", "Save  (Ctrl+S)").Pad({5, 2, 1, 2}), HeaderIcon("", Icon::Add, "StudioUI", "NewScript", "New C++ class"),
            Text("Notice", "", 12, Colors::Muted).Set("Justification", BppValue(2)).Size(200, 15).Pad({6, 0, 6, 0})}),
        Box().Fill().Add({Node("SizeBox", "NumberHost").Size(48, 0), Node("SizeBox", "TextHost").Fill()})}));
    // ---- Material editor. The nodes and the field for code are created by MaterialPanel.
    Node shapes("ComboBoxString", "ShapeChoice");
    shapes.Set("ForegroundColor", Colors::Ink).Set("FontSize", BppValue(12.0f)).On(Slot::OnSelectionChanged, "MaterialPanel", "ShapeChosen").Tip("Shape of the preview").Size(0, 24).Pad({8, 6, 8, 6});
    Page("MaterialPanel", "Material editor", "AreaPanel", Column().Add({
        Header({Flat("ChooseButton", Box().Add({Text("NameText", "Choose a material", 12, Colors::Ink), Picture("", Icon::Expand, 12, Colors::Muted).Pad({5, 0, 0, 0})})).Set("ContentPadding", FMargin(8, 0, 6, 0)).On(Slot::OnClicked, "MaterialPanel", "ChooseMaterial").Tip("Choose a material of the project").Pad({1, 2, 5, 2}),
            HeaderIcon("", Icon::Add, "MaterialPanel", "ChooseNew", "New material, function or instance"), HeaderIcon("SaveButton", Icon::Save, "MaterialPanel", "Save", "Save  (Ctrl+S)"),
            HeaderIcon("", Icon::Undo, "MaterialPanel", "Undo", "Undo a change of the nodes  (Ctrl+Z)"), HeaderIcon("", Icon::Redo, "MaterialPanel", "Redo", "Redo  (Ctrl+Y)"),
            HeaderText("", "Add node", "MaterialPanel", "AddNode").Tip("Space or a right click opens the same list"), HeaderText("", "Assign", "MaterialPanel", "Assign").Tip("Save and give the material to the selected objects"),
            Text("Notice", "", 12, Colors::Muted).Set("Justification", BppValue(2)).Fill().Pad({6, 5, 8, 0})}),
        Box().Fill().Add({
            Node("SizeBox", "SideBox").Size(252, 0).Add({Panel("", Colors::Panel).Add({Column().Add({
                Node("Image", "PreviewPicture").Size(0, 252).Collapsed(), std::move(shapes),
                Node("ScrollBox", "Scroll").Fill().Add({Column("Rows").Pad({8, 0, 8, 4}),
                    Node("ColorPicker", "NodeColor").Set("ShowAlpha", BppValue(false)).On(Slot::OnValueChanged, "MaterialPanel", "ColorChanged").Size(0, 150).Pad({8, 4, 8, 6}).Collapsed(),
                    Node("SizeBox", "CodeHost").Size(0, 170).Pad({8, 4, 8, 6}).Collapsed()})})})}),
            Node("SizeBox", "CanvasHost").Fill()})}));
    // ---- Graph editor: behavior trees and other assets made of nodes.
    Page("GraphPanel", "Graph editor", "AreaPanel", Column().Add({
        Header({Flat("ChooseButton", Box().Add({Text("NameText", "Choose an asset", 12, Colors::Ink), Picture("", Icon::Expand, 12, Colors::Muted).Pad({5, 0, 0, 0})})).Set("ContentPadding", FMargin(8, 0, 6, 0)).On(Slot::OnClicked, "GraphPanel", "ChooseAsset").Tip("Choose a behavior tree or another asset with nodes").Pad({1, 2, 5, 2}),
            HeaderIcon("", Icon::Add, "GraphPanel", "ChooseNew", "New asset with nodes"), HeaderIcon("SaveButton", Icon::Save, "GraphPanel", "Save", "Save  (Ctrl+S)"),
            HeaderIcon("", Icon::Undo, "GraphPanel", "Undo", "Undo  (Ctrl+Z)"), HeaderIcon("", Icon::Redo, "GraphPanel", "Redo", "Redo  (Ctrl+Y)"),
            HeaderText("", "Add node", "GraphPanel", "AddNode").Tip("Space or a right click opens the same list"),
            Flat("", Text("UseText", "Use", 12, Colors::Soft)).Set("ContentPadding", FMargin(8, 0, 8, 0)).On(Slot::OnClicked, "GraphPanel", "Use").Tip("Save it and give it to the active object").Pad({1, 2, 1, 2}),
            Text("Notice", "", 12, Colors::Muted).Set("Justification", BppValue(2)).Fill().Pad({6, 5, 8, 0})}),
        Box().Fill().Add({
            Node("SizeBox", "SideBox").Size(252, 0).Add({Panel("", Colors::Panel).Add({Node("ScrollBox", "Scroll").Fill().Add({Column("Rows").Pad({8, 6, 8, 4})})})}),
            Node("SizeBox", "CanvasHost").Fill()})}));
    // ---- Animation editor. The time line, the curves and the nodes are created by AnimationPanel.
    {
        const auto icon = [](const char* name, const char* iconName, const char* picture, const char* function, const char* tip) { return Flat(name, Picture(iconName, picture, 16, Colors::Soft)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, "AnimationPanel", function).Tip(tip).Size(30, 26).Pad({1, 0, 1, 0}); };
        Page("AnimationPanel", "Animation editor", "AreaPanel", Column().Add({
            Header({Flat("ChooseButton", Box().Add({Text("NameText", "Choose an animation", 12, Colors::Ink), Picture("", Icon::Expand, 12, Colors::Muted).Pad({5, 0, 0, 0})})).Set("ContentPadding", FMargin(8, 0, 6, 0)).On(Slot::OnClicked, "AnimationPanel", "ChooseAsset").Tip("Choose an animation or animation graph").Pad({1, 2, 5, 2}),
                HeaderIcon("", Icon::Add, "AnimationPanel", "ChooseNew", "New animation or animation graph"), HeaderIcon("SaveButton", Icon::Save, "AnimationPanel", "Save", "Save  (Ctrl+S)"),
                HeaderIcon("", Icon::Undo, "AnimationPanel", "Undo", "Undo  (Ctrl+Z)"), HeaderIcon("", Icon::Redo, "AnimationPanel", "Redo", "Redo  (Ctrl+Y)"),
                HeaderText("", "Add", "AnimationPanel", "AddThing").Tip("Event, curve, node, state or place"), HeaderText("", "Assign", "AnimationPanel", "Assign").Tip("Save and give it to the active character"),
                Flat("BackButton", Box().Add({Picture("", Icon::Left, 14, Colors::Accent).Pad({0, 0, 5, 0}), Text("BackText", "Back", 12, Colors::Ink)})).Set("ContentPadding", FMargin(7, 0, 8, 0)).On(Slot::OnClicked, "AnimationPanel", "Back").Tip("Back to the nodes").Pad({6, 2, 2, 2}).Collapsed(),
                Text("Notice", "", 12, Colors::Muted).Set("Justification", BppValue(2)).Fill().Pad({6, 5, 8, 0})}),
            Box().Fill().Add({
                Node("SizeBox", "SideBox").Size(252, 0).Add({Panel("", Colors::Panel).Add({Column().Add({
                    Node("Image", "PreviewPicture").Size(0, 252).Collapsed(),
                    Box().Size(0, 32).Pad({6, 3, 6, 3}).Add({icon("", "", Icon::Home, "ToStart", "Go to the start"), icon("PlayButton", "PlayIcon", Icon::Pause, "TogglePlay", "Play or pause  (Space)"), icon("LoopButton", "", Icon::Refresh, "ToggleLoop", "Repeat"),
                        icon("BonesButton", "", Icon::List, "ToggleBones", "Show the bones"), icon("", "", Icon::Character, "ChooseCharacter", "Choose the character"), Number("SpeedBox", 0, 4, .05, 2, nullptr).On(Slot::OnValueChanged, "AnimationPanel", "SpeedChanged").Tip("Speed of the preview").Fill().Pad({5, 1, 0, 1})}),
                    Node("ScrollBox", "Scroll").Fill().Add({Column("Rows").Pad({8, 0, 8, 4})})})})}),
                Column().Fill().Add({Node("SizeBox", "MainHost").Fill(1.6f), Node("SizeBox", "LowerHost").Fill(1)})})}));
    }
    // ---- Console
    Page("ConsolePanel", "Console", "AreaPanel", Column().Add({
        Header({Search("FilterBox", "Filter", "ConsolePanel", "FilterChanged").Size(0, 22).Middle().Fill(), HeaderText("", "Clear", "ConsolePanel", "Clear").Tip("Remove all lines").Pad({6, 2, 2, 2})}),
        Node("SizeBox", "OutputHost").Fill(), Panel("", Colors::Panel, {6, 4, 6, 4}).Size(0, 34).Add({Node("SizeBox", "InputHost")})}));
    // ---- Statistics
    Page("StatisticsPanel", "Statistics", "AreaPanel", Panel("", Colors::Panel, {6, 4, 6, 6}).Add({Node("ScrollBox", "Scroll")}));
}
/** Menus of areas, borders, workspaces and of the header of the viewport. */
void AreaMenus() {
    const auto run = [](const char* icon, const char* text, const char* command) { return Item("", icon, text, "", (std::string("Shortcut_") + command).c_str()); };
    const auto area = [](const char* name, const char* icon, const char* text, const char* function, const char* argument = nullptr) {
        return Item(name, icon, text, std::string("AreaManager.") + function + (argument ? "(" + std::string(argument) + ")" : ""));
    };
    const auto caption = [](const char* name, const char* text) { return Text(name, text, 11, Colors::Muted, true).Pad({10, 4, 10, 6}); };
    const auto editor = [&](const char* id, const char* icon, const char* text) { return area(("Editor_" + std::string(id)).c_str(), icon, text, "ChooseEditor", id); };
    Menu("EditorMenu", "Editors", {200, 200}, {
        caption("", "Scene"), editor("Viewport", Icon::Monitor, "3D Viewport"), editor("Outliner", Icon::List, "Outliner"), editor("Properties", Icon::Details, "Properties"), Group(),
        caption("", "Files"), editor("Content", Icon::Drawer, "Content Browser"), editor("Text", Icon::Code, "Text Editor"), editor("Material", Icon::Material, "Material Editor"), editor("Animation", Icon::Play, "Animation Editor"), editor("Graph", Icon::Modifier, "Graph Editor"), Group(),
        caption("", "Developer"), editor("Console", Icon::Console, "Console"), editor("Statistics", Icon::Chart, "Statistics")});
    Menu("AreaMenu", "Area", {200, 200}, {
        area("SplitVerticalButton", Icon::SplitVertical, "Split left and right", "SplitVertical"), area("SplitHorizontalButton", Icon::SplitHorizontal, "Split above and below", "SplitHorizontal"), Group(),
        area("JoinLeftButton", Icon::Left, "Join with the left area", "JoinArea", "Left"), area("JoinRightButton", Icon::Next, "Join with the right area", "JoinArea", "Right"),
        area("JoinTopButton", Icon::Up, "Join with the area above", "JoinArea", "Top"), area("JoinBottomButton", Icon::Down, "Join with the area below", "JoinArea", "Bottom"), Group(),
        area("SwapButton", Icon::Swap, "Swap with the next area", "SwapNext"), area("FloatButton", Icon::Float, "Float above the others", "ToggleFloating"),
        area("MaximizeButton", Icon::Maximize, "Maximize", "ToggleMaximize").Tip("The same key restores all areas"), Group(),
        area("CloseButton", Icon::Close, "Close area", "CloseArea")});
    Menu("BorderMenu", "Border", {200, 200}, {
        area("", Icon::SplitVertical, "Split left and right", "SplitVertical"), area("", Icon::SplitHorizontal, "Split above and below", "SplitHorizontal"), Group(),
        area("FirstButton", Icon::Merge, "Join: keep the first area", "BorderKeepFirst"), area("SecondButton", Icon::Merge, "Join: keep the second area", "BorderKeepSecond"), Group(),
        area("", Icon::Swap, "Swap areas", "BorderSwap")});
    Menu("WorkspaceMenu", "Workspace", {200, 40}, {
        caption("Caption", "Workspace"), area("", Icon::Rename, "Rename", "RenameWorkspace"), area("", Icon::Copy, "Duplicate", "DuplicateWorkspace"), area("", Icon::Reset, "Reset the areas", "ResetWorkspace"),
        area("DeleteButton", Icon::Delete, "Delete", "DeleteWorkspace"), Group(),
        caption("", "Add"), area("", Icon::Layout, "Layout", "AddWorkspace", "Layout"), area("", Icon::EditMode, "Modeling", "AddWorkspace", "Modeling"), area("", Icon::Code, "Scripting", "AddWorkspace", "Scripting"), area("", Icon::Chart, "Debug", "AddWorkspace", "Debug"), Group(),
        area("", Icon::Reset, "Restore all workspaces", "ResetAllWorkspaces")});
    Menu("ViewMenu", "View", {200, 200}, {
        run(Icon::Home, "Reset view", "Camera_Reset"), run(Icon::Grid, "Show all objects", "Camera_FrameAll"), run(Icon::Focus, "Focus on the selection", "Selection_Focus"), Group(),
        run(Icon::Plane, "Perspective or orthographic", "Camera_Ortho"), run(Icon::Monitor, "Front", "Camera_Front"), run(Icon::Monitor, "Right", "Camera_Right"), run(Icon::Monitor, "Top", "Camera_Top"), run(Icon::Monitor, "Opposite side", "Camera_Opposite"), Group(),
        run(Icon::Physics, "Show colliders", "View_Colliders"), run(Icon::Physics, "Physics debugger", "View_Physics"), run(Icon::Character, "Show bones", "View_Bones"), run(Icon::Grid, "Show navigation mesh", "View_Navigation"), run(Icon::Eye, "Paths and senses", "View_Characters"), Group(),
        run(Icon::Shading, "Kinds of view", "View_Modes"), run(Icon::Monitor, "Shape of the picture", "View_Frame"), run(Icon::Grid, "Grid", "View_Grid"), run(Icon::Monitor, "Safe frames", "View_SafeFrames"), run(Icon::Scale, "Ruler", "View_Ruler"), Group(),
        run(Icon::Camera, "Look through a camera", "Camera_Preview"), run(Icon::Maximize, "Maximize the area", "Area_Maximize")});
    Menu("SelectMenu", "Select", {200, 200}, {
        run(Icon::Select, "All", "Selection_All"), run(Icon::Close, "Nothing", "Selection_None"), Item("", Icon::Select, "Rectangle", "BoxSelect", "Shortcut_Selection_Box"), Group(),
        run(Icon::Hidden, "Hide the selection", "Selection_Hide"), run(Icon::Hidden, "Hide everything else", "Selection_HideOthers"), run(Icon::Eye, "Show all hidden objects", "Selection_ShowAll")});
    Node name("EditableTextBox", "NameBox");
    name.Data.HintText = "Name";
    name.Set("BackgroundColor", Colors::Field).Set("SelectAllOnFocus", BppValue(true)).Set("MaxLength", BppValue(40)).On(Slot::OnTextCommitted, "WorkspaceWindow", "NameEntered").Size(0, 32).Pad({0, 10, 0, 0});
    Window("UnsavedWindow", "Save changes?", Icon::Save, {470, 270}, Column().Pad({20, 18, 20, 16}).Add({
        Text("", "These have changes that are not saved:", 13, Colors::Soft), Text("Names", "", 13, Colors::Ink).Fill().Align(H::HAlign_Fill, V::VAlign_Top).Pad({0, 10, 0, 0}),
        Box().Size(0, 32).Add({Action("", "", "", "Do not save").On(Slot::OnClicked, "StudioUI", "AnswerSaving", {BppValue(2)}).Tip("The changes are lost"), Space(), Action("", "", "", "Cancel").On(Slot::OnClicked, "StudioUI", "AnswerSaving", {BppValue(0)}).Pad({0, 0, 8, 0}), Action("", "", "", "Save", true).On(Slot::OnClicked, "StudioUI", "AnswerSaving", {BppValue(1)})})}));
    Window("WorkspaceWindow", "Rename workspace", Icon::Layout, {420, 190}, Column().Pad({20, 18, 20, 16}).Add({
        Text("", "Name of the workspace", 13, Colors::Soft), name, Space(),
        Box().Size(0, 32).Add({Space(), Action("CancelButton", "", "", "Cancel").On(Slot::OnClicked, "WorkspaceWindow", "Close").Pad({0, 0, 8, 0}), Action("ApplyButton", "", "", "Rename", true).On(Slot::OnClicked, "WorkspaceWindow", "Apply")})}));
}
void MainPage() {
    Node canvas("CanvasPanel");
    canvas.Add({Node("SizeBox", "AreaHost").At({0, 0, 1, 1}, {0, float(TopHeight), 0, float(StatusHeight)}), StatusBar(), Toolbar(), TitleBar()});
    Page("MainHud", "HUD", "StudioWidget", std::move(canvas));
}
void Menus() {
    constexpr float top = TitleHeight + 2;
    Menu("FileMenu", "File", {116, top}, {
        Item("ProjectsButton", Icon::Folder, "Projects", "OpenProjects", "Shortcut_Project_Open"), Item("GameButton", Icon::Monitor, "Game settings", "OpenGameSettings", "Shortcut_Project_Game"), Group(),
        Item("NewButton", Icon::Add, "New level", "NewLevel", "Shortcut_Scene_New"), Item("DocumentsButton", Icon::Scene, "Levels and prefabs", "OpenDocuments", "Shortcut_Scene_Documents"), Item("CopiesButton", Icon::Refresh, "Copies of the editor", "OpenBackups"), Item("ProjectCopiesButton", Icon::Refresh, "Copies of the project", "OpenProjectCopies"), Item("CheckButton", Icon::Check, "Check the assets", "CheckAssets"),
        Item("OpenButton", Icon::Open, "Open saved level", "LoadScene", "Shortcut_Scene_Open"), Item("SaveButton", Icon::Save, "Save level", "SaveScene", "Shortcut_Scene_Save"), Item("SaveAsButton", Icon::Copy, "Save level as", "SaveSceneAs", "Shortcut_Scene_SaveAs"), Item("SaveAllButton", Icon::Save, "Save everything", "SaveEverything", "Shortcut_Scene_SaveAll"), Group(),
        Item("ImportButton", Icon::Import, "Import", "OpenImport", "Shortcut_View_Import"), Item("ExportButton", Icon::Export, "Export", "OpenExport", "Shortcut_Scene_Export"), Item("SaveAssetButton", Icon::Mesh, "Save selection as asset", "SaveSelectionAsAsset"), Item("ConvertButton", Icon::Refresh, "Convert old files", "ConvertOldFiles"), Group(), Item("TexturesButton", Icon::Picture, "Textures", "OpenLibrary", "Shortcut_View_Textures"), Group(),
        Item("SettingsButton", Icon::Settings, "Settings", "OpenSettings", "Shortcut_View_Settings"), Item("KeysButton", Icon::Keyboard, "Key bindings", "OpenKeyBindings", "Shortcut_View_Keys"),
        Item("HelpButton", Icon::Help, "Help", "OpenHelp", "Shortcut_View_Help"), Group(), Item("ExitButton", Icon::Exit, "Exit", "Exit", "Shortcut_Window_Exit")});
    Menu("AddMenu", "Add", {168, top}, {
        Sub(Icon::Mesh, "Mesh", "MeshMenu", "MeshButton"), Sub(Icon::Light, "Light", "LightMenu", "LightButton"), Sub(Icon::Camera, "Camera", "CameraMenu", "CameraButton"), Group(), Item("LandscapeButton", Icon::Plane, "Landscape", "AddLandscape"), Item("PlantsButton", Icon::World, "Plants", "AddPlants"), Item("PathButton", Icon::Edge, "Path or road", "AddPath"), Group(),
        Item("DemoButton", Icon::Physics, "Physics demo", "PhysicsDemo")});
    constexpr float side = 168 + 234;
    Menu("MeshMenu", "Mesh", {side, top}, {
        Item("", Icon::Cube, "Cube", "AddCube"), Item("", Icon::Sphere, "Sphere", "AddSphere"), Item("", Icon::Plane, "Plane", "AddPlane"), Item("", Icon::Cylinder, "Cylinder", "AddCylinder"),
        Item("", Icon::Cone, "Cone", "AddCone"), Item("", Icon::Torus, "Torus", "AddTorus"), Item("", Icon::Capsule, "Capsule", "AddCapsule")});
    Menu("LightMenu", "Light", {side, top + 30}, {Item("", Icon::Light, "Point light", "AddPointLight"), Item("", Icon::Light, "Warm light", "AddWarmLight"), Item("", Icon::Light, "Cool light", "AddCoolLight"), Item("", Icon::Light, "Spot light", "AddSpotLight"), Item("", Icon::Light, "Area light", "AddAreaLight"),
        Group(), Item("", Icon::Material, "Reflection probe", "AddReflectionProbe"), Item("", Icon::Texture, "Look volume", "AddLookVolume")});
    Menu("CameraMenu", "Camera", {side, top + 60}, {Item("", Icon::Camera, "Camera", "AddCamera"), Item("", Icon::CameraWide, "Wide angle", "AddWideCamera"), Item("", Icon::CameraTele, "Telephoto", "AddTeleCamera")});
    Menu("ContentMenu", "Content", {200, 400}, {
        Text("Caption", "Content", 11, Colors::Muted, true).Set("Ellipsis", BppValue(true)).Size(200, 20).Pad({10, 4, 10, 4}),
        Item("RenameButton", Icon::Rename, "Rename", "RenameContentItem"),
        Item("DeleteButton", Icon::Delete, "Delete", "DeleteContentItem").Tip("Move to project trash"),
        Item("CopyAssetButton", Icon::Copy, "Duplicate", "DuplicateAsset"),
        Item("EditMaterialButton", Icon::Material, "Edit material", "EditMaterial"),
        Item("EditPrefabButton", Icon::Cube, "Edit prefab", "EditPrefab"),
        Item("UsesButton", Icon::List, "Show uses", "ShowAssetUses"),
        Item("ExportButton", Icon::Export, "Export", "ExportAsset"), Group(),
        Sub(Icon::Add, "Add", "ContentAddMenu", "ContentAddButton"),
        Item("RefreshButton", Icon::Refresh, "Refresh", "Rescan")});
    Menu("ContentAddMenu", "Add", {430, 496}, {
        Item("NewFolderButton", Icon::NewFolder, "Folder", "NewFolder"),
        Item("NewScriptButton", Icon::Code, "C++ class", "NewScript"),
        Item("NewHudButton", Icon::Monitor, "HUD / UserWidget", "NewHud"),
        Item("ImportButton", Icon::Import, "Import files", "OpenImport"), Group(),
        Item("LevelButton", Icon::Scene, "Level", "NewLevel"),
        Item("MaterialButton", Icon::Material, "Material", "NewContentMaterial"),
        Item("FunctionButton", Icon::Code, "Material function", "NewContentFunction"),
        Item("InstanceButton", Icon::Copy, "Material instance", "InstanceMaterial"),
        Item("AnimationButton", Icon::Play, "Animation or graph", "NewContentAnimation"),
        Item("BehaviorButton", Icon::Modifier, "Behavior tree", "NewContentBehavior"),
        Item("ProceduralButton", Icon::World, "Procedural graph", "NewContentProcedural"),
        Text("SelectionLabel", "FROM SELECTION", 11, Colors::Muted, true).Pad({10, 8, 10, 4}),
        Item("SaveAssetButton", Icon::Mesh, "Mesh asset", "SaveSelectionAsAsset"),
        Item("SaveMaterialButton", Icon::Material, "Material from mesh", "SaveMaterialAsAsset"),
        Item("PrefabButton", Icon::Cube, "Prefab", "SavePrefab")});
}
void Windows() {
    Window("SettingsWindow", "Settings", Icon::Settings, {940, 640}, Box().Add({
        Panel("", Colors::Title, {10, 10, 10, 10}, 8).Size(206, 0).Add({List("Categories", "SettingsWindow", "CategoryChanged", nullptr, 34).Set("BackgroundColor", Colors::Title)}),
        Column().Fill().Pad({20, 14, 10, 12}).Add({
            Box().Size(0, 40).Pad({0, 0, 10, 10}).Add({
                Column().Fill().Add({Text("PageTitle", "General", 17, Colors::Ink, true), Text("PageInfo", "", 11.5f, Colors::Muted).Pad({0, 1, 0, 0})}),
                Search("SearchBox", "Search all settings", "SettingsWindow", "SearchChanged").Size(230, 30).Middle()}),
            Node("ScrollBox", "Rows").Fill(),
            Box().Size(0, 30).Pad({0, 10, 10, 0}).Add({Space(), Action("ResetButton", "", Icon::Reset, "Reset this page").On(Slot::OnClicked, "SettingsWindow", "ResetPage")})})}));
    Window("ImportWindow", "Import", Icon::Import, {720, 520}, Column().Pad({16, 14, 16, 14}).Add({
        Box().Size(0, 30).Pad({0, 0, 0, 10}).Add({
            Flat("UpButton", Picture("", Icon::Up, 16, Colors::Soft)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, "ImportWindow", "ParentFolder").Tip("Parent folder").Size(34, 0).Pad({0, 0, 8, 0}), Text("PathText", "", 13, Colors::Ink).Fill(),
            Search("SearchBox", "Search", "ImportWindow", "SearchChanged").Size(200, 30)}),
        List("Files", "ImportWindow", nullptr, "OpenItem", 27).Fill(), Box().Size(0, 32).Pad({0, 10, 0, 0}).Add({Text("Notice", "", 12, Colors::Muted).Fill(), Action("ImportButton", "", "", "Open", true).On(Slot::OnClicked, "ImportWindow", "OpenItem")})}));
    Window("TextureWindow", "Textures", Icon::Picture, {720, 520}, Column().Pad({16, 14, 16, 14}).Add({
        Box().Size(0, 30).Pad({0, 0, 0, 10}).Add({Text("Notice", "", 12, Colors::Muted).Fill(), Search("SearchBox", "Search", "TextureWindow", "SearchChanged").Size(200, 30).Pad({0, 0, 8, 0}), Action("ImportButton", "", Icon::Import, "Import").Click("OpenImport")}),
        Node("ScrollBox", "Scroll").Fill().Add({Node("WrapBox", "Tiles").Set("InnerSlotPadding", BppValue(std::string("8 8"))).Set("WrapSize", BppValue(676.0f))})}));
    const auto keys = [](const char* name) { return Node("RichTextBlock", name).Set("Text", BppValue(std::string())).Set("FontSize", BppValue(13.0f)).Set("Color", Colors::Soft).Set("LineHeight", BppValue(1.25f)).Fill().Pad({0, 0, 16, 0}); };
    Window("HelpWindow", "Help", Icon::Help, {900, 640}, Column().Pad({22, 16, 12, 14}).Add({
        Node("ScrollBox", "Scroll").Fill().Add({Box().Add({keys("LeftColumn"), keys("RightColumn")})}),
        Box().Size(0, 30).Pad({0, 10, 10, 0}).Add({Text("", "Every key can be changed in Settings", 12, Colors::Muted).Fill(), Action("KeysButton", "", Icon::Keyboard, "Key bindings").Click("OpenKeyBindings")})}));
    Node name("EditableTextBox", "NameBox");
    name.Data.HintText = "Name";
    name.Set("BackgroundColor", Colors::Field).Set("SelectAllOnFocus", BppValue(true)).Size(0, 32).Pad({0, 10, 0, 0});
    Node kind("SegmentedControl", "Kind");
    kind.Set("Options", BppValue("Object\nCharacter\nWhole game")).Set("ForegroundColor", Colors::Ink).Set("BackgroundColor", Colors::Field).Set("SelectedColor", Colors::AccentDark).On(Slot::OnSelectionChanged, "ScriptWindow", "KindChanged").Size(0, 30).Pad({0, 12, 0, 0});
    Window("ScriptWindow", "New C++ class", Icon::Code, {520, 290}, Column().Pad({20, 18, 20, 16}).Add({
        Text("Info", "", 13, Colors::Soft), name, kind, Text("KindInfo", "", 12, Colors::Muted).Pad({0, 8, 0, 0}), Text("Notice", "", 12, Colors::Danger).Pad({0, 8, 0, 0}), Space(),
        Box().Size(0, 32).Add({Space(), Action("CancelButton", "", "", "Cancel").On(Slot::OnClicked, "ScriptWindow", "Close").Pad({0, 0, 8, 0}), Action("ApplyButton", "ApplyText", "", "Create", true).On(Slot::OnClicked, "ScriptWindow", "Apply")})}), "Title");
}
/** Start of the editor and the settings of the finished game. */
void ProjectWindows() {
    const auto label = [](const char* text) { return Text("", text, 12, Colors::Muted).Pad({0, 10, 0, 4}); };
    const auto field = [](const char* name, const char* className) { return Node("EditableTextBox", name).Set("BackgroundColor", Colors::Field).On(Slot::OnTextChanged, className, "Changed").Size(0, 32); };
    const auto check = [](const char* name, const char* textName, const char* text) { return Node("CheckBox", name).Add({Text(textName, text, 13, Colors::Soft)}).Size(0, 22); };
    auto name = field("NameBox", "ProjectWindow");
    name.Data.HintText = "MyGame";
    Node choice("SegmentedControl", "Template");
    choice.Set("Options", BppValue("Empty\nCharacter")).Set("ForegroundColor", Colors::Ink).Set("BackgroundColor", Colors::Field).Set("SelectedColor", Colors::AccentDark).On(Slot::OnSelectionChanged, "ProjectWindow", "Changed").Size(0, 30);
    Window("ProjectWindow", "Projects", Icon::Folder, {860, 560}, Box().Add({
        Panel("", Colors::Title, {14, 16, 14, 16}, 8).Size(372, 0).Add({Column().Add({
            Text("", "Recent projects", 15, Colors::Ink, true).Pad({0, 0, 0, 10}),
            List("Recent", "ProjectWindow", "ItemChosen", "OpenItem", 30).Fill(),
            Text("RecentInfo", "", 12, Colors::Muted).Pad({0, 8, 0, 0}),
            Text("RecentNotice", "", 12, Colors::Danger).Set("AutoWrapText", BppValue(true)).Size(0, 30).Pad({0, 4, 0, 6}),
            Box().Size(0, 32).Add({
                Action("OpenButton", "", "", "Open").On(Slot::OnClicked, "ProjectWindow", "OpenItem").Pad({0, 0, 8, 0}), Action("BrowseButton", "", "", "Browse").On(Slot::OnClicked, "ProjectWindow", "Browse"), Space(),
                Action("RemoveButton", "", "", "Remove from list").On(Slot::OnClicked, "ProjectWindow", "RemoveItem").Tip("The files of the project stay")})})}),
        Column().Fill().Pad({22, 16, 20, 16}).Add({
            Text("", "New project", 15, Colors::Ink, true), label("Name"), name, label("Folder"),
            Box().Size(0, 32).Add({field("FolderBox", "ProjectWindow").Fill(), Action("FolderButton", "", "", "...").Set("ContentPadding", FMargin(2)).On(Slot::OnClicked, "ProjectWindow", "ChooseFolder").Tip("Choose a folder").Size(38, 0).Pad({8, 0, 0, 0})}),
            label("Start with"), choice, Text("TemplateInfo", "", 12, Colors::Muted).Pad({0, 6, 0, 0}),
            check("CopyLibraries", "", "Install physics and game libraries automatically").Pad({0, 14, 0, 0}), check("CopyContent", "CopyContentText", "Take scripts and assets from Engine/Content").Pad({0, 6, 0, 0}), Space(),
            Text("", "New folder of the project", 12, Colors::Muted), Text("PathText", "", 12, Colors::Soft).Pad({0, 3, 0, 0}),
            Text("Notice", "", 12, Colors::Danger).Set("AutoWrapText", BppValue(true)).Size(0, 30).Pad({0, 6, 0, 6}),
            Box().Size(0, 32).Add({Space(), Action("CreateButton", "", "", "Create project", true).On(Slot::OnClicked, "ProjectWindow", "CreateProject")})})}));
    const auto row = [](const char* text, Node control) { return Box().Size(0, 32).Pad({0, 0, 0, 10}).Add({Text("", text, 13, Colors::Soft).Size(130, 0), std::move(control.Fill())}); };
    const auto number = [](const char* id, double low) { return Number(id, low, 16384, 10, 0, nullptr).Set("ShowFill", BppValue(false)).On(Slot::OnValueChanged, "GameWindow", "Changed").Fill(); };
    Node level("ComboBoxString", "Level");
    level.Set("ForegroundColor", Colors::Ink).Set("FontSize", BppValue(13.0f)).On(Slot::OnSelectionChanged, "GameWindow", "Changed");
    Window("GameWindow", "Game", Icon::Monitor, {560, 470}, Column().Pad({20, 18, 20, 16}).Add({
        row("Title of the window", field("TitleBox", "GameWindow")), row("First level", level),
        row("Size of the window", Box().Add({number("Width", 320), Text("", "x", 13, Colors::Muted).Pad({10, 0, 10, 0}), number("Height", 240)})),
        check("Fullscreen", "", "Fullscreen").On(Slot::OnCheckStateChanged, "GameWindow", "Changed").Pad({0, 4, 0, 0}),
        check("CopyLibraries", "", "Keep physics and game libraries up to date").On(Slot::OnCheckStateChanged, "GameWindow", "Changed").Pad({0, 8, 0, 0}),
        Action("InstallLibrariesButton", "", Icon::Refresh, "Install or repair libraries").On(Slot::OnClicked, "GameWindow", "InstallLibraries").Size(0, 30).Pad({0, 8, 0, 0}),
        Space(), Line().Pad({0, 0, 0, 12}),
        Text("", "Makes a folder with the game, its assets and all DLLs. It runs on computers without the engine.", 12, Colors::Muted).Set("AutoWrapText", BppValue(true)).Size(0, 32).Pad({0, 0, 0, 12}),
        Box().Size(0, 32).Add({
            Action("PlayButton", "", Icon::Gamepad, "Play in own window").On(Slot::OnClicked, "GameWindow", "Play").Pad({0, 0, 8, 0}), Action("FolderButton", "", Icon::Folder, "Show folder").Click("ShowProjectFolder"), Space(),
            Action("PackageButton", "PackageText", Icon::Export, "Package game", true).On(Slot::OnClicked, "GameWindow", "Package")})}));
}
void Rows() {
    const auto reset = [](const char* className) { return Flat("ResetButton", Picture("", Icon::Reset, 16, Colors::Muted)).Set("ContentPadding", FMargin(0)).On(Slot::OnClicked, className, "Reset").Tip("Restore the default").Size(28, 28).Middle().Pad({8, 0, 0, 0}); };
    Page("SettingHeading", "Setting heading", "StudioWidget", Text("Title", "Group", 12, Colors::Accent, true).Pad({2, 0, 0, 0}));
    Node choice("ComboBoxString", "Choice");
    choice.Set("ForegroundColor", Colors::Ink).Set("FontSize", BppValue(13.0f)).On(Slot::OnSelectionChanged, "SettingRow", "ChoiceChanged").Middle().Size(0, 28);
    Page("SettingRow", "Setting row", "StudioWidget", Panel("", Colors::Raised, {14, 8, 10, 8}, 6).Add({Box().Add({
        Column().Fill().Middle().Add({Text("Label", "Setting", 13.5f, Colors::Ink), Text("Description", "Description", 11.5f, Colors::Muted).Pad({0, 1, 0, 0})}),
        Node("Overlay").Size(196, 30).Middle().Add({
            Check("Toggle", "", "SettingRow", "ToggleChanged").Align(H::HAlign_Right, V::VAlign_Center).Size(24, 24),
            Number("Number", 0, 1, 1, 2, nullptr).On(Slot::OnValueChanged, "SettingRow", "NumberChanged").Middle().Size(0, 28), choice}),
        reset("SettingRow")})}));
    Page("KeyBindingRow", "Key binding row", "StudioWidget", Panel("", Colors::Raised, {14, 5, 10, 5}, 6).Add({Box().Add({
        Text("Action", "Action", 13.5f, Colors::Ink).Fill(),
        Node("InputKeySelector", "Key").Set("NoKeyText", BppValue("No key")).Set("BackgroundColor", Colors::Field).Set("ForegroundColor", Colors::Ink).On(Slot::OnValueChanged, "KeyBindingRow", "KeyChosen").Size(196, 28).Middle(),
        reset("KeyBindingRow")})}));
    Page("ContentTile", "Content tile", "StudioWidget", Node("SizeBox", "Size").Set("WidthOverride", BppValue(92.0f)).Set("HeightOverride", BppValue(116.0f)).Add({
        Flat("OpenButton", Column().Add({
            Node("Overlay").Fill().Add({Picture("Icon", Icon::File, 48, Colors::Soft), Node("Image", "Picture").Set("CornerRadius", BppValue(4.0f)).Pad({4, 2, 4, 4})}),
            Text("Label", "File", 12, Colors::Ink).Align(H::HAlign_Center, V::VAlign_Center).Pad({0, 2, 0, 0})}))
            .Set("ContentHorizontal", BppValue(0)).Set("ContentVertical", BppValue(0)).Set("ContentPadding", FMargin(5, 5, 5, 5)).On(Slot::OnClicked, "ContentTile", "Open")}));
}

/** @brief Preserve user pages from previous layouts. */
size_t KeepOwnPages(const FHudDocument& old) {
    // Pages of older versions that the editor no longer has.
    static const std::set<std::string> removed = {"InputWindow", "InputHeading", "InputRow"};
    size_t kept = 0;
    for (const auto& page : old.Classes) {
        if (document.FindClass(page.ClassName) || removed.count(page.ClassName)) continue;
        std::map<uint32_t, uint32_t> ids;
        for (auto record : old.PageRecords(page.RootId)) {
            ids[record.WidgetId] = nextId;
            record.WidgetId = nextId++;
            if (record.ParentId) record.ParentId = ids[record.ParentId];
            document.Records.push_back(std::move(record));
        }
        auto entry = page;
        entry.RootId = ids[page.RootId];
        document.Classes.push_back(std::move(entry));
        ++kept;
    }
    return kept;
}
}
int main() {
    Nwxinit();
    int result = 0;
    try {
        namespace fs = std::filesystem;
        wchar_t path[32768]{};
        GetModuleFileNameW(nullptr, path, 32768);
        if (!fs::exists("Engine/assets")) fs::current_path(fs::path(path).parent_path().parent_path());
        Templates();
        const auto templates = document.Classes.size();
        MainPage();
        AreaPages();
        AreaMenus();
        Menus();
        EditModeMenus();
        Windows();
        ProjectWindows();
        Rows();
        DetailParts();
        // The window of the editor stays the first tab, because the preview of HudEditor starts with it.
        std::rotate(document.Classes.begin(), document.Classes.begin() + std::ptrdiff_t(templates), document.Classes.end());
        const auto ownPages = nextId;
        const std::string file = "Engine/assets/hud/hud.hud";
        size_t kept = 0;
        if (fs::exists(file)) {
            fs::create_directories("build/Backup");
            const auto backup = fs::path("build/Backup") / ("hud-" + std::to_string(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now())) + ".hud");
            BPP::CopyFileOver(file, backup);
            std::cout << "Old layout copied to " << backup.generic_string() << '\n';
            FHudDocument old;
            if (LoadHudDocument(file, old) == HResult::SUCES) { LegacyHud::Upgrade(old); LoadHudNames(file, old); kept = KeepOwnPages(old); }
        }
        // The engine code uses every name given in this file.
        for (auto& record : document.Records) if (record.WidgetId < ownPages) record.bIsVariable = !record.Name.empty();
        if (!SaveHudDocument(file, document)) throw std::runtime_error("Cannot write " + file);
        std::cout << "Written " << file << ": " << document.Classes.size() << " classes, " << document.Records.size() << " widgets, " << kept << " own pages kept\n";
    } catch (const std::exception& error) {
        std::cerr << "build_hud: " << error.what() << '\n';
        result = 1;
    }
    NwxDestroy();
    return result;
}
