// Areas and workspaces: creates the pages for the layout in AreaTree.hpp and changes it with the mouse, menus and commands.
#include "App/Areas.hpp"
#include "App/EditorHud.hpp"
#include "App/StudioUI.hpp"
#include "App/UI/AreaFrame.hpp"
#include "App/UI/AreaMenus.hpp"
#include "App/UI/ConsolePanel.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/MainHud.hpp"
#include "App/UI/TextPanel.hpp"
#include "App/UI/AnimationPanel.hpp"
#include "App/UI/GraphPanel.hpp"
#include "App/UI/MaterialPanel.hpp"
#include "Slate/Painter.hpp"
#include <algorithm>
using namespace BPP;
using BPP::Slate::ENotification;

namespace {
constexpr const char* LayoutFile = "Engine/Config/Layout.json";
constexpr EAreaSide Sides[] = {EAreaSide::Left, EAreaSide::Right, EAreaSide::Top, EAreaSide::Bottom};
bool SideOf(const std::string& name, EAreaSide& side) {
    constexpr const char* names[] = {"Left", "Right", "Top", "Bottom"};
    for (int i = 0; i < 4; ++i) if (name == names[i]) { side = Sides[i]; return true; }
    return false;
}
bool Inside(const FRect& r, FVector2D p) { return p.X >= r.X && p.Y >= r.Y && p.X < r.X + r.Width && p.Y < r.Y + r.Height; }
FVector2D Mouse() { const auto [x, y] = GetMousePosition(); const float s = Slate::InterfaceScale(); return {float(x) / s, float(y) / s}; }
}

AreaManager::AreaManager(StudioUI& ui, bool saved) : studio(ui), persistent(saved), canvas(std::make_unique<AreaCanvas>()), preview(std::make_unique<AreaPreview>()) {
    std::error_code ignored;
    if (persistent && std::filesystem::exists(LayoutFile, ignored) && !layout.Load(LayoutFile)) {
        LOG_ERR("Engine/Config/Layout.json is damaged. The default workspaces are used");
        // The user may want to repair the file, so it is not simply replaced.
        std::filesystem::rename(LayoutFile, std::string(LayoutFile) + ".damaged", ignored);
    }
}
AreaManager::~AreaManager() { Save(); Detach(); TextPanel::KeepUnsaved(); MaterialPanel::KeepUnsaved(); AnimationPanel::KeepUnsaved(); GraphPanel::KeepUnsaved(); }
void AreaManager::Save() {
    if (persistent && changed && !layout.Save(LayoutFile)) LOG_ERR("Engine/Config/Layout.json could not be written");
    changed = false;
}

