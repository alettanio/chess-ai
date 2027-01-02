#include "App/UI/OutlinerPanel.hpp"
#include "Core/Text.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
using BPP::Lower;
bool Contains(const std::string& text, const std::string& search) { return search.empty() || Lower(text).find(Lower(search)) != std::string::npos; }
// In the order of BPP::SceneEditor::Primitive.
constexpr const char* Shapes[PrimitiveCount] = {Icon::Cube, Icon::Sphere, Icon::Plane, Icon::Camera, Icon::Light, Icon::Cylinder, Icon::Cone, Icon::Torus, Icon::Capsule, Icon::Mesh};
constexpr const char* Kinds[]{"Everything", "Shapes and models", "Lamps", "Cameras", "With physics", "With scripts", "Characters with bones", "Parts of prefabs", "Hidden", "Locked"};
constexpr const char* Orders[]{"Order of the scene", "Name", "Kind"};
bool Fits(const Component& c, int kind) {
    switch (kind) {
        case 1: return IsMesh(c.kind);
        case 2: return c.kind == Primitive::Light;
        case 3: return c.kind == Primitive::Camera;
        case 4: return c.body.motion != EMotion::Disabled;
        case 5: return !c.scripts.empty();
        case 6: return !c.animation.skeleton.empty();
        case 7: return !c.prefab.asset.empty();
        case 8: return c.hidden;
        case 9: return c.locked;
        default: return true;
    }
}
const char* GroupOf(const Component& c) { return c.kind == Primitive::Light ? "Lamps" : c.kind == Primitive::Camera ? "Cameras" : !c.animation.skeleton.empty() ? "Characters" : c.kind == Primitive::Model ? "Models" : "Shapes"; }
}
void OutlinerPanel::NativeOnInitialized() {
    Outliner->bAllowReorder = Outliner->bDropOnRows = true;
    Outliner->OnToggle = [this](int32_t row) {
        if (row < 0 || size_t(row) >= rowKeys.size()) return;
        if (!closed.erase(rowKeys[size_t(row)])) closed.insert(rowKeys[size_t(row)]);
        Studio().dirty = true;
    };
    Outliner->OnRowButton = [this](int32_t row, int32_t button) { RowButton(row, button); };
    Outliner->OnMoved = [this](int32_t from, int32_t to) { return MoveTo(from, to); };
    Outliner->OnContext = [this](int32_t) { Studio().OpenObjectMenu(); };
}
std::vector<int> OutlinerPanel::ObjectsOf(int32_t row) const {
    if (row < 0 || size_t(row) >= rowObjects.size()) return {};
    if (rowObjects[size_t(row)] >= 0) return {rowObjects[size_t(row)]};
    // A folder stands for everything inside of it, also when it is closed.
    std::vector<int> all;
    const auto& scene = Studio().scene;
    const auto& key = rowKeys[size_t(row)];
    for (int i = 0; i < int(scene.objects.size()); ++i) {
        const auto& c = scene.components[size_t(i)];
        if (key[0] == '#' ? GroupOf(c) == key.substr(1) : c.folder == key || !c.folder.compare(0, key.size() + 1, key + "/")) for (const int k : scene.TreeOf(i)) if (std::find(all.begin(), all.end(), k) == all.end()) all.push_back(k);
    }
    return all;
}
void OutlinerPanel::RowButton(int32_t row, int32_t button) {
    auto& scene = Studio().scene;
    const auto objects = ObjectsOf(row);
    if (objects.empty()) return;
    scene.Finish(false);
    scene.Checkpoint();
    if (button == 0) { const bool hide = std::any_of(objects.begin(), objects.end(), [&](int i) { return !scene.components[size_t(i)].hidden; }); for (const int i : objects) scene.SetHidden(i, hide); }
    else { const bool lock = std::any_of(objects.begin(), objects.end(), [&](int i) { return !scene.components[size_t(i)].locked; }); for (const int i : objects) scene.components[size_t(i)].locked = lock; }
    Studio().dirty = true;
}
bool OutlinerPanel::MoveTo(int32_t from, int32_t to) {
    auto& scene = Studio().scene;
    const auto moved = Outliner->Selection.count(from) ? Outliner->Selection : std::set<int32_t>{from};
    const bool end = to < 0 || size_t(to) >= rowObjects.size();
    const int parent = end ? -1 : rowObjects[size_t(to)];
    if (!end && parent < 0 && rowKeys[size_t(to)][0] == '#') return false;
    if (!end && moved.count(to)) return false;
    scene.Finish(false);
    scene.Checkpoint();
    int count = 0;
    for (const auto row : moved) {
        if (row < 0 || size_t(row) >= rowObjects.size()) continue;
        if (rowObjects[size_t(row)] < 0) {
            // A folder goes into another folder with everything in it.
            const auto key = rowKeys[size_t(row)];
            if (key[0] == '#' || parent >= 0) continue;
            const auto name = key.substr(key.rfind('/') + 1), target = end ? name : rowKeys[size_t(to)] + "/" + name;
            if (target == key || !target.compare(0, key.size() + 1, key + "/")) continue;
            for (auto& c : scene.components) if (c.folder == key || !c.folder.compare(0, key.size() + 1, key + "/")) { c.folder = target + c.folder.substr(key.size()); ++count; }
            continue;
        }
        const int i = rowObjects[size_t(row)];
        if (parent >= 0) { count += scene.SetParent(i, parent); continue; }
        if (scene.ParentOf(i) >= 0) scene.SetParent(i, -1);
        scene.components[size_t(i)].folder = end ? std::string() : rowKeys[size_t(to)];
        ++count;
    }
    if (!count) scene.Undo();
    Studio().dirty = true;
    return count > 0;
}
void OutlinerPanel::OnRefresh() {
    auto& scene = Studio().scene;
    scene.EnsureIds();
    const int kind = std::clamp(Studio().outlinerKind, 0, int(std::size(Kinds)) - 1), order = std::clamp(Studio().outlinerOrder, 0, 2);
    std::vector<std::string> items, icons, buttons;
    std::vector<int32_t> depths, open;
    std::set<int32_t> selection, muted;
    rowObjects.clear();
    rowKeys.clear();
    const size_t count = scene.objects.size();
    Outliner->CurrentRow = -1;
    const auto addRow = [&](const std::string& text, const char* icon, int depth, int expansion, int object, std::string key) {
        items.push_back(text); icons.push_back(icon); depths.push_back(depth); open.push_back(expansion); rowObjects.push_back(object); rowKeys.push_back(std::move(key));
    };
    const auto addObject = [&](int i, int depth, int expansion) {
        const auto& c = scene.components[size_t(i)];
        const auto row = int32_t(items.size());
        if (scene.objects[size_t(i)].data.selected) selection.insert(row);
        if (i == scene.active) Outliner->CurrentRow = row;
        if (c.hidden || c.locked) muted.insert(row);
        addRow(scene.names[size_t(i)], size_t(c.kind) < std::size(Shapes) ? Shapes[size_t(c.kind)] : Icon::Mesh, depth, expansion, i, std::to_string(c.uid));
        buttons.push_back(std::string(c.hidden ? Icon::Hidden : Icon::Eye) + "|" + (c.locked ? Icon::Lock : Icon::Unlock));
    };
    std::vector<std::vector<int>> children(count);
    std::vector<int> roots;
    const bool flat = !OutlinerSearch->Text.empty() || kind;
    for (int i = 0; i < int(count); ++i) {
        // A search and a filter show a plain list.
        if (flat) { if (Contains(scene.names[size_t(i)], OutlinerSearch->Text) && Fits(scene.components[size_t(i)], kind)) roots.push_back(i); continue; }
        if (const int parent = scene.ParentOf(i); parent >= 0) children[size_t(parent)].push_back(i); else roots.push_back(i);
    }
    const auto before = [&](int a, int b) { return Lower(scene.names[size_t(a)]) < Lower(scene.names[size_t(b)]); };
    if (order) { std::stable_sort(roots.begin(), roots.end(), before); for (auto& list : children) std::stable_sort(list.begin(), list.end(), before); }
    const std::function<void(int, int)> addTree = [&](int i, int depth) {
        if (items.size() > count * 3) return;
        const auto& list = children[size_t(i)];
        const bool shown = !closed.count(std::to_string(scene.components[size_t(i)].uid));
        addObject(i, depth, list.empty() ? -1 : shown);
        if (shown) for (const int child : list) addTree(child, depth + 1);
    };
    const auto addFolder = [&](const std::string& text, const std::string& key, int depth) {
        const bool shown = !closed.count(key);
        addRow(text, Icon::Folder, depth, shown, -1, key);
        const auto objects = ObjectsOf(int32_t(items.size()) - 1);
        const bool hidden = !objects.empty() && std::all_of(objects.begin(), objects.end(), [&](int i) { return scene.components[size_t(i)].hidden; }), locked = !objects.empty() && std::all_of(objects.begin(), objects.end(), [&](int i) { return scene.components[size_t(i)].locked; });
        buttons.push_back(std::string(hidden ? Icon::Hidden : Icon::Eye) + "|" + (locked ? Icon::Lock : Icon::Unlock));
        return shown;
    };
    if (flat) for (const int i : roots) addObject(i, 0, -1);
    else if (order == 2) {
        for (const char* group : {"Lamps", "Cameras", "Characters", "Models", "Shapes"}) {
            std::vector<int> own;
            for (const int i : roots) if (!std::strcmp(GroupOf(scene.components[size_t(i)]), group)) own.push_back(i);
            if (!own.empty() && addFolder(group, std::string("#") + group, 0)) for (const int i : own) addTree(i, 1);
        }
    } else {
        // Folders come first, like in a file browser. A folder exists as long as something is in it.
        std::map<std::string, std::vector<int>> folders;
        for (const int i : roots) {
            const auto& folder = scene.components[size_t(i)].folder;
            for (size_t at = folder.find('/'); at != std::string::npos; at = folder.find('/', at + 1)) folders[folder.substr(0, at)];
            if (!folder.empty()) folders[folder].push_back(i);
        }
        const std::function<void(const std::string&, int)> addFolders = [&](const std::string& inside, int depth) {
            for (const auto& [path, own] : folders) {
                const auto slash = path.rfind('/');
                if ((slash == std::string::npos ? std::string() : path.substr(0, slash)) != inside) continue;
                if (!addFolder(slash == std::string::npos ? path : path.substr(slash + 1), path, depth)) continue;
                addFolders(path, depth + 1);
                for (const int i : own) addTree(i, depth + 1);
            }
        };
        addFolders({}, 0);
        for (const int i : roots) if (scene.components[size_t(i)].folder.empty()) addTree(i, 0);
    }
    const auto put = [](auto& target, auto& value) { if (target != value) target = std::move(value); };
    put(Outliner->Items, items);
    put(Outliner->ItemIcons, icons);
    put(Outliner->Depths, depths);
    put(Outliner->Expansions, open);
    put(Outliner->RowButtons, buttons);
    put(Outliner->MutedRows, muted);
    // An object chosen in the viewport becomes visible in the list.
    if (selection != Outliner->Selection) { Outliner->Selection = std::move(selection); if (Outliner->CurrentRow >= 0) Outliner->ScrollRowIntoView(Outliner->CurrentRow); }
    ObjectCount->Text = flat ? std::to_string(roots.size()) + " / " + std::to_string(count) : std::to_string(count);
}
void OutlinerPanel::SearchObjects(std::string) { Outliner->ScrollOffset = 0; Studio().dirty = true; }
void OutlinerPanel::OpenFilter() {
    std::vector<FPickerItem> items;
    for (int i = 0; i < int(std::size(Kinds)); ++i) items.push_back({Kinds[i], "k" + std::to_string(i), i == Studio().outlinerKind ? Icon::Check : Icon::Eye, "Show", {}});
    for (int i = 0; i < int(std::size(Orders)); ++i) items.push_back({Orders[i], "o" + std::to_string(i), i == Studio().outlinerOrder ? Icon::Check : Icon::List, "Sort by", i == 2 ? "One folder for each kind" : ""});
    items.push_back({"Open everything", "e", Icon::Expand, "Folders", {}});
    items.push_back({"Close everything", "c", Icon::Right, "Folders", {}});
    items.push_back({"Put the selection into a folder", "f", Icon::Folder, "Folders", "Drag objects on a folder or on another object to move them"});
    Studio().OpenPicker("List of objects", std::move(items), [this](const std::string& v) {
        auto& studio = Studio();
        if (v[0] == 'k') studio.outlinerKind = v[1] - '0';
        if (v[0] == 'o') studio.outlinerOrder = v[1] - '0';
        if (v[0] == 'e') closed.clear();
        if (v[0] == 'c') for (size_t i = 0; i < rowKeys.size(); ++i) if (Outliner->Expansions.size() > i && Outliner->Expansions[i] >= 0) closed.insert(rowKeys[i]);
        if (v[0] == 'f') { studio.MoveToFolder(); return; }
        studio.SettingsChanged();
        studio.dirty = true;
    });
}
void OutlinerPanel::SelectionChanged() {
    auto& scene = Studio().scene;
    scene.Finish(false);
    // The row that was clicked last becomes the active object.
    std::vector<int> objects;
    for (const auto row : Outliner->Selection) if (row != Outliner->CurrentRow) for (const int i : ObjectsOf(row)) objects.push_back(i);
    if (Outliner->Selection.count(Outliner->CurrentRow)) for (const int i : ObjectsOf(Outliner->CurrentRow)) objects.push_back(i);
    scene.Select(-1, false);
    std::set<int> done;
    for (const int i : objects) if (done.insert(i).second) scene.Select(i, true);
    Studio().dirty = true;
}
void OutlinerPanel::ObjectActivated() {
    auto& scene = Studio().scene;
    const auto row = Outliner->CurrentRow;
    if (row < 0 || size_t(row) >= rowObjects.size() || rowObjects[size_t(row)] < 0) return;
    // Hidden objects cannot be selected, so a double click brings them back first.
    if (const int object = rowObjects[size_t(row)]; scene.components[size_t(object)].hidden) { scene.Checkpoint(); scene.SetHidden(object, false); scene.Select(object, false); }
    Studio().FocusSelection();
}
