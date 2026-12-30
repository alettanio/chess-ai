// Functions of the editor. Each one is reflected, so HudEditor can connect any button to it by name.
#include "App/StudioUI.hpp"
#include "App/Areas.hpp"
#include "App/SceneFile.hpp"
#include "App/ScriptFiles.hpp"
#include "App/UI/InputWindow.hpp"
#include "App/UI/Menus.hpp"
#include "App/UI/SettingsWindow.hpp"
#include "App/UI/Windows.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "TextureEngine/TextureLoader.hpp"
#include <shellapi.h>
#include <algorithm>
#include <cctype>
#include <stdexcept>
namespace fs = std::filesystem;
using namespace BPP::SceneEditor;
using BPP::Slate::ENotification;

void StudioUI::Begin(bool keepMenus) {
    dirty = true;
    if (!keepMenus) CloseMenus();
}

// ---- Window ----------------------------------------------------------------
void StudioUI::Exit() { Begin(true); RequestExit(); }
void StudioUI::Minimize() { Begin(true); ::ShowWindow(engine.window, SW_MINIMIZE); }
void StudioUI::Maximize() { Begin(true); ::ShowWindow(engine.window, IsZoomed(engine.window) ? SW_RESTORE : SW_MAXIMIZE); }
void StudioUI::OpenWindow(std::string name) { Begin(); ShowPage(name); }
void StudioUI::CloseWindow() { Begin(); if (!windows.empty()) ClosePage(windows.back().get()); }

// ---- Menus and tools -------------------------------------------------------
void StudioUI::ToggleFileMenu() { ToggleMenu("FileMenu"); }
void StudioUI::ToggleAddMenu() { ToggleMenu("AddMenu"); }
void StudioUI::ToggleMeshMenu() { ToggleMenu("MeshMenu", true); }
void StudioUI::ToggleLightMenu() { ToggleMenu("LightMenu", true); }
void StudioUI::ToggleCameraMenu() { ToggleMenu("CameraMenu", true); }
void StudioUI::OpenContentMenu() {
    const auto script = selectedScript;
    CloseMenus();
    selectedScript = script;
    ToggleMenu("ContentMenu");
    const auto [x, y] = GetMousePosition();
    if (auto* menu = dynamic_cast<ContentMenu*>(FindPage("ContentMenu"))) { menu->OnRefresh(); menu->PlaceAt({float(x), float(y)}); }
}
void StudioUI::OpenSettings() { Begin(); OpenPage<SettingsWindow>(); }
void StudioUI::OpenKeyBindings() { Begin(); if (auto* page = OpenPage<SettingsWindow>()) page->ShowCategory("Key Bindings"); }
void StudioUI::OpenProjectInput() { Begin(); OpenPage<InputWindow>(); }
void StudioUI::OpenImport() { Begin(); OpenPage<ImportWindow>(); }
void StudioUI::OpenLibrary() { Begin(); OpenPage<TextureWindow>(); }
void StudioUI::OpenHelp() { Begin(); OpenPage<HelpWindow>(); }

