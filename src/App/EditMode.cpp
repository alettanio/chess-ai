// Edit Mode, tools for the shapes of objects and selection with a rectangle.
#include "App/StudioUI.hpp"
#include "App/UI/Menus.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include <algorithm>
using namespace BPP::SceneEditor;
using BPP::Slate::ENotification;

namespace {
bool Held(int key) { return IsInputKeyDown(FKey{static_cast<InputValue>(key)}); }
}
// ---- Commands --------------------------------------------------------------
void StudioUI::MapEditCommands() {
    const auto map = [this](const char* name, const char* category, const char* label, const char* chord, bool editing, void (StudioUI::*run)(), std::function<bool()> checked = {}) {
        BPP::Slate::FUICommand command;
        command.Name = name;
        command.Category = category;
        command.Label = label;
        command.DefaultChord = command.Chord = BPP::Slate::FKeyChord::Parse(chord);
        // The same key may do something else with whole objects.
        command.Context = editing ? "Edit Mode" : "Editor";
        command.Execute = [this, run] { (this->*run)(); };
        command.IsChecked = std::move(checked);
        command.CanExecute = [this, editing] {
            const auto [x, y] = GetMousePosition();
            return Idle() && editing == edit.Active() && scene.preview < 0 && InViewport({x, y});
        };
        commands.Map(std::move(command));
    };
    const auto both = [&](const char* name, const char* category, const char* label, const char* chord, void (StudioUI::*run)(), std::function<bool()> checked = {}) {
        map(name, category, label, chord, false, run, std::move(checked));
        commands.Find(name)->CanExecute = [this] { return Idle(); };
    };
    both("Edit.Mode", "Object", "Edit Mode or Object Mode", "Tab", &StudioUI::ToggleEditMode, [this] { return edit.Active(); });
    both("Selection.Box", "Object", "Select with a rectangle", "B", &StudioUI::BoxSelect, [this] { return box != EBox::None; });
    map("Selection.Invert", "Object", "Invert selection", "Ctrl+Alt+I", false, &StudioUI::InvertSelection);

    map("Object.Menu", "Object", "Object menu", "Q", false, &StudioUI::OpenObjectMenu);
    map("Object.Join", "Object", "Join meshes to the active one", "Ctrl+J", false, &StudioUI::JoinObjects);
    map("Object.ApplyMenu", "Object", "Apply menu", "Ctrl+A", false, &StudioUI::OpenApplyMenu);
    map("Object.Apply", "Object", "Apply rotation and scale", "Ctrl+Shift+A", false, &StudioUI::ApplyTransform);
    map("Object.ApplyLocation", "Object", "Apply location", "", false, &StudioUI::ApplyLocation);
    map("Object.ApplyRotation", "Object", "Apply rotation", "", false, &StudioUI::ApplyRotation);
    map("Object.ApplyScale", "Object", "Apply scale", "", false, &StudioUI::ApplyScale);
    map("Object.ApplyAll", "Object", "Apply all transforms", "", false, &StudioUI::ApplyAllTransforms);
    map("Object.Origin", "Object", "Origin to the middle", "Ctrl+Shift+C", false, &StudioUI::OriginToGeometry);
    map("Object.Array", "Object", "Copies in a row", "Shift+R", false, &StudioUI::ArrayTool);
    map("Object.Drop", "Object", "Drop to the surface below", "End", false, &StudioUI::DropToFloor);
    map("Object.MirrorX", "Object", "Mirror X", "Ctrl+M", false, &StudioUI::MirrorX);
    map("Object.MirrorY", "Object", "Mirror Y", "", false, &StudioUI::MirrorY);
    map("Object.MirrorZ", "Object", "Mirror Z", "", false, &StudioUI::MirrorZ);
    map("Object.ShadeSmooth", "Object", "Shade smooth", "", false, &StudioUI::ShadeSmooth);
    map("Object.ShadeFlat", "Object", "Shade flat", "", false, &StudioUI::ShadeFlat);

    constexpr const char* group = "Edit Mode";
    map("Mesh.Vertices", group, "Select vertices", "1", true, &StudioUI::SelectVertices, [this] { return edit.Active() && edit.Mode() == ESelect::Vertex; });
    map("Mesh.Edges", group, "Select edges", "2", true, &StudioUI::SelectEdges, [this] { return edit.Active() && edit.Mode() == ESelect::Edge; });
    map("Mesh.Faces", group, "Select faces", "3", true, &StudioUI::SelectFaces, [this] { return edit.Active() && edit.Mode() == ESelect::Face; });
    map("Mesh.Extrude", group, "Extrude", "E", true, &StudioUI::ExtrudeTool, [this] { return edit.Tool() == ETool::Extrude; });
    map("Mesh.ExtrudeFaces", group, "Extrude each face", "Alt+E", true, &StudioUI::ExtrudeFacesTool);
    map("Mesh.Inset", group, "Inset", "I", true, &StudioUI::InsetTool, [this] { return edit.Tool() == ETool::Inset; });
    map("Mesh.InsetFaces", group, "Inset each face", "Alt+I", true, &StudioUI::InsetFacesTool);
    map("Mesh.Bevel", group, "Bevel", "Ctrl+B", true, &StudioUI::BevelTool, [this] { return edit.Tool() == ETool::Bevel; });
    map("Mesh.BevelVertices", group, "Bevel corners", "Ctrl+Shift+B", true, &StudioUI::BevelVerticesTool);
    map("Mesh.LoopCut", group, "Loop cut", "Ctrl+R", true, &StudioUI::LoopCutTool, [this] { return edit.Tool() == ETool::LoopCut || edit.Tool() == ETool::LoopSlide; });
    map("Mesh.AlongNormals", group, "Move along normals", "Alt+S", true, &StudioUI::AlongNormalsTool);
    map("Mesh.Subdivide", group, "Subdivide", "W", true, &StudioUI::SubdivideMesh);
    map("Mesh.Merge", group, "Merge menu", "M", true, &StudioUI::ToggleMergeMenu);
    map("Mesh.MergeCenter", group, "Merge at center", "Alt+M", true, &StudioUI::MergeCenter);
    map("Mesh.MergeCursor", group, "Merge at the mouse", "", true, &StudioUI::MergeCursor);
    map("Mesh.MergeDistance", group, "Merge by distance", "Shift+M", true, &StudioUI::MergeByDistance);
    map("Mesh.Fill", group, "Fill or make a face", "F", true, &StudioUI::FillFaces);
    map("Mesh.Connect", group, "Connect vertices", "J", true, &StudioUI::ConnectVertices);
    map("Mesh.Delete", group, "Delete menu", "X", true, &StudioUI::ToggleDeleteMenu);
    map("Mesh.DeleteKey", group, "Delete menu (second key)", "Delete", true, &StudioUI::ToggleDeleteMenu);
    map("Mesh.Dissolve", group, "Dissolve", "Ctrl+X", true, &StudioUI::DissolveSelection);
    map("Mesh.DeleteVertices", group, "Delete vertices", "", true, &StudioUI::DeleteVertices);
    map("Mesh.DeleteEdges", group, "Delete edges", "", true, &StudioUI::DeleteEdges);
    map("Mesh.DeleteFaces", group, "Delete faces", "", true, &StudioUI::DeleteFaces);
    map("Mesh.DeleteOnlyFaces", group, "Delete only faces", "", true, &StudioUI::DeleteOnlyFaces);
    map("Mesh.DissolveVertices", group, "Dissolve vertices", "", true, &StudioUI::DissolveVertices);
    map("Mesh.DissolveEdges", group, "Dissolve edges", "", true, &StudioUI::DissolveEdges);
    map("Mesh.DissolveFaces", group, "Dissolve faces", "", true, &StudioUI::DissolveFaces);
    map("Mesh.DissolveFlat", group, "Dissolve flat places (limited dissolve)", "", true, &StudioUI::DissolveFlat);
    map("Mesh.Collapse", group, "Collapse edges", "", true, &StudioUI::CollapseEdges);
    map("Mesh.VertexMenu", group, "Vertex menu", "Ctrl+V", true, &StudioUI::OpenVertexMenu);
    map("Mesh.EdgeMenu", group, "Edge menu", "Ctrl+E", true, &StudioUI::OpenEdgeMenu);
    map("Mesh.FaceMenu", group, "Face menu", "Ctrl+F", true, &StudioUI::OpenFaceMenu);
    map("Mesh.Recalculate", group, "Recalculate normals", "Shift+N", true, &StudioUI::RecalculateNormals);
    map("Mesh.Flip", group, "Flip normals", "Alt+N", true, &StudioUI::FlipNormals);
    map("Mesh.Smooth", group, "Shade smooth", "Ctrl+Shift+H", true, &StudioUI::ShadeSmooth);
    map("Mesh.Flat", group, "Shade flat", "Ctrl+Alt+H", true, &StudioUI::ShadeFlat);
    map("Mesh.Proportional", group, "Proportional editing", "O", true, &StudioUI::ToggleProportional, [this] { return edit.proportional; });
    map("Mesh.XRay", group, "X-ray", "Alt+Z", true, &StudioUI::ToggleXRay, [this] { return edit.xray; });
    map("Mesh.Linked", group, "Select all connected", "Ctrl+L", true, &StudioUI::SelectLinked);
    map("Mesh.Invert", group, "Invert selection", "Ctrl+I", true, &StudioUI::InvertSelection);
    map("Mesh.Grow", group, "Grow selection", "Ctrl+NumAdd", true, &StudioUI::GrowSelection);
    map("Mesh.Shrink", group, "Shrink selection", "Ctrl+NumSubtract", true, &StudioUI::ShrinkSelection);
    map("Mesh.Separate", group, "Separate to a new object", "P", true, &StudioUI::SeparateSelection);
    map("Mesh.Triangulate", group, "Triangulate", "Ctrl+T", true, &StudioUI::Triangulate);
    map("Mesh.Quads", group, "Triangles to quads", "Alt+J", true, &StudioUI::JoinQuads);
    map("Mesh.Texture", group, "Place the texture again", "U", true, &StudioUI::ProjectTexture);
    map("Mesh.Menu", group, "Mesh menu", "Q", true, &StudioUI::OpenEditMenu);
    // The part below the mouse has no button, because a button would cover it.
    const auto linked = [&](const char* name, const char* label, const char* chord, bool selected) {
        map(name, group, label, chord, true, &StudioUI::SelectLinked);
        commands.Find(name)->Execute = [this, selected] { edit.SelectLinkedAt(LocalMouse(), selected); dirty = true; };
    };
    linked("Mesh.LinkedMouse", "Select connected at the mouse", "L", true);
    linked("Mesh.UnlinkedMouse", "Deselect connected at the mouse", "Shift+L", false);
}