// ---- Widgets ---------------------------------------------------------------
bool AreaManager::PagesComplete() {
    for (const char* name : {"AreaFrame", "ViewportPanel"}) {
        const auto page = CreateWidget(std::string(name));
        if (!page || !page->MissingWidgets.empty()) return false;
    }
    return true;
}
void AreaManager::Attach(MainHud& page) {
    main = &page;
    page.AreaHost->AddChild(canvas.get());
    rebuild = true;
    Arrange();
    Rebuild();
}
void AreaManager::Detach() {
    CancelDrag();
    if (main) main->RemoveFromParent();
    if (canvas->Slot && canvas->Slot->Parent) canvas->Slot->Parent->RemoveChild(canvas.get());
    canvas->ClearChildren();
    canvas->Places.clear();
    for (auto& entry : frames) entry.second.clip->ClearChildren();
    frames.clear();
    handles.clear();
    old.clear();
    visible.clear();
    main = nullptr;
}
void AreaManager::Modified() { rebuild = changed = studio.dirty = true; Arrange(); }
void AreaManager::RebuildPage() { if (main) main->RebuildTree(); }
void AreaManager::Rebuild() {
    rebuild = false;
    if (!main) return;
    auto& workspace = Current();
    // Areas that no longer exist. Those of other workspaces keep their pages, so scroll positions and searches stay.
    for (auto it = frames.begin(); it != frames.end();) {
        const auto found = std::find_if(layout.Workspaces.begin(), layout.Workspaces.end(), [&](const auto& w) { return w.Uid == it->first.first; });
        const int id = it->first.second;
        const bool alive = found != layout.Workspaces.end() && (found->Tree.Contains(id) || std::any_of(found->Floating.begin(), found->Floating.end(), [&](const auto& f) { return f.Id == id; }));
        if (alive) { ++it; continue; }
        it->second.clip->ClearChildren();
        if (it->second.clip->Slot) canvas->RemoveChild(it->second.clip.get());
        old.push_back(std::move(it->second.frame));
        old.push_back(std::move(it->second.clip));
        it = frames.erase(it);
    }
    canvas->ClearChildren();
    for (auto& handle : handles) old.push_back(std::move(handle));
    handles.clear();
    visible.clear();

    const auto add = [&](int id, const std::string& editor, bool floating) {
        auto& entry = frames[{workspace.Uid, id}];
        if (!entry.frame) {
            entry.frame = CreateWidget<AreaFrame>();
            entry.clip = std::make_unique<AreaClip>();
            if (!entry.frame || !entry.frame->MissingWidgets.empty()) { frames.erase({workspace.Uid, id}); return; }
            entry.clip->AddChild(entry.frame.get());
        }
        entry.frame->Id = id;
        entry.frame->Floating = entry.clip->Floating = floating && !workspace.Maximized;
        entry.frame->SetEditor(editor, old);
        entry.clip->Background = editor != ViewportEditor;
        canvas->AddChild(entry.clip.get());
        visible.push_back(id);
    };
    const auto handle = [&](AreaHandle::EKind kind, int id, int edges) {
        handles.push_back(std::make_unique<AreaHandle>());
        handles.back()->Setup(*this, kind, id, edges);
        canvas->AddChild(handles.back().get());
    };
    if (workspace.Maximized) add(workspace.Maximized, EditorOf(workspace.Maximized), false);
    else {
        const auto areas = workspace.Tree.Areas();
        for (const auto& area : areas) add(area.Id, area.Editor, false);
        for (const auto& border : workspace.Tree.Borders()) handle(AreaHandle::EKind::Border, border.Id, border.Vertical ? AreaHandle::Left : AreaHandle::Top);
        for (const auto& area : areas) for (const int edges : {AreaHandle::Left | AreaHandle::Top, AreaHandle::Right | AreaHandle::Top, AreaHandle::Left | AreaHandle::Bottom, AreaHandle::Right | AreaHandle::Bottom})
            handle(AreaHandle::EKind::Corner, area.Id, edges);
        for (const auto& area : workspace.Floating) {
            add(area.Id, area.Editor, true);
            for (const int edges : {int(AreaHandle::Left), int(AreaHandle::Right), int(AreaHandle::Bottom), AreaHandle::Left | AreaHandle::Bottom, AreaHandle::Right | AreaHandle::Bottom}) handle(AreaHandle::EKind::FloatEdge, area.Id, edges);
        }
    }
    canvas->AddChild(preview.get());
    main->RebuildTree();
    Arrange();
}
FRect AreaManager::LimitFloating(FRect r, const std::string& editor) const {
    const auto* type = FindEditorType(editor);
    r.Width = std::clamp(std::round(r.Width), type ? type->MinWidth : 160.f, std::max(type ? type->MinWidth : 160.f, region.Width));
    r.Height = std::clamp(std::round(r.Height), type ? type->MinHeight : 90.f, std::max(type ? type->MinHeight : 90.f, region.Height));
    r.X = std::clamp(std::round(r.X), 0.f, std::max(0.f, region.Width - r.Width));
    r.Y = std::clamp(std::round(r.Y), 0.f, std::max(0.f, region.Height - r.Height));
    return r;
}
FVector2D AreaManager::NeededSize() const {
    const auto least = Current().Maximized ? FVector2D(0, 0) : Current().Tree.MinSize();
    return {least.X, least.Y + EditorHud::TopHeight + EditorHud::StatusHeight};
}
void AreaManager::Arrange() {
    using namespace EditorHud;
    studio.UpdateScale();
    const float scale = Slate::InterfaceScale();
    const auto size = studio.UiSize();
    region = {0, float(TopHeight), size.X, std::max(0.f, size.Y - TopHeight - StatusHeight)};
    auto& workspace = Current();
    if (workspace.Maximized && EditorOf(workspace.Maximized).empty()) { workspace.Maximized = 0; rebuild = true; }
    workspace.Tree.Arrange(region);
    scene = {};
    const auto body = [&](const FRect& r) { return FRect{r.X, r.Y + AreaFrame::HeaderHeight, r.Width, std::max(0.f, r.Height - AreaFrame::HeaderHeight)}; };
    if (workspace.Maximized) { if (EditorOf(workspace.Maximized) == ViewportEditor) scene = body(region); }
    else if (const int id = workspace.Tree.FindEditor(ViewportEditor)) scene = body(workspace.Tree.Get(id).Rect);
    // The renderer always needs a view. Without one it draws a single pixel behind the areas.
    auto& view = studio.engine.editorViewport;
    whole = scene;
    // The picture of the scene has whole pixels, also while the interface around it is smaller or larger.
    const float left = std::round(scene.X * scale), top = std::round(scene.Y * scale);
    const auto pixels = studio.FitView({left, top, std::round((scene.X + scene.Width) * scale) - left, std::round((scene.Y + scene.Height) * scale) - top});
    const auto window = studio.engine.swapChainExtent;
    if (pixels.Width >= 1 && pixels.Height >= 1) {
        view = {{int32_t(pixels.X), int32_t(pixels.Y)}, {uint32_t(pixels.Width), uint32_t(pixels.Height)}};
        scene = {pixels.X / scale, pixels.Y / scale, pixels.Width / scale, pixels.Height / scale};
    } else { scene = {}; view = {{0, int32_t(std::min<uint32_t>(TopHeight, window.height ? window.height - 1 : 0))}, {1, 1}}; }
    studio.dirty = true;
    // Places exist only for widgets that are on the canvas. After a change of the structure Rebuild() calls this function again.
    if (rebuild || !main) return;

    const auto local = [&](FRect r) { r.X -= region.X; r.Y -= region.Y; return r; };
    std::vector<FRect> places;
    canvas->Lines.clear();
    for (int i = 0; i < canvas->GetChildrenCount(); ++i) {
        auto* child = canvas->GetChildAt(i);
        FRect rect;
        if (auto* clip = dynamic_cast<AreaClip*>(child)) {
            auto* frame = static_cast<AreaFrame*>(clip->GetChildAt(0));
            if (auto* floating = Floating(frame->Id); floating && !workspace.Maximized) rect = LimitFloating(floating->Rect, floating->Editor);
            else rect = local(workspace.Maximized ? region : workspace.Tree.Get(frame->Id).Rect);
            frame->SetSize({rect.Width, rect.Height});
        } else if (auto* handle = dynamic_cast<AreaHandle*>(child)) {
            const bool left = handle->Edges & AreaHandle::Left, right = handle->Edges & AreaHandle::Right, top = handle->Edges & AreaHandle::Top, bottom = handle->Edges & AreaHandle::Bottom;
            if (handle->Kind == AreaHandle::EKind::Border) {
                for (const auto& border : workspace.Tree.Borders()) if (border.Id == handle->Id) rect = local(border.Rect);
                canvas->Lines.push_back(rect);
                // Wider than the visible line, so it is easy to hit.
                if (left) { rect.X -= 2; rect.Width += 4; } else { rect.Y -= 2; rect.Height += 4; }
            } else {
                constexpr float corner = 11, edge = 6;
                const auto* floating = Floating(handle->Id);
                const auto r = floating ? LimitFloating(floating->Rect, floating->Editor) : local(workspace.Tree.Get(handle->Id).Rect);
                if (handle->Kind == AreaHandle::EKind::Corner) rect = {left ? r.X : r.X + r.Width - corner, top ? r.Y : r.Y + r.Height - corner, corner, corner};
                else {
                    rect = {left ? r.X - 2 : right ? r.X + r.Width - edge + 2 : r.X, bottom ? r.Y + r.Height - edge + 2 : r.Y, left || right ? edge : r.Width, bottom ? edge : r.Height};
                    if (bottom && (left || right)) { rect.Y -= 8; rect.Height += 8; rect.X -= right ? 8 : 0; rect.Width += 8; }
                }
            }
        } else rect = {0, 0, region.Width, region.Height};
        places.push_back(rect);
    }
    canvas->Places = std::move(places);
}
void AreaManager::Tick() {
    old.clear();
    // Windows took the mouse away. A moved border stays, but nothing is split or joined.
    if (Dragging() && !studio.slate.GetCaptured()) { drop = EDrop::None; EndDrag(); }
    if (rebuild) Rebuild();
}
void AreaManager::Refresh() { for (const int id : visible) if (auto* frame = Frame(id)) { frame->RefreshCommands(); frame->OnRefresh(); } }