// ---- Scene -----------------------------------------------------------------
void StudioUI::WriteScene(const std::string& path) {
    const auto lookup = [&](uint32_t texture) -> std::string {
        if (texture == UINT32_MAX) return {};
        for (const auto& item : textures) if (item.second == texture) return fs::path(item.first).filename().string();
        throw std::runtime_error("Unknown texture");
    };
    try {
        const bool ok = SceneFile::Save(scene, path, lookup);
        Notify(ok ? "Saved " + fs::path(path).filename().string() : "The scene could not be saved", ok ? ENotification::Success : ENotification::Error);
    } catch (const std::exception&) { Notify("The scene could not be saved", ENotification::Error); }
    ReloadAssets();
}
void StudioUI::SaveScene() { Begin(); WriteScene("Engine/Content/Studio.scene"); }
void StudioUI::LoadScene() { Begin(); ReadScene("Engine/Content/Studio.scene"); }
void StudioUI::ReadScene(const std::string& path) {
    const auto resolve = [&](const std::string& name) {
        if (name == "@default") return textures.at(name);
        const auto key = (fs::path("Engine/assets/texture") / name).string();
        if (!textures.count(key)) {
            vkDeviceWaitIdle(engine.device);
            const auto texture = engine.loadCachedTextureFromGPU(key);
            if (texture == UINT32_MAX) return texture;
            textures[key] = texture;
        }
        return textures.at(key);
    };
    bool ok = false;
    LeaveEditMode();
    try { ok = SceneFile::Load(scene, path, resolve); } catch (const std::exception&) {}
    Notify(ok ? "Opened " + fs::path(path).filename().string() : fs::path(path).filename().string() + " could not be opened", ok ? ENotification::Success : ENotification::Error);
}
void StudioUI::Undo() { Begin(); status = (edit.Active() ? edit.Undo() : scene.Undo()) ? "Undo" : edit.Active() ? "Nothing to undo in Edit Mode. Tab returns to the scene" : "Nothing to undo"; }
void StudioUI::Redo() { Begin(); status = (edit.Active() ? edit.Redo() : scene.Redo()) ? "Redo" : "Nothing to redo"; }
void StudioUI::AddObject(Primitive kind, const std::function<void(Component&)>& setup) {
    Begin();
    scene.Finish(false);
    scene.preview = -1;
    scene.Checkpoint();
    if (!scene.Add(kind)) { Notify("Limit reached: 2048 objects and 8 lights", ENotification::Warning); return; }
    if (setup) setup(scene.components.back());
    status = "Added " + scene.names.back();
}
void StudioUI::AddCube() { AddObject(Primitive::Cube); }
void StudioUI::AddSphere() { AddObject(Primitive::Sphere); }
void StudioUI::AddPlane() { AddObject(Primitive::Plane); }
void StudioUI::AddCylinder() { AddObject(Primitive::Cylinder); }
void StudioUI::AddCone() { AddObject(Primitive::Cone); }
void StudioUI::AddTorus() { AddObject(Primitive::Torus); }
void StudioUI::AddCapsule() { AddObject(Primitive::Capsule); }
void StudioUI::AddPointLight() { AddObject(Primitive::Light); }
void StudioUI::AddWarmLight() { AddObject(Primitive::Light, [](Component& c) { c.color = {1.f, .45f, .13f}; }); }
void StudioUI::AddCoolLight() { AddObject(Primitive::Light, [](Component& c) { c.color = {.24f, .62f, 1.f}; }); }
void StudioUI::AddCamera() { AddObject(Primitive::Camera); }
void StudioUI::AddWideCamera() { AddObject(Primitive::Camera, [](Component& c) { c.fov = 80; }); }
void StudioUI::AddTeleCamera() { AddObject(Primitive::Camera, [](Component& c) { c.fov = 25; }); }
void StudioUI::PhysicsDemo() {
    Begin();
    scene.Checkpoint();
    const bool ok = scene.Demo();
    Notify(ok ? "JumpBall added: Space jumps after landing" : "The demo is already in the scene or the scene is full", ok ? ENotification::Success : ENotification::Warning);
}
void StudioUI::TogglePlay() {
    Begin();
    LeaveEditMode();
    if (game.IsWaiting()) { game.Stop(); status = "Play was cancelled"; return; }
    if (!scene.HasPlayState()) { game.Play(); status = game.IsWaiting() ? "The game starts when the scripts are ready" : "Playing"; return; }
    scene.playing = !scene.playing;
    status = scene.playing ? "Playing" : "Paused";
}
void StudioUI::StopPlay() {
    Begin();
    const bool playing = scene.HasPlayState();
    game.Stop();
    status = playing ? "Stopped, the scene is restored" : "Nothing is playing";
}
void StudioUI::ReloadScripts() { Begin(); game.Reload(); status = "Building scripts"; }
bool StudioUI::LoadLevel(const std::string& name) {
    auto path = fs::path("Engine/Content") / fs::u8path(name);
    if (path.extension() != ".scene") path += ".scene";
    std::error_code error;
    if (!fs::exists(path, error)) return false;
    ReadScene(path.string());
    return true;
}
void StudioUI::StepPlay() {
    Begin();
    LeaveEditMode();
    if (!scene.HasPlayState()) { scene.BeginPlay(); game.Tick(0, false); }
    if (!game.IsRunning()) return;
    // One frame of 1/60 second with scripts and physics.
    scene.playing = true;
    game.Tick(1.f / 60, false);
    for (int i = 0; i < 2 && game.IsRunning(); ++i) { game.BeforeStep(1.f / 120); scene.Step(1.f / 120); game.AfterStep(); }
    scene.playing = false;
    status = "One frame";
}
void StudioUI::TogglePreview() {
    Begin();
    LeaveEditMode();
    if (scene.preview >= 0) scene.preview = -1;
    else for (int i = 0; i < int(scene.components.size()); ++i) if (scene.components[size_t(i)].kind == Primitive::Camera) { scene.preview = i; if (i == scene.active) break; }
    status = scene.preview < 0 ? "Editor view. Add a camera to look through it" : "Looking through " + scene.names[size_t(scene.preview)];
}

