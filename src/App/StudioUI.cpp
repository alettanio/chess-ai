// Window, pages and input of the scene editor.
#include "App/StudioUI.hpp"
#include "Engine/Assets/Assets.hpp"
#include <commctrl.h>
#include <shellapi.h>
#include "App/Areas.hpp"
#include "App/Packaging.hpp"
#include "App/EditorHud.hpp"
#include "App/UI/MainHud.hpp"
#include "App/UI/Menus.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "Slate/Animation.hpp"
#include <algorithm>
#include <stdexcept>
#include <thread>
using namespace EditorHud;
using namespace BPP::SceneEditor;
using BPP::UserWidget;

namespace {
constexpr const char* SettingsFile = "Engine/Config/Studio.json";
constexpr const char* KeysFile = "Engine/Config/KeyBindings.json";
}
StudioUI* StudioUI::current = nullptr;

/** Files that are dragged from the desktop onto the window. They are imported in the next tick, not inside of the message. */
static LRESULT CALLBACK DropProcedure(HWND window, UINT message, WPARAM first, LPARAM second, UINT_PTR, DWORD_PTR data) {
    if (message == WM_GETMINMAXINFO) {
        // Below this size not even the smallest interface has room for its buttons.
        const auto result = DefSubclassProc(window, message, first, second);
        auto& limits = *reinterpret_cast<MINMAXINFO*>(second);
        limits.ptMinTrackSize.x = std::max<LONG>(limits.ptMinTrackSize.x, MinWindowWidth);
        limits.ptMinTrackSize.y = std::max<LONG>(limits.ptMinTrackSize.y, MinWindowHeight);
        return result;
    }
    if (message != WM_DROPFILES) return DefSubclassProc(window, message, first, second);
    const auto drop = reinterpret_cast<HDROP>(first);
    for (UINT i = 0, count = DragQueryFileW(drop, UINT_MAX, nullptr, 0); i < count; ++i) {
        std::wstring file(size_t(DragQueryFileW(drop, i, nullptr, 0)) + 1, L'\0');
        file.resize(DragQueryFileW(drop, i, file.data(), UINT(file.size())));
        reinterpret_cast<StudioUI*>(data)->droppedFiles.push_back(file);
    }
    DragFinish(drop);
    return 0;
}

StudioUI::StudioUI(BppEngine& e, Scene& s, bool saved) : FFrameHost(e, s), edit(s), slate(BPP::Viewport::Get(), e.window), console(slate), persistent(saved) {
    current = this;
    game.EditorView = true;
    DragAcceptFiles(engine.window, TRUE);
    SetWindowSubclass(engine.window, DropProcedure, 1, reinterpret_cast<DWORD_PTR>(this));
    game.Notify = [this](const std::string& text, BPP::Slate::ENotification kind) { Notify(text, kind); };
    game.LoadLevel = [this](const std::string& name) { return LoadLevel(name); };
    game.OnClassesChanged = [this] { ScriptClassesChanged(); dirty = true; };
    game.AfterBuild = [] {
        if (!FProject::Get().IsOpen() || !FProject::Get().Settings.bCopyLibraries) return;
        if (const auto problem = Packaging::CopyLibraries(); !problem.empty()) LOG_ERR("DLLs of the game: " + problem);
    };
    LiveScript = [this](int object, size_t slot) -> void* { return game.World() ? game.World()->Running(object, slot) : nullptr; };
    // From now on buttons loaded from hud.hud call the methods of this object.
    BPP::FHudReflection::BindInstance("StudioUI", this);
    areas = std::make_unique<AreaManager>(*this, persistent);
    BPP::FHudReflection::BindInstance("AreaManager", areas.get());
    MapCommands();
    MapSettings();
    if (persistent) {
        FJson keys;
        if (FJson::Load(KeysFile, keys)) commands.LoadChords(keys);
        settings.Load(SettingsFile);
        // A project's simulation speed must not become the next project's default.
        if (auto* scale = settings.Find("p.TimeScale")) scale->Apply(scale->Default);
        // The look of the game belongs to its project.
        if (FProject::Get().IsOpen() && !settings.Load(FProject::Get().Config("Game.json"))) settings.SaveGame(FProject::Get().Config("Game.json"));
    }
    commands.OnChordsChanged = [this] { chordsDirty = dirty = true; };
    ShowProjectFiles();
    if (!CreatePages()) {
        areas.reset();
        current = nullptr;
        BPP::FHudReflection::UnbindInstance("AreaManager");
        BPP::FHudReflection::UnbindInstance("StudioUI");
        throw std::runtime_error("Engine/assets/hud/hud.hud has no complete MainHud page. Run Binaries/build_hud.exe to create the default interface");
    }

    FUiHitTreeBuilder::ClearPublishedTree();
    input.BindMouseButton(EKeys::LeftMouseButton, IE_Pressed, this, &StudioUI::LeftClick);
    input.BindMouseButton(EKeys::LeftMouseButton, IE_Released, [this](int32_t x, int32_t y) { LeftRelease(x, y); });
    input.BindMouseButton(EKeys::RightMouseButton, IE_Pressed, this, &StudioUI::RightClick);
    input.BindMouseButton(EKeys::RightMouseButton, IE_Released, [this](int32_t, int32_t) { OrbitReleased(1); });
    input.BindMouseButton(EKeys::MiddleMouseButton, IE_Pressed, [this](int32_t x, int32_t y) { OrbitPressed(0, x, y); });
    input.BindMouseButton(EKeys::MiddleMouseButton, IE_Released, [this](int32_t, int32_t) { OrbitReleased(0); });
    input.BindMouseMove(this, &StudioUI::MouseMove);
    input.BindMouseWheel(this, &StudioUI::Wheel);
    // The automatic test clicks by itself. A real click into its window would change what it checks.
    input.bEnabled = persistent;
}
StudioUI::~StudioUI() {
    game.Stop();
    SaveSettings();
    for (const auto& name : consoleCommands) FConsole::Get().RemoveCommand(name);
    slate.Reset();
    windows.clear();
    menus.clear();
    closed.clear();
    areas.reset();
    main.reset();
    BPP::FHudReflection::UnbindInstance("AreaManager");
    BPP::FHudReflection::UnbindInstance("StudioUI");
    FUiHitTreeBuilder::ClearPublishedTree();
    if (GetCapture() == engine.window) ReleaseCapture();
    current = nullptr;
}
void StudioUI::SaveSettings() {
    if (areas) areas->Save();
    if (persistent && settingsDirty) {
        settings.Save(SettingsFile);
        if (FProject::Get().IsOpen()) settings.SaveGame(FProject::Get().Config("Game.json"));
    }
    if (persistent && chordsDirty) {
        std::error_code ignored;
        std::filesystem::create_directories("Engine/Config", ignored);
        commands.SaveChords().Save(KeysFile);
    }
    settingsDirty = chordsDirty = false;
}