// ---- Search ----------------------------------------------------------------
FFloatingArea* AreaManager::Floating(int id) {
    if (id < 0) for (auto& area : Current().Floating) if (area.Id == id) return &area;
    return nullptr;
}
AreaFrame* AreaManager::Frame(int id) const {
    const auto found = frames.find({Current().Uid, id});
    return found == frames.end() ? nullptr : found->second.frame.get();
}
std::string AreaManager::EditorOf(int id) const { const auto* floating = Floating(id); return floating ? floating->Editor : Current().Tree.Get(id).Editor; }
FRect AreaManager::RectOf(int id) const {
    if (id && id == Maximized()) return region;
    const auto* floating = Floating(id);
    if (!floating) return Current().Tree.Get(id).Rect;
    // A small window moves the area without changing the saved place.
    const auto r = LimitFloating(floating->Rect, floating->Editor);
    return {r.X + region.X, r.Y + region.Y, r.Width, r.Height};
}
bool AreaManager::IsFloating(int id) const { return Floating(id) != nullptr; }
int AreaManager::AreaAt(FVector2D point) const {
    if (Maximized()) return Inside(region, point) ? Maximized() : 0;
    const auto& floating = Current().Floating;
    for (auto it = floating.rbegin(); it != floating.rend(); ++it) if (Inside(RectOf(it->Id), point)) return it->Id;
    return Current().Tree.AreaAt(point);
}
bool AreaManager::IsScene(FVector2D point) const { return Inside(scene, point) && (Maximized() || AreaAt(point) > 0); }
int AreaManager::Target() const {
    for (const char* menu : {"AreaMenu", "EditorMenu", "BorderMenu"}) if (studio.FindPage(menu)) return menuArea;
    return AreaAt(Mouse());
}
int AreaManager::TakeTarget() { const int id = Target(); studio.CloseMenus(); studio.dirty = true; return id; }
int AreaManager::Neighbor(int id, EAreaSide side) const { return Current().Tree.Neighbor(id, side); }
bool AreaManager::CanJoin(int keep, int remove) const { return keep > 0 && remove > 0 && !Maximized() && Current().Tree.CanJoin(keep, remove); }
bool AreaManager::CanClose(int id) const { return id < 0 || (id > 0 && Current().Tree.Count() > 1); }
bool AreaManager::IsShown(const std::string& name) const {
    const auto* type = FindEditorType(name);
    return type && std::any_of(visible.begin(), visible.end(), [&](int id) { return EditorOf(id) == type->Id; });
}
UserWidget* AreaManager::FindPage(const std::string& className) const {
    for (const int id : visible) if (auto* frame = Frame(id)) {
        if (auto* page = frame->Page(); page && page->GetClassName() == className) return page;
        if (className == "AreaFrame") return frame;
    }
    return nullptr;
}

