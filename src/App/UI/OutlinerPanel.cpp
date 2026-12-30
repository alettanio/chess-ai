#include "App/UI/OutlinerPanel.hpp"
#include "App/UI/Icons.hpp"
#include <cctype>
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
bool Contains(const std::string& text, const std::string& search) { return search.empty() || Lower(text).find(Lower(search)) != std::string::npos; }
}
void OutlinerPanel::OnRefresh() {
    const auto& scene = Studio().scene;
    // In the order of BPP::SceneEditor::Primitive.
    static const char* const shapes[PrimitiveCount] = {Icon::Cube, Icon::Sphere, Icon::Plane, Icon::Camera, Icon::Light, Icon::Cylinder, Icon::Cone, Icon::Torus, Icon::Capsule};
    std::vector<std::string> items, icons;
    items.reserve(scene.objects.size());
    icons.reserve(scene.objects.size());
    rowObjects.clear();
    std::set<int32_t> selection;
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        if (!Contains(scene.names[i], OutlinerSearch->Text)) continue;
        const auto& component = scene.components[i];
        if (scene.objects[i].data.selected) selection.insert(int32_t(items.size()));
        if (int(i) == scene.active) Outliner->CurrentRow = int32_t(items.size());
        items.push_back(scene.names[i]);
        icons.push_back(component.hidden ? Icon::Hidden : size_t(component.kind) < std::size(shapes) ? shapes[size_t(component.kind)] : Icon::Mesh);
        rowObjects.push_back(int(i));
    }
    if (scene.active < 0 || Outliner->CurrentRow >= int32_t(items.size())) Outliner->CurrentRow = -1;
    if (Outliner->Items != items) Outliner->Items = std::move(items);
    if (Outliner->ItemIcons != icons) Outliner->ItemIcons = std::move(icons);
    // An object chosen in the viewport becomes visible in the list.
    if (selection != Outliner->Selection) { Outliner->Selection = std::move(selection); if (Outliner->CurrentRow >= 0) Outliner->ScrollRowIntoView(Outliner->CurrentRow); }
    ObjectCount->Text = std::to_string(scene.objects.size());
}
void OutlinerPanel::SearchObjects(std::string) { Outliner->ScrollOffset = 0; Studio().dirty = true; }
void OutlinerPanel::SelectionChanged() {
    auto& scene = Studio().scene;
    scene.Finish(false);
    // The row that was clicked last becomes the active object.
    std::vector<int> objects;
    for (const auto row : Outliner->Selection) if (row != Outliner->CurrentRow && size_t(row) < rowObjects.size()) objects.push_back(rowObjects[size_t(row)]);
    if (Outliner->Selection.count(Outliner->CurrentRow) && size_t(Outliner->CurrentRow) < rowObjects.size()) objects.push_back(rowObjects[size_t(Outliner->CurrentRow)]);
    scene.Select(-1, false);
    for (size_t i = 0; i < objects.size(); ++i) scene.Select(objects[i], i > 0);
    Studio().dirty = true;
}
void OutlinerPanel::ObjectActivated() {
    auto& scene = Studio().scene;
    const auto row = Outliner->CurrentRow;
    if (row < 0 || size_t(row) >= rowObjects.size()) return;
    // Hidden objects cannot be selected, so a double click brings them back first.
    if (const int object = rowObjects[size_t(row)]; scene.components[size_t(object)].hidden) { scene.Checkpoint(); scene.SetHidden(object, false); scene.Select(object, false); }
    Studio().FocusSelection();
}
