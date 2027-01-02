// Shapes of objects and tools of Object Mode that change them.
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "SceneEditor/SceneEditor.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace BPP::SceneEditor {
namespace {
glm::quat Turn(const ObjectData& d) { return glm::quat(glm::radians(d.rotation)); }
glm::mat4 Model(const ObjectData& d) { return glm::translate(glm::mat4(1), d.position) * glm::mat4_cast(Turn(d)) * glm::scale(glm::mat4(1), d.scale); }
/** Balls keep rolling after an edit that did not change their shape much. */
bool IsBall(const EditMesh& mesh, glm::vec3 center, glm::vec3 half) {
    const float radius = std::max({half.x, half.y, half.z});
    if (mesh.faces.size() < 20 || std::min({half.x, half.y, half.z}) < radius * .95f || !mesh.Closed()) return false;
    for (const auto& v : mesh.vertices) if (std::abs(glm::length(v.pos - center) - radius) > radius * .05f) return false;
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) if (glm::length(mesh.Center(f) - center) < radius * .85f) return false;
    return true;
}
}
std::shared_ptr<const EditMesh> Scene::Mesh(int i) const {
    if (i < 0 || i >= int(objects.size()) || !IsMesh(components[size_t(i)].kind)) return nullptr;
    if (components[size_t(i)].mesh) return components[size_t(i)].mesh;
    // The triangles of the object belong to the modifiers now.
    if (const auto& base = components[size_t(i)].base) return {base, &base->mesh};
    return std::make_shared<const EditMesh>(EditMesh::FromTriangles(objects[size_t(i)].vertices, objects[size_t(i)].indices));
}
bool Scene::SetMesh(int i, std::shared_ptr<const EditMesh> mesh) {
    if (!mesh || i < 0 || i >= int(objects.size()) || !IsMesh(components[size_t(i)].kind)) return false;
    auto& component = components[size_t(i)];
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    // The own shape has to fit alone, because every modifier can be turned off.
    if (!mesh->ToTriangles(vertices, indices)) return false;
    glm::vec3 low, high;
    if (!mesh->Bounds(low, high)) low = high = glm::vec3(0);
    const auto old = component.ShapeCenter();
    // Edit Mode changes the same mesh again and again, so its address says nothing.
    if (component.uid) CacheOf(component.uid) = {};
    if (component.modifiers.empty()) component.modified.reset(); else Modify(i, mesh, vertices, indices);
    component.center = (low + high) * .5f;
    component.half = glm::max((high - low) * .5f, glm::vec3(.005f));
    component.round = IsBall(*mesh, component.center, component.half);
    component.mesh = std::move(mesh);
    component.asset.clear();
    component.base.reset();
    ShowShape(i, vertices, indices, old);
    return true;
}
void Scene::ShowShape(int i, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 old) {
    auto& object = objects[size_t(i)];
    auto& component = components[size_t(i)];
    // While vertices are dragged only their positions change.
    const bool moved = object.editing && !object.vertices.empty() && object.vertices.size() == vertices.size() && object.indices == indices && (movedMesh < 0 || movedMesh == i);
    object.vertices.swap(vertices);
    object.indices.swap(indices);
    float radius = .001f;
    for (const auto& v : object.vertices) radius = std::max(radius, glm::length(v.pos));
    object.data.radius = component.hidden ? -radius : radius;
    // Joints are attached to the middle of the body, which may be somewhere else now.
    if (const auto shift = (old - component.ShapeCenter()) * object.data.scale; component.uid && shift != glm::vec3(0))
        for (size_t j = 0; j < world.JointCount(); ++j) if (auto* joint = world.FindJoint(world.JointAt(j)->handle)) {
            if (joint->a == component.uid) joint->anchorA += shift;
            if (joint->b == component.uid) joint->anchorB += shift;
        }
    component.body.sleeping = false;
    RefreshSkin(i);
    component.solid.reset();
    if (moved) { movedMesh = i; dataDirty = true; }
    else geometryDirty = true;
}
void Scene::Modify(int i, std::shared_ptr<const EditMesh> own, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    EnsureIds();
    auto& component = components[size_t(i)];
    auto& cache = CacheOf(component.uid);
    const auto mesh = RunModifiers(std::move(own), component.modifiers, objects[size_t(i)].editing, cache);
    auto shape = std::make_shared<FModifiedShape>();
    glm::vec3 low, high;
    if (!mesh->Bounds(low, high)) low = high = glm::vec3(0);
    shape->center = (low + high) * .5f;
    shape->half = glm::max((high - low) * .5f, glm::vec3(.005f));
    shape->round = IsBall(*mesh, shape->center, shape->half);
    for (const auto& stage : cache.stages) shape->reports.push_back(stage.report);
    // Without any active modifier the triangles of the own shape stay as they are.
    if (mesh != cache.base) mesh->ToTriangles(vertices, indices);
    component.modified = std::move(shape);
}
glm::vec3 Scene::Center(int i) const {
    const auto& d = objects[size_t(i)].data;
    const auto& c = components[size_t(i)];
    return d.position + Turn(d) * (c.ShapeCenter() * d.scale);
}