// ---- Joints ----------------------------------------------------------------
void StudioUI::Connect(BPP::Physics::JointType type) {
    using namespace BPP::Physics;
    Begin();
    const int a = scene.active;
    int b = -1;
    for (size_t i = 0; i < scene.objects.size(); ++i) if (int(i) != a && scene.objects[i].data.selected) { b = int(i); break; }
    if (a < 0) { Notify("Select one or two objects first", ENotification::Warning); return; }
    const auto movable = [&](int i) { return i >= 0 && scene.components[size_t(i)].body.motion == Motion::Dynamic; };
    if (!movable(a) && !movable(b)) { Notify("A joint needs a dynamic object", ENotification::Warning); return; }
    scene.Finish(false);
    scene.Checkpoint();
    const auto position = [&](int i) { return scene.objects[size_t(i)].data.position; };
    // Two objects meet in the middle. The world holds a single object from above.
    auto anchor = b < 0 ? position(a) : (position(a) + position(b)) * .5f;
    if (b < 0 && (type == JointType::Ball || type == JointType::Distance)) anchor.y += 2;
    if (!scene.Connect(type, a, b, anchor)) { Notify("These objects cannot be connected", ENotification::Error); return; }
    Notify(scene.names[size_t(a)] + " connected to " + (b < 0 ? std::string("the world") : scene.names[size_t(b)]), ENotification::Success);
}
void StudioUI::ConnectBall() { Connect(BPP::Physics::JointType::Ball); }
void StudioUI::ConnectHinge() { Connect(BPP::Physics::JointType::Hinge); }
void StudioUI::ConnectFixed() { Connect(BPP::Physics::JointType::Fixed); }
void StudioUI::ConnectRope() { Connect(BPP::Physics::JointType::Distance); }
void StudioUI::Disconnect() {
    Begin();
    if (scene.active < 0) return;
    const auto uid = scene.components[size_t(scene.active)].uid;
    std::vector<uint32_t> joints;
    for (size_t i = 0; i < scene.world.JointCount(); ++i) { const auto& j = *scene.world.JointAt(i); if (uid && (j.a == uid || j.b == uid)) joints.push_back(j.handle); }
    if (!joints.empty()) scene.Checkpoint();
    for (const auto handle : joints) scene.world.RemoveJoint(handle);
    Notify(joints.empty() ? "The object has no joints" : "Joints removed: " + std::to_string(joints.size()));
}