// ---- Editors ---------------------------------------------------------------
void AreaManager::ShowEditor(const std::string& name) {
    const auto* type = FindEditorType(name);
    if (!type) { studio.Notify("There is no editor named " + name, ENotification::Warning); return; }
    const std::string editor = type->Id;
    auto& workspace = Current();
    int id = workspace.Tree.FindEditor(editor);
    for (auto it = workspace.Floating.begin(); !id && it != workspace.Floating.end(); ++it) if (it->Editor == editor) {
        // The last one is painted above the others.
        id = it->Id;
        std::rotate(it, it + 1, workspace.Floating.end());
        break;
    }
    if (id) {
        if (workspace.Maximized != id) workspace.Maximized = 0;
    } else if (workspace.Maximized = 0, editor == ViewportEditor) {
        id = workspace.Tree.Largest();
        workspace.Tree.SetEditor(id, editor);
    } else {
        const int view = workspace.Tree.FindEditor(ViewportEditor), beside = view ? view : workspace.Tree.Largest();
        const bool below = editor == "Content" || editor == "Console";
        const auto known = dockSizes.find(editor);
        const float wanted = known != dockSizes.end() ? known->second : below ? 232.f : editor == "Text" ? 720.f : editor == "Material" || editor == "Animation" || editor == "Graph" ? 860.f : 330.f;
        id = workspace.Tree.Dock(beside, below ? EAreaSide::Bottom : editor == "Text" ? EAreaSide::Left : EAreaSide::Right, wanted, editor);
        if (!id) id = workspace.Tree.Dock(beside, below ? EAreaSide::Right : EAreaSide::Bottom, below ? type->MinWidth : type->MinHeight, editor);
        if (!id) {
            // No space at all: the largest area that is not the scene changes its editor.
            id = workspace.Tree.Largest(ViewportEditor);
            if (id) workspace.Tree.SetEditor(id, editor);
            else { studio.Notify("There is not enough space for another area", ENotification::Warning); return; }
        }
    }
    Modified();
    Rebuild();
    if (auto* frame = Frame(id); frame && frame->Panel()) frame->Panel()->Focus();
}
void AreaManager::ToggleEditor(const std::string& name) {
    const auto* type = FindEditorType(name);
    if (!type) return;
    if (!IsShown(name)) { ShowEditor(name); return; }
    auto& workspace = Current();
    workspace.Maximized = 0;
    auto& floating = workspace.Floating;
    floating.erase(std::remove_if(floating.begin(), floating.end(), [&](const auto& area) { return area.Editor == type->Id; }), floating.end());
    while (const int id = workspace.Tree.FindEditor(type->Id)) {
        const auto rect = workspace.Tree.Get(id).Rect;
        dockSizes[type->Id] = std::string(type->Id) == "Content" || std::string(type->Id) == "Console" ? rect.Height : rect.Width;
        if (workspace.Tree.Close(id)) continue;
        workspace.Tree.SetEditor(id, ViewportEditor);
        break;
    }
    Modified();
}
bool AreaManager::OpenText(const std::filesystem::path& path, int line) {
    auto* panel = dynamic_cast<TextPanel*>(FindPage("TextPanel"));
    return panel && panel->Open(path, line);
}
void AreaManager::ShowLarge(const char* editor) {
        ShowEditor(editor);
        // Nodes and keys need much room, so the editor takes at least half of the window when it opens.
        if (const int id = Current().Tree.FindEditor(editor)) if (Current().Tree.Get(id).Rect.Height < 330 || Current().Tree.Get(id).Rect.Width < 560) Current().Maximized = id;
        Modified();
        Rebuild();
}
bool AreaManager::OpenAnimation(const std::string& name) {
    // Both editors use the same small picture, so only one of them is open.
    if (MaterialPanel::Current()) ToggleEditor("Material");
    if (!AnimationPanel::Current()) ShowLarge("Animation");
    auto* panel = AnimationPanel::Current();
    return panel && (name.empty() || panel->Open(name));
}
bool AreaManager::OpenMaterial(const std::string& name) {
    if (AnimationPanel::Current()) ToggleEditor("Animation");
    if (!MaterialPanel::Current()) ShowLarge("Material");
    auto* panel = MaterialPanel::Current();
    return panel && (name.empty() || panel->Open(name));
}
bool AreaManager::OpenGraph(const std::string& name) {
    if (!GraphPanel::Current()) ShowLarge("Graph");
    auto* panel = GraphPanel::Current();
    return panel && (name.empty() || panel->Open(name));
}
bool AreaManager::FocusConsole() {
    auto* panel = dynamic_cast<ConsolePanel*>(FindPage("ConsolePanel"));
    if (panel) panel->FocusFromKey();
    return panel != nullptr;
}
void AreaManager::SetFocus(Widget* widget) { studio.slate.SetFocus(widget); studio.dirty = true; }
FRect AreaManager::GeometryOf(const Widget* widget) const { return studio.slate.GeometryOf(widget); }
void AreaManager::Type(const std::string& text) { for (const char c : text) studio.slate.OnCharacter(uint32_t(static_cast<unsigned char>(c))); }

