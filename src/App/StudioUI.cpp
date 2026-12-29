// Window, pages and input of the scene editor.
#include "App/StudioUI.hpp"
#include "App/EditorHud.hpp"
#include "App/UI/MainHud.hpp"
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

StudioUI::StudioUI(BppEngine& e, Scene& s, bool saved) : engine(e), scene(s), edit(s), slate(BPP::Viewport::Get(), e.window), console(slate), persistent(saved) {
    current = this;
    if (!scene.objects.empty()) textures["@default"] = scene.objects.front().data.texturePair;
    assetRoot = std::filesystem::absolute("Engine/Content").lexically_normal();
    assetPath = assetRoot;
    // From now on buttons loaded from hud.hud call the methods of this object.
    BPP::FHudReflection::BindInstance("StudioUI", this);
    MapCommands();
    MapSettings();
    if (persistent) {
        FJson keys;
        if (FJson::Load(KeysFile, keys)) commands.LoadChords(keys);
        settings.Load(SettingsFile);
    }
    commands.OnChordsChanged = [this] { chordsDirty = dirty = true; };
    ReloadAssets();
    if (!CreatePages()) {
        current = nullptr;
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
}
StudioUI::~StudioUI() {
    SaveSettings();
    for (const auto& name : consoleCommands) FConsole::Get().RemoveCommand(name);
    slate.Reset();
    windows.clear();
    menus.clear();
    closed.clear();
    main.reset();
    BPP::FHudReflection::UnbindInstance("StudioUI");
    FUiHitTreeBuilder::ClearPublishedTree();
    if (GetCapture() == engine.window) ReleaseCapture();
    current = nullptr;
}
void StudioUI::SaveSettings() {
    if (persistent && settingsDirty) settings.Save(SettingsFile);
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
    if (!next || !next->MissingWidgets.empty()) return false;
    slate.Reset();
    windows.clear();
    menus.clear();
    if (main) BPP::Slate::FWidgetAnimator::Get().StopAll(main.get());
    main = std::move(next);
    main->AddToViewport(MainLayer);
    Resize();
    return true;
}
bool StudioUI::ReloadInterface(const char* file) {
    scene.Finish(true);
    edit.Cancel();
    box = EBox::None;
    if (GetCapture() == engine.window) ReleaseCapture();
    orbiting = false;
    auto& library = BPP::FWidgetLibrary::Get();
    auto previous = library.Documents();
    if (BPP::InitHudFolder(file) != BPP::HResult::SUCES) return false;
    if (CreatePages()) return true;
    // The old pages stay on the screen, so their classes have to stay in memory too.
    library.Load(std::move(previous));
    return false;
}
UserWidget* StudioUI::FindPage(const std::string& className) const {
    if (main && main->IsA(className)) return main.get();
    for (const auto* list : {&menus, &windows}) for (const auto& page : *list) if (page->GetClassName() == className) return page.get();
    return nullptr;
}
UserWidget* StudioUI::ShowPage(const std::string& className) {
    CloseMenus();
    dirty = true;
    if (auto* open = FindPage(className)) return open;
    scene.Finish(false);
    edit.Confirm();
    auto page = BPP::CreateWidget(className);
    if (!page || !page->MissingWidgets.empty()) { Notify("The page " + className + " is missing or incomplete. See bpp-engine.log", BPP::Slate::ENotification::Error); return nullptr; }
    auto* result = page.get();
    windows.push_back(std::move(page));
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
void StudioUI::Resize() {
    const auto size = engine.swapChainExtent;
    const uint32_t side = uint32_t(panelWidth), below = StatusHeight + (drawer ? uint32_t(drawerHeight) : 0u);
    engine.editorViewport = {{dockLeft ? panelWidth : 0, TopHeight},
        {size.width > side ? size.width - side : 1u, size.height > TopHeight + below ? size.height - TopHeight - below : 1u}};
    if (auto* page = dynamic_cast<MainHud*>(main.get())) page->Resize(dockLeft, float(panelWidth), float(drawerHeight));
    // Windows moves the program by the empty part of the title bar.
    iboxClear();
    Rect caption{{int16_t(330), 0}, {0, 0}, {int16_t(std::max(331, int(std::min(size.width, 32767u)) - 142)), 0}, {0, int16_t(TitleHeight)}};
    ibox(&caption, 2);
    dirty = true;
}
void StudioUI::Refresh() {
    const auto update = [](UserWidget* page) {
        if (auto* widget = dynamic_cast<StudioWidget*>(page)) { widget->RefreshCommands(); widget->OnRefresh(); }
    };
    update(main.get());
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
FRect StudioUI::DrawerRect() const {
    const auto view = engine.editorViewport;
    return {float(view.offset.x), float(engine.swapChainExtent.height) - StatusHeight - float(drawerHeight), float(view.extent.width), drawer ? float(drawerHeight) : 0.f};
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
    // One undo step lasts as long as the mouse button or the text field is in use.
    if (changing && !slate.GetCaptured() && !slate.WantsKeyboard()) changing = false;
    console.Tick();
    BPP::Viewport::Get().Tick(seconds);
    BPP::Slate::FWidgetAnimator::Get().Tick(seconds);
    BPP::Slate::FNotificationManager::Get().Tick(seconds);
    if (orbiting && GetCapture() != engine.window) orbiting = false;
    if ((box == EBox::Pressed || box == EBox::Dragging) && GetCapture() != engine.window) { box = EBox::None; dirty = true; }

    saveDelay = settingsDirty || chordsDirty ? saveDelay + seconds : 0;
    if (saveDelay > 1) { SaveSettings(); saveDelay = 0; }
    if (autosave && !scene.playing && !scene.HasPlayState() && !Moving()) {
        autosaveTime += seconds;
        if (autosaveTime > autosaveMinutes * 60) { autosaveTime = 0; WriteScene("Engine/Content/Autosave.scene"); }
    }
    return slate.ConsumeRepaint();
}
void StudioUI::FramePresented() {
    if (frameLimit > 0) std::this_thread::sleep_until(presented + std::chrono::microseconds(1000000 / frameLimit));
    presented = std::chrono::steady_clock::now();
    ++frameCount;
    const float elapsed = std::chrono::duration<float>(presented - fpsStart).count();
    if (elapsed < .5f) return;
    fps = uint32_t(float(frameCount) / elapsed + .5f);
    frameCount = 0;
    fpsStart = presented;
    dirty = true;
}

// ---- Keyboard --------------------------------------------------------------
bool StudioUI::Idle() const { return windows.empty() && menus.empty() && !Moving() && !orbiting && box == EBox::None; }
bool StudioUI::HandleKey(const BPP::FKeyEvent& event) {
    if (console.OnKey(event) || HandleEditKey(event)) return true;
    if (event.Key == VK_ESCAPE) {
        if (scene.mode != Transform::None) scene.Finish(true);
        else if (!menus.empty()) CloseMenus();
        else if (!windows.empty()) ClosePage(windows.back().get());
        else return false;
        return dirty = true;
    }
    if (event.Key == VK_RETURN && scene.mode != Transform::None) { scene.Finish(false); return dirty = true; }
    return commands.ProcessKey(event);
}

// ---- Mouse -----------------------------------------------------------------
bool StudioUI::InViewport(glm::vec2 p) const {
    const auto r = engine.editorViewport;
    return p.x >= float(r.offset.x) && p.y >= float(r.offset.y) && p.x < float(r.offset.x) + float(r.extent.width) && p.y < float(r.offset.y) + float(r.extent.height);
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
        bool inside = false;
        for (const auto& menu : menus) for (const auto& widget : menu->Content.allWidgets) inside |= widget.get() == target;
        if (!inside && !dynamic_cast<BPP::Button*>(target)) { CloseMenus(); if (!target) return; }
    }
    if (slate.OnMouseDown({float(x), float(y)}) || !windows.empty() || !InViewport({x, y})) { box = EBox::None; return; }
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
    box = EBox::None;
    if (!windows.empty()) return;
    if (!menus.empty()) { CloseMenus(); return; }
    // A tile opens the menu for its own file. Free space below the tiles belongs to the folder.
    selectedScript.clear();
    if (slate.OnMouseDown({float(x), float(y)}, 1)) return;
    if (DrawerRect().Contains({float(x), float(y)})) { OpenContentMenu(); return; }
    OrbitPressed(1, x, y);
    if (orbiting || !Idle() || scene.preview >= 0 || !InViewport({x, y}) || slate.WidgetAt({float(x), float(y)})) return;
    if (edit.Active()) OpenEditMenu();
    else {
        const auto p = Local({x, y});
        const int object = scene.Pick(p.x, p.y, float(engine.editorViewport.extent.width), float(engine.editorViewport.extent.height));
        if (object < 0) return;
        if (!scene.objects[size_t(object)].data.selected) scene.Select(object, false);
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
        require(widget != nullptr, name);
        const auto size = engine.swapChainExtent;
        for (int y = 2; y < int(size.height); y += 4) for (int x = 2; x < int(size.width); x += 4)
            if (slate.WidgetAt({float(x), float(y)}) == widget) { click(x, y); return; }
        require(false, name);
    };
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
        const std::filesystem::path texture = "Engine/assets/texture/huj.bc7";
        if (std::filesystem::exists(texture)) require(ApplyTexture(std::filesystem::absolute(texture)), "Texture assignment failed");
        CloseWindow();
        scene.Begin(Transform::Move, {300, 300});
        scene.Constrain(4);
        dirty = true;
    }
    if (frame == 18) { scene.Finish(true); dirty = true; }
    if (frame == 20 && drawer && writableFolder) {
        RightClick(engine.editorViewport.offset.x + int(engine.editorViewport.extent.width) - 40, int(engine.swapChainExtent.height) - StatusHeight - 20);
        require(FindPage("ContentMenu"), "The content menu did not open");
    }
    if (frame == 24) CloseMenus();
    if (frame == 26) {
        // Pages made in HudEditor are created from memory as well.
        for (const auto& name : BPP::FWidgetLibrary::Get().ClassNames()) {
            const auto* type = BPP::FWidgetLibrary::Get().FindClass(name);
            if (type && !type->NativeType) { OpenWindow(name); require(FindPage(name), "A custom page did not open"); break; }
        }
    }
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
        if (main->GetWidgetFromName("Tool_Mesh_Subdivide")) clickWidget(main.get(), "Tool_Mesh_Subdivide"); else SubdivideMesh();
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
    if (frame == 80) Undo();
    if (frame == 32) { while (!windows.empty()) CloseWindow(); require(BPP::FWidgetLibrary::Get().FileReads() == 1, "hud.hud was read more than once"); }
}