// ---- Edit Mode -------------------------------------------------------------
void StudioUI::ToggleEditMode() {
    Begin();
    if (edit.Active()) { LeaveEditMode(); return; }
    scene.Finish(false);
    if (scene.HasPlayState()) { Notify("Stop physics before you edit a mesh", ENotification::Warning); return; }
    if (scene.active < 0 || !IsMesh(scene.components[size_t(scene.active)].kind)) { Notify("Select a mesh to edit it", ENotification::Warning); return; }
    scene.preview = -1;
    if (!edit.Enter()) return;
    UpdateOverlay();
    status = "Editing " + scene.names[size_t(scene.active)];
}
void StudioUI::LeaveEditMode() {
    if (!edit.Active()) return;
    edit.Leave();
    box = EBox::None;
    status = "Object Mode";
    dirty = true;
}
void StudioUI::UpdateOverlay() {
    // Another active object ends the session, for example after a click in the list.
    edit.Validate();
    if (edit.Active() && edit.Object() != scene.active) LeaveEditMode();
    auto& overlay = engine.overlay;
    const auto size = engine.editorViewport.extent;
    edit.view = {float(std::max(1u, size.width)), float(std::max(1u, size.height))};
    if (!edit.Active()) {
        overlayRevision = 0;
        FFrameHost::UpdateOverlay();
        return;
    }
    shapeRevision = 0;
    shownTools.clear();
    if (overlayRevision != edit.Revision()) {
        overlayRevision = edit.Revision();
        edit.Shapes(overlay.shapes);
        overlay.Changed();
    }
    overlay.matrix = edit.OverlayMatrix();
    // A modifier may cover the cage with its result, for example a thicker shell. It stays faintly visible.
    const auto& modifiers = scene.components[size_t(edit.Object())].modifiers;
    overlay.hidden = edit.xray ? .4f : modifiers.empty() ? 0.f : .22f;
}
void StudioUI::BeginTool(ETool tool) {
    Begin();
    if (!edit.Active()) return;
    if (edit.Begin(tool, LocalMouse())) return;
    const bool selected = edit.Mesh().Selected().vertices != 0;
    Notify(!selected ? "Select something first" : tool == ETool::Extrude ? "The whole body is selected, so nothing can be pulled out" : tool == ETool::Bevel || tool == ETool::BevelVertices ? "Only edges between two faces can be beveled" : "This tool needs selected faces", ENotification::Warning);
}
bool StudioUI::EditMesh(const std::function<bool(class EditMesh&)>& operation, const char* done, const char* failed) {
    Begin();
    if (!edit.Active()) return false;
    const bool ok = edit.Edit(operation);
    if (ok) status = done; else Notify(failed, ENotification::Warning);
    return ok;
}
void StudioUI::SelectVertices() { Begin(); edit.SetMode(ESelect::Vertex); }
void StudioUI::SelectEdges() { Begin(); edit.SetMode(ESelect::Edge); }
void StudioUI::SelectFaces() { Begin(); edit.SetMode(ESelect::Face); }
void StudioUI::ExtrudeTool() { BeginTool(ETool::Extrude); }
void StudioUI::ExtrudeFacesTool() { BeginTool(ETool::ExtrudeFaces); }
void StudioUI::InsetTool() { BeginTool(ETool::Inset); }
void StudioUI::InsetFacesTool() { BeginTool(ETool::InsetFaces); }
void StudioUI::BevelTool() { BeginTool(ETool::Bevel); }
void StudioUI::BevelVerticesTool() { BeginTool(ETool::BevelVertices); }
void StudioUI::LoopCutTool() { BeginTool(ETool::LoopCut); }
void StudioUI::AlongNormalsTool() { BeginTool(ETool::AlongNormals); }
void StudioUI::SubdivideMesh() { EditMesh([](auto& m) { return m.Subdivide(); }, "Subdivided", "Select edges or faces to divide them"); }
void StudioUI::MergeCenter() { EditMesh([](auto& m) { return m.MergeAt(m.SelectionCenter()); }, "Merged", "Select at least two vertices"); }
void StudioUI::MergeCursor() {
    // A click in the menu moved the mouse, so its place before the menu opened counts.
    const auto point = edit.Active() ? edit.LocalPoint(menus.empty() && !searchAnywhere ? LocalMouse() : menuMouse) : glm::vec3(0);
    EditMesh([&](auto& m) { return m.MergeAt(point); }, "Merged", "Select at least two vertices");
}
void StudioUI::MergeByDistance() {
    size_t removed = 0;
    if (EditMesh([&](auto& m) { return (removed = m.MergeByDistance(mergeDistance)) != 0; }, "Merged", "No vertices are close to each other")) status = "Removed vertices: " + std::to_string(removed);
}
void StudioUI::FillFaces() {
    const auto towards = edit.Active() ? edit.ViewDirection() : glm::vec3(0, 1, 0);
    EditMesh([&](auto& m) { return m.Fill(towards); }, "Filled", "Select a border, some faces or loose vertices");
}
void StudioUI::ConnectVertices() { EditMesh([](auto& m) { return m.ConnectVertices(); }, "Connected", "Select two vertices of one face"); }
void StudioUI::DeleteVertices() { EditMesh([](auto& m) { return m.Delete(ESelect::Vertex); }, "Vertices deleted", "No vertices are selected"); }
void StudioUI::DeleteEdges() { EditMesh([](auto& m) { return m.Delete(ESelect::Edge); }, "Edges deleted", "No edges are selected"); }
void StudioUI::DeleteFaces() { EditMesh([](auto& m) { return m.Delete(ESelect::Face); }, "Faces deleted", "No faces are selected"); }
void StudioUI::DissolveSelection() { const auto mode = edit.Mode(); EditMesh([&](auto& m) { return m.Dissolve(mode); }, "Dissolved", "These elements cannot be dissolved"); }
void StudioUI::DissolveVertices() { EditMesh([](auto& m) { return m.Dissolve(ESelect::Vertex); }, "Vertices dissolved", "These vertices cannot be dissolved"); }
void StudioUI::DissolveEdges() { EditMesh([](auto& m) { return m.Dissolve(ESelect::Edge); }, "Edges dissolved", "These edges cannot be dissolved"); }
void StudioUI::DissolveFaces() { EditMesh([](auto& m) { return m.Dissolve(ESelect::Face); }, "Faces joined", "Select at least two faces beside each other"); }
void StudioUI::DissolveFlat() { EditMesh([](auto& m) { return m.DissolveFlat(); }, "Flat places joined", "Nothing lies in one plane"); }
void StudioUI::DeleteOnlyFaces() { EditMesh([](auto& m) { return m.DeleteOnlyFaces(); }, "Faces deleted, edges kept", "No faces are selected"); }
void StudioUI::CollapseEdges() { EditMesh([](auto& m) { return m.Collapse(); }, "Edges collapsed", "Select edges that lie beside each other"); }
void StudioUI::FlipNormals() { EditMesh([](auto& m) { return m.FlipNormals(); }, "Faces turned around", "The mesh has no faces"); }
void StudioUI::RecalculateNormals() { EditMesh([](auto& m) { return m.RecalculateNormals(); }, "Faces look outside", "All faces look outside already"); }
void StudioUI::ShadeSmooth() {
    if (edit.Active()) { EditMesh([](auto& m) { return m.SetSmooth(true); }, "Smooth", "The faces are smooth already"); return; }
    Begin(); ObjectsChanged(scene.ShadeSelected(true), "Shaded smooth", "Select a mesh that is not smooth yet");
}
void StudioUI::ShadeFlat() {
    if (edit.Active()) { EditMesh([](auto& m) { return m.SetSmooth(false); }, "Flat", "The faces are flat already"); return; }
    Begin(); ObjectsChanged(scene.ShadeSelected(false), "Shaded flat", "Select a mesh that is not flat yet");
}
void StudioUI::ToggleProportional() { Begin(); edit.proportional = !edit.proportional; status = edit.proportional ? "Neighbors follow. The mouse wheel changes the radius" : "Only the selection moves"; }
void StudioUI::ToggleXRay() { Begin(); edit.xray = !edit.xray; status = edit.xray ? "Hidden elements can be selected" : "Only visible elements can be selected"; }
void StudioUI::SeparateSelection() {
    Begin();
    if (!edit.Active()) return;
    if (edit.Separate()) status = "Created " + scene.names.back(); else Notify("Select some faces, but not all of them", ENotification::Warning);
}
void StudioUI::SelectLinked() { Begin(); const auto mode = edit.Mode(); edit.Select([&](auto& m) { m.SelectLinked(); m.Flush(mode); }); }
void StudioUI::InvertSelection() {
    Begin();
    if (edit.Active()) { const auto mode = edit.Mode(); edit.Select([&](auto& m) { m.Invert(mode); }); return; }
    scene.active = -1;
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        auto& selected = scene.objects[i].data.selected;
        selected = !selected && !scene.components[i].hidden;
        if (selected) scene.active = int(i);
    }
    scene.dataDirty = true;
}
void StudioUI::GrowSelection() { Begin(); const auto mode = edit.Mode(); edit.Select([&](auto& m) { m.Grow(mode); }); }
void StudioUI::ShrinkSelection() { Begin(); const auto mode = edit.Mode(); edit.Select([&](auto& m) { m.Shrink(mode); }); }
void StudioUI::Triangulate() { EditMesh([](auto& m) { return m.SplitToTriangles(); }, "Split into triangles", "These faces are triangles already"); }
void StudioUI::JoinQuads() { EditMesh([](auto& m) { return m.JoinToQuads(); }, "Joined to quads", "No triangles can be joined"); }
void StudioUI::ProjectTexture() { const auto scale = edit.Scale(); EditMesh([&](auto& m) { return m.ProjectUV(scale); }, "Texture placed", "The mesh has no faces"); }