// ---- Commands --------------------------------------------------------------
void AreaManager::ChooseEditor(std::string name) {
    const int id = TakeTarget();
    const auto* type = FindEditorType(name);
    if (!id || !type) return;
    if (auto* floating = Floating(id)) {
        if (type->Id == std::string(ViewportEditor)) { studio.Notify("The viewport cannot float", ENotification::Warning); return; }
        floating->Editor = type->Id;
    } else {
        auto& workspace = Current();
        const int view = workspace.Tree.FindEditor(ViewportEditor);
        // There is one viewport. Both areas change places, so the other page keeps its state.
        if (type->Id == std::string(ViewportEditor) && view) {
            if (!workspace.Tree.Swap(id, view)) return;
            if (workspace.Maximized == id) workspace.Maximized = view;
        } else if (!workspace.Tree.SetEditor(id, name)) return;
    }
    Modified();
}
std::string AreaManager::EditorForSplit(int id) const {
    const auto editor = EditorOf(id);
    if (editor != ViewportEditor) return editor;
    // There is only one viewport, so its other half shows something that is still missing.
    for (const char* next : {"Outliner", "Properties", "Content", "Console"}) if (!Current().Tree.FindEditor(next)) return next;
    return "Outliner";
}
void AreaManager::Split(int id, bool vertical) {
    const auto rect = RectOf(id);
    const auto editor = EditorForSplit(id);
    const float half = std::round(((vertical ? rect.Width : rect.Height) - FAreaTree::Gap) * .5f);
    if (id <= 0) { studio.Notify(id ? "A floating area cannot be split" : "Place the mouse over an area first", ENotification::Warning); return; }
    if (Maximized()) { studio.Notify("Restore the area before you split it", ENotification::Warning); return; }
    if (!Current().Tree.Split(id, vertical, half, false, editor)) { studio.Notify("This area is too small to be split", ENotification::Warning); return; }
    Modified();
}
void AreaManager::SplitVertical() { Split(TakeTarget(), true); }
void AreaManager::SplitHorizontal() { Split(TakeTarget(), false); }
void AreaManager::JoinArea(std::string name) {
    const int id = TakeTarget();
    EAreaSide side;
    if (!SideOf(name, side) || !id) return;
    if (const int other = Neighbor(id, side); !other || Maximized() || !Current().Tree.Join(id, other)) { studio.Notify("There is no area that could be joined on this side", ENotification::Warning); return; }
    Modified();
}
void AreaManager::SwapArea(std::string name) {
    const int id = TakeTarget();
    EAreaSide side;
    if (SideOf(name, side) && !Maximized() && Current().Tree.Swap(id, Neighbor(id, side))) Modified();
}
void AreaManager::SwapNext() {
    const int id = TakeTarget();
    const auto areas = Current().Tree.Areas();
    if (Maximized()) return;
    for (size_t i = 0; i < areas.size(); ++i) if (areas[i].Id == id && Current().Tree.Swap(id, areas[(i + 1) % areas.size()].Id)) { Modified(); return; }
}
void AreaManager::CloseArea() {
    const int id = TakeTarget();
    auto& workspace = Current();
    if (!id) return;
    if (workspace.Maximized == id) workspace.Maximized = 0;
    const auto known = EditorOf(id);
    const auto rect = RectOf(id);
    if (id < 0) workspace.Floating.erase(std::remove_if(workspace.Floating.begin(), workspace.Floating.end(), [&](const auto& area) { return area.Id == id; }), workspace.Floating.end());
    else if (workspace.Tree.Close(id)) dockSizes[known] = known == "Content" || known == "Console" ? rect.Height : rect.Width;
    else studio.Notify("The last area stays open", ENotification::Warning);
    Modified();
}
void AreaManager::Maximize(int id) {
    auto& workspace = Current();
    if (workspace.Maximized) workspace.Maximized = 0;
    else if (workspace.Tree.Contains(id) || Floating(id)) workspace.Maximized = id;
    else return;
    // The layout itself is the same, so nothing has to be saved.
    rebuild = studio.dirty = true;
    Arrange();
}
void AreaManager::ToggleMaximize() { const int id = TakeTarget(); Maximize(id); }
/** Pages keep their state while an area changes between the layout and a floating window. */
void AreaManager::Rename(int from, int to) {
    const auto found = frames.find({Current().Uid, from});
    if (found == frames.end()) return;
    auto entry = std::move(found->second);
    frames.erase(found);
    frames[{Current().Uid, to}] = std::move(entry);
}
void AreaManager::ToggleFloating() {
    const int id = TakeTarget();
    auto& workspace = Current();
    if (!id) return;
    const auto editor = EditorOf(id);
    if (auto* floating = Floating(id)) {
        const auto rect = floating->Rect;
        // The area returns to the side of the window where it was.
        const FVector2D center{region.X + rect.X + rect.Width * .5f, region.Y + rect.Y + rect.Height * .5f};
        int beside = workspace.Tree.AreaAt(center);
        if (!beside) beside = workspace.Tree.Largest();
        const auto area = workspace.Tree.Get(beside).Rect;
        const bool vertical = area.Width > area.Height;
        const bool first = vertical ? center.X < area.X + area.Width * .5f : center.Y < area.Y + area.Height * .5f;
        const int next = workspace.Tree.Dock(beside, vertical ? first ? EAreaSide::Left : EAreaSide::Right : first ? EAreaSide::Top : EAreaSide::Bottom, vertical ? rect.Width : rect.Height, editor);
        if (!next) { studio.Notify("There is not enough space below this area", ENotification::Warning); return; }
        workspace.Maximized = 0;
        Rename(id, next);
        workspace.Floating.erase(std::remove_if(workspace.Floating.begin(), workspace.Floating.end(), [&](const auto& item) { return item.Id == id; }), workspace.Floating.end());
        Modified();
        return;
    }
    if (editor == ViewportEditor) { studio.Notify("The viewport cannot float", ENotification::Warning); return; }
    if (workspace.Floating.size() >= 8 || workspace.Tree.Count() < 2) { studio.Notify(workspace.Tree.Count() < 2 ? "The last area stays in the layout" : "Too many floating areas", ENotification::Warning); return; }
    const auto rect = workspace.Tree.Get(id).Rect;
    int next = -1;
    for (const auto& item : workspace.Floating) next = std::min(next, item.Id - 1);
    workspace.Maximized = 0;
    if (!workspace.Tree.Close(id)) return;
    Rename(id, next);
    workspace.Floating.push_back({next, editor, LimitFloating({rect.X - region.X - 60, rect.Y - region.Y + 40, std::min(rect.Width, 520.f), std::min(rect.Height, 420.f)}, editor)});
    Modified();
}
void AreaManager::BorderKeepFirst() { const int keep = borderFirst, other = borderSecond; studio.CloseMenus(); if (Current().Tree.Join(keep, other)) Modified(); }
void AreaManager::BorderKeepSecond() { const int keep = borderSecond, other = borderFirst; studio.CloseMenus(); if (Current().Tree.Join(keep, other)) Modified(); }
void AreaManager::BorderSwap() { studio.CloseMenus(); if (Current().Tree.Swap(borderFirst, borderSecond)) Modified(); }
void AreaManager::Invoke(std::string name) {
    studio.CloseMenus();
    const auto* command = studio.commands.Find(name);
    if (!command) { studio.Notify("Unknown command " + name, ENotification::Warning); return; }
    const auto run = command->Execute;
    if (run) run();
    studio.dirty = true;
}

