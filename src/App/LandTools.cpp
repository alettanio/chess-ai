// Landscapes in the editor: a brush for heights, layers and plants in the viewport, and hills and rain in the background.
#include "App/StudioUI.hpp"
#include "App/UI/DetailsPanel.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "Core/Core.h"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include <algorithm>
#include <cmath>
#include <windows.h>
#include <commdlg.h>
using namespace BPP;
using namespace BPP::SceneEditor;
using BPP::Slate::ENotification;
namespace fs = std::filesystem;

namespace { bool Down(int key) { return GetKeyState(key) < 0; } }
bool StudioUI::HasLand() const { return scene.active >= 0 && (scene.components[size_t(scene.active)].landscape || scene.components[size_t(scene.active)].foliage || scene.components[size_t(scene.active)].path); }
bool StudioUI::LandActive() const { return land.Tool != ELandTool::None && HasLand() && !edit.Active() && !game.IsRunning() && scene.preview < 0; }
void StudioUI::SetLandTool(ELandTool tool) {
    EndLand();
    const bool ground = HasLand() && scene.components[size_t(scene.active)].landscape;
    if (tool != ELandTool::None && tool < ELandTool::Plant && !ground) { Notify("This object has no landscape", ENotification::Warning); return; }
    if (tool >= ELandTool::Plant && !HasLand()) return;
    if (tool == ELandTool::Path && !scene.components[size_t(scene.active)].path) return;
    land.Tool = tool;
    static const char* names[]{"The brush is off", "Raise. Ctrl lowers, Shift smooths, Alt and the wheel change the size", "Lower. Ctrl raises", "Smooth", "Flatten to the height where the stroke begins", "Noise", "Rain carries ground away", "Paint the chosen layer", "Plant. Ctrl removes", "Remove plants", "Click adds a point, a point can be moved, Ctrl removes it"};
    status = names[size_t(tool)];
    dirty = true;
}
void StudioUI::AddLandscape() {
    Begin();
    LeaveEditMode();
    scene.Checkpoint();
    const int i = scene.AddLandscape(4, 1);
    if (i < 0) { Notify("A scene has room for 2048 objects", ENotification::Warning); return; }
    scene.Select(i, false);
    ShowLandTab();
    status = "A landscape with 256 x 256 units. Its tab in the details has hills and brushes";
    dirty = true;
}
void StudioUI::AddPlants() {
    Begin();
    LeaveEditMode();
    scene.Checkpoint();
    const int i = scene.Create(Primitive::Model, "Plants");
    if (i < 0) { Notify("A scene has room for 2048 objects", ENotification::Warning); return; }
    auto& plants = scene.EditFoliage(i);
    plants.Types.push_back({});
    plants.Changed();
    scene.objects[size_t(i)].vertices.clear();
    scene.objects[size_t(i)].indices.clear();
    scene.objects[size_t(i)].data.position = glm::vec3(0);
    scene.Select(i, false);
    ShowLandTab();
    status = "Choose plants in the details. They grow on everything that collides";
    dirty = true;
}
void StudioUI::AddPath() {
    Begin();
    LeaveEditMode();
    std::vector<FPickerItem> items;
    for (const auto& [name, kind, tip] : {std::tuple<const char*, FPath::EKind, const char*>{"Road", FPath::EKind::Road, "Flat, with borders in the ground"}, {"River", FPath::EKind::River, "Its coordinates flow along it, for a material that moves"}, {"Rails", FPath::EKind::Rails, "With sleepers"}, {"Wall", FPath::EKind::Wall, ""}, {"Fence", FPath::EKind::Fence, "Posts and two beams"}, {"Tube", FPath::EKind::Tube, ""}, {"Model", FPath::EKind::Model, "A mesh of the project, repeated and bent"}, {"Only the curve", FPath::EKind::Line, "For patrols, cameras and procedural graphs"}}) items.push_back({name, std::to_string(int(kind)), Icon::Edge, "Along a path", tip});
    OpenPicker("Path", std::move(items), [this](const std::string& kind) {
        scene.Checkpoint();
        const auto middle = scene.camera.target;
        const int i = scene.AddPath({middle + glm::vec3(-8, 0, 0), middle, middle + glm::vec3(8, 0, 0)}, FPath::EKind(std::stoi(kind)));
        if (i < 0) { Notify("A scene has room for 2048 objects", ENotification::Warning); return; }
        scene.Select(i, false);
        ShowLandTab();
        SetLandTool(ELandTool::Path);
    });
}
void StudioUI::RunProcedural() {
    if (scene.active < 0) { Notify("Select an object with a procedural graph", ENotification::Warning); return; }
    const auto uid = scene.components[size_t(scene.active)].uid;
    const auto problem = scene.RunProcedural(scene.active);
    scene.Select(scene.IndexOf(uid), false);
    if (!problem.empty()) Notify(problem, ENotification::Warning); else status = "The procedural graph has run";
    dirty = true;
}
void StudioUI::ShowLandTab() {
    detailsTab = int(DetailsPanel::ETab::Ground);
    if (auto* panel = dynamic_cast<DetailsPanel*>(FindPage("DetailsPanel"))) panel->ChooseTab(detailsTab);
}
bool StudioUI::PressLand(glm::vec2 window) {
    if (!LandActive()) return false;
    land.Mouse = window;
    FindLand();
    if (!land.Over) return true;
    scene.Checkpoint();
    if (land.Tool == ELandTool::Path) { PressPath(); return true; }
    land.Painting = true;
    land.Brush.Target = land.Point.y - scene.objects[size_t(scene.active)].data.position.y;
    SetCapture(engine.window);
    return true;
}
/** Number of the point below the mouse, or -1. */
int StudioUI::PathPointAt(glm::vec2 window) const {
    const int i = scene.active;
    const auto& path = scene.components[size_t(i)].path;
    int best = -1;
    float nearest = 14;
    if (path) for (size_t k = 0; k < path->Points.size(); ++k) { glm::vec2 at(0); if (ProjectPoint(scene.camera, ViewSize(), scene.objects[size_t(i)].data.position + path->Points[k], at)) if (const float d = glm::length(at - Local(window)); d < nearest) { nearest = d; best = int(k); } }
    return best;
}
void StudioUI::PressPath() {
    const int i = scene.active, at = PathPointAt(land.Mouse);
    auto path = *scene.components[size_t(i)].path;
    const auto place = land.Point - scene.objects[size_t(i)].data.position;
    if (Down(VK_CONTROL)) { if (at >= 0 && path.Points.size() > 2) { path.Points.erase(path.Points.begin() + at); scene.SetPath(i, path); } dirty = true; return; }
    land.PathPoint = at;
    if (at < 0) {
        // Near the curve a point is put into it, elsewhere the curve grows at its nearer end.
        float away;
        const float along = path.Nearest(place, away);
        size_t where = path.Points.size();
        if (away < std::max(path.Width, 1.f) && along > .01f && along < path.Length() - .01f) { where = 1; for (size_t k = 1; k < path.Points.size(); ++k) { float unused; if (path.Nearest(path.Points[k], unused) < along) where = k + 1; } }
        else if (glm::length(place - path.Points.front()) < glm::length(place - path.Points.back())) where = 0;
        path.Points.insert(path.Points.begin() + int(where), place);
        land.PathPoint = int(where);
        scene.SetPath(i, path);
    }
    land.Painting = true;
    SetCapture(engine.window);
    dirty = true;
}
void StudioUI::EndLand() {
    if (!land.Painting) return;
    land.Painting = false;
    land.PathPoint = -1;
    if (GetCapture() == engine.window) ReleaseCapture();
    dirty = true;
}
void StudioUI::FindLand() {
    const auto p = Local(land.Mouse), size = ViewSize();
    const int i = scene.active;
    glm::vec3 origin, direction;
    scene.Ray(p.x, p.y, size.x, size.y, origin, direction);
    const auto& c = scene.components[size_t(i)];
    land.Over = false;
    if (c.landscape) { float t; if (c.landscape->Ray(origin - scene.objects[size_t(i)].data.position, direction, 100000, t, land.Normal)) { land.Over = true; land.Point = origin + direction * t; } }
    else if (RayHit hit; scene.Raycast(origin, direction, 100000, hit, i)) { land.Over = true; land.Point = hit.point; land.Normal = hit.normal; }
    // Without any ground a path lies on the plane of its object.
    else if (const float plane = scene.objects[size_t(i)].data.position.y; c.path && std::abs(direction.y) > 1e-4f && (plane - origin.y) / direction.y > 0) { land.Over = true; land.Point = origin + direction * ((plane - origin.y) / direction.y); land.Normal = {0, 1, 0}; }
}
bool StudioUI::WheelLand(float notches) {
    if (!LandActive() || !Down(VK_MENU)) return false;
    land.Brush.Radius = std::clamp(land.Brush.Radius * std::pow(1.15f, notches), .25f, 200.f);
    dirty = true;
    return true;
}
void StudioUI::TickLand(float seconds) {
    // Work in the background that is finished
    if (land.Task.IsValid() && land.Task.IsReady()) {
        try {
            auto ready = land.Task.Get();
            const int i = scene.IndexOf(land.Object);
            if (i >= 0 && ready) {
                scene.Checkpoint();
                scene.components[size_t(i)].landscape = ready;
                scene.LandscapeChanged(i, {0, 0, ready->Corners() - 1, ready->Corners() - 1});
                Notify(land.Work + " finished", ENotification::Success);
            }
        } catch (const std::exception& e) { Notify(e.what(), ENotification::Error); }
        land.Task = {};
        dirty = true;
    }
    if (land.Task.IsValid()) dirty = true;
    if (land.Tool != ELandTool::None && !LandActive() && !game.IsRunning()) { EndLand(); land.Tool = ELandTool::None; dirty = true; }
    if (!LandActive()) return;
    const auto old = land.Point;
    const bool was = land.Over;


    if (!land.Painting && (!InViewport(land.Mouse) || slate.WidgetAt({land.Mouse.x, land.Mouse.y}) || !windows.empty() || !menus.empty())) land.Over = false; else FindLand();
    if (was != land.Over || glm::length(old - land.Point) > 1e-4f) dirty = true;
    if (!land.Painting || !land.Over) return;
    const int i = scene.active;
    const auto place = land.Point - scene.objects[size_t(i)].data.position;
    const glm::vec2 middle(place.x, place.z);
    seconds = std::clamp(seconds, .001f, .05f);
    ++land.Brush.Seed;
    if (land.Tool == ELandTool::Path) {
        auto path = *scene.components[size_t(i)].path;
        if (land.PathPoint >= 0 && size_t(land.PathPoint) < path.Points.size() && glm::length(path.Points[size_t(land.PathPoint)] - place) > 1e-3f) { path.Points[size_t(land.PathPoint)] = place; scene.SetPath(i, path); dirty = true; }
        return;
    }
    const bool ctrl = Down(VK_CONTROL), shift = Down(VK_SHIFT);
    if (land.Tool >= ELandTool::Plant) {
        auto& plants = scene.EditFoliage(i);
        if (land.Tool == ELandTool::Clear || ctrl) plants.Erase(land.EveryPlant ? -1 : land.Plant, middle, land.Brush.Radius, std::min(1.f, land.Brush.Strength * seconds * 8), land.Brush.Seed);
        else plants.Paint(land.Plant, middle, land.Brush.Radius, std::min(1.f, land.Brush.Strength * seconds * 6), scene.GroundOf(i), land.Brush.Seed);
    } else {
        auto brush = land.Brush;
        using E = FLandscapeBrush::ETool;
        static const E tools[]{E::Raise, E::Raise, E::Lower, E::Smooth, E::Flatten, E::Noise, E::Erode, E::Paint};
        brush.Tool = tools[size_t(land.Tool)];
        if (shift && brush.Tool != E::Paint) brush.Tool = E::Smooth;
        else if (ctrl && brush.Tool == E::Raise) brush.Tool = E::Lower;
        else if (ctrl && brush.Tool == E::Lower) brush.Tool = E::Raise;
        // Hills grow faster under a large brush, so the slopes are equal.
        if (brush.Tool == E::Raise || brush.Tool == E::Lower || brush.Tool == E::Noise) brush.Strength *= std::max(1.f, brush.Radius * .6f);
        auto& ground = scene.EditLandscape(i);
        const auto area = ground.Apply(brush, middle, seconds);
        if (brush.Tool != E::Paint) scene.LandscapeChanged(i, area);
    }
    dirty = true;
}
void StudioUI::StartLandWork(const std::string& name, std::function<void(FLandscape&)> work) {
    if (!HasLand() || !scene.components[size_t(scene.active)].landscape) return;
    if (land.Task.IsValid()) { Notify(land.Work + " is not finished yet"); return; }
    land.Work = name;
    land.Object = scene.components[size_t(scene.active)].uid;
    status = name + " ...";
    land.Task = FTaskGraph::Async<std::shared_ptr<FLandscape>>("Landscape work", [copy = std::make_shared<FLandscape>(*scene.components[size_t(scene.active)].landscape), work = std::move(work)] { work(*copy); return copy; });
    dirty = true;
}
void StudioUI::LandShapes(std::vector<OverlayShape>& shapes) const {
    if (HasLand() && !game.IsRunning()) if (const auto& path = scene.components[size_t(scene.active)].path) {
        const auto origin = scene.objects[size_t(scene.active)].data.position + glm::vec3(0, .08f, 0);
        const uint32_t line = 0xFF40D8F8, point = 0xFFFFFFFF, chosen = 0xFF30A0FF;
        auto places = path->Places(std::max(path->Length() / 400, .2f));
        if (path->bClosed && !places.empty()) places.push_back(places.front());
        for (auto& p : places) { p += origin; if (path->bOnGround) { float h; if (scene.GroundBelow(p, h)) p.y = h + .12f; } }
        for (size_t k = 1; k < places.size(); ++k) shapes.push_back({places[k - 1], line, places[k], line, places[k], 2});
        const int hot = LandActive() && land.Tool == ELandTool::Path ? land.PathPoint >= 0 ? land.PathPoint : PathPointAt(land.Mouse) : -1;
        for (size_t k = 0; k < path->Points.size(); ++k) { const auto p = origin + path->Points[k]; shapes.push_back({p, int(k) == hot ? chosen : point, p, int(k) == hot ? chosen : point, p, int(k) == hot ? 13.f : 9.f}); }
    }
    if (land.Tool == ELandTool::Path) return;
    if (!LandActive() || !land.Over) return;
    const auto color = [&](uint32_t alpha) { return (land.Tool == ELandTool::Clear ? 0x4040F0u : land.Tool == ELandTool::Paint ? 0xF0A040u : land.Tool == ELandTool::Plant ? 0x50D060u : 0x40D8F8u) | alpha << 24; };
    const int i = scene.active;
    const auto origin = scene.objects[size_t(i)].data.position;
    const auto& ground = scene.components[size_t(i)].landscape;
    for (const float part : {1.f, 1 - std::clamp(land.Brush.Falloff, 0.f, 1.f)}) {
        if (part < .02f) continue;
        constexpr int Steps = 64;
        glm::vec3 last(0);
        for (int k = 0; k <= Steps; ++k) {
            const float a = float(k) / Steps * 6.2831853f;
            auto p = land.Point + glm::vec3(std::cos(a), 0, std::sin(a)) * (land.Brush.Radius * part);
            float h;
            if (ground && ground->HeightAt(p.x - origin.x, p.z - origin.z, h)) p.y = origin.y + h;
            p.y += .05f;
            if (k) shapes.push_back({last, color(part == 1 ? 230 : 110), p, color(part == 1 ? 230 : 110), p, part == 1 ? 2.2f : 1.4f});
            last = p;
        }
    }
    shapes.push_back({land.Point, color(230), land.Point + land.Normal * std::max(.5f, land.Brush.Radius * .15f), color(230), land.Point, 2});
}
void StudioUI::ImportHeights() {
    Begin();
    wchar_t file[MAX_PATH]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = engine.window;
    dialog.lpstrFilter = L"Heights\0*.png;*.r16;*.raw;*.tga;*.bmp;*.jpg\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrTitle = L"Import heights";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;
    StartLandWork("Import", [path = fs::path(file).u8string(), low = land.Low, high = land.High](FLandscape& ground) { if (const auto problem = ground.Import(path, low, high); !problem.empty()) throw std::runtime_error(problem); });
}
void StudioUI::ExportHeights() {
    Begin();
    if (!HasLand() || !scene.components[size_t(scene.active)].landscape) return;
    const auto file = AskForFile(L"Export heights", L"PNG with 16 bits\0*.png\0Numbers with 16 bits\0*.r16\0", scene.names[size_t(scene.active)]);
    if (file.empty()) return;
    const auto problem = scene.components[size_t(scene.active)].landscape->Export(file.u8string());
    float low, high;
    scene.components[size_t(scene.active)].landscape->Limits(low, high);
    char text[96];
    std::snprintf(text, sizeof text, "Exported. Black is %.2f and white is %.2f", low, high);
    Notify(problem.empty() ? text : problem, problem.empty() ? ENotification::Success : ENotification::Error);
}
