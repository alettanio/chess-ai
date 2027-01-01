#define GLM_FORCE_RADIANS
#include "SceneEditor/Navigation.hpp"
#include "SceneEditor/Landscape.hpp"
#include "Core/Core.h"
#include "Core/Systems/Parallel.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>

// ---- Areas -----------------------------------------------------------------
FNavigationConfig& FNavigationConfig::Get() { static FNavigationConfig config = [] { FNavigationConfig c; c.Reset(); return c; }(); return config; }
void FNavigationConfig::Reset() {
    Areas = {{"Blocked", 1, {.8f, .1f, .1f}}, {"Ground", 1, {.15f, .55f, .95f}}, {"Mud", 4, {.6f, .4f, .15f}}, {"Water", 8, {.1f, .8f, .8f}}, {"Road", .6f, {.75f, .75f, .8f}}, {"Danger", 15, {.95f, .35f, .1f}}, {"Jump", 2, {.95f, .85f, .2f}}};
    Agent = {};
}
uint8_t FNavigationConfig::Find(const std::string& name) const { for (size_t i = 0; i < Areas.size(); ++i) if (Areas[i].Name == name) return uint8_t(i); return NavGround; }
FNavFilter FNavigationConfig::Filter() const { FNavFilter filter; for (size_t i = 1; i < Areas.size() && i < NavAreas; ++i) filter.cost[i] = std::max(Areas[i].Cost, .01f); return filter; }
bool FNavigationConfig::Load(const std::string& file) {
    Reset();
    FJson json;
    if (!FJson::Load(file, json) || !json.IsObject()) return false;
    const auto& agent = json["Agent"];
    for (const auto& [name, value] : {std::pair<const char*, float*>{"Radius", &Agent.Radius}, {"Height", &Agent.Height}, {"Step", &Agent.MaxStep}, {"Slope", &Agent.MaxSlope}, {"Cell", &Agent.CellSize}}) if (const double n = agent[name].AsNumber(-1); std::isfinite(n) && n >= 0) *value = float(n);
    Agent.CellSize = std::clamp(Agent.CellSize, .05f, 5.f);
    if (json["Areas"].Size() >= 2) {
        Areas.clear();
        for (const auto& [unused, item] : json["Areas"].Items()) if (Areas.size() < NavAreas && !item["Name"].AsString().empty()) { FNavAreaType area{item["Name"].AsString(), float(std::clamp(item["Cost"].AsNumber(1), .01, 1000.)), {}}; for (int i = 0; i < 3; ++i) area.Color[i] = float(item["Color"][size_t(i)].AsNumber(.5)); Areas.push_back(std::move(area)); }
    }
    return true;
}
bool FNavigationConfig::Save(const std::string& file) const {
    auto json = FJson::Object(), agent = FJson::Object(), areas = FJson::Array();
    for (const auto& [name, value] : {std::pair<const char*, float>{"Radius", Agent.Radius}, {"Height", Agent.Height}, {"Step", Agent.MaxStep}, {"Slope", Agent.MaxSlope}, {"Cell", Agent.CellSize}}) agent.Set(name, double(value));
    for (const auto& area : Areas) { auto item = FJson::Object(), color = FJson::Array(); item.Set("Name", area.Name); item.Set("Cost", double(area.Cost)); for (int i = 0; i < 3; ++i) color.Add(double(area.Color[i])); item.Set("Color", std::move(color)); areas.Add(std::move(item)); }
    json.Set("Agent", std::move(agent));
    json.Set("Areas", std::move(areas));
    return json.Save(file);
}