// ---- Menus -----------------------------------------------------------------
void StudioUI::ToggleMenuAtMouse(const std::string& name) {
    if (menus.empty()) menuMouse = LocalMouse();
    ToggleMenu(name);
    if (auto* menu = dynamic_cast<StudioMenu*>(FindPage(name))) { menu->RefreshCommands(); menu->OnRefresh(); menu->PlaceAt(UiMouse()); }
}
void StudioUI::ToggleMergeMenu() { if (edit.Active()) ToggleMenuAtMouse("MergeMenu"); }
void StudioUI::ToggleDeleteMenu() { if (edit.Active()) ToggleMenuAtMouse("MeshDeleteMenu"); }
void StudioUI::OpenVertexMenu() { if (edit.Active()) ToggleMenuAtMouse("VertexMenu"); }
void StudioUI::OpenEdgeMenu() { if (edit.Active()) ToggleMenuAtMouse("EdgeMenu"); }
void StudioUI::OpenFaceMenu() { if (edit.Active()) ToggleMenuAtMouse("FaceMenu"); }
void StudioUI::OpenApplyMenu() { if (!edit.Active()) ToggleMenuAtMouse("ApplyMenu"); }
void StudioUI::OpenEditMenu() { if (edit.Active()) ToggleMenuAtMouse("EditMenu"); }
void StudioUI::OpenObjectMenu() { if (!edit.Active()) ToggleMenuAtMouse("ObjectMenu"); }

