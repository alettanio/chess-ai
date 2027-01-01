// Tools in the viewport: handles, spaces and pivots, kinds of view, the ruler, safe frames and the list of all commands.
#include "App/StudioUI.hpp"
#include "App/Areas.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "App/UI/ViewportPanel.hpp"
#include "Engine/Renderer/ViewModes.hpp"
#include "SceneEditor/Bodies.hpp"
#include "SceneEditor/Drag.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
constexpr const char* SpaceNames[]{"World", "Object", "Parent", "View"};
constexpr const char* PivotNames[]{"Middle of the selection", "Active object", "Each object by itself", "Chosen place"};
struct FFrameShape { const char* name; uint32_t width, height; bool exact; };
constexpr FFrameShape FrameShapes[]{
    {"Whole area", 0, 0, false}, {"16 : 9", 16, 9, false}, {"16 : 10", 16, 10, false}, {"21 : 9", 21, 9, false}, {"4 : 3", 4, 3, false}, {"1 : 1", 1, 1, false}, {"9 : 16", 9, 16, false},
    {"1920 x 1080", 1920, 1080, true}, {"1280 x 720", 1280, 720, true}, {"1280 x 800", 1280, 800, true}, {"800 x 600", 800, 600, true}, {"640 x 360", 640, 360, true}, {"390 x 844", 390, 844, true}};
constexpr uint32_t Rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a = 255) { return r | g << 8 | b << 16 | a << 24; }
std::string Number(float v, const char* unit) { char text[40]; std::snprintf(text, sizeof text, "%.3f%s", v, unit); return text; }
}
glm::vec2 StudioUI::ViewSize() const { return {float(std::max(1u, engine.editorViewport.extent.width)), float(std::max(1u, engine.editorViewport.extent.height))}; }