// ---- Pages -----------------------------------------------------------------
bool StudioUI::CreatePages() {
    // The classes come from memory. The file was read once by InitHud.
    auto next = BPP::CreateWidget<MainHud>();
    if (!next || !next->MissingWidgets.empty() || !AreaManager::PagesComplete()) return false;
    slate.Reset();
    windows.clear();
    menus.clear();
    if (main) BPP::Slate::FWidgetAnimator::Get().StopAll(main.get());
    auto& page = *next;
    areas->Detach();
    main = std::move(next);
    main->AddToViewport(MainLayer);
    areas->Attach(page);
    Resize();
    return true;
}
bool StudioUI::ReadInterface() {
    scene.Finish(true);
    edit.Cancel();
    box = EBox::None;
    if (GetCapture() == engine.window) ReleaseCapture();
    orbiting = false;
    auto& library = BPP::FWidgetLibrary::Get();
    auto previous = library.Documents();
    if (BPP::InitHudFolder(BPP::MainHudFile) != BPP::HResult::SUCES) return false;
    if (CreatePages()) return true;
    // The old pages stay on the screen, so their classes have to stay in memory too.
    library.Load(std::move(previous));
    return false;
}
void StudioUI::ReloadInterface() {
    if (ReadInterface()) Notify("Interface reloaded", BPP::Slate::ENotification::Success);
    else Notify("hud.hud is damaged or incomplete. The old interface stays", BPP::Slate::ENotification::Error);
}
bool StudioUI::TestFrame(int number) {
    CheckWorkspace(number);
    if (number == 30) scene.preview = scene.Find("Camera");
    if (number < 124) return true;
    if (!editorsChecked) { if (CheckEditors(number - 124)) return true; editorsChecked = true; toolFrame = 0; }
    if (!charactersChecked) { if (CheckCharacters(toolFrame++)) return true; charactersChecked = true; toolFrame = 0; }
    if (!landscapeChecked) { if (CheckLandscape(toolFrame++)) return true; landscapeChecked = true; toolFrame = 0; }
    if (!interfaceChecked) { if (CheckInterface(toolFrame++)) return true; interfaceChecked = true; toolFrame = 0; }
    if (CheckTools(toolFrame++)) return true;
    LOG_OUT("Physics demo: " + std::to_string(number) + " frames presented", true);
    return false;
}
UserWidget* StudioUI::FindPage(const std::string& className) const {
    if (main && main->IsA(className)) return main.get();
    for (const auto* list : {&menus, &windows}) for (const auto& page : *list) if (page->GetClassName() == className) return page.get();
    return areas ? areas->FindPage(className) : nullptr;
}
UserWidget* StudioUI::ShowPage(const std::string& className) {
    CloseMenus();
    dirty = true;
    if (auto* open = FindPage(className)) return open;
    scene.Finish(false);
    edit.Confirm();
    auto page = BPP::CreateWidget(className);
    if (!page || !page->MissingWidgets.empty()) { Notify("The page " + className + " is missing or incomplete. See latest.log", BPP::Slate::ENotification::Error); return nullptr; }
    auto* result = page.get();
    windows.push_back(std::move(page));
    if (auto* window = dynamic_cast<StudioWindow*>(result)) window->FitWindow();
    result->AddToViewport(WindowLayer + int(windows.size()));
    LimitInput();
    return result;
}
void StudioUI::ClosePage(UserWidget* page) {
    for (auto* list : {&menus, &windows}) {
        const auto found = std::find_if(list->begin(), list->end(), [&](const auto& item) { return item.get() == page; });
        if (found == list->end()) continue;
        page->RemoveFromParent();
        closed.push_back(std::move(*found));
        list->erase(found);
    }
    LimitInput();
    dirty = true;
}
void StudioUI::CloseMenus() { while (!menus.empty()) ClosePage(menus.back().get()); }
void StudioUI::ToggleMenu(const std::string& className, bool submenu) {
    dirty = true;
    const bool open = FindPage(className) != nullptr;
    // A submenu replaces only the menus that opened after its parent.
    while (menus.size() > (submenu ? 1u : 0u)) ClosePage(menus.back().get());
    if (open || !windows.empty()) return;
    scene.Finish(false);
    auto page = BPP::CreateWidget(className);
    if (!page || !page->MissingWidgets.empty()) { Notify("The menu " + className + " is missing or incomplete", BPP::Slate::ENotification::Error); return; }
    page->AddToViewport(MenuLayer + int(menus.size()));
    menus.push_back(std::move(page));
}
FVector2D StudioUI::UiMouse() const { const auto [x, y] = GetMousePosition(); const float s = BPP::Slate::InterfaceScale(); return {float(x) / s, float(y) / s}; }
FVector2D StudioUI::UiSize() const { const float s = BPP::Slate::InterfaceScale(); return {float(engine.swapChainExtent.width) / s, float(engine.swapChainExtent.height) / s}; }
void StudioUI::OpenSubmenu(const std::string& name, UserWidget* row) {
    size_t level = menus.size();
    for (size_t i = 0; i < menus.size(); ++i) if (slate.IsInside(row, menus[i].get())) level = i;
    if (level == menus.size()) { ToggleMenuAtMouse(name); return; }
    if (level + 1 < menus.size() && menus[level + 1]->GetClassName() == name) return;
    while (menus.size() > level + 1) ClosePage(menus.back().get());
    auto page = BPP::CreateWidget<StudioMenu>(name);
    if (!page || !page->MissingWidgets.empty()) { Notify("The menu " + name + " is missing or incomplete", BPP::Slate::ENotification::Error); return; }
    const auto* parent = dynamic_cast<StudioMenu*>(menus[level].get());
    const auto panel = slate.GeometryOf(parent ? static_cast<const BPP::Widget*>(parent->Panel) : row), place = slate.GeometryOf(row);
    page->RefreshCommands();
    page->OnRefresh();
    const float width = page->Panel->ComputeDesiredSize().X, right = panel.X + panel.Width + 2;
    page->PlaceAt({right + width <= UiSize().X ? right : panel.X - width - 2, place.Y - 6});
    page->AddToViewport(MenuLayer + int(menus.size()));
    menus.push_back(std::move(page));
    LimitInput();
    dirty = true;
}
void StudioUI::UpdateScale() {
    // The areas tell how much room they need. A smaller window gets a smaller interface instead of hidden parts.
    const auto need = areas ? areas->NeededSize() : FVector2D(0, 0);
    const float width = std::max(need.X, 980.f), height = std::max(need.Y, 560.f);
    const auto size = engine.swapChainExtent;
    const float fits = std::min(float(size.width) / width, float(size.height) / height);
    const float scale = std::clamp(fitInterface ? std::min(interfaceScale, fits) : interfaceScale, .5f, 2.f);
    if (std::abs(scale - BPP::Slate::InterfaceScale()) < .001f) return;
    BPP::Slate::SetInterfaceScale(scale);
    BPP::Viewport::Get().Invalidate();
    dirty = true;
}
void StudioUI::Resize() {
    if (!engine.swapChainExtent.width || !engine.swapChainExtent.height) return;
    UpdateScale();
    const auto size = engine.swapChainExtent;
    const float scale = BPP::Slate::InterfaceScale();
    areas->Arrange();
    for (const auto& window : windows) if (auto* page = dynamic_cast<StudioWindow*>(window.get())) page->FitWindow();
    int left = 330;
    if (auto* page = dynamic_cast<MainHud*>(main.get())) left = int(page->ArrangeTitle(UiSize().X) * scale);
    // Windows moves the program by the empty part of the title bar.
    iboxClear();
    Rect caption{{int16_t(left), 0}, {0, 0}, {int16_t(std::max(left + 1, int(std::min(size.width, 32767u)) - int(142 * scale))), 0}, {0, int16_t(float(TitleHeight) * scale)}};
    ibox(&caption, 2);
    dirty = true;
}
void StudioUI::Refresh() {
    const auto update = [](UserWidget* page) {
        if (auto* widget = dynamic_cast<StudioWidget*>(page)) { widget->RefreshCommands(); widget->OnRefresh(); }
    };
    update(main.get());
    areas->Refresh();
    for (const auto& page : menus) update(page.get());
    for (const auto& page : windows) update(page.get());
}
void StudioUI::Notify(const std::string& text, BPP::Slate::ENotification kind) {
    status = text;
    dirty = true;
    if (notifications || kind == BPP::Slate::ENotification::Error) BPP::Slate::FNotificationManager::Get().Add(text, kind);
}
std::string StudioUI::ChordOf(const std::string& command) {
    const auto* entry = commands.Find(command);
    return entry && entry->Chord.IsValid() ? entry->Chord.ToString() : std::string();
}
void StudioUI::BeginChange() {
    if (changing) return;
    changing = true;
    scene.Finish(false);
    scene.Checkpoint();
}

