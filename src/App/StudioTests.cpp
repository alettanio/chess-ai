// Part of --smoke-test: the editors for assets are used with the mouse.
#include "App/StudioUI.hpp"
#include "App/ScriptFiles.hpp"
#include "App/Areas.hpp"
#include "App/UI/AnimationPanel.hpp"
#include "App/UI/ContentPanel.hpp"
#include "App/UI/ContentTile.hpp"
#include "App/UI/GraphPanel.hpp"
#include "App/UI/MaterialPanel.hpp"
#include "SceneEditor/Bodies.hpp"
#include "SceneEditor/Navigation.hpp"
#include "App/UI/OutlinerPanel.hpp"
#include "App/UI/PickerMenu.hpp"
#include "App/UI/Menus.hpp"
#include "App/UI/ViewportPanel.hpp"
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/Drag.hpp"
#include "Core/Project.hpp"
#include <algorithm>
#include "Engine/Materials/MaterialLibrary.hpp"
#include "Core/Core.h"
#include <filesystem>
#include <stdexcept>
using namespace BPP;

namespace {
void Require(bool ok, const char* text) { if (!ok) throw std::runtime_error(text); }
/** Keep a picture of the window in build/, so a person can look at what the test saw. */
void Picture(HWND window, const char* name) {
    RECT area{};
    GetClientRect(window, &area);
    std::vector<uint32_t> pixels(size_t(area.right) * size_t(area.bottom));
    const HDC screen = GetDC(window), memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, area.right, area.bottom);
    const auto old = SelectObject(memory, bitmap);
    PrintWindow(window, memory, 1 | 2);  // client area, including GPU content
    SelectObject(memory, old);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), area.right, -area.bottom, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    GetDIBits(memory, bitmap, 0, UINT(area.bottom), pixels.data(), &info, DIB_RGB_COLORS);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(window, screen);
    BITMAPFILEHEADER header{0x4D42, DWORD(sizeof header + sizeof info.bmiHeader + pixels.size() * 4), 0, 0, DWORD(sizeof header + sizeof info.bmiHeader)};
    std::string data(reinterpret_cast<const char*>(&header), sizeof header);
    data.append(reinterpret_cast<const char*>(&info.bmiHeader), sizeof info.bmiHeader);
    data.append(reinterpret_cast<const char*>(pixels.data()), pixels.size() * 4);
    NwxWriteFile(std::string("build/smoke-test/") + name + ".bmp", data.data(), data.size());
}
/** A leg of three bones with two clips. */
std::shared_ptr<FSkeleton> Leg() { auto s = std::make_shared<FSkeleton>(); s->Name = "Test skeleton"; s->Add("Root", -1, {{0, 1, 0}}); s->Add("Knee", 0, {{0, -.5f, 0}}); s->Add("Foot", 1, {{0, -.5f, 0}}); return s; }
}
/** The same for the animation editor. */
bool StudioUI::CheckAnimation(int frame) {
    auto& studio = *this;
    auto& areas = studio.Areas();
    auto* panel = AnimationPanel::Current();
    const auto down = [&](FVector2D at) { studio.slate.OnMouseMove(at); studio.slate.OnMouseDown(at); };
    if (frame == 0) { Require(areas.OpenAnimation(""), "The animation editor did not open"); return true; }
    if (frame == 2) {
        FAnimationClip clip;
        clip.Length = 2;
        clip.Notifies = {{"Step", 1, 0}};
        auto* t = clip.Track("Knee", true);
        t->Rotation.Set(0, {1, 0, 0, 0});
        t->Rotation.Set(1, glm::angleAxis(1.f, glm::vec3(1, 0, 0)));
        t->Rotation.Set(2, {1, 0, 0, 0});
        clip.Curve("Dust", true)->Keys.Set(0, 0);
        clip.Curve("Dust")->Keys.Set(2, 1);
        panel->ShowClip("Test clip", clip, Leg());
        return true;
    }
    if (frame == 6) {
        auto& line = panel->Timeline();
        Picture(engine.window, "animation-start");
        Require(line.Rows.size() == 5 && line.Rows[3].Name == "Knee" && line.Rows[3].Times.size() == 3, "The time line shows no keys");
        // Choose the key in the middle and pull it to the right.
        const FVector2D from{line.ToX(1), line.RowY(3) + 9}, to{line.ToX(1.5f), line.RowY(3) + 9};
        down(from);
        studio.slate.OnMouseMove({(from.X + to.X) / 2, from.Y});
        studio.slate.OnMouseMove(to);
        studio.slate.OnMouseUp(to);
        const auto& times = panel->Clip().Track("Knee")->Rotation.Times;
        Require(times.size() == 3 && std::abs(times[1] - 1.5f) < .02f, "The key was not moved");
        panel->Undo();
        Require(std::abs(panel->Clip().Track("Knee")->Rotation.Times[1] - 1) < .001f, "The key did not go back");
        panel->Redo();
        studio.dirty = true;
        return true;
    }
    if (frame == 8) {
        // The bone is chosen, so its numbers can be changed. This makes a key.
        const auto y = panel->Timeline().area.Y + 8, x = panel->Timeline().ToX(.5f);
        down({x, y});
        studio.slate.OnMouseUp({x, y});
        studio.dirty = true;
        return true;
    }
    if (frame == 10) {
        auto* rotation = dynamic_cast<VectorRow*>(panel->List().Find("Rotation"));
        Require(rotation != nullptr, "The bone shows no values");
        rotation->NumberChanged(45, 0);
        Require(panel->Clip().Track("Knee")->Rotation.Times.size() == 4, "The pose did not make a key");
        return true;
    }
    if (frame == 16) Picture(studio.engine.window, "animation-editor");
    if (frame == 17) {
        Require(studio.engine.preview.active && studio.engine.preview.texture != UINT32_MAX && studio.engine.skinning.draws.size() == 1, "The preview of the animation does not work");
        auto graph = FAnimationGraph::Create("Test skeleton");
        graph.Variables = {{"Speed", FAnimationVariable::EKind::Number, 0}};
        graph.Spaces.push_back({"Ground", "Speed", "", {0, 0}, {6, 0}, .1f, {{"", {0, 0}}, {"", {6, 0}}}});
        graph.Machines[0].States = {{1, "Stand", {0, 0}, FAnimationState::EContent::Space, "Ground"}, {2, "Run", {300, 120}, FAnimationState::EContent::Space, "Ground"}};
        graph.Machines[0].Entry = 1;
        panel->ShowGraph("Test graph", graph, Leg());
        panel->OpenMachine("Movement");
        return true;
    }
    if (frame == 20) {
        // Pull from the lower edge of the first state to the second one.
        auto& canvas = panel->Canvas();
        Require(canvas.Nodes.size() == 2, "The states are not shown");
        const auto a = canvas.NodeRect(canvas.Nodes[0]), b = canvas.NodeRect(canvas.Nodes[1]);
        const FVector2D from{a.X + a.Width / 2, a.Y + a.Height - 5 * canvas.Zoom}, to{b.X + b.Width / 2, b.Y + b.Height / 3};
        down(from);
        studio.slate.OnMouseMove({from.X + 20, from.Y + 20});
        studio.slate.OnMouseMove(to);
        studio.slate.OnMouseUp(to);
        Require(panel->Graph().Machines[0].Transitions.size() == 1, "The mouse did not make a transition");
        studio.dirty = true;
        return true;
    }
    if (frame == 22) {
        auto* add = dynamic_cast<PropertyRow*>(panel->List().Find("Conditions"));
        Require(add != nullptr, "The transition shows no values");
        add->Press();
        auto& c = panel->Graph().Machines[0].Transitions[0].Conditions;
        Require(c.size() == 1 && c[0].Variable == "Speed", "The condition was not added");
        c[0].Value = 3;
        panel->Changed();
        return true;
    }
    if (frame == 24) { Require(panel->Player().StateOf("Movement") == "Stand", "The machine did not start"); panel->Player().SetNumber("Speed", 5); return true; }
    if (frame == 28) { Require(panel->Player().StateOf("Movement") == "Run", "The machine did not change its state"); Picture(studio.engine.window, "state-machine"); panel->OpenSpace(0); studio.dirty = true; return true; }
    if (frame == 32) { Picture(studio.engine.window, "blend-space"); areas.ToggleEditor("Animation"); studio.dirty = true; LOG_OUT("Animation editor checked", true); }
    return frame < 34;
}
/** @param frame Counted from the first frame of this part. Returns false when it is finished. */
bool StudioUI::CheckEditors(int frame) {
    static int materials = -1;
    if (materials >= 0) return CheckAnimation(frame - materials);
    if (CheckMaterials(frame)) return true;
    materials = frame + 1;
    return true;
}
bool StudioUI::CheckMaterials(int frame) {
    static int waited = 0, settled = 0;
    static uint64_t revision = 0;
    const auto drag = [&](FVector2D from, FVector2D to) {
        slate.OnMouseMove(from);
        slate.OnMouseDown(from);
        slate.OnMouseMove({(from.X + to.X) / 2, (from.Y + to.Y) / 2});
        slate.OnMouseMove(to);
        slate.OnMouseUp(to);
        dirty = true;
    };
    auto* panel = MaterialPanel::Current();
    if (frame == 0) {
        std::filesystem::create_directories("build/smoke-test");
        Require(areas->OpenMaterial(""), "The material editor did not open"); return true; }
    if (frame == 2) {
        auto graph = FMaterialGraph::Create();
        const auto color = graph.Add("Vector Parameter", {0, 0});
        graph.Find(color)->Values.Set("Name", "Paint");
        panel->ShowGraph("Test material", graph);
        return true;
    }
    if (frame < 6) return true;
    if (frame == 6) {
        // A connection from the color to the surface, pulled with the mouse.
        auto& canvas = panel->Canvas();
        Require(canvas.Nodes.size() == 2 && canvas.Links.empty(), "The nodes are not shown");
        drag(canvas.PinPlace(2, 0, true), canvas.PinPlace(1, 0, false));
        Require(panel->Graph().Links.size() == 1, "The mouse did not connect two nodes");
        drag(canvas.PinPlace(1, 1, false), {canvas.PinPlace(1, 1, false).X + 2, canvas.PinPlace(1, 1, false).Y});
        return true;
    }
    if (frame == 8) {
        panel->Undo();
        Require(panel->Graph().Links.empty(), "The connection was not undone");
        panel->Redo();
        Require(panel->Graph().Links.size() == 1, "The connection was not made again");
        panel->Canvas().Selected = {2};
        dirty = true;
        return true;
    }
    if (frame == 10) {
        auto* value = panel->List().Find("Default");
        Require(value != nullptr && panel->NodeColor->IsVisible(), "The values of the node are not shown");
        revision = FMaterialLibrary::Get().CodeRevision();
        panel->ColorChanged({1, 0, 0, 1});
        // Move the node by its title.
        auto& canvas = panel->Canvas();
        const auto r = canvas.NodeRect(canvas.Nodes[1]);
        drag({r.X + 40, r.Y + 8}, {r.X + 90, r.Y + 48});
        Require(panel->Graph().Find(2)->Place.x > 5, "The node was not moved");
        return true;
    }
    if (frame == 12) {
        Require(FMaterialLibrary::Get().CodeRevision() == revision, "Another color needed a new shader");
        waited = 0;
        return true;
    }
    if (frame > 12 && engine.isCompilingMaterials() && ++waited < 3000) { Sleep(5); return true; }
    if (frame > 12 && !revision) return false;
    if (frame > 14 && ++settled < 6) { dirty = true; return true; }
    if (frame > 14) {
        Picture(engine.window, "material-editor");
        const auto& preview = engine.preview;
        Require(preview.active && preview.texture != UINT32_MAX && FMaterialLibrary::Get().Error(preview.object.material.graph).empty(), "The preview of the material does not work");
        areas->ToggleEditor("Material");
        revision = 0;
        dirty = true;
        LOG_OUT("Material editor checked", true);
    }
    return true;
}
/** Hills in the background, a brush with the mouse, layers and plants, and the pictures of them. */
bool StudioUI::CheckLandscape(int frame) {
    static int waited = 0, settled = 0;
    static float before = 0;
    static std::string graphName;
    const auto land3 = [&]() -> const FLandscape& { return *scene.components[size_t(scene.active)].landscape; };
    if (frame == 0) {
        toolCount = scene.objects.size();
        NewLevel();
        AddLandscape();
        Require(HasLand() && scene.active >= 0, "The landscape was not added");
        land.Noise.Size = 90;
        land.Noise.Height = 22;
        StartLandWork("Hills", [n = land.Noise](FLandscape& l) { l.Generate(n); l.Erode({40000}); l.AutoPaint({}); });
        scene.environment.sky = true;
        scene.environment.sunHeight = 38;
        scene.camera.target = {0, 2, 0};
        scene.camera.distance = 75;
        scene.camera.pitch = .42f;
        waited = settled = 0;
        return true;
    }
    if (frame == 1) { if (land.Task.IsValid() && ++waited < 3000) { --toolFrame; Sleep(2); } return true; }
    if (frame == 2) {
        float low, high;
        land3().Limits(low, high);
        Require(high - low > 8, "The background made no hills");
        auto& plants = scene.EditFoliage(scene.active);
        FFoliageType grass, tree, stone;
        grass.Density = 250; grass.Distance = 60; grass.bShadow = false; grass.Layer = 0;
        tree.Mesh = "*Tree"; tree.Density = .8f; tree.SlopeMax = 28; tree.Wind = .012f;
        stone.Mesh = "*Stone"; stone.Density = .7f; stone.Wind = 0; stone.ScaleMax = 2.5f;
        plants.Types = {grass, tree, stone};
        const int count = plants.Scatter(0, {-60, -60}, {60, 60}, scene.GroundOf(scene.active), 1) + plants.Scatter(1, {-128, -128}, {128, 128}, scene.GroundOf(scene.active), 1) + plants.Scatter(2, {-128, -128}, {128, 128}, scene.GroundOf(scene.active), 1);
        Require(count > 10000, "The plants did not grow");
        dirty = true;
        return true;
    }
    // Shaders of the layers are compiled in the background.
    if (frame == 4) { if ((engine.isCompilingMaterials() || scene.LandscapesBusy()) && ++waited < 6000) { --toolFrame; Sleep(3); } dirty = true; return true; }
    if (frame > 4 && frame < 12) { dirty = true; return true; }
    if (frame == 12) {
        Require(engine.extras.size() > 100, "The parts of the landscape are not drawn");
        Picture(engine.window, "landscape");
        scene.camera.distance = 7;
        scene.camera.pitch = .2f;
        float h = 0;
        land3().HeightAt(0, 0, h);
        scene.camera.target = {0, h + 1.2f, 0};
        scene.camera.pitch = .42f;
        return true;
    }
    if (frame == 20) {
        Picture(engine.window, "plants");
        scene.camera.distance = 40;
        scene.camera.pitch = .9f;
        SetLandTool(ELandTool::Raise);
        land.Brush.Radius = 7;
        land.Brush.Strength = 2;
        return true;
    }
    if (frame == 22) {
        const auto view = engine.editorViewport;
        const int x = view.offset.x + int(view.extent.width / 2), y = view.offset.y + int(view.extent.height / 2);
        MouseMove(x, y);
        LeftClick(x, y);
        Require(land.Painting, "The brush does not draw");
        before = land.Point.y;
        return true;
    }
    if (frame == 40) {
        const auto view = engine.editorViewport;
        LeftRelease(view.offset.x + int(view.extent.width / 2), view.offset.y + int(view.extent.height / 2));
        FindLand();
        Require(!land.Painting && land.Point.y > before + .05f, "The brush did not raise the ground");
        return true;
    }
    if (frame == 42) {
        Picture(engine.window, "landscape-brush");
        SetLandTool(ELandTool::None);
        const float now = land3().Height(128, 128);
        Undo();
        Require(land3().Height(128, 128) != now || now == 0, "The stroke was not undone");
        TogglePlay();
        return true;
    }
    if (frame == 50) {
        Require(game.IsRunning(), "The game did not start on a landscape");
        StopPlay();
        // A road drawn with the mouse, level ground below it, and a world made by rules.
        const int ground = scene.active, road = scene.AddPath({{-50, 0, -30}, {0, 0, 0}, {45, 0, 30}});
        scene.LevelGround(road, 4, 1);
        scene.Select(road, false);
        ShowLandTab();
        SetLandTool(ELandTool::Path);
        scene.camera.target = {0, 0, 0};
        scene.camera.distance = 60;
        scene.camera.pitch = .8f;
        land.Plant = ground;
        return true;
    }
    if (frame == 54) {
        const auto view = engine.editorViewport;
        const int x = view.offset.x + int(view.extent.width * .5f), y = view.offset.y + int(view.extent.height * .22f);
        const auto before = scene.components[size_t(scene.active)].path->Points.size();
        MouseMove(x, y);
        LeftClick(x, y);
        LeftRelease(x, y);
        Require(scene.components[size_t(scene.active)].path->Points.size() == before + 1, "The mouse did not add a point to the road");
        Undo();
        Require(scene.components[size_t(scene.active)].path->Points.size() == before, "The point was not undone");
        SetLandTool(ELandTool::None);
        scene.Select(std::exchange(land.Plant, 0), false);
        Require(areas->OpenGraph(""), "The graph editor did not open");
        graphName = GraphPanel::Current()->Create(EAssetType::Procedural);
        Require(!graphName.empty(), "The procedural graph was not created");
        dirty = true;
        return true;
    }
    if (frame == 58) {
        auto* panel = GraphPanel::Current();
        Require(panel->Canvas().Nodes.size() == 10 && panel->Document()->Notice().empty(), "The procedural graph is not shown");
        scene.components[size_t(scene.active)].foliage.reset();
        panel->Use();
        Require(scene.components[size_t(scene.active)].foliage && scene.components[size_t(scene.active)].foliage->Num() > 3000, "The graph made no plants");
        return true;
    }
    if (frame == 66) {
        Picture(engine.window, "procedural");
        areas->ToggleEditor("Graph");
        std::error_code error;
        std::filesystem::remove(std::filesystem::u8path(FProject::Get().Content(graphName + ".bppasset")), error);
        ReloadAssets();
        closing = true;
        CloseDocument();
        Require(scene.objects.size() == toolCount, "The first level did not come back");
        dirty = true;
        LOG_OUT("Landscape checked", true);
    }
    return frame < 70;
}
/** A new behavior tree, nodes with the mouse, the navigation mesh, and a character of the running game in the graph editor. */
bool StudioUI::CheckCharacters(int frame) {
    static std::string tree;
    static glm::vec3 start;
    const auto drag = [&](FVector2D from, FVector2D to) { slate.OnMouseMove(from); slate.OnMouseDown(from); slate.OnMouseMove({(from.X + to.X) / 2, (from.Y + to.Y) / 2}); slate.OnMouseMove(to); slate.OnMouseUp(to); dirty = true; };
    auto* panel = GraphPanel::Current();
    if (frame == 0) {
        using BPP::SceneEditor::Primitive;
        toolCount = scene.objects.size();
        NewLevel();
        const auto make = [&](Primitive kind, const char* name, glm::vec3 place, glm::vec3 size, BPP::SceneEditor::EBodyKind body) { const int i = scene.Create(kind, name); auto& d = scene.objects[size_t(i)].data; d.position = place; d.scale = size; if (body != BPP::SceneEditor::EBodyKind::None) scene.AddBody(i, body); return i; };
        make(Primitive::Cube, "Floor", {0, -.5f, 0}, {24, 1, 24}, BPP::SceneEditor::EBodyKind::Static);
        make(Primitive::Cube, "Wall", {2, 1, 0}, {1, 2, 10}, BPP::SceneEditor::EBodyKind::Static);
        const int mud = make(Primitive::Cube, "Mud", {-5, 0, 4}, {5, 1, 4}, BPP::SceneEditor::EBodyKind::None);
        scene.components[size_t(mud)].navigation = {BPP::SceneEditor::ENavRole::Area, "Mud"};
        scene.components[size_t(mud)].hidden = true;
        const int guard = make(Primitive::Capsule, "Guard", {-4, .9f, -3}, {1.6f, 1.8f, 1.6f}, BPP::SceneEditor::EBodyKind::None);
        scene.components[size_t(guard)].scripts = {{"UNavigationComponent", true, {}}, {"UPerceptionComponent", true, {}}};
        const int thief = make(Primitive::Sphere, "Thief", {7, .9f, 3}, glm::vec3(1), BPP::SceneEditor::EBodyKind::None);
        scene.components[size_t(thief)].tags = {"Player"};
        scene.camera.distance = 24;
        scene.camera.target = {0, 0, 0};
        scene.Select(guard, false);
        start = scene.objects[size_t(guard)].data.position;
        Require(areas->OpenGraph(""), "The graph editor did not open");
        tree = GraphPanel::Current()->Create(EAssetType::BehaviorTree);
        Require(!tree.empty(), "The behavior tree was not created");
        dirty = true;
        return true;
    }
    if (frame == 4) {
        auto& canvas = panel->Canvas();
        Require(canvas.Nodes.size() == 6 && canvas.Links.size() == 5 && panel->Document()->Notice().empty(), "The new tree is not shown");
        const auto id = panel->Document()->Add("Wait", {520, 460});
        panel->Changed();
        Require(id == 7, "The node was not added");
        return true;
    }
    if (frame == 6) {
        auto& canvas = panel->Canvas();
        drag(canvas.PinPlace(3, 0, true), canvas.PinPlace(7, 0, false));
        Require(panel->Document()->Text().find("4,5,6,7") != std::string::npos || panel->Canvas().Nodes.size() == 7, "The mouse did not connect two nodes");
        return true;
    }
    if (frame == 8) {
        Require(panel->Canvas().Links.size() == 6, "The mouse did not connect two nodes");
        panel->Undo();
        panel->Undo();
        panel->Canvas().Selected = {2};
        dirty = true;
        return true;
    }
    if (frame == 10) {
        Require(panel->Canvas().Nodes.size() == 6 && panel->List().Find("Distance") && panel->List().Find("Key"), "The values of the node and its rule are not shown");
        Picture(engine.window, "behavior-tree");
        panel->Canvas().Selected.clear();
        physicsView = BPP::SceneEditor::ShowNavigation;
        dirty = true;
        return true;
    }
    if (frame == 20) {
        Picture(engine.window, "navigation-mesh");
        Require(!scene.Navigation()->IsEmpty(), "There is no navigation mesh");
        panel->Use();
        Require(scene.components[size_t(scene.active)].scripts.size() == 3, "The character did not get the tree");
        physicsView = BPP::SceneEditor::ShowNavigation | BPP::SceneEditor::ShowPaths | BPP::SceneEditor::ShowSenses;
        TogglePlay();
        return true;
    }
    if (frame == 110) {
        Require(game.IsRunning(), "The game stopped");
        // Pictures may be drawn faster than the time passes.
        static int waited = 0;
        if (scene.time < 1.5f && ++waited < 2000) { --toolFrame; Sleep(1); return true; }
        const auto& nodes = panel->Canvas().Nodes;
        Require(std::any_of(nodes.begin(), nodes.end(), [](const auto& n) { return n.Active; }), "The running tasks are not shown");
        Require(glm::length(scene.objects[size_t(scene.Find("Guard"))].data.position - start) > .2f, "The character did not walk");
        Require(panel->List().Find("Character") && panel->List().Find("Sees Target"), "The values of the character are not shown");
        Picture(engine.window, "behavior-live");
        StopPlay();
        physicsView = 0;
        return true;
    }
    if (frame == 114) {
        areas->ToggleEditor("Graph");
        closing = true;
        CloseDocument();
        Require(scene.objects.size() == toolCount, "The first level did not come back");
        std::error_code error;
        std::filesystem::remove(std::filesystem::u8path(FProject::Get().Content(tree + ".bppasset")), error);
        ReloadAssets();
        dirty = true;
        LOG_OUT("Characters and the graph editor checked", true);
    }
    return frame < 116;
}
/** Handles, views, the list of objects, shared changes, open levels and the prefab editor. */
/** Menus of Edit Mode, the panel of the view, snapping and the size of the whole interface. */
bool StudioUI::CheckInterface(int frame) {
    const auto click = [this](glm::vec2 p) { MouseMove(int(p.x), int(p.y)); LeftClick(int(p.x), int(p.y)); LeftRelease(int(p.x), int(p.y)); };
    const auto middle = [this](const Widget* widget) { const auto r = slate.GeometryOf(widget); const float s = Slate::InterfaceScale(); return glm::vec2(r.X + r.Width * .5f, r.Y + r.Height * .5f) * s; };
    const auto row = [this](const char* page, const char* label) -> MenuItem* {
        auto* menu = FindPage(page);
        if (menu) for (const auto& widget : menu->Content.allWidgets) if (auto* item = dynamic_cast<MenuItem*>(widget.get()); item && item->Label->Text == label) return item;
        return nullptr;
    };
    auto* viewport = dynamic_cast<ViewportPanel*>(FindPage("ViewportPanel"));
    Require(viewport != nullptr, "The viewport is missing");
    const auto toWindow = [this](glm::vec2 p) { return p + glm::vec2(engine.editorViewport.offset.x, engine.editorViewport.offset.y); };
    static glm::ivec2 before{0};
    if (frame == 0) {
        AddCube();
        scene.objects[size_t(scene.active)].data.position = {0, 50, 0};
        scene.objects[size_t(scene.active)].data.rotation = {};
        scene.camera.target = {0, 50, 0};
        scene.camera.distance = 3;
        scene.camera.yaw = .5f; scene.camera.pitch = .4f;
        viewPanel = true;
        ToggleEditMode();
        Require(edit.Active(), "Edit Mode did not start");
        SelectFaces();
        // One side, so Delete has something to remove.
        glm::vec2 p;
        Require(SceneEditor::ProjectPoint(scene.camera, ViewSize(), {0, 50.5f, 0}, p), "The cube is not visible");
        click(toWindow(p));
        Require(edit.Mesh().Selected().faces == 1, "A click did not select a face");
        return true;
    }
    if (frame == 2) {
        Require(viewport->SidePanel->IsVisible() && viewport->SideRows->GetChildrenCount() >= 7, "The panel of the view is missing");
        ToggleMenuAtMouse("EditMenu");
        return true;
    }
    if (frame == 4) {
        auto* item = row("EditMenu", "Delete");
        Require(item && item->Arrow->IsVisible(), "The menu has no part for deleting");
        // The mouse alone slides the next menu out.
        const auto p = middle(item);
        MouseMove(int(p.x), int(p.y));
        Require(FindPage("MeshDeleteMenu") != nullptr && menus.size() == 2, "The menu for deleting did not open beside its row");
        return true;
    }
    if (frame == 6) {
        Picture(engine.window, "menu-delete");
        const auto parent = slate.GeometryOf(dynamic_cast<StudioMenu*>(FindPage("EditMenu"))->Panel), child = slate.GeometryOf(dynamic_cast<StudioMenu*>(FindPage("MeshDeleteMenu"))->Panel);
        Require(child.X >= parent.X + parent.Width || child.X + child.Width <= parent.X + 1, "Two menus cover each other");
        click(middle(row("MeshDeleteMenu", "Only faces")));
        Require(menus.empty() && edit.Mesh().faces.size() == 5 && edit.Mesh().edges.size() == 12, "The menu did not delete the face");
        edit.Undo();
        return true;
    }
    if (frame == 8) {
        BeginTool(SceneEditor::ETool::LoopCut);
        glm::vec2 p;
        Require(SceneEditor::ProjectPoint(scene.camera, ViewSize(), {-.12f, 50.06f, .5f}, p), "The cube is not visible");
        edit.Drag(p);
        edit.Wheel(1);
        edit.Wheel(1);
        dirty = true;
        return true;
    }
    if (frame == 10) { Picture(engine.window, "loop-cut"); edit.Confirm(); Require(edit.Tool() == SceneEditor::ETool::LoopSlide, "A loop cut inside of a face did nothing"); edit.Confirm(); Require(edit.Mesh().faces.size() == 18, "The loop cut is wrong"); LeaveEditMode(); return true; }
    if (frame == 12) { click(middle(viewport->SnapSwitch)); Require(scene.snap, "The switch for snapping does not work"); click(middle(viewport->SnapButton)); Require(FindPage("SnapMenu"), "The options of snapping did not open"); return true; }
    if (frame == 14) { Picture(engine.window, "snap-menu"); CloseMenus(); scene.snap = false; click(middle(viewport->SearchButton)); return true; }
    if (frame == 16) {
        auto* picker = dynamic_cast<PickerMenu*>(FindPage("PickerMenu"));
        Require(picker != nullptr, "The search did not open");
        picker->SearchBox->Text = "subdivision modifier";
        picker->SearchChanged({});
        return true;
    }
    if (frame == 18) {
        auto* picker = dynamic_cast<PickerMenu*>(FindPage("PickerMenu"));
        Picture(engine.window, "search");
        Require(picker && picker->List->Items.size() == 2, "The search found the wrong commands");
        CloseMenus();
        OpenApplyMenu();
        return true;
    }
    if (frame == 20) {
        scene.objects[size_t(scene.active)].data.scale = {2, 1, 1};
        click(middle(row("ApplyMenu", "Scale")));
        Require(scene.objects[size_t(scene.active)].data.scale == glm::vec3(1), "The menu did not apply the scale");
        settings.Find("Interface.Scale")->Apply(.7);
        return true;
    }
    if (frame == 22) {
        Require(std::abs(Slate::InterfaceScale() - .7f) < .01f, "The interface kept its size");
        // Everything is smaller, and the mouse still hits it.
        click(middle(viewport->SnapSwitch));
        Require(scene.snap, "A smaller button does not react");
        scene.snap = false;
        OpenSettings();
        return true;
    }
    if (frame == 24) { Picture(engine.window, "small-interface"); CloseWindow(); settings.Find("Interface.Scale")->Apply(1.35); return true; }
    if (frame == 26) { Picture(engine.window, "large-interface"); settings.Find("Interface.Scale")->Apply(1); return true; }
    if (frame == 28) {
        RECT area{};
        GetWindowRect(engine.window, &area);
        before = {area.right - area.left, area.bottom - area.top};
        SetWindowPos(engine.window, nullptr, 0, 0, 300, 200, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return true;
    }
    if (frame == 36) {
        const auto size = engine.swapChainExtent;
        Require(size.width >= 700 && size.height >= 430, "The window can be too small");
        Require(Slate::InterfaceScale() < 1, "The interface does not fit into a small window");
        for (const auto& area : areas->Layout().Current().Tree.Areas()) {
            const auto* type = FindEditorType(area.Editor);
            Require(area.Rect.Width >= type->MinWidth - 1 && area.Rect.Height >= type->MinHeight - 1, "An area is too small");
        }
        OpenSettings();
        return true;
    }
    if (frame == 38) {
        const auto frameRect = slate.GeometryOf(dynamic_cast<StudioWindow*>(FindPage("SettingsWindow"))->Frame);
        Require(frameRect.X >= 0 && frameRect.Y >= 0 && frameRect.X + frameRect.Width <= UiSize().X && frameRect.Y + frameRect.Height <= UiSize().Y, "Settings do not fit into a small window");
        Picture(engine.window, "small-window");
        CloseWindow();
        SetWindowPos(engine.window, nullptr, 0, 0, before.x, before.y, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return true;
    }
    if (frame == 46) { scene.Remove(scene.active); ResetView(); return true; }
    return frame < 48;
}
bool StudioUI::CheckTools(int frame) {
    const auto view = engine.editorViewport;
    const glm::vec2 corner(view.offset.x, view.offset.y);
    const auto pixel = [&](glm::vec3 p) { glm::vec2 at(0); Require(BPP::SceneEditor::ProjectPoint(scene.camera, ViewSize(), p, at), "The object is outside of the view"); return at + corner; };
    const auto outliner = [&] { auto* page = dynamic_cast<OutlinerPanel*>(FindPage("OutlinerPanel")); Require(page != nullptr, "There is no list of objects"); return page->Outliner; };
    const auto row = [&](const std::string& name) { const auto& items = outliner()->Items; const auto it = std::find(items.begin(), items.end(), name); return it == items.end() ? -1 : int(it - items.begin()); };
    if (frame == 0) {
        // An empty level beside the scene of the test.
        toolLevel = CurrentDocument();
        toolCount = scene.objects.size();
        NewLevel();
        Require(scene.objects.empty() && DocumentNames().size() == 2, "The new level is not empty");
        const int box = scene.Create(BPP::SceneEditor::Primitive::Cube, "Box"), ball = scene.Create(BPP::SceneEditor::Primitive::Sphere, "Ball"), floor = scene.Create(BPP::SceneEditor::Primitive::Cube, "Floor");
        scene.objects[size_t(ball)].data.position = {2, 0, 0};
        scene.objects[size_t(floor)].data.position = {0, -1, 0};
        scene.objects[size_t(floor)].data.scale = {12, .3f, 12};
        scene.components[size_t(floor)].locked = true;
        scene.components[size_t(ball)].folder = "Toys/Round";
        scene.gizmo = BPP::SceneEditor::Transform::Move;
        scene.camera.distance = 7;
        scene.Select(box, false);
        dirty = true;
        return true;
    }
    if (frame == 4) {
        // Take the red arrow with the mouse.
        const float unit = BPP::SceneEditor::UnitsPerPixel(scene.camera, ViewSize(), glm::vec3(0));
        const auto from = pixel({unit * 70, 0, 0}), to = pixel({unit * 70 - 1.5f, 0, 0});
        const auto steps = scene.changes;
        MouseMove(int(from.x), int(from.y));
        Require(hotHandle == 0, "The arrow does not react to the mouse");
        LeftClick(int(from.x), int(from.y));
        MouseMove(int(to.x), int(to.y));
        LeftRelease(int(to.x), int(to.y));
        const auto place = scene.objects[0].data.position;
        Require(std::abs(place.x + 1.5f) < .06f && place.y == 0 && std::abs(place.z) < 1e-4f && scene.changes == steps + 1, "The arrow did not move the object");
        Undo();
        Require(glm::length(scene.objects[0].data.position) < 1e-4f, "The movement was not undone");
        // The floor is locked, so a click on it chooses nothing.
        const auto ground = pixel({-2.5f, -.85f, 1.5f});
        LeftClick(int(ground.x), int(ground.y));
        LeftRelease(int(ground.x), int(ground.y));
        Require(scene.active < 0, "A locked object was chosen");
        dirty = true;
        return true;
    }
    if (frame == 6) {
        Require(row("Toys") == 0 && row("Round") == 1 && row("Ball") == 2 && outliner()->Depths[2] == 2, "The folders are not shown");
        outliner()->OnToggle(0);
        dirty = true;
        return true;
    }
    if (frame == 8) {
        Require(row("Toys") == 0 && row("Ball") < 0, "The folder was not closed");
        outliner()->OnToggle(0);
        dirty = true;
        return true;
    }
    if (frame == 10) {
        // A row on another one makes it a child, and below the list it is free again.
        Require(outliner()->OnMoved(row("Ball"), row("Box")) && scene.ParentOf(scene.Find("Ball")) == scene.Find("Box"), "The object did not get a parent");
        Undo();
        outliner()->OnRowButton(row("Ball"), 0);
        Require(scene.components[size_t(scene.Find("Ball"))].hidden, "The eye did not hide the object");
        Undo();
        // One change for two objects.
        scene.Select(scene.Find("Ball"), false);
        scene.Select(scene.Find("Box"), true);
        dirty = true;
        return true;
    }
    if (frame == 12) { BeginChange(); auto m = scene.objects[size_t(scene.active)].material; m.roughness = .33f; scene.SetMaterial(scene.active, m); dirty = true; return true; }
    if (frame == 14) {
        Require(scene.objects[size_t(scene.Find("Ball"))].material.roughness == .33f, "The change did not reach the other object");
        Undo();
        Require(scene.objects[size_t(scene.Find("Ball"))].material.roughness != .33f && scene.objects[size_t(scene.Find("Box"))].material.roughness != .33f, "One step did not undo both changes");
        showGrid = safeFrames = true;
        ToggleRuler();
        const auto a = pixel({2, 0, 0}), b = pixel({-2.5f, -.85f, 1.5f});
        for (const auto& p : {a, b}) { LeftClick(int(p.x), int(p.y)); LeftRelease(int(p.x), int(p.y)); }
        Require(measured.size() == 2 && RulerText().find("Distance") == 0, "The ruler measured nothing");
        dirty = true;
        return true;
    }
    if (frame == 18) {
        Picture(engine.window, "viewport-tools");
        ToggleRuler();
        showGrid = safeFrames = false;
        viewMode = 3;
        scene.space = BPP::SceneEditor::ESpace::View;
        SetGizmo(2);
        Require(scene.space == BPP::SceneEditor::ESpace::World && scene.gizmo == BPP::SceneEditor::Transform::Rotate, "New handles kept the axes of the view");
        dirty = true;
        return true;
    }
    if (frame == 24) { Picture(engine.window, "wireframe"); viewMode = 0; OpenCommandPalette(); return true; }
    if (frame == 26) { auto* menu = dynamic_cast<PickerMenu*>(FindPage("PickerMenu")); Require(menu && menu->List->Items.size() > 80, "The list of commands is empty"); menu->SearchBox->Text = "ruler"; menu->SearchChanged("ruler"); dirty = true; return true; }
    if (frame == 28) { auto* menu = dynamic_cast<PickerMenu*>(FindPage("PickerMenu")); Require(menu && menu->List->Items.size() == 2, "The search found something else"); Picture(engine.window, "commands"); CloseMenus(); OpenHistory(); return true; }
    if (frame == 30) { auto* menu = dynamic_cast<PickerMenu*>(FindPage("PickerMenu")); Require(menu && !menu->List->Items.empty(), "The history is empty"); CloseMenus(); dirty = true; return true; }
    if (frame == 32) {
        // Another shape of the picture leaves borders beside it.
        frameShape = 5;
        areas->Arrange();
        Require(engine.editorViewport.extent.width == engine.editorViewport.extent.height && areas->SceneShift().X + areas->SceneShift().Y > 10, "The picture is not a square");
        return true;
    }
    if (frame == 36) { Picture(engine.window, "square"); frameShape = 0; areas->Arrange(); return true; }
    if (frame == 38) {
        // A prefab in a scene of its own changes the instances of the level.
        const std::string name = "Smoke test prefab";     // the only file of the test, deleted at its end
        Require(scene.SavePrefab(name, {scene.Find("Box")}).empty(), "The prefab was not saved");
        FAssets::Get().Refresh();
        OpenPrefab(name);
        Require(DocumentNames().size() == 3 && scene.objects.size() == 1, "The prefab was not opened");
        scene.Checkpoint();
        scene.objects[0].data.scale = {1, 2, 1};
        const int lamp = scene.Create(BPP::SceneEditor::Primitive::Light, "Extra lamp");
        scene.objects[size_t(lamp)].data.position = {0, 2, 0};
        dirty = true;
        return true;
    }
    if (frame == 42) {
        Picture(engine.window, "prefab-editor");
        Require(IsChanged(CurrentDocument()), "The change of the prefab was not noticed");
        CloseDocument();
        Require(FindPage("UnsavedWindow"), "Nobody asked about the changes");
        return true;
    }
    if (frame == 44) {
        Picture(engine.window, "unsaved");
        AnswerSaving(1);
        Require(!FindPage("UnsavedWindow") && DocumentNames().size() == 2, "The prefab was not closed");
        Require(scene.objects.size() == 4 && scene.Find("Extra lamp") >= 0, "The level did not get the new part of the prefab");
        // The scene of the test comes back unchanged.
        closing = true;
        CloseDocument();
        Require(DocumentNames().size() == 1 && scene.objects.size() == toolCount, "The first level did not come back");
        std::error_code error;
        std::filesystem::remove(std::filesystem::u8path(FProject::Get().Content("Smoke test prefab.bppasset")), error);
        ReloadAssets();
        dirty = true;
        LOG_OUT("Tools of the editor checked", true);
        return true;
    }
    // Exercise the real drag route, including the folder icon, in a disposable project.
    namespace fs = std::filesystem;
    auto& project = FProject::Get();
    if (frame == 46) {
        std::string file, error;
        const auto root = fs::absolute("build/content-drop") / std::to_string(GetTickCount64());
        fs::create_directories(root);
        Require(FProject::Create({"DropTest", root.generic_u8string(), "", false}, file, error) &&
                project.Open(file, error), "Could not create the content browser test project");
        level = Document().name = "Main";
        fs::create_directories(fs::u8path(project.Content("Maps")));
        Require(scene.Save(level), "Could not save the test level");
        showEngine = false;
        ShowProjectFiles();
    }
    if (frame == 50 || frame == 54) {
        auto* panel = dynamic_cast<ContentPanel*>(FindPage("ContentPanel"));
        Require(panel && panel->Tiles, "No content browser for the drop test");
        const auto center = [&](const char* label) {
            for (int i = 0; i < panel->Tiles->GetChildrenCount(); ++i) {
                auto* tile = dynamic_cast<ContentTile*>(panel->Tiles->GetChildAt(i));
                if (!tile || tile->Label->Text != label) continue;
                const auto r = slate.GeometryOf(tile->Icon);
                return FVector2D(r.X + r.Width / 2, r.Y + r.Height / 2);
            }
            throw std::runtime_error(std::string("Missing content tile ") + label);
        };
        const auto from = center("Main");
        FVector2D to;
        if (frame == 50) to = center("Maps");
        else {
            const auto r = slate.GeometryOf(panel->Folders);
            to = {r.X + 32, r.Y + panel->Folders->ItemHeight * 1.5f};
        }
        LeftClick(int(from.X), int(from.Y));
        MouseMove(int(to.X), int(to.Y));
        Require(slate.IsDragging(), "Level drag did not start");
        LeftRelease(int(to.X), int(to.Y));
        const std::string expected = frame == 50 ? "Maps/Main" : "Main";
        FProject saved;
        std::string error;
        Require(level == expected && Document().name == expected && saved.Open(project.File(), error) &&
                saved.Settings.StartLevel == expected, "The level tab or start level lost the move");
        Require(fs::exists(fs::u8path(project.Content(expected + ".bppasset"))) &&
                !fs::exists(fs::u8path(project.Content(frame == 50 ? "Main.bppasset" : "Maps/Main.bppasset"))),
                "The level did not move to the dropped folder");
        if (frame == 50) Navigate(fs::u8path(project.Content("Maps")));
        else {
            ScriptFiles::CreateHud("FuelHud");
            ScriptFiles::CreateHud("MapHud");
            Navigate(fs::u8path(project.Content("UI")));
            panel->NativeTick(0);
            Require(panel->Tiles->GetChildrenCount()==2,"HUD pages must have individual tiles");
            center("FuelHud");
            center("MapHud");
            LOG_OUT("Two HUD classes have separate tiles in Content Browser",true);
            project.Close();
            ShowProjectFiles();
            LOG_OUT("Level moved to a folder icon and back through the folder list", true);
        }
    }
    return frame < 56;
}