// ---- Menus -----------------------------------------------------------------
void AreaManager::OpenMenuAt(const std::string& name, FVector2D point) {
    studio.ToggleMenu(name);
    if (auto* menu = dynamic_cast<StudioMenu*>(studio.FindPage(name))) { menu->RefreshCommands(); menu->OnRefresh(); menu->PlaceAt(point); }
}
void AreaManager::OpenMenuBelow(const std::string& name, const Widget* anchor) {
    const auto r = GeometryOf(anchor);
    OpenMenuAt(name, {r.X, r.Y + r.Height + 2});
}
void AreaManager::OpenEditorMenu(int id) {
    menuArea = id;
    const auto r = RectOf(id);
    OpenMenuAt("EditorMenu", {r.X + 4, r.Y + AreaFrame::HeaderHeight});
}
void AreaManager::OpenAreaMenu(int id, bool atMouse) {
    if (!id) return;
    menuArea = id;
    const auto r = RectOf(id);
    OpenMenuAt("AreaMenu", atMouse ? Mouse() : FVector2D(r.X + r.Width - 236, r.Y + AreaFrame::HeaderHeight));
}
void AreaManager::OpenMenu() { const int id = AreaAt(Mouse()); studio.CloseMenus(); OpenAreaMenu(id, true); }
void AreaManager::OpenBorderMenu(int border, FVector2D point) {
    for (const auto& line : Current().Tree.Borders()) {
        if (line.Id != border) continue;
        const float x = line.Rect.X + line.Rect.Width * .5f, y = line.Rect.Y + line.Rect.Height * .5f;
        borderVertical = line.Vertical;
        borderFirst = Current().Tree.AreaAt(line.Vertical ? FVector2D(x - 4, point.Y) : FVector2D(point.X, y - 4));
        borderSecond = Current().Tree.AreaAt(line.Vertical ? FVector2D(x + 4, point.Y) : FVector2D(point.X, y + 4));
        // Split divides the area on the side of the mouse.
        menuArea = (line.Vertical ? point.X < x : point.Y < y) ? borderFirst : borderSecond;
        if (borderFirst && borderSecond) OpenMenuAt("BorderMenu", point);
        return;
    }
}

