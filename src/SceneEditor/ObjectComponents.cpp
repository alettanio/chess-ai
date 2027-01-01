// Things that are added to an object: modifiers and physics.
#include "SceneEditor/Modifiers.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace BPP::SceneEditor {
namespace {
bool Has(const Scene& scene, int object) { return object >= 0 && object < int(scene.components.size()); }
FModifier* ModifierAt(Scene& scene, int object, int modifier) {
    if (!Has(scene, object)) return nullptr;
    auto& list = scene.components[size_t(object)].modifiers;
    return modifier >= 0 && modifier < int(list.size()) ? &list[size_t(modifier)] : nullptr;
}
}

// ---- Modifiers -------------------------------------------------------------
FModifierCache& Scene::CacheOf(uint32_t uid) const {
    const auto found = std::find_if(modifierCache.begin(), modifierCache.end(), [&](const auto& entry) { return entry.first == uid; });
    if (found != modifierCache.end()) std::rotate(modifierCache.begin(), found, found + 1);
    else {
        // Every step of a list is kept, which would need much memory for all objects of a large scene.
        if (modifierCache.size() >= 8) modifierCache.pop_back();
        modifierCache.insert(modifierCache.begin(), {uid, std::make_shared<FModifierCache>()});
    }
    return *modifierCache.front().second;
}
void Scene::UpdateModifiers(int i) {
    if (!Has(*this, i) || !IsMesh(components[size_t(i)].kind)) return;
    auto& component = components[size_t(i)];
    auto& object = objects[size_t(i)];
    if (component.modifiers.empty() && !component.modified) return;
    const auto old = component.ShapeCenter();
    if (!component.mesh && !component.base) {
        // The first modifier: remember the shape of the primitive as it is.
        auto base = std::make_shared<FBaseShape>();
        base->mesh = EditMesh::FromTriangles(object.vertices, object.indices);
        base->vertices = object.vertices;
        base->indices = object.indices;
        component.base = std::move(base);
    }
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    if (component.base) { vertices = component.base->vertices; indices = component.base->indices; }
    else component.mesh->ToTriangles(vertices, indices);
    if (component.modifiers.empty()) { component.modified.reset(); component.base.reset(); }
    else Modify(i, Mesh(i), vertices, indices);
    ShowShape(i, vertices, indices, old);
}
std::shared_ptr<const EditMesh> Scene::ModifiedMesh(int i) const {
    auto mesh = Mesh(i);
    if (!mesh || components[size_t(i)].modifiers.empty()) return mesh;
    const auto& component = components[size_t(i)];
    FModifierCache single;
    return RunModifiers(std::move(mesh), component.modifiers, false, component.uid ? CacheOf(component.uid) : single);
}
int Scene::AddModifier(int i, const std::string& name) {
    const auto* type = FindModifierType(name);
    if (!type || !Has(*this, i) || !IsMesh(components[size_t(i)].kind)) return -1;
    FModifier modifier;
    modifier.type = type->name;
    components[size_t(i)].modifiers.push_back(std::move(modifier));
    UpdateModifiers(i);
    return int(components[size_t(i)].modifiers.size()) - 1;
}
/** Store an option without a new calculation. 0 unknown option or value, 1 same value, 2 changed. */
static int Store(FModifier* modifier, const std::string& name, const BppValue& value) {
    const auto* type = modifier ? FindModifierType(modifier->type) : nullptr;
    const auto* option = type ? type->Find(name) : nullptr;
    if (!option) return 0;
    double number = value.AsFloat();
    if (value.Type() == EBppType::String) {
        const auto text = value.AsString();
        const auto choice = std::find(option->choices.begin(), option->choices.end(), text);
        if (choice != option->choices.end()) number = double(choice - option->choices.begin());
        else if (text == "true" || text == "false") number = text == "true";
        else if (option->type == EModifierOption::Choice && (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)) return 0;
    }
    if (!std::isfinite(number)) return 0;
    float next = float(std::clamp(number, double(option->low), double(option->high)));
    if (option->type != EModifierOption::Number) next = std::round(next);
    if (FModifierValues(*type, *modifier).Number(name.c_str()) == next) return 1;
    auto& values = modifier->values;
    values.erase(std::remove_if(values.begin(), values.end(), [&](const auto& v) { return v.first == name; }), values.end());
    if (next != option->value) values.emplace_back(name, next);
    return 2;
}
bool Scene::SetModifierOption(int i, int index, const std::string& name, const BppValue& value) {
    const int result = Store(ModifierAt(*this, i, index), name, value);
    if (result == 2) UpdateModifiers(i);
    return result != 0;
}
bool Scene::SetModifierOption(int i, int index, const std::string& name, glm::vec3 value) {
    int worst = 2, best = 0;
    for (int axis = 0; axis < 3; ++axis) {
        const int result = Store(ModifierAt(*this, i, index), name + char('X' + axis), BppValue(value[axis]));
        worst = std::min(worst, result);
        best = std::max(best, result);
    }
    if (best == 2) UpdateModifiers(i);
    return worst != 0;
}
BppValue Scene::ModifierOption(int i, int index, const std::string& name) const {
    const auto* modifier = ModifierAt(const_cast<Scene&>(*this), i, index);
    const auto* type = modifier ? FindModifierType(modifier->type) : nullptr;
    const auto* option = type ? type->Find(name) : nullptr;
    if (!option) return {};
    const FModifierValues values(*type, *modifier);
    if (option->type == EModifierOption::Toggle) return BppValue(values.Is(name.c_str()));
    return option->type == EModifierOption::Number ? BppValue(values.Number(name.c_str())) : BppValue(values.Integer(name.c_str()));
}
bool Scene::EnableModifier(int i, int index, bool enabled) {
    auto* modifier = ModifierAt(*this, i, index);
    if (!modifier) return false;
    modifier->enabled = enabled;
    UpdateModifiers(i);
    return true;
}
bool Scene::MoveModifier(int i, int from, int to) {
    if (!ModifierAt(*this, i, from) || !ModifierAt(*this, i, to)) return false;
    auto& list = components[size_t(i)].modifiers;
    if (from < to) std::rotate(list.begin() + from, list.begin() + from + 1, list.begin() + to + 1);
    else std::rotate(list.begin() + to, list.begin() + from, list.begin() + from + 1);
    UpdateModifiers(i);
    return true;
}
int Scene::DuplicateModifier(int i, int index) {
    if (!ModifierAt(*this, i, index)) return -1;
    auto& list = components[size_t(i)].modifiers;
    list.insert(list.begin() + index + 1, FModifier(list[size_t(index)]));
    UpdateModifiers(i);
    return index + 1;
}
bool Scene::RemoveModifier(int i, int index) {
    if (!ModifierAt(*this, i, index)) return false;
    auto& list = components[size_t(i)].modifiers;
    list.erase(list.begin() + index);
    UpdateModifiers(i);
    return true;
}
bool Scene::ApplyModifier(int i, int index) {
    if (!ModifierAt(*this, i, index)) return false;
    auto& list = components[size_t(i)].modifiers;
    if (!list[size_t(index)].enabled) return false;
    EnsureIds();
    auto mesh = RunModifiers(Mesh(i), {list.begin(), list.begin() + index + 1}, false, CacheOf(components[size_t(i)].uid));
    // Modifiers that are turned off did nothing and may be needed later.
    std::vector<FModifier> left;
    for (int k = 0; k < int(list.size()); ++k) if (k > index || !list[size_t(k)].enabled) left.push_back(list[size_t(k)]);
    auto old = std::exchange(list, std::move(left));
    if (SetMesh(i, std::move(mesh))) return true;
    list = std::move(old);
    return false;
}
bool Scene::ApplyAllModifiers(int i) {
    if (!Has(*this, i)) return false;
    auto& list = components[size_t(i)].modifiers;
    int last = int(list.size()) - 1;
    while (last >= 0 && !list[size_t(last)].enabled) --last;
    return last >= 0 && ApplyModifier(i, last);
}
int Scene::CopyModifiersToSelected(int from) {
    if (!Has(*this, from)) return 0;
    int count = 0;
    for (int i = 0; i < int(components.size()); ++i) if (i != from && objects[size_t(i)].data.selected && IsMesh(components[size_t(i)].kind)) {
        components[size_t(i)].modifiers = components[size_t(from)].modifiers;
        UpdateModifiers(i);
        ++count;
    }
    return count;
}