// ---- Handles ---------------------------------------------------------------
bool StudioUI::CanHandle() const { return !edit.Active() && !game.IsRunning() && !measuring && !LandActive() && scene.HasGizmo(); }
bool StudioUI::PressHandle(glm::vec2 window) {
    if (!CanHandle()) return false;
    const int handle = scene.GizmoHandle(Local(window), ViewSize());
    if (handle < 0 || !scene.BeginGizmo(handle, Local(window))) return false;
    hotHandle = handle;
    handling = true;
    pressedAt = window;
    SetCapture(engine.window);
    return true;
}
bool StudioUI::ReleaseHandle(glm::vec2 window) {
    if (!handling) return false;
    handling = false;
    if (GetCapture() == engine.window) ReleaseCapture();
    // A click without a movement leaves no undo step.
    if (scene.mode != Transform::None) scene.Finish(glm::length(window - pressedAt) < .5f);
    return dirty = true;
}
void StudioUI::HoverView(glm::vec2 window) {
    const bool free = Idle() && InViewport(window) && !slate.WidgetAt({window.x, window.y});
    const int hot = free && CanHandle() ? scene.GizmoHandle(Local(window), ViewSize()) : -1;
    if (hot != hotHandle) { hotHandle = hot; dirty = true; }
    if (!measuring) return;
    glm::vec3 point;
    hovering = free && MeasurePoint(Local(window), point);
    if (hovering) hovered = point;
    dirty = true;
}
void StudioUI::SetGizmo(int Kind) {
    Begin();
    scene.gizmo = Transform(std::clamp(Kind, 0, 3));
    // Axes of the view are for a single task. New handles begin with the world again.
    if (scene.space == ESpace::View) scene.space = ESpace::World;
    hotHandle = -1;
    SettingsChanged();
}
void StudioUI::CycleSpace() { Begin(); scene.space = ESpace((int(scene.space) + 1) % 3); status = std::string("Axes: ") + SpaceNames[int(scene.space)]; SettingsChanged(); }
void StudioUI::CyclePivot() { Begin(); scene.pivotMode = EPivot((int(scene.pivotMode) + 1) % 4); status = std::string("Pivot: ") + PivotNames[int(scene.pivotMode)]; SettingsChanged(); }
void StudioUI::PivotHere() {
    // Below the mouse, or at the selection when the mouse is elsewhere.
    glm::vec3 point;
    const auto p = LocalMouse();
    const auto size = ViewSize();
    const bool found = p.x >= 0 && p.y >= 0 && p.x < size.x && p.y < size.y && MeasurePoint(p, point);
    if (!found) { scene.pivotMode = EPivot::Middle; point = scene.TransformPoint(); }
    Begin();
    scene.pivotPoint = point;
    scene.pivotMode = EPivot::Point;
    status = "The pivot is at " + Number(point.x, ", ") + Number(point.y, ", ") + Number(point.z, "");
    SettingsChanged();
}
void StudioUI::OpenSnapMenu() {
    auto* viewport = dynamic_cast<ViewportPanel*>(FindPage("ViewportPanel"));
    const auto [x, y] = GetMousePosition();
    // Beside its button, or at the mouse for the key.
    if (viewport && viewport->SnapButton && !InViewport({x, y})) areas->OpenMenuBelow("SnapMenu", viewport->SnapButton);
    else ToggleMenuAtMouse("SnapMenu");
}
void StudioUI::ToggleViewPanel() { Begin(); viewPanel = !viewPanel; SettingsChanged(); }
void StudioUI::OpenTransformOptions() {
    Begin();
    std::vector<FPickerItem> items;
    const auto add = [&](const char* group, const char* label, const std::string& value, bool on, const char* icon, const char* tip) { items.push_back({label, value, on ? Icon::Check : icon, group, tip}); };
    add("Handles", "None", "g0", scene.gizmo == Transform::None, Icon::Select, "Only select. The keys G, R and S still work");
    add("Handles", "Move", "g1", scene.gizmo == Transform::Move, Icon::Move, "Arrows move along an axis, squares in a plane, the dot everywhere");
    add("Handles", "Rotate", "g2", scene.gizmo == Transform::Rotate, Icon::Rotate, "Rings turn around an axis, the outer one around the view");
    add("Handles", "Scale", "g3", scene.gizmo == Transform::Scale, Icon::Scale, "Boxes change one direction, the dot all of them");
    const char* spaces[]{"The axes of the world", "The axes of the active object", "The axes of its parent", "Right and up on the screen. These handles turn together with the camera. Another kind of handles returns to the world"};
    for (int i = 0; i < 4; ++i) add("Axes", SpaceNames[i], "s" + std::to_string(i), int(scene.space) == i, Icon::Layout, spaces[i]);
    const char* pivots[]{"Everything turns around the common middle", "Everything turns around the object that was chosen last", "Every object turns and grows by itself", "A place that you choose with 'Put the pivot here'"};
    for (int i = 0; i < 4; ++i) add("Pivot", PivotNames[i], "p" + std::to_string(i), int(scene.pivotMode) == i, Icon::Focus, pivots[i]);
    const float steps[]{.01f,.05f,.1f,.25f,.5f,1.f,2.f,5.f,10.f};
    const char* labels[]{"0.01","0.05","0.1","0.25","0.5","1","2","5","10"};
    for (int i = 0; i < 9; ++i) add("Grid size", labels[i], "d"+std::to_string(i), scene.snapMove == steps[i], Icon::Grid, "Grid spacing and snap step");
    OpenPicker("Handles", std::move(items), [this, steps](const std::string& v) {
        const int n = v.size() > 1 ? v[1] - '0' : 0;
        if (v[0] == 'g') { SetGizmo(n); return; }
        if (v[0] == 's') scene.space = ESpace(n);
        if (v[0] == 'p') scene.pivotMode = EPivot(n);
        if (v[0] == 'd') { scene.snapMove = steps[n]; showGrid = true; }
        SettingsChanged();
        dirty = true;
    });
}