// ---- Frame -----------------------------------------------------------------
bool StudioUI::TickWidgets(float seconds) {
    BPP_PROFILE_SCOPE("Interface input");
    closed.clear();
    LimitInput();
    slate.Tick();
    areas->Tick();
    TickProject();
    TickLand(seconds);
    for (const auto& file : std::exchange(droppedFiles, {})) if (const auto asset = ImportFile(file); !asset.empty()) UseAsset(asset, FAssets::TypeOf(FAssets::Get().Find(asset)));
    UpdateProfiler();
    if (dirty || changing) ShareChanges();
    // One undo step lasts as long as the mouse button or the text field is in use.
    if (changing && !slate.GetCaptured() && !slate.WantsKeyboard()) changing = false;
    console.Tick();
    BPP::Viewport::Get().Tick(seconds);
    BPP::Slate::FWidgetAnimator::Get().Tick(seconds);
    BPP::Slate::FNotificationManager::Get().Tick(seconds);
    // Ctrl turns snapping on or off for a moment.
    const bool held = Moving() && IsInputKeyDown(EKeys::Control);
    if (held != scene.snapHeld) {
        scene.snapHeld = held;
        if (edit.Busy()) edit.Drag(LocalMouse()); else if (scene.mode != Transform::None) scene.Drag(LocalMouse(), float(engine.editorViewport.extent.width), float(engine.editorViewport.extent.height));
        dirty = true;
    }
    if (orbiting && GetCapture() != engine.window) orbiting = false;
    if (handling && GetCapture() != engine.window && persistent) ReleaseHandle(pressedAt + 1.f);
    if ((box == EBox::Pressed || box == EBox::Dragging) && GetCapture() != engine.window) { box = EBox::None; dirty = true; }

    saveDelay = settingsDirty || chordsDirty || areas->Changed() ? saveDelay + seconds : 0;
    if (saveDelay > 1) { SaveSettings(); saveDelay = 0; }
    if (autosave && !scene.playing && !scene.HasPlayState() && !Moving()) {
        autosaveTime += seconds;
        if (autosaveTime > autosaveMinutes * 60) { autosaveTime = 0; WriteBackup(); }
    }
    return slate.ConsumeRepaint();
}

