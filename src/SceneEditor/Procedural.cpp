#include "SceneEditor/Procedural.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/Landscape.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <unordered_map>
using namespace BPP;

namespace {
using E = FBehaviorField::EKind;
uint32_t Hash(uint32_t v) { v ^= v >> 16; v *= 0x7FEB352Du; v ^= v >> 15; v *= 0x846CA68Bu; return v ^ v >> 16; }
float Unit(uint32_t v) { return float(Hash(v) >> 8) / 16777216.f; }
FBehaviorField Number(const char* name, double usual, const char* help = "") { return {name, E::Number, FJson(usual), {}, help}; }
FBehaviorField Text(const char* name, const char* usual, const char* help = "") { return {name, E::Text, FJson(usual), {}, help}; }
FBehaviorField Toggle(const char* name, bool usual, const char* help = "") { return {name, E::Toggle, FJson(usual), {}, help}; }
FBehaviorField Asset(const char* name, const char* usual, const char* help = "") { return {name, E::Asset, FJson(usual), {}, help}; }
/** Smooth noise from 0 to 1. */
float Noise(float x, float z, uint32_t seed) {
    const float fx = std::floor(x), fz = std::floor(z), u = x - fx, v = z - fz;
    const auto corner = [&](int i, int k) { return Unit(uint32_t(int(fx) + i) * 0x9E3779B1u ^ Hash(uint32_t(int(fz) + k) * 0x85EBCA77u ^ seed)); };
    const auto fade = [](float t) { return t * t * (3 - 2 * t); };
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), fade(u)), glm::mix(corner(0, 1), corner(1, 1), fade(u)), fade(v));
}
/** Finds points near a place quickly. */
struct FNear {
    float cell;
    std::unordered_map<uint64_t, std::vector<glm::vec2>> cells;
    explicit FNear(float size) : cell(std::max(size, .01f)) {}
    static uint64_t Key(int x, int z) { return uint64_t(uint32_t(x)) << 32 | uint32_t(z); }
    void Add(glm::vec2 p) { cells[Key(int(std::floor(p.x / cell)), int(std::floor(p.y / cell)))].push_back(p); }
    /** Up to the size of a cell. */
    float Distance(glm::vec2 p) const {
        float best = 1e30f;
        const int x = int(std::floor(p.x / cell)), z = int(std::floor(p.y / cell));
        for (int k = z - 1; k <= z + 1; ++k) for (int i = x - 1; i <= x + 1; ++i) if (const auto found = cells.find(Key(i, k)); found != cells.end()) for (const auto& q : found->second) best = std::min(best, glm::length(p - q));
        return best;
    }
};
}
const std::vector<FProceduralType>& FProceduralGraph::Types() {
    static const std::vector<FProceduralType> types{
        {"Surface Points", "Points", "Spread over the ground without a pattern", {}, true, {Number("Density", 2, "Per 100 square units"), Number("Radius", 0, "Around the object. 0 takes the whole ground"), Number("Seed", 0, "Added to the seed of the object")}},
        {"Grid Points", "Points", "In rows, for example an orchard", {}, true, {Number("Distance", 4), Number("Disorder", 0, "0 is exact, 1 moves every point up to half of the distance"), Number("Radius", 0, "Around the object. 0 takes the whole ground"), Number("Seed", 0)}},
        {"Path Points", "Points", "Beside or along a path of the level", {}, true, {Text("Path", "Road", "Paths whose names begin with this"), Number("Distance", 6), Number("Beside", 3, "Units to the side, 0 is on the path"), Toggle("Both sides", true)}},
        {"Object Points", "Points", "At all objects with a tag", {}, true, {Text("Tag", "Spawn")}},
        {"Slope", "Choose", "Keeps points on ground that is neither too flat nor too steep", {"Points"}, true, {Number("From", 0, "In degrees"), Number("To", 30, "In degrees")}},
        {"Height", "Choose", "Keeps points between two heights", {"Points"}, true, {Number("From", -1000), Number("To", 1000)}},
        {"Layer", "Choose", "Keeps points where a layer of the landscape is strong", {"Points"}, true, {Number("Layer", 1, "1 to 4"), Number("From", .5, "Strength from 0 to 1")}},
        {"Patches", "Choose", "Keeps points inside of irregular patches", {"Points"}, true, {Number("Size", 25, "Of a patch"), Number("Part", .5, "Of the ground that is covered"), Number("Seed", 0)}},
        {"Chance", "Choose", "Keeps a part of the points", {"Points"}, true, {Number("Part", .5), Number("Seed", 0)}},
        {"Distance", "Choose", "Compares with other points: keeps those that are far enough from them or near enough to them", {"Points", "Others"}, true, {Number("From", 3), Number("To", 0, "0 has no limit")}},
        {"Path Distance", "Choose", "Keeps points away from a path, or near to it", {"Points"}, true, {Text("Path", "Road", "Paths whose names begin with this"), Number("From", 4), Number("To", 0, "0 has no limit")}},
        {"Keep Apart", "Choose", "Removes points that are too near to each other", {"Points"}, true, {Number("Distance", 2)}},
        {"Move", "Change", "Moves points, and puts them back on the ground", {"Points"}, true, {Number("X", 0), Number("Y", 0), Number("Z", 0), Number("Random", 0, "Up to so many units in every direction"), Toggle("On ground", true)}},
        {"Turn", "Change", "Direction of everything that is placed", {"Points"}, true, {Number("From", 0, "In degrees"), Number("To", 360, "In degrees")}},
        {"Size", "Change", "Scale of everything that is placed", {"Points"}, true, {Number("From", .8), Number("To", 1.25)}},
        {"Merge", "Change", "All points of both inputs", {"Points", "Others"}, true, {}},
        {"Place Plants", "Result", "Many equal things without collision: grass, trees, stones", {"Points"}, false, {Asset("Mesh", "*Tree", "*Grass, *Bush, *Tree and *Stone are parts of the engine"), Number("Lean", 4, "Random angle in degrees"), Number("Follow slope", 0, "1 stands at right angles to the ground"), Number("Wind", .012), Number("Visible up to", 0, "0 is always"), Toggle("Shadow", true), Number("Deep", .02)}},
        {"Place Objects", "Result", "Real objects with collision and scripts: prefabs, models or meshes", {"Points"}, false, {Asset("Asset", "", "Prefab, model or mesh"), Number("Most", 200, "A scene has room for 2048 objects"), Number("Deep", 0), Toggle("Solid", true, "Meshes get a collision that stands still")}},
        {"Paint Ground", "Result", "Paints a layer of the landscape around the points", {"Points"}, false, {Number("Layer", 2, "1 to 4"), Number("Radius", 2), Number("Strength", 1)}},
        {"Flatten Ground", "Result", "Level places, for example below houses", {"Points"}, false, {Number("Radius", 5), Number("Soft edge", .5)}},
        {"Make Hills", "Ground", "New heights for the landscape, before all points are made", {}, false, {Number("Height", 24), Number("Width", 160), Number("Roughness", .5), Number("Ridges", 0), Number("Terraces", 0), Number("Island", 0), Number("Rain", 0, "Drops of water that dig valleys"), Toggle("Paint", true, "Rock on steep places"), Number("Seed", 0)}}};
    return types;
}
const FProceduralType* FProceduralGraph::FindType(const std::string& name) { for (const auto& t : Types()) if (t.name == name) return &t; return nullptr; }
const FProceduralNode* FProceduralGraph::Find(uint32_t id) const { for (const auto& n : nodes) if (n.id == id) return &n; return nullptr; }
uint32_t FProceduralGraph::Add(const std::string& type, glm::vec2 place) {
    FProceduralNode node;
    for (const auto& n : nodes) node.id = std::max(node.id, n.id);
    ++node.id;
    node.type = type;
    node.place = place;
    if (const auto* known = FindType(type)) for (const auto& f : known->fields) node.values.Set(f.name, f.usual);
    nodes.push_back(std::move(node));
    return nodes.back().id;
}
void FProceduralGraph::Remove(uint32_t id) { nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const auto& n) { return n.id == id; }), nodes.end()); links.erase(std::remove_if(links.begin(), links.end(), [&](const auto& l) { return l.from == id || l.to == id; }), links.end()); }
std::string FProceduralGraph::Connect(uint32_t from, uint32_t to, int input) {
    const auto *a = Find(from), *b = Find(to);
    const auto *x = a ? FindType(a->type) : nullptr, *y = b ? FindType(b->type) : nullptr;
    if (!x || !y || !x->output || input < 0 || size_t(input) >= y->inputs.size()) return "These nodes cannot be connected";
    std::vector<uint32_t> waiting{from};
    for (size_t i = 0; i < waiting.size() && i < 10000; ++i) { if (waiting[i] == to) return "A node cannot need its own result"; for (const auto& l : links) if (l.to == waiting[i]) waiting.push_back(l.from); }
    links.erase(std::remove_if(links.begin(), links.end(), [&](const auto& l) { return l.to == to && l.input == input; }), links.end());
    links.push_back({from, to, input});
    return {};
}
std::vector<FBehaviorProblem> FProceduralGraph::Check() const {
    std::vector<FBehaviorProblem> problems;
    for (const auto& n : nodes) {
        const auto* type = FindType(n.type);
        if (!type) { problems.push_back({n.id, "There is no " + n.type + " in this version"}); continue; }
        for (size_t i = 0; i < type->inputs.size(); ++i) if (std::none_of(links.begin(), links.end(), [&](const auto& l) { return l.to == n.id && l.input == int(i); })) problems.push_back({n.id, n.type + ": connect " + type->inputs[i]});
        if (n.type == "Place Objects" && n.values["Asset"].AsString().empty()) problems.push_back({n.id, "Choose what is placed"});
    }
    if (std::none_of(nodes.begin(), nodes.end(), [](const auto& n) { const auto* t = FindType(n.type); return t && (t->category == "Result" || t->category == "Ground"); })) problems.push_back({0, "Nothing is placed. Add a node from Result"});
    return problems;
}
FProceduralResult FProceduralGraph::Run(const FProceduralWorld& world, uint32_t seed) const {
    FProceduralResult result;
    std::map<uint32_t, std::vector<FProceduralPoint>> done;
    std::map<uint32_t, int> state;
    const std::function<const std::vector<FProceduralPoint>&(uint32_t)> points = [&](uint32_t id) -> const std::vector<FProceduralPoint>& {
        auto& out = done[id];
        if (state[id]) return out;
        state[id] = 1;
        const auto* node = Find(id);
        if (!node) return out;
        const auto number = [&](const char* name) { const double v = node->values[name].AsNumber(); return std::isfinite(v) ? float(v) : 0.f; };
        const auto input = [&](int i) { for (const auto& l : links) if (l.to == id && l.input == i) return points(l.from); return std::vector<FProceduralPoint>(); };
        const uint32_t own = Hash(seed + uint32_t(number("Seed")) * 7919u + id * 104729u);
        const auto& type = node->type;
        const auto add = [&](float x, float z, uint32_t number, glm::vec3 way) {
            FProceduralPoint p;
            float h = 0;
            if (x < world.low.x || z < world.low.y || x > world.high.x || z > world.high.y || (world.ground && !world.ground(x, z, h, p.normal)) || out.size() >= 2000000) return;
            p.position = {x, h, z};
            p.seed = Hash(number ^ own);
            if (glm::length(way) > 0) p.turn = glm::degrees(std::atan2(way.x, way.z));
            out.push_back(p);
        };
        const auto keep = [&](const std::function<bool(const FProceduralPoint&)>& test) { for (const auto& p : input(0)) if (test(p)) out.push_back(p); };
        if (type == "Surface Points" || type == "Grid Points") {
            const bool grid = type == "Grid Points";
            const float radius = number("Radius"), step = grid ? std::max(number("Distance"), .1f) : 10 / std::sqrt(std::max(number("Density"), .0001f)), disorder = grid ? glm::clamp(number("Disorder"), 0.f, 1.f) : 1;
            const auto low = radius > 0 ? glm::max(world.low, glm::vec2(-radius)) : world.low, high = radius > 0 ? glm::min(world.high, glm::vec2(radius)) : world.high;
            for (int z = int(std::floor(low.y / step)); float(z) * step <= high.y; ++z) for (int x = int(std::floor(low.x / step)); float(x) * step <= high.x; ++x) {
                const auto cell = uint32_t(x) * 0x9E3779B1u ^ Hash(uint32_t(z) * 0x85EBCA77u ^ own);
                const float px = (float(x) + .5f + (Unit(cell) - .5f) * disorder) * step, pz = (float(z) + .5f + (Unit(cell + 1) - .5f) * disorder) * step;
                if (radius > 0 && px * px + pz * pz > radius * radius) continue;
                add(px, pz, cell, glm::vec3(0));
            }
        } else if (type == "Path Points") {
            std::vector<glm::vec3> ways;
            const auto places = world.path ? world.path(node->values["Path"].AsString(), std::max(number("Distance"), .1f), &ways) : std::vector<glm::vec3>();
            for (size_t i = 0; i < places.size(); ++i) for (int s = 0; s < (node->values["Both sides"].AsBool() && number("Beside") != 0 ? 2 : 1); ++s) { const auto side = glm::normalize(glm::vec3(-ways[i].z, 0, ways[i].x) + glm::vec3(1e-9f, 0, 0)) * number("Beside") * (s ? -1.f : 1.f); add(places[i].x + side.x, places[i].z + side.z, uint32_t(i * 2 + size_t(s)), ways[i]); }
        } else if (type == "Object Points") {
            uint32_t k = 0;
            if (world.objects) for (const auto& p : world.objects(node->values["Tag"].AsString())) { add(p.x, p.z, ++k, glm::vec3(0)); }
        } else if (type == "Slope") keep([&, from = number("From"), to = number("To")](const auto& p) { const float s = glm::degrees(std::acos(glm::clamp(p.normal.y, -1.f, 1.f))); return s >= from && s <= to; });
        else if (type == "Height") keep([&, from = number("From"), to = number("To")](const auto& p) { return p.position.y >= from && p.position.y <= to; });
        else if (type == "Layer") keep([&, layer = int(number("Layer")) - 1, from = number("From")](const auto& p) { return world.layer && world.layer(p.position.x, p.position.z, layer) >= from; });
        else if (type == "Patches") keep([&, size = std::max(number("Size"), .1f), part = number("Part")](const auto& p) { const float x = p.position.x / size, z = p.position.z / size; return Noise(x, z, own) * .7f + Noise(x * 2.7f + 5, z * 2.7f - 3, own) * .3f < .15f + part * .7f; });
        else if (type == "Chance") keep([&, part = number("Part")](const auto& p) { return Unit(p.seed ^ own) < part; });
        else if (type == "Distance") {
            const float from = std::max(number("From"), 0.f), to = number("To");
            FNear near_(std::max({from, to, .1f}));
            for (const auto& p : input(1)) near_.Add({p.position.x, p.position.z});
            keep([&](const auto& p) { const float d = near_.Distance({p.position.x, p.position.z}); return d >= from && (to <= 0 || d <= to); });
        } else if (type == "Path Distance") {
            const float from = std::max(number("From"), 0.f), to = number("To"), size = std::max({from, to, 1.f});
            FNear near_(size + .5f);
            if (world.path) for (const auto& p : world.path(node->values["Path"].AsString(), std::min(1.f, size * .25f), nullptr)) near_.Add({p.x, p.z});
            keep([&](const auto& p) { const float d = near_.Distance({p.position.x, p.position.z}); return d >= from && (to <= 0 || d <= to); });
        } else if (type == "Keep Apart") {
            const float apart = std::max(number("Distance"), .01f);
            FNear near_(apart);
            keep([&](const auto& p) { const glm::vec2 q(p.position.x, p.position.z); if (near_.Distance(q) < apart) return false; near_.Add(q); return true; });
        } else if (type == "Merge") { out = input(0); const auto more = input(1); out.insert(out.end(), more.begin(), more.end()); }
        else if (type == "Move" || type == "Turn" || type == "Size") {
            out = input(0);
            const float random = number("Random"), from = number("From"), to = number("To");
            for (auto& p : out) {
                if (type == "Turn") p.turn += glm::mix(from, to, Unit(p.seed ^ own));
                else if (type == "Size") p.scale *= glm::mix(from, to, Unit(p.seed ^ own));
                else {
                    p.position += glm::vec3(number("X") + (Unit(p.seed ^ own) * 2 - 1) * random, 0, number("Z") + (Unit(p.seed + 1 ^ own) * 2 - 1) * random);
                    float h;
                    if (node->values["On ground"].AsBool() && world.ground && world.ground(p.position.x, p.position.z, h, p.normal)) p.position.y = h;
                    p.position.y += number("Y");
                }
            }
        }
        result.points += out.size();
        return out;
    };
    for (const auto& n : nodes) {
        auto* list = n.type == "Place Plants" ? &result.plants : n.type == "Place Objects" ? &result.objects : n.type == "Paint Ground" || n.type == "Flatten Ground" ? &result.ground : nullptr;
        if (!list) continue;
        for (const auto& l : links) if (l.to == n.id) list->push_back({&n, points(l.from)});
    }
    return result;
}
FJson FProceduralGraph::ToJson() const {
    auto json = FJson::Object(), all = FJson::Array(), lines = FJson::Array();
    for (const auto& n : nodes) { auto item = FJson::Object(); item.Set("Id", double(n.id)); item.Set("Type", n.type); item.Set("Values", n.values); item.Set("X", double(n.place.x)); item.Set("Y", double(n.place.y)); all.Add(std::move(item)); }
    for (const auto& l : links) { auto item = FJson::Object(); item.Set("From", double(l.from)); item.Set("To", double(l.to)); item.Set("Input", l.input); lines.Add(std::move(item)); }
    json.Set("Version", 1);
    json.Set("Nodes", std::move(all));
    json.Set("Links", std::move(lines));
    return json;
}
FProceduralGraph FProceduralGraph::FromJson(const FJson& json) {
    FProceduralGraph g;
    const auto& all = json["Nodes"];
    for (size_t i = 0; i < std::min<size_t>(all.Size(), 2000); ++i) {
        FProceduralNode n;
        n.id = uint32_t(std::clamp(all[i]["Id"].AsNumber(), 0., 4e9));
        n.type = all[i]["Type"].AsString();
        if (!n.id || g.Find(n.id)) continue;
        if (all[i]["Values"].IsObject()) n.values = all[i]["Values"];
        if (const auto* type = FindType(n.type)) for (const auto& f : type->fields) if (!n.values.Has(f.name)) n.values.Set(f.name, f.usual);
        n.place = {float(all[i]["X"].AsNumber()), float(all[i]["Y"].AsNumber())};
        g.nodes.push_back(std::move(n));
    }
    for (size_t i = 0; i < std::min<size_t>(json["Links"].Size(), 8000); ++i) { const auto& l = json["Links"][i]; g.Connect(uint32_t(std::clamp(l["From"].AsNumber(), 0., 4e9)), uint32_t(std::clamp(l["To"].AsNumber(), 0., 4e9)), int(l["Input"].AsNumber())); }
    return g;
}
FProceduralGraph FProceduralGraph::Create() {
    FProceduralGraph g;
    const auto set = [&](uint32_t id, std::initializer_list<std::pair<const char*, FJson>> values) { for (const auto& [name, v] : values) g.Find(id)->values.Set(name, v); return id; };
    const auto trees = set(g.Add("Surface Points", {0, 0}), {{"Density", 3.}}), patches = g.Add("Patches", {240, 0}), slope = g.Add("Slope", {480, 0}), road = g.Add("Path Distance", {720, 0}), size = g.Add("Size", {960, 0}), place = g.Add("Place Plants", {1200, 0});
    g.Connect(trees, patches); g.Connect(patches, slope); g.Connect(slope, road); g.Connect(road, size); g.Connect(size, place);
    const auto grass = set(g.Add("Surface Points", {0, 260}), {{"Density", 150.}}), flat = set(g.Add("Slope", {480, 260}), {{"To", 38.}}), free = set(g.Add("Path Distance", {720, 260}), {{"From", 2.3}}), low = set(g.Add("Place Plants", {1200, 260}), {{"Mesh", "*Grass"}, {"Wind", .1}, {"Visible up to", 60.}, {"Shadow", false}});
    g.Connect(grass, flat); g.Connect(flat, free); g.Connect(free, low);
    return g;
}
bool FProceduralGraph::Save(const std::string& asset, const FProceduralGraph& graph) {
    FPackageWriter package;
    std::vector<std::string> uses;
    for (const auto& n : graph.nodes) for (const char* f : {"Mesh", "Asset"}) if (const auto& other = n.values[f].AsString(); !other.empty() && other[0] != '*') uses.push_back(other);
    AddJson(package, EAssetType::Procedural, std::filesystem::u8path(asset).filename().u8string(), "Procedural", graph.ToJson(), uses);
    return FAssets::Get().Save(FProject::Get().Content(asset) + AssetExtension, package);
}
bool FProceduralGraph::Load(const std::string& asset, FProceduralGraph& graph) {
    std::string type;
    FJson json;
    if (!FAssets::Get().Json(asset, EAssetType::Procedural, type, json)) return false;
    graph = FromJson(json);
    return true;
}