// ---- Views -----------------------------------------------------------------
void StudioUI::OpenViewModes() {
    Begin();
    std::vector<FPickerItem> items;
    for (int i = 0; i < ViewModeCount; ++i) items.push_back({ViewModeNames[i], std::to_string(i), i == viewMode ? Icon::Check : Icon::Shading, "Colors", ViewModeHelp[i]});
    items.push_back({"Colliders", "c", physicsView & ShowColliders ? Icon::Check : Icon::Physics, "Above the scene", "Shapes that the physics uses"});
    items.push_back({"Grid", "g", showGrid ? Icon::Check : Icon::Grid, "Above the scene", "Grid spacing follows the move step"});
    items.push_back({"Safe frames", "f", safeFrames ? Icon::Check : Icon::Monitor, "Above the scene", "Important things belong into the outer frame, texts into the inner one"});
    OpenPicker("What the view shows", std::move(items), [this](const std::string& v) {
        if (v == "c") physicsView ^= ShowColliders;
        else if (v == "g") showGrid = !showGrid;
        else if (v == "f") safeFrames = !safeFrames;
        else viewMode = std::stoi(v);
        SettingsChanged();
        dirty = true;
    });
}
void StudioUI::OpenFrameShapes() {
    Begin();
    std::vector<FPickerItem> items;
    for (int i = 0; i < int(std::size(FrameShapes)); ++i) items.push_back({FrameShapes[i].name, std::to_string(i), i == frameShape ? Icon::Check : Icon::Monitor, FrameShapes[i].exact ? "Resolution" : "Shape", FrameShapes[i].exact ? "Exactly these pixels when the area is large enough, otherwise the same shape" : ""});
    OpenPicker("Picture of the game", std::move(items), [this](const std::string& v) { frameShape = std::stoi(v); areas->Arrange(); SettingsChanged(); });
}
std::vector<std::string> StudioUI::FrameShapeNames() { std::vector<std::string> names; for (const auto& shape : FrameShapes) names.push_back(shape.name); return names; }
FRect StudioUI::FitView(FRect area) const {
    const auto& shape = FrameShapes[std::clamp(frameShape, 0, int(std::size(FrameShapes)) - 1)];
    if (!shape.width || area.Width < 2 || area.Height < 2) return area;
    float width = float(shape.width), height = float(shape.height);
    const float fit = std::min(area.Width / width, area.Height / height);
    if (!shape.exact || fit < 1) { width *= fit; height *= fit; }
    width = std::max(1.f, std::floor(width));
    height = std::max(1.f, std::floor(height));
    return {std::floor(area.X + (area.Width - width) * .5f), std::floor(area.Y + (area.Height - height) * .5f), width, height};
}