// ---- Keyboard --------------------------------------------------------------
bool StudioUI::Idle() const { return windows.empty() && menus.empty() && !Moving() && !orbiting && box == EBox::None && !areas->Dragging(); }
bool StudioUI::GameHasKeys() const { return game.IsRunning() && windows.empty() && menus.empty() && !console.IsOpen() && !slate.WantsKeyboard(); }
bool StudioUI::HandleKey(const BPP::FKeyEvent& event) {
    if (event.Key == VK_ESCAPE && areas->CancelDrag()) return true;
    if (game.IsRunning() && game.Focus && GameHasKeys()) {
        // The game gets every key. Only the keys that control Play itself work as usual.
        if (event.Key == VK_F1 && event.Shift) { game.Focus = false; return dirty = true; }
        if (event.Key == VK_ESCAPE) { StopPlay(); return true; }
        for (const char* name : {"Play.Toggle", "Play.Stop", "Play.Step", "View.Profiler", "View.Console"})
            if (const auto* command = commands.Find(name); command && command->Chord.Matches(event)) return commands.Execute(name);
        return console.OnKey(event);
    }
    // A visible console area is used instead of the window.
    if (event.Key == VK_OEM_3 && !event.Ctrl && !event.Alt && !event.Repeat && !console.IsOpen() && windows.empty() && areas->FocusConsole()) return true;
    if (console.OnKey(event) || HandleEditKey(event)) return true;
    if (event.Key == VK_ESCAPE) {
        if (scene.mode != Transform::None) scene.Finish(true);
        else if (measuring && menus.empty() && windows.empty()) ToggleRuler();
        else if (!menus.empty()) CloseMenus();
        else if (!windows.empty()) CloseWindow();
        else if (land.Tool != ELandTool::None) SetLandTool(ELandTool::None);
        else return false;
        return dirty = true;
    }
    if (event.Key == VK_RETURN && scene.mode != Transform::None) { scene.Finish(false); return dirty = true; }
    return commands.ProcessKey(event);
}

