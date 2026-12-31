// Functions of the editor. Each one is reflected, so HudEditor can connect any button to it by name.
#include "App/StudioUI.hpp"
#include "App/Areas.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Engine/Assets/Assets.hpp"
#include "App/ScriptFiles.hpp"
#include "App/UI/Menus.hpp"
#include "App/UI/SettingsWindow.hpp"
#include "App/UI/Windows.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include <shellapi.h>
#include <commdlg.h>
#include <cwchar>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include "Gameplay/World.hpp"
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
void StudioUI::CloseWindow() {
    Begin();
    if (windows.empty()) return;
    const auto* window = dynamic_cast<StudioWindow*>(windows.back().get());
    if (!window || window->CanClose()) ClosePage(windows.back().get());
}

// ---- Menus and tools -------------------------------------------------------
void StudioUI::ToggleFileMenu() { ToggleMenu("FileMenu"); }
void StudioUI::ToggleAddMenu() { ToggleMenu("AddMenu"); }
void StudioUI::ToggleMeshMenu() { ToggleMenu("MeshMenu", true); }
void StudioUI::ToggleLightMenu() { ToggleMenu("LightMenu", true); }
void StudioUI::ToggleCameraMenu() { ToggleMenu("CameraMenu", true); }
void StudioUI::OpenContentMenu() {
    const auto script = selectedScript;
    const auto asset = selectedAsset;
    CloseMenus();
    selectedScript = script;
    selectedAsset = asset;
    ToggleMenu("ContentMenu");
    const auto [x, y] = GetMousePosition();
    if (auto* menu = dynamic_cast<ContentMenu*>(FindPage("ContentMenu"))) { menu->OnRefresh(); menu->PlaceAt({float(x), float(y)}); }
}
void StudioUI::OpenSettings() { Begin(); OpenPage<SettingsWindow>(); }
void StudioUI::OpenKeyBindings() { Begin(); if (auto* page = OpenPage<SettingsWindow>()) page->ShowCategory("Key Bindings"); }
void StudioUI::OpenImport() { Begin(); OpenPage<ImportWindow>(); }
void StudioUI::OpenLibrary() { Begin(); OpenPage<TextureWindow>(); }
void StudioUI::OpenHelp() { Begin(); OpenPage<HelpWindow>(); }