// ---- Selection -------------------------------------------------------------
void StudioUI::Duplicate() {
    Begin();
    if (edit.Active()) { if (EditMesh([](auto& m) { return m.Duplicate(); }, "Duplicated", "Select something first")) BeginTool(ETool::Move); return; }
    if (!scene.DuplicateSelected()) return;
    // The copy follows the mouse until the next click. From a menu it stays where it is.
    const auto [x, y] = GetMousePosition();
    if (InViewport({x, y})) scene.Begin(Transform::Move, Local({x, y}));
    status = "Duplicated";
}
void StudioUI::DeleteSelection() { Begin(); if (edit.Active()) { edit.Mode() == ESelect::Vertex ? DeleteVertices() : edit.Mode() == ESelect::Edge ? DeleteEdges() : DeleteFaces(); return; } const int count = scene.DeleteSelected(); status = count ? "Deleted " + std::to_string(count) + (count == 1 ? " object" : " objects") : "The scene keeps at least one object"; }
void StudioUI::SelectAll() {
    Begin();
    if (edit.Active()) { edit.Select([](auto& m) { m.SelectAll(true); }); return; }
    scene.Select(-1, false);
    for (int i = 0; i < int(scene.objects.size()); ++i) scene.Select(i, i > 0);
}
void StudioUI::DeselectAll() { Begin(); if (edit.Active()) edit.Select([](auto& m) { m.SelectAll(false); }); else scene.Select(-1, false); }
void StudioUI::HideSelection() { Begin(); scene.HideSelected(false); }
void StudioUI::HideOthers() { Begin(); scene.HideSelected(true); }
void StudioUI::ShowAll() { Begin(); scene.UnhideAll(); }
void StudioUI::FocusSelection() {
    Begin();
    scene.preview = -1;
    glm::vec3 low, high;
    if (!edit.Active()) scene.Focus();
    else if (edit.Mesh().SelectionBounds(low, high) || edit.Mesh().Bounds(low, high)) {
        scene.camera.target = glm::vec3(edit.Model() * glm::vec4((low + high) * .5f, 1));
        scene.camera.distance = std::max(.5f, glm::length((high - low) * edit.Scale()) * 1.8f);
    }
}
void StudioUI::RemoveTexture() {
    Begin();
    if (scene.active < 0 || !IsMesh(scene.components[size_t(scene.active)].kind)) return;
    scene.Checkpoint();
    scene.objects[size_t(scene.active)].data.texturePair = UINT32_MAX;
    scene.dataDirty = true;
}

// ---- Transform and view ----------------------------------------------------
void StudioUI::BeginTransform(Transform kind) {
    if (edit.Active()) { BeginTool(kind == Transform::Move ? ETool::Move : kind == Transform::Rotate ? ETool::Rotate : ETool::Scale); return; }
    Begin();
    if (!scene.Begin(kind, LocalMouse())) status = "Select an object first";
}
void StudioUI::MoveTool() { BeginTransform(Transform::Move); }
void StudioUI::RotateTool() { BeginTransform(Transform::Rotate); }
void StudioUI::ScaleTool() { BeginTransform(Transform::Scale); }
void StudioUI::ConstrainAxis(int axis) {
    if (edit.Busy()) { edit.Constrain(axis); dirty = true; return; }
    scene.Constrain(axis);
    const auto p = LocalMouse();
    scene.Drag(p, float(engine.editorViewport.extent.width), float(engine.editorViewport.extent.height));
    dirty = true;
}
void StudioUI::ToggleSnap() { Begin(); scene.snap = !scene.snap; status = scene.snap ? "Snapping on" : "Snapping off"; SettingsChanged(); }
void StudioUI::Align(int axis) { scene.camera.Align(axis); dirty = true; }
void StudioUI::TurnCamera(float yaw, float pitch) { scene.camera.Turn(yaw, pitch); dirty = true; }
void StudioUI::ResetView() {
    Begin();
    scene.preview = -1;
    // Only the place of the camera returns to its start. Preferences stay.
    const Camera start;
    auto& camera = scene.camera;
    camera.target = start.target; camera.yaw = start.yaw; camera.pitch = start.pitch; camera.distance = start.distance; camera.ortho = start.ortho;
    status = "View reset";
}
void StudioUI::FrameAll() { Begin(); scene.preview = -1; scene.FrameAll(); }
void StudioUI::ToggleOrtho() { Begin(); scene.camera.ortho = !scene.camera.ortho; }
void StudioUI::CycleViewMode() { Begin(); viewMode = (viewMode + 1) % 3; SettingsChanged(); }