// ---- Workspaces ------------------------------------------------------------
void AreaManager::SelectWorkspace(int index) {
    CancelDrag();
    studio.CloseMenus();
    if (!layout.Select(index)) return;
    Modified();
    studio.Resize();
}
void AreaManager::NextWorkspace() { SelectWorkspace((layout.Active + 1) % int(layout.Workspaces.size())); }
void AreaManager::PreviousWorkspace() { const int count = int(layout.Workspaces.size()); SelectWorkspace((layout.Active + count - 1) % count); }
void AreaManager::AddWorkspace(std::string name) {
    studio.CloseMenus();
    if (!layout.Add(name)) { studio.Notify("There are too many workspaces", ENotification::Warning); return; }
    Modified();
    studio.Resize();
}
void AreaManager::DuplicateWorkspace() {
    studio.CloseMenus();
    if (!layout.Duplicate()) { studio.Notify("There are too many workspaces", ENotification::Warning); return; }
    Modified();
    studio.Resize();
}
void AreaManager::RenameWorkspace() {
    studio.CloseMenus();
    if (auto* page = studio.OpenPage<WorkspaceWindow>()) SetFocus(page->NameBox);
}
void AreaManager::SetWorkspaceName(const std::string& name) {
    if (!layout.Rename(name)) return;
    changed = studio.dirty = true;
    studio.Resize();
}
void AreaManager::DeleteWorkspace() {
    studio.CloseMenus();
    const auto name = Current().Name;
    if (!layout.Remove()) { studio.Notify("The last workspace stays", ENotification::Warning); return; }
    studio.Notify("Workspace " + name + " deleted");
    Modified();
    studio.Resize();
}
void AreaManager::ResetWorkspace() { studio.CloseMenus(); layout.ResetCurrent(); Modified(); studio.Notify(Current().Name + ": default areas restored", ENotification::Success); }
void AreaManager::ResetAllWorkspaces() { studio.CloseMenus(); layout.Reset(); Modified(); studio.Resize(); studio.Notify("Default workspaces restored", ENotification::Success); }
void AreaManager::OpenWorkspaceMenu() { OpenMenuBelow("WorkspaceMenu", main ? main->WorkspaceTabs : nullptr); }

void AreaManager::MapCommands(Slate::FUICommandList& commands) {
    const auto map = [&](const char* name, const char* label, const char* chord, std::function<void()> run, std::function<bool()> checked = {}) {
        Slate::FUICommand command;
        command.Name = name;
        command.Category = "Windows";
        command.Label = label;
        command.DefaultChord = command.Chord = Slate::FKeyChord::Parse(chord);
        command.Context = "Editor";
        command.Execute = std::move(run);
        command.IsChecked = std::move(checked);
        command.CanExecute = [this] { return studio.Idle(); };
        commands.Map(std::move(command));
    };
    map("Area.Maximize", "Maximize or restore the area below the mouse", "Ctrl+Space", [this] { ToggleMaximize(); }, [this] { return Maximized() != 0; });
    map("Area.Menu", "Menu of the area below the mouse", "", [this] { OpenMenu(); });
    map("Area.SplitVertical", "Split the area: left and right", "", [this] { SplitVertical(); });
    map("Area.SplitHorizontal", "Split the area: above and below", "", [this] { SplitHorizontal(); });
    map("Area.JoinLeft", "Join with the area on the left", "", [this] { JoinArea("Left"); });
    map("Area.JoinRight", "Join with the area on the right", "", [this] { JoinArea("Right"); });
    map("Area.JoinTop", "Join with the area above", "", [this] { JoinArea("Top"); });
    map("Area.JoinBottom", "Join with the area below", "", [this] { JoinArea("Bottom"); });
    map("Area.Swap", "Swap with the next area", "", [this] { SwapNext(); });
    map("Area.Float", "Lift the area out of the layout or put it back", "", [this] { ToggleFloating(); });
    map("Area.Close", "Close the area below the mouse", "", [this] { CloseArea(); });
    map("Workspace.Next", "Next workspace", "Ctrl+PageDown", [this] { NextWorkspace(); });
    map("Workspace.Previous", "Previous workspace", "Ctrl+PageUp", [this] { PreviousWorkspace(); });
    map("Workspace.Reset", "Restore the areas of the workspace", "", [this] { ResetWorkspace(); });
    for (const auto& type : EditorTypes()) map(("Editor." + std::string(type.Id)).c_str(), ("Show in the area below the mouse: " + std::string(type.Label)).c_str(), "", [this, id = std::string(type.Id)] { ChooseEditor(id); });
}