// ---- Ruler -----------------------------------------------------------------
void StudioUI::ToggleRuler() {
    Begin();
    measuring = !measuring;
    measured.clear();
    hovering = false;
    status = measuring ? "Click two points for a distance, a third one for an angle" : "The ruler is off";
}
bool StudioUI::MeasurePoint(glm::vec2 pixel, glm::vec3& point) const {
    // A corner near the mouse wins against the surface around it, except when it lies behind the surface.
    glm::vec3 surface, normal, corner;
    const auto size = ViewSize();
    const bool hit = scene.SurfaceAt(pixel, size, false, surface, normal);
    glm::vec3 other;
    const glm::vec3 eye = glm::inverse(scene.View())[3];
    const bool a = scene.CornerAt(pixel, size, false, corner, 12), b = scene.CornerAt(pixel, size, true, other, 12);
    if (a || b) {
        if (!a || (b && glm::length(other - eye) < glm::length(corner - eye))) corner = other;
        if (!hit || glm::length(corner - eye) < glm::length(surface - eye) * 1.01f + .01f) { point = corner; return true; }
    }
    if (hit) { point = surface; return true; }
    // Nothing there: the ground.
    glm::vec3 origin, direction;
    scene.Ray(pixel.x, pixel.y, size.x, size.y, origin, direction);
    if (std::abs(direction.y) < 1e-4f || -origin.y / direction.y <= 0 || -origin.y / direction.y > scene.camera.FarPlane()) return false;
    point = origin + direction * (-origin.y / direction.y);
    return true;
}
bool StudioUI::PressRuler(glm::vec2 window) {
    if (!measuring) return false;
    glm::vec3 point;
    if (measured.size() >= 3) measured.clear();
    if (MeasurePoint(Local(window), point)) measured.push_back(point);
    return dirty = true;
}
std::string StudioUI::RulerText() const {
    auto points = measured;
    if (hovering && points.size() < 3) points.push_back(hovered);
    if (points.size() < 2) return measured.empty() ? "Click the first point" : "Click the second point";
    const auto d = points[1] - points[0];
    std::string text = "Distance " + Number(glm::length(d), "") + "     X " + Number(d.x, "") + "   Y " + Number(d.y, "") + "   Z " + Number(d.z, "");
    if (points.size() == 3) {
        const auto a = points[0] - points[1], b = points[2] - points[1];
        const float size = glm::length(a) * glm::length(b);
        text += "     Second " + Number(glm::length(b), "");
        if (size > 1e-8f) text += "     Angle " + Number(glm::degrees(std::acos(std::clamp(glm::dot(a, b) / size, -1.f, 1.f))), " degrees");
    }
    return text;
}

// ---- Shapes ----------------------------------------------------------------
void StudioUI::ToolShapes(std::vector<OverlayShape>& shapes) {
    const auto size = ViewSize();
    if (size.x < 8 || size.y < 8) return;
    if (showGrid && !game.IsRunning()) {
        // Keep a readable spacing at distant zoom levels.
        float step = std::max(.0001f,scene.snapMove);
        while (step > .0011f && step * 4 > scene.camera.distance) step *= .1f;
        while (step * 40 < scene.camera.distance) step *= 10;
        const auto middle = glm::round(scene.camera.target / (step * 10)) * step * 10.f;
        constexpr int Half = 64;
        for (int i = -Half; i <= Half; ++i) for (int side = 0; side < 2; ++side) {
            glm::vec3 a(0), b(0);
            const int along = side ? 0 : 2, across = side ? 2 : 0;
            a[across] = b[across] = middle[across] + float(i) * step;
            a[along] = middle[along] - Half * step;
            b[along] = middle[along] + Half * step;
            const bool axis = std::abs(a[across]) < step * .01f, tenth = std::abs(std::remainder(a[across], step * 10)) < step * .01f;
            const auto color = axis ? side ? Rgba(226, 74, 84, 190) : Rgba(70, 130, 240, 190) : Rgba(190, 205, 220, tenth ? 80 : 34);
            shapes.push_back({a, color, b, color, a, axis ? 2.f : 1.2f});
        }
    }
    // Everything after this is drawn in front of the scene: it is moved towards the eye, where it covers the same pixels.
    const size_t first = shapes.size();
    if (CanHandle() || handling) scene.GizmoShapes(size, hotHandle, shapes);
    scene.SnapShapes(size, shapes);
    LandShapes(shapes);
    if (measuring) {
        auto points = measured;
        if (hovering && points.size() < 3) points.push_back(hovered);
        const auto color = Rgba(255, 214, 80);
        for (size_t i = 0; i + 1 < points.size(); ++i) shapes.push_back({points[i], color, points[i + 1], color, points[i], 2.5f});
        for (const auto& p : points) shapes.push_back({p, color, p, color, p, 9});
    }
    const auto view = scene.View();
    const glm::vec3 eye = glm::inverse(view)[3], forward = -glm::vec3(view[0].z, view[1].z, view[2].z);
    const bool ortho = scene.preview < 0 && scene.camera.ortho;
    if (shapes.size() > first) {
        const float front = (scene.preview < 0 ? scene.camera.NearPlane() : scene.camera.nearPlane) * 1.7f;
        float nearest = 1e30f, farthest = 0;
        for (size_t i = first; i < shapes.size(); ++i) for (const auto& p : {shapes[i].a, shapes[i].b, shapes[i].c}) { const float d = glm::dot(p - eye, forward); if (d > front * .8f) nearest = std::min(nearest, d); farthest = std::max(farthest, d); }
        if (nearest < 1e29f) for (size_t i = first; i < shapes.size(); ++i) for (auto* p : {&shapes[i].a, &shapes[i].b, &shapes[i].c}) *p = ortho ? *p - forward * (nearest - front) : eye + (*p - eye) * (front / nearest);
    }
    if (safeFrames) {
        const auto inverse = glm::inverse(scene.Projection(size.x / size.y) * view);
        const auto at = [&](glm::vec2 p) { const auto v = inverse * glm::vec4(p, .4f, 1); return glm::vec3(v) / v.w; };
        for (const auto& [part, color] : {std::pair<float, uint32_t>{.9f, Rgba(255, 255, 255, 150)}, {.8f, Rgba(255, 190, 70, 170)}}) {
            const glm::vec2 corners[]{{-part, -part}, {part, -part}, {part, part}, {-part, part}};
            for (int i = 0; i < 4; ++i) { const auto a = at(corners[i]), b = at(corners[(i + 1) % 4]); shapes.push_back({a, color, b, color, a, 1.5f}); }
        }
    }
}