// ---- Mouse -----------------------------------------------------------------
bool StudioUI::InViewport(glm::vec2 p) const {
    if (searchAnywhere) return true;
    const float s = BPP::Slate::InterfaceScale();
    return areas->IsScene({p.x / s, p.y / s});
}
glm::vec2 StudioUI::Local(glm::vec2 p) const { return p - glm::vec2(engine.editorViewport.offset.x, engine.editorViewport.offset.y); }
glm::vec2 StudioUI::LocalMouse() const { const auto [x, y] = GetMousePosition(); return Local({x, y}); }
/** An open window is modal: only pages at its height or above react. */
void StudioUI::LimitInput() { slate.SetInputLayer(windows.empty() ? INT32_MIN : WindowLayer + int(windows.size())); }

void StudioUI::LeftClick(int32_t x, int32_t y) {
    if (scene.mode != Transform::None) { scene.Finish(false); dirty = true; return; }
    if (edit.Busy()) { edit.Confirm(); dirty = true; return; }
    LimitInput();
    if (!menus.empty()) {
        // Buttons of the title bar switch menus by themselves. Any other place closes them.
        auto* target = slate.WidgetAt({float(x), float(y)});
        bool inside = slate.HasOpenPopup();
        for (const auto& menu : menus) inside |= slate.IsInside(target, menu.get());
        if (!inside && !dynamic_cast<BPP::Button*>(target)) { CloseMenus(); if (!target) return; }
    }
    const bool used = slate.OnMouseDown({float(x), float(y)});
    if (game.IsRunning()) {
        const bool inside = windows.empty() && InViewport({x, y});
        if (inside && !used) { if (game.Focus) game.World()->MousePressed(); game.Focus = true; }
        else if (!inside) game.Focus = false;
        dirty = true;
        if (used || inside) { box = EBox::None; return; }
    }
    if (used || !windows.empty() || !InViewport({x, y})) { box = EBox::None; return; }
    PressViewport({x, y});
    dirty = true;
}
void StudioUI::LeftRelease(int32_t x, int32_t y) { if (!ReleaseViewport({x, y})) slate.OnMouseUp({float(x), float(y)}); }
void StudioUI::OrbitPressed(int button, int32_t x, int32_t y) {
    if (button != orbitButton || !Idle() || scene.preview >= 0 || !InViewport({x, y}) || slate.WidgetAt({float(x), float(y)})) return;
    slate.ClearFocus();
    orbiting = true;
    lastMouse = {x, y};
    SetCapture(engine.window);
}
void StudioUI::OrbitReleased(int button) {
    if (!orbiting || button != orbitButton) return;
    orbiting = false;
    if (GetCapture() == engine.window) ReleaseCapture();
}
void StudioUI::RightClick(int32_t x, int32_t y) {
    if (scene.mode != Transform::None) { scene.Finish(true); dirty = true; return; }
    if (edit.Busy()) {
        // A cut that exists already returns to the middle of its edges.
        if (edit.Tool() == ETool::LoopSlide) { while (edit.Type('\b')) {} edit.Type('0'); edit.Confirm(); } else edit.Cancel();
        dirty = true;
        return;
    }
    if (areas->CancelDrag()) return;
    box = EBox::None;
    if (!windows.empty()) return;
    if (game.IsRunning() && game.Focus && InViewport({x, y})) { OrbitPressed(1, x, y); return; }
    if (!menus.empty()) { CloseMenus(); return; }
    // A tile opens the menu for its own file. Free space below the tiles belongs to the folder.
    selectedScript.clear();
    selectedAsset.clear();
    if (slate.OnMouseDown({float(x), float(y)}, 1)) return;
    OrbitPressed(1, x, y);
    if (orbiting || !Idle() || scene.preview >= 0 || !InViewport({x, y}) || slate.WidgetAt({float(x), float(y)})) return;
    if (edit.Active()) OpenEditMenu();
    else {
        const auto p = Local({x, y});
        const int object = scene.Pick(p.x, p.y, float(engine.editorViewport.extent.width), float(engine.editorViewport.extent.height));
        if (object < 0) return;
        if (!scene.objects[size_t(object)].data.selected) scene.SelectGroup(object, false);
        OpenObjectMenu();
    }
}
void StudioUI::MouseMove(int32_t x, int32_t y) {
    const glm::vec2 p{x, y};
    const auto view = engine.editorViewport;
    if (orbiting) {
        const auto delta = p - lastMouse;
        if (IsInputKeyDown(EKeys::Shift)) scene.camera.Pan(delta.x, delta.y, float(view.extent.height));
        else scene.camera.Orbit(delta.x, delta.y);
        lastMouse = p;
        // The cursor continues on the other side, so the view can turn without an end.
        const int left = view.offset.x, top = view.offset.y, right = left + int(view.extent.width) - 1, bottom = top + int(view.extent.height) - 1;
        if (!wrapMouse || right - left <= 8 || bottom - top <= 8 || GetForegroundWindow() != engine.window) return;
        POINT next{x <= left ? right - 2 : x >= right ? left + 2 : x, y <= top ? bottom - 2 : y >= bottom ? top + 2 : y};
        if (next.x == x && next.y == y) return;
        const glm::vec2 wrapped{next.x, next.y};
        ClientToScreen(engine.window, &next);
        if (SetCursorPos(next.x, next.y)) lastMouse = wrapped;
    } else if (land.Painting) {
        land.Mouse = p;
    } else if (edit.Busy()) {
        edit.Drag(Local(p));
        dirty = true;
    } else if (box == EBox::Pressed || box == EBox::Dragging) {
        boxEnd = p;
        if (glm::length(boxEnd - boxStart) > 5) box = EBox::Dragging;
        dirty = true;
    } else if (scene.mode == Transform::None) {
        LimitInput();
        slate.OnMouseMove({float(x), float(y)});
        land.Mouse = p;
        HoverView(p);
        // Shortcuts belong to the scene while the mouse is above it, except when a text is being written.
        if (Idle() && InViewport(p) && slate.GetFocused() && !slate.GetCaptured() && !slate.WantsKeyboard() && !slate.WidgetAt({float(x), float(y)})) slate.ClearFocus();
    } else {
        scene.Drag(Local(p), float(view.extent.width), float(view.extent.height));
        dirty = true;
    }
}
void StudioUI::Wheel(int32_t delta) {
    const auto [x, y] = GetMousePosition();
    LimitInput();
    const float notches = float(delta) / 120.f;
    if (slate.OnMouseWheel({float(x), float(y)}, notches)) return;
    if (WheelLand(notches)) return;
    if (edit.Busy() || scene.ArrayCount()) {
        if (edit.Busy()) edit.Wheel(notches);
        else scene.SetArrayCount(std::clamp(scene.ArrayCount() + (notches > 0 ? 1 : -1), 1, 256), LocalMouse(), float(engine.editorViewport.extent.width), float(engine.editorViewport.extent.height));
        dirty = true;
        return;
    }
    if (Idle() && scene.preview < 0 && InViewport({x, y})) scene.camera.Zoom(notches);
}