// ---- Content browser -------------------------------------------------------
void StudioUI::ToggleDrawer() { Begin(); areas->ToggleEditor("Content"); }
void StudioUI::ToggleEngineFolder() {
    Begin();
    showEngine = !showEngine;
    assetRoot = fs::absolute(showEngine ? "Engine" : "Engine/Content").lexically_normal();
    Navigate(assetRoot);
}
void StudioUI::Rescan() { Begin(); ReloadAssets(); }
void StudioUI::ParentFolder() { Begin(); if (assetPath != assetRoot) Navigate(assetPath.parent_path()); }
void StudioUI::Navigate(fs::path folder) { assetPath = std::move(folder); selectedScript.clear(); ReloadAssets(); }
void StudioUI::ReloadAssets() {
    assets.clear();
    folders.clear();
    ++assetRevision;
    dirty = true;
    std::error_code error;
    fs::create_directories("Engine/Content", error);
    if (!fs::is_directory(assetPath, error)) assetPath = assetRoot;
    writableFolder = ScriptFiles::Writable(assetPath);
    for (auto path = assetPath; !path.empty(); path = path.parent_path()) {
        folders.push_back({path, true});
        if (path == assetRoot || path == path.root_path()) break;
    }
    std::reverse(folders.begin(), folders.end());
    for (fs::directory_iterator it(assetPath, error), end; !error && it != end; it.increment(error)) {
        const auto path = it->path();
        if (path.filename() == ".gitkeep" || (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        const bool directory = it->is_directory(error);
        if (error) break;
        bool pair = false;
        if (!directory && (path.extension() == ".cpp" || path.extension() == ".hpp")) {
            // A header and its source are one script.
            auto other = path;
            other.replace_extension(path.extension() == ".cpp" ? ".hpp" : ".cpp");
            pair = !(GetFileAttributesW(other.c_str()) & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY));
            if (pair && path.extension() == ".hpp") continue;
        }
        assets.push_back({path, directory, pair});
    }
    if (error) status = "The folder cannot be read";
    std::sort(assets.begin(), assets.end(), [](const auto& a, const auto& b) { return a.directory != b.directory ? a.directory > b.directory : a.path < b.path; });
    for (const auto& asset : assets) if (asset.directory) folders.push_back(asset);
}
void StudioUI::OpenAsset(const fs::path& chosen) {
    auto path = chosen;
    std::error_code error;
    Begin();
    if (fs::is_directory(path, error)) { Navigate(path); return; }
    const auto extension = path.extension();
    if (extension == ".bc7") { if (ApplyTexture(path) && FindPage("TextureWindow")) CloseWindow(); return; }
    if (extension == ".scene") { ReadScene(path.string()); return; }
    if (extension == ".cpp" && IsInputKeyDown(EKeys::Shift) && fs::exists(fs::path(path).replace_extension(".hpp"), error)) path.replace_extension(".hpp");
    status = path.filename().u8string();
    // A visible text editor shows the file. Without one the program of the computer opens it.
    if (!IsInputKeyDown(EKeys::Control) && areas->OpenText(path)) return;
    if (extension != ".cpp" && extension != ".hpp") return;
    if (OpenInCodeEditor(path)) return;
    const auto argument = L"\"" + path.wstring() + L"\"";
    if (INT_PTR(ShellExecuteW(engine.window, L"open", L"notepad.exe", argument.c_str(), nullptr, SW_SHOW)) <= 32) Notify("No program can open this file", ENotification::Error);
}
void StudioUI::OpenScript(int action) {
    const auto script = selectedScript;
    Begin();
    selectedScript = script;
    if (!writableFolder) { Notify("Choose a folder inside Content", ENotification::Warning); return; }
    if ((action == int(ScriptWindow::EAction::Rename) || action == int(ScriptWindow::EAction::Delete)) && script.empty()) { Notify("Right click a C++ class first", ENotification::Warning); return; }
    if (auto* page = OpenPage<ScriptWindow>()) page->Setup(ScriptWindow::EAction(action));
}
void StudioUI::NewScript() { OpenScript(int(ScriptWindow::EAction::Create)); }
void StudioUI::RenameScript() { OpenScript(int(ScriptWindow::EAction::Rename)); }
void StudioUI::DeleteScript() { OpenScript(int(ScriptWindow::EAction::Delete)); }
void StudioUI::NewFolder() { OpenScript(int(ScriptWindow::EAction::Folder)); }

// ---- Textures --------------------------------------------------------------
std::string StudioUI::TextureName(int object) const {
    if (object < 0 || size_t(object) >= scene.objects.size()) return {};
    const auto id = scene.objects[size_t(object)].data.texturePair;
    if (id == UINT32_MAX) return "None";
    for (const auto& item : textures) if (item.second == id && item.first != "@default") return fs::path(item.first).filename().u8string();
    return "Default texture";
}
bool StudioUI::ApplyTexture(const fs::path& path) {
    if (scene.active < 0 || !IsMesh(scene.components[size_t(scene.active)].kind)) { Notify("Select a mesh to assign a texture", ENotification::Warning); return false; }
    auto key = path.lexically_relative(fs::current_path()).string();
    if (key.empty()) key = path.string();
    auto found = textures.find(key);
    if (found == textures.end()) {
        vkDeviceWaitIdle(engine.device);
        const auto id = engine.loadCachedTextureFromGPU(key);
        if (id == UINT32_MAX) { Notify("This texture cannot be loaded", ENotification::Error); return false; }
        found = textures.emplace(key, id).first;
    }
    scene.Checkpoint();
    scene.objects[size_t(scene.active)].data.texturePair = found->second;
    scene.dataDirty = dirty = true;
    status = "Assigned " + path.filename().u8string();
    return true;
}
fs::path StudioUI::ImportFile(const fs::path& path) {
    const fs::path library = "Engine/assets/texture";
    // The converter uses the ANSI file API, so it gets a copy with a plain unique name.
    std::string stem = path.stem().u8string();
    for (auto& c : stem) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-') c = '_';
    stem = "tex_" + stem.substr(0, 54);
    std::string name = stem;
    for (int i = 1; fs::exists(library / (name + ".bc7")); ++i) name = stem + "_" + std::to_string(i);
    fs::create_directories("build/import");
    const auto copy = fs::path("build/import") / (name + ".image");
    fs::copy_file(path, copy, fs::copy_options::overwrite_existing);
    const bool ok = ConvertAndSaveTextureBC7(copy.string(), library.string());
    fs::remove(copy);
    if (!ok) return {};
    ReloadAssets();
    return fs::absolute(library / (name + ".bc7"));
}

// ---- Areas -----------------------------------------------------------------
void StudioUI::ShowEditor(const std::string& type) { Begin(); areas->ShowEditor(type); }

// ---- Developer tools and settings ------------------------------------------
void StudioUI::ToggleConsole() { console.Toggle(); }
void StudioUI::ToggleProfiler() {
    profiler.SetVisible(!profiler.IsVisible());
    UpdateProfiler();
    dirty = true;
}
void StudioUI::UpdateProfiler() {
    // Scopes cost almost nothing while nobody looks at them.
    const bool wanted = profiler.IsVisible() || areas->IsShown("Statistics");
    if (wanted == profiling) return;
    profiling = wanted;
    FProfiler::Get().SetEnabled(wanted);
    engine.collectSceneStats = wanted;
}
void StudioUI::RunCommand(std::string line) { FConsole::Get().Execute(line); }
void StudioUI::SetOption(std::string name, float value) {
    auto* setting = settings.Find(name);
    if (!setting) { Notify("Unknown option " + name, ENotification::Warning); return; }
    setting->Apply(value);
    SettingsChanged();
}