// ---- Scene -----------------------------------------------------------------
void StudioUI::WriteScene(const std::string& name) {
    const bool ok = scene.Save(name);
    Notify(ok ? "Saved " + name : "The scene could not be saved", ok ? ENotification::Success : ENotification::Error);
    ReloadAssets();
}
void StudioUI::SaveScene() { Begin(); WriteScene(level); }
void StudioUI::LoadScene() { Begin(); ReadScene(level); }
void StudioUI::SaveSceneAs() { Begin(); if (auto* page = OpenPage<ScriptWindow>()) { page->Setup(ScriptWindow::EAction::Level); slate.SetFocus(page->NameBox); } }
void StudioUI::ReadScene(const std::string& name) {
    LeaveEditMode();
    const bool ok = scene.Load(name);
    if (ok && !game.IsRunning() && name != "Autosave") level = FAssets::NameOf(FAssets::Get().Find(name, EAssetType::Scene));
    Notify(ok ? "Opened " + name : name + " could not be opened", ok ? ENotification::Success : ENotification::Error);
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
    if (FAssets::Get().Find(name, EAssetType::Scene).empty()) return false;
    ReadScene(name);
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
    const auto joints = scene.JointsOf(scene.active);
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
    scene.SetTexture(scene.active, {});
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
    ShowProjectFiles();
}
void StudioUI::ShowProjectFiles() {
    const auto& project = FProject::Get();
    const auto content = fs::absolute(fs::u8path(project.Content())).lexically_normal().parent_path();
    assetRoot = showEngine ? fs::absolute("Engine").lexically_normal() : project.IsOpen() ? content.parent_path() : content;
    Navigate(showEngine ? assetRoot : content);
}
void StudioUI::Rescan() { Begin(); ReloadAssets(); }
void StudioUI::ParentFolder() { Begin(); if (assetPath != assetRoot) Navigate(assetPath.parent_path()); }
void StudioUI::Navigate(fs::path folder) { assetPath = std::move(folder); selectedScript.clear(); ReloadAssets(); }
void StudioUI::ReloadAssets() {
    assets.clear();
    folders.clear();
    fs::path other;
    FAssets::Get().Refresh();
    ++assetRevision;
    dirty = true;
    std::error_code error;
    for (const auto& folder : {FProject::Get().Content(), FProject::Get().Source()}) fs::create_directories(fs::u8path(folder), error);
    if (!fs::is_directory(assetPath, error)) assetPath = assetRoot;
    writableFolder = ScriptFiles::Writable(assetPath);
    for (auto path = assetPath; !path.empty(); path = path.parent_path()) {
        folders.push_back({path, true});
        if (path == assetRoot || path == path.root_path()) break;
    }
    std::reverse(folders.begin(), folders.end());
    // Content and Source of the project are always in the list, one click apart.
    if (FProject::Get().IsOpen() && !showEngine && folders.size() > 1) {
        const auto content = assetRoot / "Content", source = assetRoot / "Source";
        if (folders[1].path == source) folders.insert(folders.begin() + 1, {content, true});
        else other = source;
    }
    for (fs::directory_iterator it(assetPath, error), end; !error && it != end; it.increment(error)) {
        const auto path = it->path();
        if (path.filename() == ".gitkeep" || (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        const bool directory = it->is_directory(error);
        if (error) break;
        // Of the project itself only the folders for assets and scripts are shown.
        if (FProject::Get().IsOpen() && !showEngine && assetPath == assetRoot && path.filename() != "Content" && path.filename() != "Source") continue;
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
    if (!other.empty()) folders.push_back({other, true});
}
void StudioUI::OpenAsset(const fs::path& chosen) {
    auto path = chosen;
    std::error_code error;
    Begin();
    if (fs::is_directory(path, error)) { Navigate(path); return; }
    const auto extension = path.extension();
    if (const auto type = FAssets::TypeOf(path.u8string()); type != EAssetType::None) { UseAsset(FAssets::NameOf(path.u8string()), type); return; }
    if (extension == ".hud") { EditPage(path); return; }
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
    // New classes go to Source by themselves.
    if (!writableFolder && action != int(ScriptWindow::EAction::Create)) { Notify("Choose a folder inside Content or Source", ENotification::Warning); return; }
    if ((action == int(ScriptWindow::EAction::Rename) || action == int(ScriptWindow::EAction::Delete)) && script.empty()) { Notify("Right click a C++ class first", ENotification::Warning); return; }
    if (auto* page = OpenPage<ScriptWindow>()) { page->Setup(ScriptWindow::EAction(action)); slate.SetFocus(page->NameBox); }
}
void StudioUI::NewScript() { OpenScript(int(ScriptWindow::EAction::Create)); }
void StudioUI::RenameScript() { OpenScript(int(ScriptWindow::EAction::Rename)); }
void StudioUI::DeleteScript() { OpenScript(int(ScriptWindow::EAction::Delete)); }
void StudioUI::NewFolder() { OpenScript(int(ScriptWindow::EAction::Folder)); }

// ---- Textures --------------------------------------------------------------
std::string StudioUI::TextureName(int object) const {
    if (object < 0 || size_t(object) >= scene.objects.size()) return {};
    const auto id = scene.objects[size_t(object)].data.texturePair;
    const auto name = FAssets::Get().TextureName(id);
    return id == UINT32_MAX ? "None" : name.empty() || name == "@default" ? "Default texture" : name;
}
bool StudioUI::ApplyTexture(const std::string& name) {
    if (scene.active < 0 || !IsMesh(scene.components[size_t(scene.active)].kind)) { Notify("Select a mesh to assign a texture", ENotification::Warning); return false; }
    scene.Checkpoint();
    if (!scene.SetTexture(scene.active, name)) { Notify("This texture cannot be loaded", ENotification::Error); return false; }
    dirty = true;
    status = "Assigned " + name;
    return true;
}
void StudioUI::UseAsset(const std::string& name, EAssetType type) {
    const bool mesh = scene.active >= 0 && IsMesh(scene.components[size_t(scene.active)].kind);
    if (type == EAssetType::Texture) { if (ApplyTexture(name) && FindPage("TextureWindow")) CloseWindow(); }
    else if (type == EAssetType::Scene) ReadScene(name);
    else if (type == EAssetType::Model || type == EAssetType::Mesh) PlaceModel(name);
    else if (type == EAssetType::Sound) UGameplayStatics::PlaySound2D(name);
    else if (type == EAssetType::Material) {
        if (!mesh) { Notify("Select a mesh to assign a material", ENotification::Warning); return; }
        scene.Checkpoint();
        if (scene.ApplyMaterial(scene.active, name)) status = "Assigned " + name;
    }
}
void StudioUI::PlaceModel(std::string name) {
    Begin();
    LeaveEditMode();
    scene.Finish(false);
    scene.preview = -1;
    scene.Checkpoint();
    const auto parts = scene.AddModel(name, scene.camera.target);
    if (parts.empty()) { Notify("The model " + name + " cannot be placed. A scene has room for 2048 objects", ENotification::Warning); return; }
    scene.Select(-1, false);
    for (const int i : parts) scene.Select(i, true);
    status = "Added " + name;
}

// ---- Import and export -----------------------------------------------------
std::string StudioUI::ContentFolder() const {
    if (!writableFolder) return {};
    const auto inside = assetPath.lexically_relative(fs::absolute(fs::u8path(FProject::Get().Content())).lexically_normal().parent_path()).generic_u8string();
    return inside == "." || !inside.rfind("..", 0) ? std::string() : inside;
}
fs::path StudioUI::ScriptFolder() const {
    const auto source = fs::absolute(fs::u8path(FProject::Get().Source())).lexically_normal().parent_path();
    const auto inside = assetPath.lexically_relative(source).generic_u8string();
    return inside.empty() || !inside.rfind("..", 0) ? source : assetPath;
}
std::string StudioUI::ImportFile(const fs::path& path) {
    std::string message;
    const auto name = UAssetTools::Import(path.u8string(), ContentFolder(), message);
    if (name.empty()) { Notify(message, ENotification::Error); return {}; }
    ReloadAssets();
    Notify("Imported " + name, ENotification::Success);
    if (!message.empty()) Notify(message, ENotification::Warning);
    return name;
}
fs::path StudioUI::AskForFile(const wchar_t* title, const wchar_t* filter, const std::string& name) {
    wchar_t file[MAX_PATH]{};
    fs::u8path(name).filename().wstring().copy(file, MAX_PATH - 1);
    // The filter is a list of pairs. The second text of the first pair is "*.fbx".
    const wchar_t* extension = filter + std::wcslen(filter) + 3;
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = engine.window;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrTitle = title;
    dialog.lpstrDefExt = extension;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&dialog)) return {};
    fs::path result(file);
    // A name without an extension gets the one that is chosen in the list.
    if (dialog.nFilterIndex > 1 && result.extension() == std::wstring(L".") + extension) {
        const wchar_t* at = filter;
        for (DWORD i = 1; i < dialog.nFilterIndex * 2; ++i) at += std::wcslen(at) + 1;
        result.replace_extension(at + 1);
    }
    return result;
}
namespace { constexpr const wchar_t* ModelFilter = L"FBX (Blender, Maya, 3ds Max, Unreal)\0*.fbx\0glTF binary\0*.glb\0Wavefront OBJ\0*.obj\0STL for 3D printers\0*.stl\0"; }
void StudioUI::OpenExport() {
    Begin();
    std::vector<int> objects;
    for (int i = 0; i < int(scene.objects.size()); ++i) if (scene.objects[size_t(i)].data.selected && IsMesh(scene.components[size_t(i)].kind)) objects.push_back(i);
    const auto file = AskForFile(objects.empty() ? L"Export the whole scene" : L"Export the selected objects", ModelFilter, objects.empty() ? "Scene" : scene.names[size_t(objects.front())]);
    if (file.empty()) return;
    std::string message;
    if (UAssetTools::ExportObjects(scene, objects, file.u8string(), message)) Notify("Exported " + file.filename().u8string(), ENotification::Success);
    else Notify(message, ENotification::Error);
}
void StudioUI::ExportAsset() {
    const auto asset = selectedAsset;
    Begin();
    const auto type = asset.empty() ? EAssetType::None : FAssets::TypeOf(asset.u8string());
    const auto name = FAssets::NameOf(asset.u8string());
    const wchar_t* filter = type == EAssetType::Model || type == EAssetType::Mesh ? ModelFilter : type == EAssetType::Texture ? L"PNG picture\0*.png\0" : type == EAssetType::Sound ? L"Wave sound\0*.wav\0" : nullptr;
    if (!filter) { Notify("Models, textures and sounds can be exported. Right click one of them", ENotification::Warning); return; }
    const auto file = AskForFile(L"Export", filter, name);
    if (file.empty()) return;
    std::string message;
    if (UAssetTools::Export(name, file.u8string(), message)) Notify("Exported " + file.filename().u8string(), ENotification::Success);
    else Notify(message, ENotification::Error);
}
void StudioUI::SaveSelectionAsAsset() {
    Begin();
    std::vector<int> objects;
    for (int i = 0; i < int(scene.objects.size()); ++i) if (scene.objects[size_t(i)].data.selected) objects.push_back(i);
    if (objects.empty()) { Notify("Select objects first", ENotification::Warning); return; }
    std::string message;
    const auto folder = ContentFolder();
    const auto name = UAssetTools::SaveObjects(scene, objects, FAssets::Get().Free((folder.empty() ? "" : folder + "/") + scene.names[size_t(std::max(scene.active, objects.front()))]), message);
    ReloadAssets();
    Notify(name.empty() ? message : "Saved as " + name, name.empty() ? ENotification::Error : ENotification::Success);
}
void StudioUI::SaveMaterialAsAsset() {
    Begin();
    std::string message;
    const auto folder = ContentFolder();
    const auto name = UAssetTools::SaveMaterial(scene, scene.active, FAssets::Get().Free((folder.empty() ? "" : folder + "/") + (scene.active < 0 ? "Material" : scene.names[size_t(scene.active)] + " material")), message);
    ReloadAssets();
    Notify(name.empty() ? message : "Saved as " + name, name.empty() ? ENotification::Warning : ENotification::Success);
}
void StudioUI::TrashAsset() {
    const auto asset = selectedAsset;
    Begin();
    std::error_code error;
    if (asset.empty() || !writableFolder || !fs::is_regular_file(asset, error)) { Notify("Right click an asset first", ENotification::Warning); return; }
    const auto trash = fs::u8path(FProject::Get().Trash()) / (asset.stem().wstring() + L"-" + std::to_wstring(GetTickCount64()));
    fs::create_directories(trash, error);
    fs::rename(asset, trash / asset.filename(), error);
    Notify(error ? "The file is used by another program" : asset.filename().u8string() + " moved to the trash of the project", error ? ENotification::Error : ENotification::Success);
    selectedAsset.clear();
    ReloadAssets();
}
void StudioUI::ConvertOldFiles() {
    Begin();
    std::string message;
    const int count = UAssetTools::ConvertOldFiles(message);
    ReloadAssets();
    Notify(count ? std::to_string(count) + " files are .bppasset files now. The old ones are in the trash of the project" : "There are no old files", ENotification::Success);
    if (!message.empty()) Notify(message, ENotification::Warning);
}
void StudioUI::GroupSelection() { Begin(); const int n = scene.GroupSelected(true); status = n ? std::to_string(n) + " objects are a group. Alt selects a single one" : "Select objects first"; }
void StudioUI::UngroupSelection() { Begin(); status = scene.GroupSelected(false) ? "The group is dissolved" : "Select objects first"; }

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