// ---- Levels of detail ------------------------------------------------------
const FLodSettings& Scene::GetLodSettings(int i) const {
    static const FLodSettings usual;
    return Has(*this, i) ? objects[size_t(i)].lod : usual;
}
bool Scene::SetLodSettings(int i, const FLodSettings& settings) {
    if (!Has(*this, i) || !IsMesh(components[size_t(i)].kind)) return false;
    auto& lod = objects[size_t(i)].lod;
    auto next = Mesh::CheckLodSettings(settings);
    if (next == lod) return true;
    (next.SameMesh(lod) ? lodDirty : geometryDirty) = true;
    lod = std::move(next);
    return true;
}

// ---- Physics ---------------------------------------------------------------
bool Scene::AddBody(int i, EBodyKind kind) {
    if (kind == EBodyKind::None) return RemoveBody(i);
    if (!Has(*this, i) || !IsMesh(components[size_t(i)].kind)) return false;
    auto& component = components[size_t(i)];
    auto& body = component.body;
    if (!HasBody(i)) { body = {}; component.shape = EBodyShape::Automatic; }
    body.motion = kind == EBodyKind::Static || kind == EBodyKind::Trigger ? Physics::Motion::Static : kind == EBodyKind::Kinematic ? Physics::Motion::Kinematic : Physics::Motion::Dynamic;
    body.trigger = kind == EBodyKind::Trigger;
    body.sleeping = false;
    body.sleepTimer = 0;
    if (kind == EBodyKind::Character) {
        // Stands upright, does not bounce and can climb over small edges.
        component.shape = EBodyShape::Capsule;
        body.lockRotation = true;
        body.bounce = 0;
        body.mass = 70;
    }
    dataDirty = true;
    return true;
}
bool Scene::RemoveBody(int i) {
    if (!HasBody(i)) return false;
    for (const auto handle : JointsOf(i)) world.RemoveJoint(handle);
    components[size_t(i)].body = {};
    components[size_t(i)].shape = EBodyShape::Automatic;
    dataDirty = true;
    return true;
}
std::vector<uint32_t> Scene::JointsOf(int i) const {
    std::vector<uint32_t> result;
    if (!Has(*this, i) || !components[size_t(i)].uid) return result;
    const auto uid = components[size_t(i)].uid;
    for (size_t j = 0; j < world.JointCount(); ++j) if (const auto* joint = world.JointAt(j); joint->a == uid || joint->b == uid) result.push_back(joint->handle);
    return result;
}
}