// ---- Objects ---------------------------------------------------------------
void StudioUI::ObjectsChanged(int count, const char* done, const char* failed) { if (count) status = done; else Notify(failed, ENotification::Warning); }
void StudioUI::JoinObjects() { Begin(); ObjectsChanged(scene.JoinSelected(), "Joined", "Select at least two meshes. Together they may have 500000 vertices"); }
void StudioUI::OriginToGeometry() { Begin(); ObjectsChanged(scene.CenterOrigins(), "Origin moved to the middle", "The origin is in the middle already"); }
void StudioUI::ApplyTransform() { Begin(); ObjectsChanged(scene.ApplyTransforms(), "Rotation and scale applied", "The meshes have no rotation or scale"); }
void StudioUI::ApplyLocation() { Begin(); ObjectsChanged(scene.ApplyTransforms(true, false, false), "Location applied", "The meshes are in the middle of the world already"); }
void StudioUI::ApplyRotation() { Begin(); ObjectsChanged(scene.ApplyTransforms(false, true, false), "Rotation applied", "The meshes have no rotation"); }
void StudioUI::ApplyScale() { Begin(); ObjectsChanged(scene.ApplyTransforms(false, false, true), "Scale applied", "The scale of the meshes is 1 already"); }
void StudioUI::ApplyAllTransforms() { Begin(); ObjectsChanged(scene.ApplyTransforms(true, true, true), "Location, rotation and scale applied", "The meshes have no location, rotation or scale"); }
void StudioUI::MirrorX() { Begin(); ObjectsChanged(scene.MirrorSelected(0), "Mirrored", "Select a mesh"); }
void StudioUI::MirrorY() { Begin(); ObjectsChanged(scene.MirrorSelected(1), "Mirrored", "Select a mesh"); }
void StudioUI::MirrorZ() { Begin(); ObjectsChanged(scene.MirrorSelected(2), "Mirrored", "Select a mesh"); }
void StudioUI::DropToFloor() { Begin(); ObjectsChanged(scene.DropSelected(), "Dropped", "The objects stand on a surface already"); }
void StudioUI::ArrayTool() {
    Begin();
    LeaveEditMode();
    if (!scene.BeginArray(std::clamp(arrayCopies, 1, 64), LocalMouse())) Notify("Select an object. The scene has room for 2048 objects and 256 lights", ENotification::Warning);
}