// ---- Drag ------------------------------------------------------------------
bool AreaManager::BeginFloatingMove(int id, FVector2D point) {
    auto& floating = Current().Floating;
    const auto found = std::find_if(floating.begin(), floating.end(), [&](const auto& area) { return area.Id == id; });
    if (found == floating.end() || Maximized()) return false;
    dragRect = LimitFloating(found->Rect, found->Editor);
    // The area that is touched last lies above the others.
    if (found + 1 != floating.end()) { std::rotate(found, found + 1, floating.end()); rebuild = true; }
    drag = EDrag::FloatMove;
    dragId = id;
    dragStart = point;
    return true;
}
bool AreaManager::BeginDrag(const AreaHandle& handle, FVector2D point, bool swap) {
    if (Dragging() || !studio.Idle()) return false;
    dragId = handle.Id;
    dragEdges = handle.Edges;
    dragStart = point;
    dragSwap = swap;
    drop = EDrop::None;
    switch (handle.Kind) {
        case AreaHandle::EKind::Border: drag = EDrag::Border; dragTree = std::make_unique<FAreaTree>(Current().Tree); break;
        case AreaHandle::EKind::Corner: drag = EDrag::Corner; break;
        case AreaHandle::EKind::FloatEdge: {
            const auto* floating = Floating(dragId);
            if (!floating) return false;
            drag = EDrag::FloatEdge;
            dragRect = LimitFloating(floating->Rect, floating->Editor);
        }
    }
    return true;
}
void AreaManager::DragTo(FVector2D point) {
    studio.dirty = true;
    if (drag == EDrag::Border) {
        if (Current().Tree.MoveBorder(dragId, dragEdges & AreaHandle::Left ? point.X - 1 : point.Y - 1)) { changed = true; Arrange(); }
    } else if (drag == EDrag::Corner) UpdatePreview(point);
    else if (auto* floating = Floating(dragId)) {
        const FVector2D moved{point.X - dragStart.X, point.Y - dragStart.Y};
        auto r = dragRect;
        if (drag == EDrag::FloatMove) { r.X += moved.X; r.Y += moved.Y; }
        else {
            const auto* type = FindEditorType(floating->Editor);
            if (dragEdges & AreaHandle::Right) r.Width += moved.X;
            if (dragEdges & AreaHandle::Bottom) r.Height += moved.Y;
            // The right edge stays while the left one moves.
            if (dragEdges & AreaHandle::Left) { const float width = std::max(type ? type->MinWidth : 160.f, r.Width - moved.X); r.X += r.Width - width; r.Width = width; }
        }
        floating->Rect = LimitFloating(r, floating->Editor);
        changed = true;
        Arrange();
    }
}
void AreaManager::UpdatePreview(FVector2D point) {
    auto& tree = Current().Tree;
    preview->Shapes.clear();
    drop = EDrop::None;
    dragTarget = tree.AreaAt(point);
    const auto own = tree.Get(dragId).Rect;
    const float dx = point.X - dragStart.X, dy = point.Y - dragStart.Y;
    if (!dragTarget || std::abs(dx) + std::abs(dy) < 14) return;
    const auto* target = FindEditorType(tree.Get(dragTarget).Editor);
    if (dragTarget != dragId) {
        const auto other = tree.Get(dragTarget).Rect;
        if (dragSwap) {
            drop = EDrop::Swap;
            preview->Shapes = {{own, true, true, target->Label, target->Icon}, {other, true, true, FindEditorType(tree.Get(dragId).Editor)->Label, FindEditorType(tree.Get(dragId).Editor)->Icon}};
            return;
        }
        auto after = tree;
        if (after.Join(dragId, dragTarget)) {
            drop = EDrop::Join;
            preview->Shapes = {{after.Get(dragId).Rect, true, true, "Join: " + std::string(target->Label) + " closes", Icon::Merge}};
        } else {
            drop = EDrop::Refused;
            preview->Shapes = {{other, false, true, "Only areas with the same edge can be joined", Icon::Close}};
        }
        return;
    }
    if (dragSwap) { preview->Shapes = {{own, true, false, "Drop on another area to swap", ""}}; return; }
    dropVertical = std::abs(dx) >= std::abs(dy);
    dropFirst = (dragEdges & (dropVertical ? AreaHandle::Left : AreaHandle::Top)) != 0;
    dropPosition = std::round(dropVertical ? point.X - own.X : point.Y - own.Y);
    const auto editor = EditorForSplit(dragId);
    const float length = (dropVertical ? own.Width : own.Height) - FAreaTree::Gap;
    // The middle is easy to hit.
    if (std::abs(dropPosition - length * .5f) < 8) dropPosition = std::round(length * .5f);
    const bool fits = tree.CanSplit(dragId, dropVertical, dropPosition, dropFirst, editor);
    drop = fits ? EDrop::Split : EDrop::Refused;
    FRect part = own;
    if (dropVertical) { if (dropFirst) part.Width = dropPosition; else { part.X += dropPosition; part.Width -= dropPosition; } }
    else { if (dropFirst) part.Height = dropPosition; else { part.Y += dropPosition; part.Height -= dropPosition; } }
    const auto* type = FindEditorType(editor);
    preview->Shapes = {{part, fits, true, fits ? std::string("New: ") + type->Label : "Not enough space", fits ? type->Icon : Icon::Close}};
}
void AreaManager::EndDrag() {
    const auto kind = std::exchange(drag, EDrag::None);
    dragTree.reset();
    preview->Shapes.clear();
    studio.dirty = true;
    if (kind != EDrag::Corner) { if (kind != EDrag::None) changed = true; return; }
    auto& tree = Current().Tree;
    bool done = false;
    if (drop == EDrop::Split) done = tree.Split(dragId, dropVertical, dropPosition, dropFirst, EditorForSplit(dragId)) != 0;
    if (drop == EDrop::Join) done = tree.Join(dragId, dragTarget);
    if (drop == EDrop::Swap) done = tree.Swap(dragId, dragTarget);
    drop = EDrop::None;
    if (done) Modified();
}
bool AreaManager::CancelDrag() {
    if (!Dragging()) return false;
    if (drag == EDrag::Border && dragTree) Current().Tree = std::move(*dragTree);
    if (drag == EDrag::FloatMove || drag == EDrag::FloatEdge) if (auto* floating = Floating(dragId)) floating->Rect = dragRect;
    dragTree.reset();
    drag = EDrag::None;
    drop = EDrop::None;
    preview->Shapes.clear();
    Arrange();
    return true;
}