// ---- In a scene ------------------------------------------------------------
namespace BPP::SceneEditor {
static std::string MadeBy(uint32_t mark) { return "Procedural " + std::to_string(mark); }
void Scene::ClearProcedural(int i) {
    if (i < 0 || size_t(i) >= components.size()) return;
    EnsureIds();
    const auto tag = MadeBy(components[size_t(i)].proceduralMark);
    if (const auto& plants = components[size_t(i)].foliage) { bool any = false; for (const auto& t : plants->Types) any |= !t.Maker.empty(); if (any) { auto& all = EditFoliage(i); for (int k = int(all.Types.size()); k--;) if (!all.Types[size_t(k)].Maker.empty()) all.RemoveType(k); } }
    for (int k = int(components.size()); k--;) if (std::find(components[size_t(k)].tags.begin(), components[size_t(k)].tags.end(), tag) != components[size_t(k)].tags.end()) Remove(k);
}
std::string Scene::RunProcedural(int i) {
    if (i < 0 || size_t(i) >= components.size()) return "There is no object";
    FProceduralGraph graph;
    if (components[size_t(i)].procedural.empty() || !FProceduralGraph::Load(components[size_t(i)].procedural, graph)) return "Choose a procedural graph";
    return RunProcedural(i, graph);
}
std::string Scene::RunProcedural(int i, const FProceduralGraph& graph) {
    if (i < 0 || size_t(i) >= components.size()) return "There is no object";
    if (const auto problems = graph.Check(); !problems.empty()) return problems[0].text;
    ClearProcedural(i);
    EnsureIds();
    const auto uid = components[size_t(i)].uid;
    i = IndexOf(uid);
    if (!components[size_t(i)].proceduralMark) { uint32_t mark = 1; for (const auto& c : components) mark = std::max(mark, c.proceduralMark + 1); components[size_t(i)].proceduralMark = mark; }
    const auto mark = components[size_t(i)].proceduralMark;
    const auto seed = components[size_t(i)].proceduralSeed;
    // ---- Ground first
    for (const auto& n : graph.nodes) if (n.type == "Make Hills" && components[size_t(i)].landscape) {
        const auto number = [&](const char* name) { return float(n.values[name].AsNumber()); };
        auto& land = EditLandscape(i);
        FLandscapeNoise noise;
        noise.Seed = seed + uint32_t(number("Seed"));
        noise.Height = number("Height"); noise.Size = number("Width"); noise.Roughness = number("Roughness"); noise.Ridges = number("Ridges"); noise.Terraces = number("Terraces"); noise.Island = number("Island");
        const auto area = land.Generate(noise);
        if (number("Rain") > 0) { FLandscapeErosion e; e.Drops = int(std::min(number("Rain"), 5e6f)); e.Seed = noise.Seed; land.Erode(e); }
        if (n.values["Paint"].AsBool()) land.AutoPaint({});
        LandscapeChanged(i, area);
    }
    const auto origin = objects[size_t(i)].data.position;
    FProceduralWorld w;
    FFoliageType any;
    const auto ground = GroundOf(i);
    if (const auto land = components[size_t(i)].landscape) {
        w.high = glm::vec2(land->Size() * .5f);
        w.low = -w.high;
        w.layer = [land](float x, float z, int layer) { return land->LayerAt(x, z, layer); };
    } else w.layer = [](float, float, int) { return 1.f; };
    w.ground = [&](float x, float z, float& h, glm::vec3& n) { return ground(x, z, h, n, any); };
    w.objects = [&](const std::string& tag) { std::vector<glm::vec3> all; for (size_t k = 0; k < components.size(); ++k) if (std::find(components[k].tags.begin(), components[k].tags.end(), tag) != components[k].tags.end()) all.push_back(objects[k].data.position - origin); return all; };
    w.path = [&](const std::string& name, float spacing, std::vector<glm::vec3>* turns) {
        std::vector<glm::vec3> all;
        for (size_t k = 0; k < components.size(); ++k) if (components[k].path && !names[k].rfind(name, 0)) {
            const auto& path = *components[k].path;
            const auto shift = objects[k].data.position - origin;
            const float length = path.Length();
            for (float d = spacing * .5f; d < length && all.size() < 200000; d += spacing) { glm::vec3 p, way(0, 0, 1); if (!path.At(d, p, way)) break; all.push_back(p + shift); if (turns) turns->push_back(way); }
        }
        return all;
    };
    auto result = graph.Run(w, seed);
    // ---- The ground below things
    if (components[size_t(i)].landscape && !result.ground.empty()) {
        for (const auto& g : result.ground) for (const auto& p : g.points) {
            FLandscapeBrush brush;
            brush.Radius = float(g.node->values["Radius"].AsNumber());
            const bool paint = g.node->type == "Paint Ground";
            brush.Tool = paint ? FLandscapeBrush::ETool::Paint : FLandscapeBrush::ETool::Flatten;
            brush.Layer = int(g.node->values["Layer"].AsNumber()) - 1;
            brush.Strength = paint ? float(g.node->values["Strength"].AsNumber()) : 4;
            brush.Falloff = paint ? .4f : float(g.node->values["Soft edge"].AsNumber());
            brush.Target = p.position.y;
            const auto area = EditLandscape(i).Apply(brush, {p.position.x, p.position.z}, 1);
            if (!paint) LandscapeChanged(i, area);
        }
    }
    // ---- Plants
    std::string problem;
    for (const auto& g : result.plants) {
        auto& plants = EditFoliage(i);
        FFoliageType type;
        const auto number = [&](const char* name) { return float(g.node->values[name].AsNumber()); };
        type.Mesh = g.node->values["Mesh"].AsString();
        type.Tilt = number("Lean"); type.Align = number("Follow slope"); type.Wind = number("Wind"); type.Distance = number("Visible up to"); type.bShadow = g.node->values["Shadow"].AsBool(); type.Sink = number("Deep");
        type.Maker = "Node " + std::to_string(g.node->id);
        plants.Types.push_back(type);
        std::vector<FInstance> made;
        made.reserve(g.points.size());
        for (const auto& p : g.points) {
            FInstance one;
            one.scale = p.scale;
            one.position = p.position - p.normal * type.Sink * p.scale;
            auto turn = glm::angleAxis(glm::radians(p.turn ? p.turn : Unit(p.seed) * 360), glm::vec3(0, 1, 0));
            if (type.Tilt > 0) { const float a = Unit(p.seed + 1) * 6.2831853f; turn = glm::angleAxis(glm::radians(type.Tilt) * Unit(p.seed + 2), glm::vec3(std::cos(a), 0, std::sin(a))) * turn; }
            if (type.Align > 0) { const auto up = glm::normalize(glm::mix(glm::vec3(0, 1, 0), p.normal, type.Align)), axis = glm::cross(glm::vec3(0, 1, 0), up); if (const float s = glm::length(axis); s > 1e-5f) turn = glm::angleAxis(std::atan2(s, up.y), axis / s) * turn; }
            one.SetTurn(turn);
            one.random = Unit(p.seed + 3);
            made.push_back(one);
        }
        plants.AddMany(int(plants.Types.size()) - 1, made);
    }
    // ---- Objects
    for (const auto& g : result.objects) {
        const auto asset = g.node->values["Asset"].AsString();
        const auto type = FAssets::TypeOf(FAssets::Get().Find(asset));
        const size_t most = size_t(std::max(0., g.node->values["Most"].AsNumber()));
        size_t count = 0;
        for (const auto& p : g.points) {
            if (count >= most) break;
            const auto place = origin + p.position - glm::vec3(0, float(g.node->values["Deep"].AsNumber()) * p.scale, 0);
            const glm::vec3 turn(0, p.turn ? p.turn : Unit(p.seed) * 360, 0);
            const auto parts = type == EAssetType::Prefab ? AddPrefab(asset, place, turn, glm::vec3(p.scale)) : AddModel(asset, place, turn, glm::vec3(p.scale));
            if (parts.empty()) { problem = "There is no room for more objects, or " + asset + " does not exist"; break; }
            for (const int k : parts) { components[size_t(k)].tags.push_back(MadeBy(mark)); components[size_t(k)].folder = names[size_t(IndexOf(uid))] + " (made)"; if (type != EAssetType::Prefab && g.node->values["Solid"].AsBool()) AddBody(k, EBodyKind::Static); }
            ++count;
        }
    }
    dataDirty = true;
    return problem;
}
}