int Scene::JoinSelected() {
    if (active < 0 || mode != Transform::None || !IsMesh(components[size_t(active)].kind)) return 0;
    std::vector<int> parts;
    for (int i = 0; i < int(objects.size()); ++i) if (i != active && objects[size_t(i)].data.selected && IsMesh(components[size_t(i)].kind)) parts.push_back(i);
    if (parts.empty()) return 0;
    auto mesh = std::make_shared<EditMesh>(*Mesh(active));
    const auto inverse = glm::inverse(Model(objects[size_t(active)].data));
    // Modifiers of the parts would be lost, so their result is added.
    for (const int i : parts) mesh->Append(*ModifiedMesh(i), inverse * Model(objects[size_t(i)].data));
    mesh->SelectAll(false);
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    if (!mesh->ToTriangles(vertices, indices)) return 0;
    Checkpoint();
    EnsureIds();
    const auto uid = components[size_t(active)].uid;
    SetMesh(active, mesh);
    for (auto i = parts.rbegin(); i != parts.rend(); ++i) Remove(*i);
    active = IndexOf(uid);
    return int(parts.size());
}
int Scene::CenterOrigins() {
    if (active < 0 || mode != Transform::None) return 0;
    int count = 0;
    for (int i = 0; i < int(objects.size()); ++i) if (objects[size_t(i)].data.selected && IsMesh(components[size_t(i)].kind)) {
        auto mesh = std::make_shared<EditMesh>(*Mesh(i));
        glm::vec3 low, high;
        if (!mesh->Bounds(low, high)) continue;
        const auto center = (low + high) * .5f;
        if (glm::length(center) < 1e-6f) continue;
        if (!count++) Checkpoint();
        mesh->Transform(glm::translate(glm::mat4(1), -center));
        auto& d = objects[size_t(i)].data;
        d.position += Turn(d) * (center * d.scale);
        SetMesh(i, mesh);
    }
    return count;
}
int Scene::ApplyTransforms(bool position, bool rotation, bool scale) {
    if (active < 0 || mode != Transform::None) return 0;
    int count = 0;
    for (int i = 0; i < int(objects.size()); ++i) if (objects[size_t(i)].data.selected && IsMesh(components[size_t(i)].kind)) {
        auto applied = objects[size_t(i)].data;
        if (!position) applied.position = glm::vec3(0);
        if (!scale) applied.scale = glm::vec3(1);
        if (!rotation) applied.rotation = glm::vec3(0);
        if (applied.rotation == glm::vec3(0) && applied.scale == glm::vec3(1) && applied.position == glm::vec3(0)) continue;
        auto mesh = std::make_shared<EditMesh>(*Mesh(i));
        if (!count++) Checkpoint();
        auto& d = objects[size_t(i)].data;
        // The scale works before the turn. What is written into the mesh has to give the same picture with the rest.
        const auto whole = Model(d);
        if (position) d.position = glm::vec3(0);
        if (rotation) d.rotation = glm::vec3(0);
        if (scale) d.scale = glm::vec3(1);
        mesh->Transform(glm::inverse(Model(d)) * whole);
        SetMesh(i, mesh);
    }
    return count;
}
int Scene::MirrorSelected(int axis) {
    if (active < 0 || mode != Transform::None || axis < 0 || axis > 2) return 0;
    int count = 0;
    for (int i = 0; i < int(objects.size()); ++i) if (objects[size_t(i)].data.selected && IsMesh(components[size_t(i)].kind)) {
        auto mesh = std::make_shared<EditMesh>(*Mesh(i));
        mesh->SelectAll(false);
        if (!mesh->Mirror(axis)) continue;
        if (!count++) Checkpoint();
        SetMesh(i, mesh);
    }
    return count;
}
int Scene::ShadeSelected(bool smooth) {
    if (active < 0 || mode != Transform::None) return 0;
    int count = 0;
    for (int i = 0; i < int(objects.size()); ++i) if (objects[size_t(i)].data.selected && IsMesh(components[size_t(i)].kind)) {
        auto mesh = std::make_shared<EditMesh>(*Mesh(i));
        mesh->SelectAll(false);
        if (!mesh->SetSmooth(smooth)) continue;
        if (!count++) Checkpoint();
        SetMesh(i, mesh);
    }
    return count;
}
bool Scene::BeginArray(int copies, glm::vec2 mouse) {
    if (active < 0 || mode != Transform::None || copies < 1) return false;
    std::vector<int> ids;
    size_t lights = 0;
    for (int i = 0; i < int(objects.size()); ++i) {
        const bool light = components[size_t(i)].kind == Primitive::Light;
        if (objects[size_t(i)].data.selected) { ids.push_back(i); lights += light * size_t(copies); }
        lights += light;
    }
    if (objects.size() + ids.size() * size_t(copies) > MaxObjects || lights > 8) return false;
    Checkpoint();
    std::vector<float> steps(objects.size(), 0.f);
    for (int n = 1; n <= copies; ++n) for (const int i : ids) {
        objects[size_t(Copy(i))].data.selected = 1;
        steps.push_back(float(n));
    }
    geometryDirty = true;
    if (!Begin(Transform::Move, mouse)) return false;
    arrayCount = copies;
    arraySteps = std::move(steps);
    return true;
}
bool Scene::SetArrayCount(int copies, glm::vec2 mouse, float width, float height) {
    if (!ArrayCount() || copies < 1 || copies == arrayCount) return false;
    const auto begin = start;
    const auto number = typed;
    const int lock = axis, before = arrayCount;
    Finish(true);
    const bool done = BeginArray(copies, begin);
    if (!done && !BeginArray(before, begin)) return false;
    axis = lock;
    typed = number;
    Drag(mouse, width, height);
    return done;
}
int Scene::DropSelected() {
    if (active < 0 || mode != Transform::None) return 0;
    std::vector<glm::vec3> floor;       // triangles that can carry something
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& o = objects[i];
        if (o.data.selected || components[i].hidden || !IsMesh(components[i].kind)) continue;
        const auto model = Model(o.data);
        for (const auto index : o.indices) floor.push_back(glm::vec3(model * glm::vec4(o.vertices[index].pos, 1)));
    }
    int count = 0;
    for (size_t i = 0; i < objects.size(); ++i) {
        auto& d = objects[i].data;
        if (!d.selected || objects[i].vertices.empty()) continue;
        const auto model = Model(d);
        float bottom = FLT_MAX;
        glm::vec2 middle(0);
        for (const auto& v : objects[i].vertices) { const auto p = glm::vec3(model * glm::vec4(v.pos, 1)); bottom = std::min(bottom, p.y); middle += glm::vec2(p.x, p.z) / float(objects[i].vertices.size()); }
        float level = 0;
        bool found = false;
        for (size_t t = 0; t + 2 < floor.size(); t += 3) {
            // Height of the triangle at the middle of the object.
            const glm::vec2 a{floor[t].x, floor[t].z}, b = glm::vec2(floor[t + 1].x, floor[t + 1].z) - a, c = glm::vec2(floor[t + 2].x, floor[t + 2].z) - a, p = middle - a;
            const float det = b.x * c.y - b.y * c.x;
            if (std::abs(det) < 1e-12f) continue;
            const float u = (p.x * c.y - p.y * c.x) / det, v = (b.x * p.y - b.y * p.x) / det;
            if (u < 0 || v < 0 || u + v > 1) continue;
            const float height = floor[t].y + u * (floor[t + 1].y - floor[t].y) + v * (floor[t + 2].y - floor[t].y);
            if (height <= bottom + 1e-3f && (!found || height > level)) { level = height; found = true; }
        }
        if (std::abs(level - bottom) < 1e-5f) continue;
        if (!count++) Checkpoint();
        d.position.y += level - bottom;
        components[i].body.sleeping = false;
    }
    if (count) dataDirty = true;
    return count;
}
int Scene::SelectBox(glm::vec2 a, glm::vec2 b, float width, float height, bool extend, bool remove) {
    if (mode != Transform::None || width <= 0 || height <= 0) return 0;
    const auto low = glm::min(a, b), high = glm::max(a, b);
    const auto matrix = Projection(width / height) * View();
    int count = 0, last = -1;
    for (size_t i = 0; i < objects.size(); ++i) {
        auto& o = objects[i];
        if (!extend && !remove) o.data.selected = 0;
        if (components[i].hidden || components[i].locked || int(i) == preview) continue;
        const auto model = matrix * Model(o.data);
        const auto inside = [&](glm::vec3 p) {
            const auto v = model * glm::vec4(p, 1);
            if (v.w < 1e-4f) return false;
            const auto pixel = (glm::vec2(v) / v.w + 1.f) * glm::vec2(width, height) * .5f;
            return glm::all(glm::greaterThanEqual(pixel, low)) && glm::all(glm::lessThanEqual(pixel, high));
        };
        bool hit = inside(glm::vec3(0));
        if (IsMesh(components[i].kind)) for (size_t v = 0; v < o.vertices.size() && !hit; ++v) hit = inside(o.vertices[v].pos);
        if (!hit) continue;
        o.data.selected = !remove;
        last = int(i);
        ++count;
    }
    if (last >= 0 && !remove) active = last;
    if (active >= 0 && !objects[size_t(active)].data.selected) {
        active = -1;
        for (size_t i = 0; i < objects.size(); ++i) if (objects[i].data.selected) active = int(i);
    }
    dataDirty = true;
    return count;
}
}