namespace BPP::SceneEditor {
FJson NavRoleToJson(const FNavRole& r) {
    auto json = FJson::Object();
    const FNavRole usual;
    if (r == usual) return json;
    json.Set("Role", int(r.role));
    if (!r.area.empty()) json.Set("Area", r.area);
    if (r.role == ENavRole::Link) { auto to = FJson::Array(); for (int i = 0; i < 3; ++i) to.Add(double(r.to[i])); json.Set("To", std::move(to)); json.Set("Width", double(r.width)); json.Set("Cost", double(r.cost)); json.Set("BothWays", r.bothWays); }
    return json;
}
void NavRoleFromJson(const FJson& json, FNavRole& r) {
    r = {};
    r.role = ENavRole(std::clamp(int(json["Role"].AsNumber()), 0, int(ENavRole::Link)));
    r.area = json["Area"].AsString();
    for (int i = 0; i < 3 && json["To"].Size() == 3; ++i) if (const double n = json["To"][size_t(i)].AsNumber(); std::isfinite(n)) r.to[i] = float(std::clamp(n, -1000., 1000.));
    r.width = float(std::clamp(json["Width"].AsNumber(1), .05, 100.));
    r.cost = float(std::clamp(json["Cost"].AsNumber(1), .01, 1000.));
    r.bothWays = json["BothWays"].AsBool(true);
}
namespace {
using FBox = std::pair<glm::vec3, glm::vec3>;
enum class EPart : uint8_t { Nothing, Surface, Volume, Bounds, Link };
EPart PartOf(const Component& c) {
    switch (c.navigation.role) {
        case ENavRole::Ignore: return EPart::Nothing;
        case ENavRole::Obstacle: return IsMesh(c.kind) ? EPart::Surface : EPart::Nothing;
        case ENavRole::Area: return EPart::Volume;
        case ENavRole::Bounds: return EPart::Bounds;
        case ENavRole::Link: return EPart::Link;
        default: break;
    }
    if (!IsMesh(c.kind) || c.owner) return EPart::Nothing;
    return c.body.motion == Physics::Motion::Static && !c.body.trigger ? EPart::Surface : EPart::Nothing;
}
uint64_t Mix(uint64_t hash, const void* data, size_t size) { const auto* p = static_cast<const uint8_t*>(data); for (size_t i = 0; i < size; ++i) hash = (hash ^ p[i]) * 1099511628211ull; return hash; }
glm::mat4 PlaceOf(const ObjectData& d) { return glm::scale(glm::translate(glm::mat4(1), d.position) * glm::mat4_cast(glm::quat(glm::radians(d.rotation))), d.scale); }
/** Triangles of one object, and the box around them. */
struct FObjectPart { uint64_t hash = 0; FBox box; std::vector<FNavTriangle> triangles; };
void TrianglesOf(const Object& o, const Component& c, uint32_t number, FObjectPart& part) {
    if (c.landscape) {
        // Cells of the mesh are about half a unit wide, so finer ground is not needed.
        const auto& land = *c.landscape;
        int step = 1;
        while (land.Spacing() * float(step) < .5f && step < 8) step *= 2;
        while (size_t(land.Corners() / step) * size_t(land.Corners() / step) > 1100000) step *= 2;
        part.box = {glm::vec3(1e9f), glm::vec3(-1e9f)};
        for (int z = 0; z + step < land.Corners(); z += step) for (int x = 0; x + step < land.Corners(); x += step) {
            const auto p = o.data.position + land.Place(x, z), q = o.data.position + land.Place(x + step, z), r = o.data.position + land.Place(x, z + step), s = o.data.position + land.Place(x + step, z + step);
            part.triangles.push_back({p, r, q, NavGround, 0});
            part.triangles.push_back({s, q, r, NavGround, 0});
            for (const auto& v : {p, q, r, s}) { part.box.first = glm::min(part.box.first, v); part.box.second = glm::max(part.box.second, v); }
        }
        return;
    }
    const auto place = PlaceOf(o.data);
    const bool turned = glm::determinant(glm::mat3(place)) < 0;
    const auto shape = c.shape != EBodyShape::Automatic ? c.shape : c.kind == Primitive::Sphere ? EBodyShape::Sphere : c.kind == Primitive::Capsule ? EBodyShape::Capsule : c.kind == Primitive::Plane ? EBodyShape::Mesh : EBodyShape::Box;
    const auto add = [&](glm::vec3 a, glm::vec3 b, glm::vec3 d, uint32_t solid) { part.triangles.push_back(turned ? FNavTriangle{a, d, b, NavGround, solid} : FNavTriangle{a, b, d, NavGround, solid}); };
    if (shape == EBodyShape::Box) {
        const auto center = c.ShapeCenter(), half = c.ShapeHalf();
        glm::vec3 p[8];
        for (int i = 0; i < 8; ++i) p[i] = glm::vec3(place * glm::vec4(center + half * glm::vec3(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1), 1));
        static const int faces[6][4]{{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
        for (const auto& f : faces) { add(p[f[0]], p[f[1]], p[f[2]], number); add(p[f[0]], p[f[2]], p[f[3]], number); }
    } else {
        // Round and convex shapes are filled, others are surfaces.
        const bool solid = shape != EBodyShape::Mesh && shape != EBodyShape::Terrain && shape != EBodyShape::Pieces;
        std::vector<glm::vec3> points(o.vertices.size());
        for (size_t i = 0; i < points.size(); ++i) points[i] = glm::vec3(place * glm::vec4(o.vertices[i].pos, 1));
        for (size_t i = 0; i + 2 < o.indices.size(); i += 3) add(points[o.indices[i]], points[o.indices[i + 1]], points[o.indices[i + 2]], solid ? number : 0);
    }
    // Planes may be seen from both sides, but people walk on the upper one.
    if (c.kind == Primitive::Plane && !part.triangles.empty()) { const auto& t = part.triangles[0]; if (glm::cross(t.b - t.a, t.c - t.a).y < 0) for (auto& triangle : part.triangles) std::swap(triangle.b, triangle.c); }
    part.box = {glm::vec3(1e9f), glm::vec3(-1e9f)};
    for (const auto& t : part.triangles) for (const auto& p : {t.a, t.b, t.c}) { part.box.first = glm::min(part.box.first, p); part.box.second = glm::max(part.box.second, p); }
}
FBox BoxOf(const ObjectData& d, const Component& c) {
    const auto place = PlaceOf(d);
    FBox box{glm::vec3(1e9f), glm::vec3(-1e9f)};
    for (int i = 0; i < 8; ++i) { const glm::vec3 p = place * glm::vec4(c.ShapeCenter() + c.ShapeHalf() * glm::vec3(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1), 1); box.first = glm::min(box.first, p); box.second = glm::max(box.second, p); }
    return box;
}
const std::function<void(int, const std::function<void(int)>&)> InParallel = [](int count, const std::function<void(int)>& work) { ParallelFor(count, [&](int i) { work(i); }, 1); };
}
namespace {
/** In a background task: other tasks take parts of the work, and the waiting one helps. */
const std::function<void(int, const std::function<void(int)>&)> InTasks = [](int count, const std::function<void(int)>& work) {
    const int parts = std::min(count, int(std::max(1u, std::thread::hardware_concurrency() / 2)));
    std::atomic<int> next{0};
    std::vector<FTask> tasks;
    for (int k = 0; k < parts; ++k) tasks.push_back(FTaskGraph::Run("Navigation tiles", [&] { for (int i = next++; i < count; i = next++) work(i); }));
    FTaskGraph::WaitAll(tasks);
};
}
struct Scene::FNavRun {
    std::shared_ptr<const FNavMesh> mesh = std::make_shared<FNavMesh>();
    std::unordered_map<uint32_t, std::shared_ptr<const FObjectPart>> parts;     ///< Of every object by its uid.
    FNavSettings settings;
    uint64_t volumes = 0;
    bool built = false;
    TTask<std::shared_ptr<const FNavMesh>> task;
    float wait = 0;
};
void Scene::NavigationInput(FNavInput& input) const {
    input = {};
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& c = components[i];
        const auto& d = objects[i].data;
        const auto part = PartOf(c);
        if (part == EPart::Surface) { FObjectPart own; TrianglesOf(objects[i], c, uint32_t(i + 1), own); input.triangles.insert(input.triangles.end(), own.triangles.begin(), own.triangles.end()); }
        else if (part == EPart::Bounds) input.bounds.push_back(BoxOf(d, c));
        else if (part == EPart::Volume) { const auto turn = glm::mat3_cast(glm::quat(glm::radians(d.rotation))); input.volumes.push_back({d.position + turn * (c.ShapeCenter() * d.scale), glm::abs(c.ShapeHalf() * d.scale), turn, FNavigationConfig::Get().Find(c.navigation.area)}); }
        else if (part == EPart::Link) input.links.push_back({c.uid, d.position, d.position + glm::quat(glm::radians(d.rotation)) * c.navigation.to, c.navigation.width, c.navigation.bothWays, c.navigation.cost, FNavigationConfig::Get().Find(c.navigation.area), names[i]});
    }
}
std::shared_ptr<const FNavMesh> Scene::Navigation() const { static const auto empty = std::make_shared<const FNavMesh>(); return navigation ? navigation->mesh : empty; }
bool Scene::NavigationBusy() const { return navigation && (navigation->task.IsValid() || !navigation->built); }
void Scene::ClearNavigation() { navigation.reset(); }
void Scene::UpdateNavigation(float seconds) {
    if (!navigation) navigation = std::make_shared<FNavRun>();
    auto& run = *navigation;
    if (run.task.IsValid()) {
        if (!run.task.IsReady()) return;
        try { run.mesh = run.task.Get(); } catch (const std::exception& e) { LOG_ERR(std::string("Navigation: ") + e.what()); }
        run.task = {};
    }
    if (run.built && (run.wait -= seconds) > 0) return;
    run.wait = .2f;
    EnsureIds();
    // ---- What has changed since the last time
    const auto& settings = FNavigationConfig::Get().Agent;
    const bool everything = !run.built || run.settings != settings;
    std::vector<FBox> changed;
    std::unordered_map<uint32_t, std::shared_ptr<const FObjectPart>> parts;
    FNavInput input;
    uint64_t volumes = 1469598103934665603ull;
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& c = components[i];
        const auto& o = objects[i];
        const auto part = PartOf(c);
        if (part == EPart::Nothing) continue;
        uint64_t hash = 1469598103934665603ull;
        for (const auto& v : {o.data.position, o.data.rotation, o.data.scale, c.ShapeCenter(), c.ShapeHalf()}) hash = Mix(hash, &v, sizeof v);
        if (part != EPart::Surface) {
            const auto text = NavRoleToJson(c.navigation).ToString(0);
            hash = Mix(hash, text.data(), text.size());
            volumes = Mix(volumes, &hash, sizeof hash);
            continue;
        }
        if (c.landscape) { const auto heights = c.landscape->HeightRevision(); hash = Mix(hash, &heights, sizeof heights); }
        const size_t sizes[]{o.vertices.size(), o.indices.size(), size_t(c.shape), size_t(reinterpret_cast<uintptr_t>(c.mesh.get())), size_t(reinterpret_cast<uintptr_t>(c.modified.get()))};
        hash = Mix(hash, sizes, sizeof sizes);
        const auto old = run.parts.find(c.uid);
        if (old != run.parts.end() && old->second->hash == hash) { parts[c.uid] = old->second; continue; }
        auto fresh = std::make_shared<FObjectPart>();
        fresh->hash = hash;
        TrianglesOf(o, c, c.uid ? c.uid : uint32_t(i + 1), *fresh);
        if (old != run.parts.end()) changed.push_back(old->second->box);
        if (!fresh->triangles.empty()) changed.push_back(fresh->box);
        parts[c.uid] = std::move(fresh);
    }
    for (const auto& [uid, part] : run.parts) if (!parts.count(uid)) changed.push_back(part->box);
    const bool newVolumes = volumes != run.volumes;
    if (!everything && !newVolumes && changed.empty()) return;
    NavigationInput(input);
    run.parts = std::move(parts);
    run.volumes = volumes;
    run.settings = settings;
    run.built = true;
    // Volumes may be anywhere, so they need the whole mesh again. That is rare in a game.
    run.task = FTaskGraph::Async<std::shared_ptr<const FNavMesh>>("Navigation mesh", [input = std::move(input), changed = std::move(changed), old = run.mesh, settings, whole = everything || newVolumes]() -> std::shared_ptr<const FNavMesh> {
        if (!whole) return std::make_shared<FNavMesh>(old->Update(input, changed, InTasks));
        auto fresh = std::make_shared<FNavMesh>();
        fresh->Build(settings, input, InTasks);
        return fresh;
    }, {}, ETaskPriority::Normal);
}
void Scene::BuildNavigation() {
    if (!navigation) navigation = std::make_shared<FNavRun>();
    if (navigation->task.IsValid()) { try { navigation->mesh = navigation->task.Get(); } catch (const std::exception&) {} navigation->task = {}; }
    EnsureIds();
    FNavInput input;
    NavigationInput(input);
    auto fresh = std::make_shared<FNavMesh>();
    fresh->Build(FNavigationConfig::Get().Agent, input, InParallel);
    // The next update compares with this state and builds nothing new.
    navigation->wait = 0;
    UpdateNavigation(0);
    if (navigation->task.IsValid()) { try { navigation->task.Get(); } catch (const std::exception&) {} navigation->task = {}; }
    navigation->mesh = std::move(fresh);
}
void Scene::NavigationShapes(std::vector<OverlayShape>& shapes) const {
    const auto mesh = Navigation();
    const auto& areas = FNavigationConfig::Get().Areas;
    const auto color = [](glm::vec3 c, float alpha) { const auto b = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 255 + .5f); }; return b(c.r) | b(c.g) << 8 | b(c.b) << 16 | b(alpha) << 24; };
    const glm::vec3 up(0, .04f, 0);
    mesh->Polygons([&](const glm::vec3 (&p)[4], uint8_t area) {
        const auto base = area < areas.size() ? areas[area].Color : glm::vec3(1, 0, 1);
        const auto fill = color(base, .32f), line = color(base, .5f);
        shapes.push_back({p[0] + up, fill, p[2] + up, fill, p[1] + up, 0});
        shapes.push_back({p[0] + up, fill, p[3] + up, fill, p[2] + up, 0});
        for (int i = 0; i < 4; ++i) shapes.push_back({p[i] + up, line, p[(i + 1) % 4] + up, line, p[i] + up, 1});
    });
    const auto border = color({.05f, .15f, .4f}, .9f);
    mesh->Borders([&](glm::vec3 a, glm::vec3 b) { shapes.push_back({a + up, border, b + up, border, a + up, 2}); });
    for (const auto& link : mesh->Links()) {
        const auto paint = color(link.area < areas.size() ? areas[link.area].Color : glm::vec3(1), .95f);
        // An arc, so links over the same place can be told apart from borders.
        glm::vec3 before = link.from;
        const float height = glm::length(link.to - link.from) * .25f;
        for (int i = 1; i <= 12; ++i) { const float t = float(i) / 12; const auto at = glm::mix(link.from, link.to, t) + glm::vec3(0, 4 * t * (1 - t) * height, 0); shapes.push_back({before + up, paint, at + up, paint, at, 2.5f}); before = at; }
        for (const auto& end : {link.from, link.to}) shapes.push_back({end + up, paint, end + up, paint, end, 9});
    }
}
}