// ---- Commands and history --------------------------------------------------
void StudioUI::OpenCommandPalette() {
    Begin();
    std::vector<FPickerItem> items;
    menuMouse = LocalMouse();
    // The list may be opened with a button, so commands for the viewport do not ask where the mouse is.
    searchAnywhere = true;
    for (const auto& [name, command] : commands.All()) {
        if (name == "View.Commands" || command.Label.find("(second key)") != std::string::npos || (command.CanExecute && !command.CanExecute())) continue;
        const auto chord = command.Chord.ToString();
        items.push_back({command.Label + (chord.empty() ? "" : "     " + chord), name, command.IsChecked && command.IsChecked() ? Icon::Check : Icon::Right, command.Category, name});
    }
    searchAnywhere = false;
    const bool mesh = scene.active >= 0 && IsMesh(scene.components[size_t(scene.active)].kind);
    if (mesh) for (const auto& type : ModifierTypes()) items.push_back({"Add modifier: " + type.label, "+" + type.name, type.icon, "Modifiers", type.tooltip});
    // What fits to the present task comes first.
    const auto rank = [this](const std::string& category) { return category == (edit.Active() ? "Edit Mode" : "Object") ? 0 : category == "Transform" || category == "Selection" ? 1 : 2; };
    std::stable_sort(items.begin(), items.end(), [&](const auto& a, const auto& b) { const int x = rank(a.Category), y = rank(b.Category); return x != y ? x < y : a.Category < b.Category; });
    OpenPicker("Search all commands", std::move(items), [this](const std::string& name) {
        if (name[0] == '+') { AddModifier(name.substr(1)); return; }
        searchAnywhere = true;
        commands.Execute(name);
        searchAnywhere = false;
    });
}
void StudioUI::OpenHistory() {
    Begin();
    if (edit.Active()) { status = "Edit Mode has its own steps. Use Undo and Redo"; return; }
    int now = 0;
    const auto steps = scene.History(now);
    std::vector<FPickerItem> items;
    for (int i = int(steps.size()) - 1; i >= 0; --i) items.push_back({steps[size_t(i)], std::to_string(i), i == now ? Icon::Check : i > now ? Icon::Redo : Icon::Undo, i > now ? "Undone steps" : "Steps", "Return to the scene as it was after this step"});
    OpenPicker("History", std::move(items), [this](const std::string& step) { LeaveEditMode(); scene.GoToStep(std::stoi(step)); status = "The scene is at another step"; dirty = true; });
}
