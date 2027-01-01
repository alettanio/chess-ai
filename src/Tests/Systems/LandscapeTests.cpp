// Landscapes: heights, brushes, levels of detail, collision, files and plants.
#include "Check.hpp"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "SceneEditor/Landscape.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/Navigation.hpp"
#include "SceneEditor/Procedural.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <filesystem>
#include <iostream>
#include <set>
#include <sstream>
using namespace BPP;
using namespace BPP::SceneEditor;
namespace fs = std::filesystem;
namespace {
using E = FLandscapeBrush::ETool;
bool Close(float a, float b, float limit) { return std::abs(a - b) <= limit; }
struct FFolder { fs::path start = fs::current_path(), own = fs::temp_directory_path() / ("bpp-landscape-test-" + std::to_string(GetCurrentProcessId())); FFolder() { fs::create_directories(own / "Engine/Content"); fs::current_path(own); } ~FFolder() { fs::current_path(start); std::error_code e; fs::remove_all(own, e); } };

void Brushes() {
    FLandscape land(2, 1);
    CHECK(land.Corners() == 129 && land.Size() == 128 && land.Height(64, 64) == 0 && land.Weights(3, 3) == glm::u8vec4(255, 0, 0, 0));
    const auto before = land;
    const auto revision = land.PartRevision(0, 0);
    for (int i = 0; i < 10; ++i) land.Apply({E::Raise, 10, 5, .6f}, {20, 30}, .1f);
    float h;
    glm::vec3 n;
    CHECK(land.HeightAt(20, 30, h, &n) && Close(h, 5, .01f) && land.HeightAt(40, 30, h) && h == 0 && !land.HeightAt(65, 0, h));
    CHECK(before.Height(84, 94) == 0 && before != land && land.PartRevision(1, 1) != before.PartRevision(1, 1) && before.PartRevision(0, 0) == revision);
    land.Apply({E::Flatten, 6, 100, .1f, 1, 2}, {20, 30}, 1);
    CHECK(land.HeightAt(20, 30, h) && Close(h, 2, .01f));
    const float rough = [&] { for (int z = 20; z < 40; ++z) for (int x = 20; x < 40; ++x) land.SetHeight(x, z, float((x + z) % 2)); return std::abs(land.Height(30, 30) - land.Height(31, 30)); }();
    for (int i = 0; i < 20; ++i) land.Apply({E::Smooth, 8, 2}, {-34, -34}, .1f);
    CHECK(rough == 1 && std::abs(land.Height(30, 30) - land.Height(31, 30)) < .1f);
    // Layers always have the sum 255, so nothing becomes dark.
    for (int i = 0; i < 50; ++i) land.Apply({E::Paint, 12, .7f, .8f, 1 + i % 3, 0, uint32_t(i)}, {float(i % 7) * 4, 0}, .1f);
    bool whole = true;
    for (int z = 0; z < land.Corners(); ++z) for (int x = 0; x < land.Corners(); ++x) { const auto w = land.Weights(x, z); whole &= w.x + w.y + w.z + w.w == 255; }
    CHECK(whole && land.LayerAt(0, 0, 0) < .05f);
    // A road under a line.
    land.Level({{-50, 3, 0}, {0, 3, 10}, {50, 6, 10}}, 6, 4, 1);
    CHECK(land.HeightAt(-50, 0, h) && Close(h, 3, .01f) && land.HeightAt(50, 10, h) && Close(h, 6, .1f) && land.LayerAt(0, 10, 1) > .99f);
    land.Resize(3);
    CHECK(land.Parts() == 3 && land.HeightAt(50, 10, h) && Close(h, 6, .1f));
}
void Hills() {
    FLandscape a(4, 2), b(4, 2);
    FLandscapeNoise noise;
    noise.Ridges = .6f;
    a.Generate(noise);
    b.Generate(noise);
    CHECK(a == b);
    float low, high;
    a.Limits(low, high);
    std::cout << "  hills from " << low << " to " << high << "\n";
    CHECK(high - low > 15 && high - low < 60);
    const auto sum = [](const FLandscape& l) { double s = 0; for (const float h : l.Heights()) s += h; return s; };
    const auto before = sum(a);
    auto old = a;
    const double ms = Milliseconds([&] { a.Erode({20000}); });
    double moved = 0;
    const auto x = a.Heights(), y = old.Heights();
    for (size_t i = 0; i < x.size(); ++i) moved += std::abs(x[i] - y[i]);
    std::cout << "  20000 drops: " << ms << " ms, earth moved " << moved << ", lost " << before - sum(a) << "\n";
    CHECK(moved > 100 && std::abs(before - sum(a)) < moved * .5 && !a.Erode({20000}, [](float) { return false; }).x0 == 0);
    a.AutoPaint({});
    int steep = 0, rock = 0;
    for (int z = 2; z < a.Corners() - 2; ++z) for (int i = 2; i < a.Corners() - 2; ++i) if (a.Normal(i, z).y < std::cos(glm::radians(43.f))) { ++steep; rock += a.Weights(i, z).z > 250; }
    CHECK(steep > 0 && rock == steep);
}
void Parts() {
    FLandscape land(2, 1);
    FLandscapeNoise noise;
    noise.Size = 60;
    land.Generate(noise);
    glm::vec3 middle, other;
    float radius;
    const auto mesh = MakeLandscapePart(land, 0, 0, middle, radius), right = MakeLandscapePart(land, 1, 0, other, radius);
    const auto& c = *mesh->cooked;
    CHECK(c.lodCount == 6 && c.lods[0].indexCount / 3 == 64 * 64 * 2 + 64 * 8 && c.lods[5].indexCount / 3 == 8 + 16 && middle.x == -32 && other.x == 32);
    for (uint32_t i = 1; i < c.lodCount; ++i) CHECK(c.lods[i].error > c.lods[i - 1].error);
    // All triangles look up, and every border hangs down.
    bool up = true, inside = true;
    for (uint32_t l = 0; l < c.lodCount; ++l) for (uint32_t i = 0; i < c.lods[l].indexCount; i += 3) {
        const auto* id = &c.indices[c.lods[l].firstIndex + i];
        if (id[0] < 65 * 65 && id[1] < 65 * 65 && id[2] < 65 * 65) up &= glm::cross(c.vertices[id[1]].pos - c.vertices[id[0]].pos, c.vertices[id[2]].pos - c.vertices[id[0]].pos).y > 0;
        for (int k = 0; k < 3; ++k) { const auto p = c.vertices[id[k]].pos; inside &= p.x >= c.low.x - 1e-3f && p.y >= c.low.y - 1e-3f && p.z >= c.low.z - 1e-3f && p.x <= c.high.x + 1e-3f && p.y <= c.high.y + 1e-3f && p.z <= c.high.z + 1e-3f; }
    }
    CHECK(up && inside);
    // Both parts have the same corners and normals where they meet.
    bool equal = true;
    for (int z = 0; z < 65; ++z) { const auto &a = c.vertices[size_t(z * 65 + 64)], &b = right->cooked->vertices[size_t(z * 65)]; equal &= glm::length(a.pos + middle - b.pos - other) < 1e-4f && a.Normal == b.Normal; }
    CHECK(equal);
}
void Rays() {
    FLandscape land(2, .5f);
    FLandscapeNoise noise;
    noise.Size = 20; noise.Height = 8;
    land.Generate(noise);
    int hits = 0, right = 0;
    for (int i = 0; i < 400; ++i) {
        const float a = float(i) * .37f, x = float(i % 20) * 2.5f - 24, z = float(i / 20) * 2.5f - 24;
        const glm::vec3 o(x, 20, z), d = glm::normalize(glm::vec3(std::cos(a), -.2f - float(i % 7) * .3f, std::sin(a)));
        float t;
        glm::vec3 n;
        if (!land.Ray(o, d, 500, t, n)) continue;
        ++hits;
        const auto p = o + d * t;
        float h;
        bool good = land.HeightAt(p.x, p.z, h) && Close(h, p.y, .01f) && n.y > 0;
        // Nothing is above the line before the hit.
        for (float s = 0; s < t - .05f && good; s += .1f) { const auto q = o + d * s; if (land.HeightAt(q.x, q.z, h)) good = q.y > h - .02f; }
        right += good;
    }
    CHECK(hits > 150 && right == hits);
    float t;
    glm::vec3 n;
    CHECK(land.Ray({3, 30, 4}, {0, -1, 0}, 100, t, n) && !land.Ray({100, 30, 4}, {0, -1, 0}, 100, t, n) && !land.Ray({3, 30, 4}, {0, 1, 0}, 100, t, n));
}
void Files() {
    FFolder folder;
    FLandscape land(2, 1);
    land.Generate({});
    land.AutoPaint({});
    land.Materials[1].Texture = "Mud";
    FAssets::Get().Refresh();
    for (const char* file : {"heights.png", "heights.r16"}) {
        CHECK(land.Export(file).empty());
        FLandscape other(2, 1);
        float low, high, most = 0;
        land.Limits(low, high);
        CHECK(other.Import(file, low, high).empty());
        const auto a = land.Heights(), b = other.Heights();
        for (size_t i = 0; i < a.size(); ++i) most = std::max(most, std::abs(a[i] - b[i]));
        CHECK(most < (high - low) / 60000);
    }
    CHECK(!land.Export("heights.jpg").empty() && !land.Import("nothing.png", 0, 1).empty());
    // In a level, with plants, undo and a copy.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.objects.clear(); scene.components.clear(); scene.names.clear();
    const int i = scene.AddLandscape(2, 1);
    scene.Checkpoint();
    auto& own = scene.EditLandscape(i);
    own = land;
    scene.LandscapeChanged(i, {0, 0, 128, 128});
    auto& plants = scene.EditFoliage(i);
    plants.Types = {{"*Grass"}, {"*Tree"}};
    plants.Types[1].Density = 1;
    const int grass = plants.Scatter(0, {-60, -60}, {60, 60}, scene.GroundOf(i), 1), trees = plants.Scatter(1, {-60, -60}, {60, 60}, scene.GroundOf(i), 1);
    std::cout << "  " << grass << " plants of grass and " << trees << " trees\n";
    CHECK(grass > 3000 && grass < 6000 && trees > 50 && trees < 160 && plants.Num() == size_t(grass + trees));
    CHECK(scene.Save("Hills"));
    const auto bytes = fs::file_size(FProject::Get().Content("Hills landscape.bppasset"));
    std::cout << "  file: " << bytes / 1024 << " KB\n";
    Scene read;
    CHECK(read.Load("Hills") && read.components.size() == 1 && read.components[0].landscape && read.components[0].foliage && read.components[0].foliage->Num() == plants.Num());
    float most = 0;
    for (int z = 0; z < 129; ++z) for (int x = 0; x < 129; ++x) most = std::max(most, std::abs(read.components[0].landscape->Height(x, z) - land.Height(x, z)));
    CHECK(most < .002f && read.components[0].landscape->Weights(50, 50) == land.Weights(50, 50) && read.components[0].landscape->Materials[1].Texture == "Mud");
    // Saved without a change, the file stays as it is.
    const auto time = fs::last_write_time(FProject::Get().Content("Hills landscape.bppasset"));
    CHECK(read.Save("Hills") && fs::last_write_time(FProject::Get().Content("Hills landscape.bppasset")) == time);
    CHECK(scene.Undo() && scene.components[0].landscape->Height(40, 40) == 0 && !scene.components[0].foliage && scene.Redo() && scene.components[0].landscape->Height(40, 40) == land.Height(40, 40) && scene.components[0].foliage);
    // Damaged files are refused.
    std::ofstream(FProject::Get().Content("Hills landscape.bppasset"), std::ios::binary) << "nonsense";
    FAssets::Get().Refresh();
    Scene broken;
    CHECK(broken.Load("Hills") && broken.components.size() == 1);
}
void Ground() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.objects.clear(); scene.components.clear(); scene.names.clear();
    const int land = scene.AddLandscape(1, 1);
    auto& own = scene.EditLandscape(land);
    FLandscapeNoise noise;
    noise.Size = 40; noise.Height = 5;
    scene.LandscapeChanged(land, own.Generate(noise));
    std::vector<int> balls;
    for (int i = 0; i < 9; ++i) { const int b = scene.Create(Primitive::Sphere); scene.objects[size_t(b)].data.position = {float(i % 3) * 12 - 12, 12, float(i / 3) * 12 - 12}; scene.AddBody(b, EBodyKind::Dynamic); balls.push_back(b); }
    scene.BeginPlay();
    for (int i = 0; i < 240; ++i) scene.Step(1.f / 120);
    int above = 0;
    for (const int b : balls) { const auto p = scene.objects[size_t(b)].data.position; float h; above += !scene.components[size_t(land)].landscape->HeightAt(p.x, p.z, h) || p.y > h + .3f; }
    CHECK(above == 9);
    RayHit hit;
    float h;
    CHECK(scene.Raycast({5, 50, 7}, {0, -1, 0}, 100, hit, balls[0]) && own.HeightAt(5, 7, h) && (hit.object != land || Close(hit.point.y, h, .01f)));
    scene.StopPlay();
    for (const int b : balls) { (void)b; scene.Remove(int(scene.objects.size()) - 1); }
    scene.BuildNavigation();
    CHECK(!scene.Navigation()->IsEmpty());
    const auto path = scene.Navigation()->FindPath({-25, 0, -25}, {25, 0, 25}, {}, {2, 12, 2});
    CHECK(path.complete);
}
void Shown() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.objects.clear(); scene.components.clear(); scene.names.clear();
    const int i = scene.AddLandscape(4, 1);
    std::vector<Object> extras;
    using X = Scene::EExtras;
    CHECK(scene.UpdateExtras(extras, true) == X::Meshes && extras.size() == 16 && scene.UpdateExtras(extras, true) == X::Same);
    std::vector<const FSharedMesh*> before;
    for (const auto& o : extras) before.push_back(o.shared.get());
    scene.Checkpoint();
    scene.LandscapeChanged(i, scene.EditLandscape(i).Apply({E::Raise, 5, 10}, {-120, -120}, .1f));
    CHECK(scene.UpdateExtras(extras, true) == X::Meshes);
    size_t same = 0;
    for (size_t k = 0; k < extras.size(); ++k) same += extras[k].shared.get() == before[k];
    CHECK(same == 12);              // the part itself and its three neighbors look at the changed block
    scene.EditLandscape(i).Apply({E::Paint, 5, 10, .5f, 2}, {0, 0}, .1f);
    CHECK(scene.UpdateExtras(extras, true) == X::Values);
    auto& plants = scene.EditFoliage(i);
    plants.Types = {{"*Tree"}};
    plants.Types[0].Distance = 80;
    plants.Scatter(0, {-20, -20}, {20, 20}, scene.GroundOf(i), 3);
    CHECK(scene.UpdateExtras(extras, true) == X::Meshes && extras.size() > 16);
    size_t drawn = 0;
    bool boxed = true;
    for (size_t k = 16; k < extras.size(); ++k) { const auto& o = extras[k]; drawn += o.instances->instances.size(); for (const auto& p : o.instances->instances) boxed &= p.position.x >= o.instances->low.x && p.position.y >= o.instances->low.y && p.position.z <= o.instances->high.z; }
    CHECK(drawn == plants.Num() * 2 && boxed);      // trunk and leaves
    // Plants follow the ground.
    scene.LandscapeChanged(i, scene.EditLandscape(i).Apply({E::Raise, 30, 50, .1f}, {0, 0}, .1f));
    float lowest = 1e9f;
    for (const auto& [key, group] : scene.components[0].foliage->Cells()) for (const auto& p : group->instances) if (glm::length(glm::vec2(p.position.x, p.position.z)) < 20) lowest = std::min(lowest, p.position.y);
    CHECK(lowest > 4);
    const auto count = scene.EditFoliage(i).Num();
    const int gone = scene.EditFoliage(i).Erase(-1, {0, 0}, 8, 1, 1);
    CHECK(gone > 0 && scene.EditFoliage(i).Num() == count - size_t(gone));
    int painted = 0;
    for (int k = 0; k < 40; ++k) painted += scene.EditFoliage(i).Paint(0, {0, 0}, 8, .3f, scene.GroundOf(i), uint32_t(k));
    const float most = 3.14159f * 64 * scene.components[0].foliage->Types[0].Density / 100;
    std::cout << "  painted " << painted << " of " << most << "\n";
    CHECK(float(painted) > most * .8f && float(painted) < most * 1.1f);
}
void Paths() {
    FPath path;
    path.Points = {{0, 0, 0}, {10, 0, 0}, {20, 0, 0}};
    path.bOnGround = false;
    glm::vec3 p, d;
    CHECK(Close(path.Length(), 20, .01f) && path.At(5, p, d) && glm::length(p - glm::vec3(5, 0, 0)) < .05f && d.x > .999f);
    float away;
    CHECK(Close(path.Nearest({7, 5, 3}, away), 7, .1f) && Close(away, 3, .01f) && path.Places(4).size() == 6);
    CHECK(FPath::FromJson(path.ToJson()) == path);
    path.Points = {{0, 0, 0}, {20, 0, 5}, {30, 4, 25}, {10, 2, 40}};
    // Every mesh is closed towards the outside: its triangles agree with their normals.
    for (int k = 1; k < 7; ++k) for (const bool closed : {false, true}) {
        path.Kind = FPath::EKind(k);
        path.bClosed = closed;
        path.Width = k == 6 ? .5f : 2;
        path.Height = k == 1 ? .1f : 1.5f;
        std::vector<Vertex> v;
        std::vector<uint32_t> in;
        path.Build({}, v, in);
        size_t right = 0, all = 0;
        for (size_t i = 0; i + 2 < in.size(); i += 3) {
            const auto n = glm::cross(v[in[i + 1]].pos - v[in[i]].pos, v[in[i + 2]].pos - v[in[i]].pos);
            if (glm::length(n) < 1e-9f) continue;
            ++all;
            right += glm::dot(n, UnpackNormal(v[in[i]].Normal)) > 0;
        }
        if (!all || right < all * 98 / 100) std::cout << "  kind " << k << ": " << right << " of " << all << "\n";
        CHECK(all > 20 && right >= all * 98 / 100);
    }
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.objects.clear(); scene.components.clear(); scene.names.clear();
    const int land = scene.AddLandscape(2, 1);
    FLandscapeNoise noise;
    noise.Size = 50; noise.Height = 12;
    scene.LandscapeChanged(land, scene.EditLandscape(land).Generate(noise));
    const int road = scene.AddPath({{-50, 0, -20}, {0, 0, 10}, {50, 0, -10}});
    scene.LevelGround(road, 4, 1);
    // Nowhere does the ground come through the road.
    int below = 0, points = 0;
    const auto& o = scene.objects[size_t(road)];
    for (const auto& v : o.vertices) if (UnpackNormal(v.Normal).y > .9f) { float h; if (scene.GroundBelow(v.pos, h)) { ++points; below += h > v.pos.y + .02f; } }
    std::cout << "  road: " << points << " points, " << below << " below the ground\n";
    CHECK(points > 100 && below < points / 50 && scene.components[size_t(land)].landscape->LayerAt(0, 10, 1) > .9f);
}
void Graphs() {
    FFolder folder;
    FAssets::Get().Refresh();
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.objects.clear(); scene.components.clear(); scene.names.clear();
    const int house = scene.Create(Primitive::Cube, "House");
    CHECK(scene.SavePrefab("Hut", {house}).empty());
    scene.objects.clear(); scene.components.clear(); scene.names.clear();
    const int land = scene.AddLandscape(2, 1);
    scene.AddPath({{-60, 0, 0}, {60, 0, 0}});
    auto g = FProceduralGraph::Create();
    CHECK(g.Check().empty() && FProceduralGraph::FromJson(g.ToJson()).ToJson().ToString(0) == g.ToJson().ToString(0));
    const auto hills = g.Add("Make Hills");
    g.Find(hills)->values.Set("Width", 70.);
    const auto beside = g.Add("Path Points"), huts = g.Add("Place Objects"), flat = g.Add("Flatten Ground");
    g.Find(beside)->values.Set("Distance", 20.);
    g.Find(beside)->values.Set("Beside", 8.);
    g.Find(huts)->values.Set("Asset", "Hut");
    CHECK(g.Connect(beside, huts).empty() && g.Connect(beside, flat).empty() && !g.Connect(huts, beside).empty() && g.Check().empty());
    const auto text = scene.RunProcedural(land, g);
    const auto count = scene.objects.size();
    const auto plants = scene.components[size_t(land)].foliage->Num();
    std::cout << "  graph: " << plants << " plants, " << count - 2 << " huts " << text << "\n";
    CHECK(text.empty() && count == 2 + 12 && plants > 2000);
    // Nothing grows on the road.
    bool free = true;
    for (const auto& [key, group] : scene.components[size_t(land)].foliage->Cells()) for (const auto& p : group->instances) free &= std::abs(p.position.z) > 2.2f || std::abs(p.position.x) > 59;
    CHECK(free);
    std::vector<glm::vec3> before;
    for (const auto& o : scene.objects) before.push_back(o.data.position);
    CHECK(scene.RunProcedural(land, g).empty() && scene.objects.size() == count && scene.components[size_t(land)].foliage->Num() == plants);
    bool same = true;
    for (size_t i = 0; i < before.size(); ++i) same &= glm::length(before[i] - scene.objects[i].data.position) < 1e-4f;
    CHECK(same);
    scene.components[size_t(land)].proceduralSeed = 5;
    CHECK(scene.RunProcedural(land, g).empty() && scene.components[size_t(land)].foliage->Num() != plants);
    CHECK(FProceduralGraph::Save("World", g));
    scene.components[size_t(land)].procedural = "World";
    CHECK(scene.Save("Level"));
    Scene read;
    CHECK(read.Load("Level") && read.components[0].procedural == "World" && read.components[0].proceduralSeed == 5 && read.components[1].path && !read.objects[1].vertices.empty() && read.RunProcedural(0).empty() && read.objects.size() == count);
    read.ClearProcedural(0);
    CHECK(read.objects.size() == 2 && read.components[0].foliage->Num() == 0);
    // A graph cannot go in a circle.
    FProceduralGraph ring;
    const auto a = ring.Add("Merge"), b = ring.Add("Merge");
    CHECK(ring.Connect(a, b).empty() && !ring.Connect(b, a).empty());
}
void Large() {
    FLandscape land(16, 1);
    FLandscapeNoise noise;
    const double generate = Milliseconds([&] { land.Generate(noise); });
    glm::vec3 m;
    float r;
    const double part = Milliseconds([&] { for (int i = 0; i < 16; ++i) MakeLandscapePart(land, i, i, m, r); }) / 16;
    const double brush = Milliseconds([&] { for (int i = 0; i < 20; ++i) land.Apply({E::Raise, 20, 5}, {float(i), 0}, .016f); }) / 20;
    FFoliage plants;
    plants.Types = {{"*Grass"}};
    plants.Types[0].SlopeMax = 90;
    const auto ground = [&](float x, float z, float& h, glm::vec3& n, const FFoliageType&) { return land.HeightAt(x, z, h, &n); };
    int count = 0;
    const double scatter = Milliseconds([&] { count = plants.Scatter(0, {-256, -256}, {256, 256}, ground, 1); });
    std::cout << "  1024 x 1024: hills " << generate << " ms, one part " << part << " ms, brush " << brush << " ms, " << count << " plants " << scatter << " ms\n";
    CHECK(generate < 3000 && part < 15 && brush < 5);
}
}
int main() { Brushes(); Hills(); Parts(); Rays(); Files(); Ground(); Shown(); Paths(); Graphs(); Large(); return Finish("Landscape"); }