// ---- Test ------------------------------------------------------------------
void StudioUI::CheckWorkspace(int frame) {
    const auto require = [](bool ok, const char* text) { if (!ok) throw std::runtime_error(text); };
    const auto click = [this](int x, int y) { LeftClick(x, y); LeftRelease(x, y); };
    const auto clickWidget = [&](UserWidget* page, const char* name) {
        // Uses the painted place, so the test follows changes of the layout.
        auto* widget = page ? page->GetWidgetFromName(name) : nullptr;
        // Parts such as the title of a window are pages of their own.
        if (page && !widget) for (const auto& part : page->Content.allWidgets) if (const auto* inner = dynamic_cast<UserWidget*>(part.get()); inner && !widget) widget = inner->GetWidgetFromName(name);
        require(widget != nullptr, name);
        const auto size = engine.swapChainExtent;
        for (int y = 2; y < int(size.height); y += 4) for (int x = 2; x < int(size.width); x += 4)
            if (slate.IsInside(slate.WidgetAt({float(x), float(y)}), widget)) { click(x, y); return; }
        require(false, name);
    };
    CheckDetails(frame);
    if (frame == 117) {
        AddCube();
        SetPhysics("Dynamic");
        scene.objects[scene.active].data.position = {10, 5, 0};
        settings.Find("p.TimeScale")->Apply(0);
        TogglePlay();
    }
    if (frame == 119 || frame == 120) {
        require(game.IsRunning(), "Play did not start");
        if (frame == 120) TogglePlay();
        const auto view = engine.editorViewport;
        const int x = view.offset.x + int(view.extent.width / 2), y = view.offset.y + int(view.extent.height / 2);
        const auto before = scene.camera;
        game.World()->SetCameraOrbit({1, 2, 3}, {20, 45, 0}, 4);
        require(scene.camera.View() == before.View(), "A script replaced the editor camera");
        OrbitPressed(orbitButton, x, y);
        MouseMove(x + 24, y + 12);
        OrbitReleased(orbitButton);
        require(scene.camera.View() != before.View(), "Editor camera cannot move during Play or pause");
        scene.camera = before;
        if (frame == 120) TogglePlay();
    }
    if (frame == 123) {
        require(scene.playing && scene.time > 0 && scene.objects[scene.active].data.position.y < 5,
                "Play did not advance a rigid body after a zero time scale");
        StopPlay();
        require(scene.objects[scene.active].data.position.y == 5, "Stop did not restore the rigid body");
        scene.DeleteSelected();
        LOG_OUT("Editor camera moved during Play and pause. Rigid body reset on Stop", true);
    }
    if (frame == 1) require(FindPage("MainHud") && BPP::StaticClass<MainHud>() == main->Class, "The main page is not a MainHud");
    if (frame == 2) clickWidget(main.get(), "FileButton");
    if (frame == 4) { require(FindPage("FileMenu"), "The file menu did not open"); clickWidget(FindPage("FileMenu"), "SettingsButton"); }
    if (frame == 6) { require(FindPage("SettingsWindow") && menus.empty(), "Settings did not open from the menu"); OpenKeyBindings(); }
    if (frame == 9) {
        auto* page = FindPage("SettingsWindow");
        require(page && page->IsA("UserWidget") && page->GetClassName() == "SettingsWindow", "Settings use a wrong class");
        clickWidget(page, "CloseButton");
        require(!FindPage("SettingsWindow"), "Settings did not close");
        OpenLibrary();
    }
    if (frame == 12) {
        require(FindPage("TextureWindow"), "Textures did not open");
        if (!FAssets::Get().Find("huj", EAssetType::Texture).empty()) require(ApplyTexture("huj"), "Texture assignment failed");
        CloseWindow();
        scene.Begin(Transform::Move, {300, 300});
        scene.Constrain(4);
        dirty = true;
    }
    if (frame == 18) { scene.Finish(true); dirty = true; }
    if (frame == 20 && writableFolder) {
        const auto r = areas->RectOf(areas->Layout().Current().Tree.FindEditor("Content"));
        RightClick(int(r.X + r.Width) - 40, int(r.Y + r.Height) - 20);
        require(FindPage("ContentMenu"), "The content menu did not open");
    }
    if (frame == 22 && writableFolder) {
        auto* menu = FindPage("ContentMenu");
        require(menu && !menu->GetWidgetFromName("RenameButton")->IsVisible() &&
                !menu->GetWidgetFromName("DeleteButton")->IsVisible(), "Empty space has file actions");
        clickWidget(menu, "ContentAddButton");
    }
    if (frame == 24) {
        if (writableFolder) require(FindPage("ContentMenu") && FindPage("ContentAddMenu"), "Add did not open beside Content");
        CloseMenus();
    }
    if (frame == 26) {
        // Pages made in HudEditor are created from memory as well.
        for (const auto& name : BPP::FWidgetLibrary::Get().ClassNames()) {
            const auto* type = BPP::FWidgetLibrary::Get().FindClass(name);
            if (type && !type->NativeType) { OpenWindow(name); require(FindPage(name), "A custom page did not open"); break; }
        }
    }
    // Areas: change the editor, maximize, split, join, move the viewport and visit every workspace.
    const auto& tree = areas->Layout().Current().Tree;
    const int outliner = tree.FindEditor("Outliner"), view = tree.FindEditor("Viewport");
    if (frame == 34) {
        require(view && outliner && FindPage("OutlinerPanel") && FindPage("DetailsPanel") && FindPage("ContentPanel"), "The default areas are missing");
        areas->OpenEditorMenu(outliner);
    }
    if (frame == 35) clickWidget(FindPage("EditorMenu"), "Editor_Console");
    if (frame == 36) {
        require(menus.empty() && FindPage("ConsolePanel") && !FindPage("OutlinerPanel"), "The editor of an area did not change");
        const int console = tree.FindEditor("Console");
        areas->OpenEditorMenu(console);
        areas->ChooseEditor("Outliner");
    }
    if (frame == 38) areas->Maximize(outliner);
    if (frame == 40) {
        const auto r = areas->RectOf(outliner);
        require(areas->IsShown("Outliner") && !areas->IsShown("Viewport") && r.Width == float(engine.swapChainExtent.width), "The area was not maximized");
        require(!InViewport({r.X + 300, r.Y + 200}) && engine.editorViewport.extent.width == 1, "The hidden viewport reacts to the mouse");
        areas->Maximize(outliner);
    }
    if (frame == 42) {
        require(areas->IsShown("Viewport") && engine.editorViewport.extent.width > 100, "The areas were not restored");
        const auto r = areas->RectOf(outliner);
        // From the lower left corner upwards, and later back.
        click(int(r.X) + 4, int(r.Y + r.Height) - 4);
        LeftClick(int(r.X) + 4, int(r.Y + r.Height) - 4);
        require(areas->Dragging(), "The corner of an area does not react");
        MouseMove(int(r.X) + 6, int(r.Y + r.Height * .5f));
        LeftRelease(int(r.X) + 6, int(r.Y + r.Height * .5f));
    }
    if (frame == 44) {
        require(tree.Count() == 5, "The area was not split");
        const auto r = areas->RectOf(outliner);
        LeftClick(int(r.X) + 4, int(r.Y + r.Height) - 4);
        MouseMove(int(r.X) + 60, int(r.Y + r.Height) + 60);
        LeftRelease(int(r.X) + 60, int(r.Y + r.Height) + 60);
        require(tree.Count() == 4, "The areas were not joined");
    }
    if (frame == 45) {
        // The keyboard of the test has no Ctrl, so the drag starts here.
        const auto a = areas->RectOf(outliner), b = areas->RectOf(tree.FindEditor("Content"));
        AreaHandle corner;
        corner.Setup(*areas, AreaHandle::EKind::Corner, outliner, AreaHandle::Left | AreaHandle::Bottom);
        for (int i = 0; i < 2; ++i) {
            require(areas->BeginDrag(corner, {a.X + 4, a.Y + a.Height - 4}, true), "A corner cannot be dragged");
            areas->DragTo(i ? FVector2D(a.X + 40, a.Y + 40) : FVector2D(b.X + 40, b.Y + 40));
            areas->EndDrag();
            require(areas->RectOf(outliner).X == (i ? a.X : b.X), "Two areas did not change places");
        }
    }
    if (frame == 46) {
        const auto before = areas->RectOf(outliner);
        areas->OpenEditorMenu(outliner);
        areas->ChooseEditor("Viewport");
        require(areas->RectOf(view).X == before.X && areas->RectOf(outliner).X == 0, "The viewport did not change its place");
    }
    if (frame == 48) { areas->OpenEditorMenu(outliner); areas->ChooseEditor("Viewport"); ShowEditor("Statistics"); }
    if (frame == 49) { require(areas->IsShown("Statistics") && FProfiler::Get().IsEnabled(), "The statistics did not open"); areas->ToggleEditor("Statistics"); }
    if (frame == 50 || frame == 52 || frame == 54) areas->NextWorkspace();
    if (frame == 56) { require(areas->Layout().Current().Name == "Debug" && areas->IsShown("Console"), "The workspace did not change"); areas->ResetAllWorkspaces(); }
    if (frame == 60) {
        // Edit Mode with its toolbar and the shapes over the scene. Physics has to stop first.
        for (const auto& entry : commands.All()) require(!entry.second.Chord.IsValid() || !commands.FindConflict(entry.first, entry.second.Chord) || persistent, ("Two commands use the key of " + entry.first).c_str());
        StopPlay();
        scene.Select(scene.Find("JumpBall"), false);
        ToggleEditMode();
        require(edit.Active(), "Edit Mode did not start");
        SelectFaces();
        SelectAll();
        edit.xray = true;
    }
    if (frame == 66) {
        require(!engine.overlay.shapes.empty(), "Edit Mode shows no vertices");
        auto* viewport = FindPage("ViewportPanel");
        if (viewport && viewport->GetWidgetFromName("Tool_Mesh_Subdivide")) clickWidget(viewport, "Tool_Mesh_Subdivide"); else SubdivideMesh();
        BeginTool(ETool::InsetFaces);
        require(edit.Type('1') && edit.Busy(), "The inset tool did not start");
        edit.Confirm();
        dirty = true;
    }
    if (frame == 74) {
        require(edit.Mesh().Closed() && edit.Mesh().faces.size() > 5000, "Edit Mode damaged the mesh");
        LeaveEditMode();
        require(scene.CanUndo() && scene.components[size_t(scene.active)].mesh != nullptr, "The edited mesh was not kept");
    }
    if (frame == 75) { ShowAll(); SelectAll(); OpenObjectMenu(); }
    if (frame == 77) {
        auto* menu = FindPage("ObjectMenu");
        MenuItem* item = nullptr;
        if (menu) for (const auto& widget : menu->Content.allWidgets) if (auto* row = dynamic_cast<MenuItem*>(widget.get()); row && row->Command->Text == "Selection.Delete") item = row;
        require(item && !item->Shortcut->Text.empty(), "Delete is missing from the object menu");
        const auto r = slate.GeometryOf(item);
        click(int(r.X + r.Width * .5f), int(r.Y + r.Height * .5f));
        require(scene.objects.empty() && scene.active == -1, "Delete did not clear the scene");
    }
    if (frame == 79) {
        require(engine.objectscount == 0, "The renderer kept objects from an empty scene");
        Undo();
        require(!scene.objects.empty(), "Undo did not restore deleted objects");
    }
    if (frame == 80) Undo();
    if (frame == 32) { while (!windows.empty()) ClosePage(windows.back().get()); require(BPP::FWidgetLibrary::Get().FileReads() == 1, "hud.hud was read more than once"); }
}