// ---- Mouse and keys --------------------------------------------------------
void StudioUI::BoxSelect() { Begin(); if (scene.preview >= 0) return; box = EBox::Waiting; status = "Drag a rectangle. Shift adds, Ctrl removes, Escape cancels"; }
bool StudioUI::BoxRect(FRect& rect) const {
    if (box != EBox::Dragging) return false;
    const auto low = glm::min(boxStart, boxEnd), high = glm::max(boxStart, boxEnd);
    rect = {low.x, low.y, high.x - low.x, high.y - low.y};
    return true;
}
bool StudioUI::PressViewport(glm::vec2 window) {
    if (box != EBox::Waiting && (PressRuler(window) || PressLand(window) || PressHandle(window))) return true;
    if (box != EBox::Waiting && !edit.Active()) {
        // Whole objects react to the press. Dragging from an empty place starts a rectangle.
        const auto p = Local(window);
        const auto size = engine.editorViewport.extent;
        const int object = scene.Pick(p.x, p.y, float(size.width), float(size.height));
        // Alt takes a single part out of a group.
        if (Held(VK_MENU)) scene.Select(object, Held(VK_SHIFT)); else scene.SelectGroup(object, Held(VK_SHIFT));
        if (object >= 0 || scene.preview >= 0) return true;
    }
    if (scene.preview >= 0) return false;
    box = box == EBox::Waiting ? EBox::Dragging : EBox::Pressed;
    boxStart = boxEnd = window;
    SetCapture(engine.window);
    return true;
}
bool StudioUI::ReleaseViewport(glm::vec2 window) {
    if (land.Painting) { EndLand(); return true; }
    if (ReleaseHandle(window)) return true;
    if (box != EBox::Pressed && box != EBox::Dragging) return false;
    const auto state = box;
    box = EBox::None;
    dirty = true;
    if (GetCapture() == engine.window) ReleaseCapture();
    const bool extend = Held(VK_SHIFT), ctrl = Held(VK_CONTROL), alt = Held(VK_MENU);
    if (state == EBox::Dragging) {
        if (glm::length(window - boxStart) < 2) return true;
        const auto size = engine.editorViewport.extent;
        if (edit.Active()) edit.SelectBox(Local(boxStart), Local(window), extend, ctrl);
        else scene.SelectBox(Local(boxStart), Local(window), float(size.width), float(size.height), extend, ctrl);
        return true;
    }
    if (!edit.Active()) return true;
    if (alt) edit.ClickLoop(Local(window), extend, ctrl); else edit.Click(Local(window), extend);
    return true;
}
bool StudioUI::HandleEditKey(const BPP::FKeyEvent& event) {
    if (box != EBox::None && event.Key == VK_ESCAPE) {
        box = EBox::None;
        if (GetCapture() == engine.window) ReleaseCapture();
        return dirty = true;
    }
    if (Moving()) {
        if (event.Key == VK_ESCAPE && edit.Busy()) { edit.Cancel(); return dirty = true; }
        if (event.Key == VK_RETURN && edit.Busy()) { edit.Confirm(); return dirty = true; }
        char key = 0;
        if (!event.Ctrl && !event.Alt && !event.Shift) {
            if (event.Key >= '0' && event.Key <= '9') key = char(event.Key);
            if (event.Key >= VK_NUMPAD0 && event.Key <= VK_NUMPAD9) key = char('0' + event.Key - VK_NUMPAD0);
            if (event.Key == VK_OEM_PERIOD || event.Key == VK_OEM_COMMA || event.Key == VK_DECIMAL) key = '.';
            if (event.Key == VK_OEM_MINUS || event.Key == VK_SUBTRACT) key = '-';
            if (event.Key == VK_BACK) key = '\b';
        }
        if (!key) return false;
        if (edit.Busy()) { if (!edit.Type(key)) return false; }
        else {
            if (!scene.typed.Key(key)) return false;
            const auto size = engine.editorViewport.extent;
            scene.Drag(LocalMouse(), float(size.width), float(size.height));
        }
        return dirty = true;
    }
    if (!edit.Active()) return false;
    for (const auto* command : commands.Ordered()) {
        if (command->Context != "Edit Mode" || !command->Chord.Matches(event) || !commands.CanExecute(command->Name)) continue;
        if (event.Repeat && !command->Repeatable) return true;
        const auto name = command->Name;
        return commands.Execute(name);
    }
    return false;
}
