// Settings for levels of detail: averaged vertices, numbers and distances, smooth transitions, methods of a game, caches and files.
#include "Check.hpp"
#include "Shapes.hpp"
#include "SceneEditor/SceneFile.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Engine.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include <atomic>
#include <filesystem>
#include <iomanip>
#include <set>
using namespace BPP::Mesh;

namespace {
FShape Sphere(int rings, int segments) {
    FShape s;
    for (int y = 0; y <= rings; ++y) for (int x = 0; x <= segments; ++x) {
        const float a = pi * float(y) / float(rings), b = 2 * pi * float(x % segments) / float(segments);
        const glm::vec3 n{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)};
        s.vertices.push_back({n, Pack(n), PackHalf2x16Bits({float(x) / segments, float(y) / rings})});
    }
    for (int y = 0; y < rings; ++y) for (int x = 0; x < segments; ++x) {
        const int a = y * (segments + 1) + x, b = a + segments + 1;
        if (y) for (const int i : {a, a + 1, b}) s.indices.push_back(uint32_t(i));
        if (y + 1 < rings) for (const int i : {a + 1, b + 1, b}) s.indices.push_back(uint32_t(i));
    }
    return s;
}
/** Every triangle with its own corners and normal, as "Shade flat" stores them. */
FShape Flat(const FShape& source) {
    FShape s;
    for (size_t t = 0; t < source.indices.size(); t += 3) {
        const auto &a = source.vertices[source.indices[t]].pos, &b = source.vertices[source.indices[t + 1]].pos, &c = source.vertices[source.indices[t + 2]].pos;
        const auto n = glm::normalize(glm::cross(b - a, c - a));
        for (size_t k = 0; k < 3; ++k) { auto v = source.vertices[source.indices[t + k]]; v.Normal = Pack(n); s.indices.push_back(uint32_t(s.vertices.size())); s.vertices.push_back(v); }
    }
    return s;
}
FSimpleMesh LevelOf(const Cooked& mesh, uint32_t level) {
    const auto& lod = mesh.lods[level];
    const auto first = mesh.vertices.begin() + lod.vertexOffset;
    return {{first, first + mesh.NumVertices(level)}, {mesh.indices.begin() + lod.firstIndex, mesh.indices.begin() + lod.firstIndex + lod.indexCount}, lod.error, {}};
}
FLodSettings Averages() { FLodSettings s; s.method = ELodMethod::AveragePosition; return s; }

// ---- Averages --------------------------------------------------------------
void SmallGrid() {
    // Six by six vertices with a height for each of them. Inner columns are not evenly spaced, so areas differ.
    constexpr int N = 6;
    const float place[N]{0, 1, 1.5f, 3, 3.6f, 5};
    FShape grid;
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x)
        grid.vertices.push_back({{place[x], float((x * 7 + y * 5) % 4) * .05f, float(y)}, Pack(glm::normalize(glm::vec3(float(x - 2) * .1f, 1, float(y - 2) * .1f))), PackHalf2x16Bits({float(x) / 8, float(y) / 8})});
    for (int y = 0; y + 1 < N; ++y) for (int x = 0; x + 1 < N; ++x) { const int a = y * N + x, b = a + N; for (const int i : {a, b, a + 1, a + 1, b, b + 1}) grid.indices.push_back(uint32_t(i)); }
    std::vector<double> area(grid.vertices.size());
    for (size_t t = 0; t < grid.indices.size(); t += 3) {
        const auto p = [&](size_t k) { return glm::dvec3(grid.vertices[grid.indices[t + k]].pos); };
        for (size_t k = 0; k < 3; ++k) area[grid.indices[t + k]] += glm::length(glm::cross(p(1) - p(0), p(2) - p(0)));
    }
    for (const bool weighted : {false, true}) {
        FSeriesOptions options;
        options.method = ELodMethod::AveragePosition;
        options.areaWeighted = weighted;
        options.countVertices = options.parents = true;
        const auto series = SimplifySeries(grid.vertices, grid.indices, {26, 18, 12}, 10, options);
        CHECK(series.size() == 3 && series[0].vertices.size() <= 26 && series[1].vertices.size() <= 18 && series[2].vertices.size() <= 12);
        size_t largest = 0;
        for (const auto& level : series) {
            CHECK(level.parents.size() == grid.vertices.size());
            for (uint32_t v = 0; v < level.vertices.size(); ++v) {
                // Corners stay. The vertices of a side are averaged on their own, and only groups without any of them use all vertices.
                int best = 0;
                glm::dvec3 position(0), normal(0);
                glm::dvec2 uv(0);
                double sum = 0;
                size_t members = 0;
                for (int i = 0; i < N * N; ++i) {
                    if (level.parents[size_t(i)] != v) continue;
                    const int x = i % N, y = i / N, rank = int(x == 0 || x == N - 1) + int(y == 0 || y == N - 1);
                    if (rank < best) continue;
                    if (rank > best) { best = rank; position = normal = glm::dvec3(0); uv = glm::dvec2(0); sum = 0; members = 0; }
                    const auto& old = grid.vertices[size_t(i)];
                    const double w = weighted ? area[size_t(i)] : 1;
                    position += w * glm::dvec3(old.pos);
                    normal += w * glm::normalize(glm::dvec3(Normal(old)));
                    uv += w * glm::dvec2(Uv(old));
                    sum += w;
                    ++members;
                }
                CHECK(members > 0);
                if (!members) continue;
                largest = std::max(largest, best ? 0 : members);
                CHECK(glm::length(glm::dvec3(level.vertices[v].pos) - position / sum) < 1e-5);
                CHECK(glm::length(glm::normalize(glm::dvec3(Normal(level.vertices[v]))) - glm::normalize(normal)) < 3e-3);
                CHECK(glm::length(glm::dvec2(Uv(level.vertices[v])) - uv / sum) < 1e-3);
            }
        }
        // Groups of more than two show that averages of averages stay exact.
        CHECK(largest >= 3);
    }
}
void Compare(const char* name, const FShape& shape, bool closed) {
    const size_t triangles = shape.indices.size() / 3;
    for (const auto method : {ELodMethod::Collapse, ELodMethod::AveragePosition}) {
        FSeriesOptions options;
        options.method = method;
        std::vector<FSimpleMesh> series;
        const double ms = Milliseconds([&] { series = SimplifySeries(shape.vertices, shape.indices, Halves(triangles, 5), 1, options); });
        const bool average = method == ELodMethod::AveragePosition;
        std::cout << "  " << std::left << std::setw(12) << name << std::setw(9) << (average ? "average" : "collapse") << std::right << shape.vertices.size() << " vertices, " << std::setprecision(3) << ms << " ms:";
        size_t before = shape.vertices.size();
        for (const auto& level : series) {
            std::cout << "  " << level.vertices.size() << "/" << level.indices.size() / 3 << " (" << level.error << ")";
            if (!average) continue;
            CHECK(level.vertices.size() < before);
            before = level.vertices.size();
            int degenerate, turned;
            Triangles(level, degenerate, turned);
            CHECK(degenerate == 0 && turned == 0);
            const int open = OpenEdges(level);
            CHECK(closed ? open == 0 : open > 0);
            // Many more points than the engine uses find no larger distance.
            const float distance = std::max(SurfaceDistance(shape.vertices, shape.indices, level.vertices, level.indices, 400000), SurfaceDistance(level.vertices, level.indices, shape.vertices, shape.indices, 400000));
            CHECK(distance <= level.error * 1.02f + 1e-6f);
        }
        std::cout << "\n";
        if (average) CHECK(series.size() == 5 && series.back().indices.size() / 3 <= triangles / 32 + 1);
    }
}
void Quality() {
    Compare("sphere", Sphere(40, 60), true);
    Compare("torus", Torus(64, 128), true);
    Compare("hard cube", HardCube(16), true);
    Compare("hills", Hills(80), false);
    Compare("flat sphere", Flat(Sphere(40, 60)), true);
    Compare("largest", Torus(250, 258), true);
    // Corners and sides of a cube are no averages with their neighbours around the edge.
    FSeriesOptions options;
    options.method = ELodMethod::AveragePosition;
    const auto cube = HardCube(16);
    for (const auto& level : SimplifySeries(cube.vertices, cube.indices, Halves(cube.indices.size() / 3, 5), 1, options)) CHECK(level.error < 1e-3f);
}

// ---- Settings --------------------------------------------------------------
bool Same(const Cooked& a, const Cooked& b) {
    return a.lodCount == b.lodCount && a.smooth == b.smooth && a.indices == b.indices && a.vertices.size() == b.vertices.size() &&
           !std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(Vertex)) && !std::memcmp(a.lods.data(), b.lods.data(), sizeof a.lods);
}
void Numbers() {
    const auto shape = Sphere(40, 60);
    const auto usual = Cook(shape.vertices, shape.indices);
    FLodSettings s;
    s.distance = {5, 10};
    s.bias = 2;
    s.forcedLevel = 1;
    s.maxDrawDistance = 9;
    CHECK(!usual.smooth && Same(usual, Cook(shape.vertices, shape.indices, s)));
    s.method = ELodMethod::Collapse;
    CHECK(Same(usual, Cook(shape.vertices, shape.indices, s)));
    for (const auto method : {ELodMethod::Collapse, ELodMethod::AveragePosition}) {
        FLodSettings own;
        own.method = method;
        own.share = {.5, .25, .1};
        const auto mesh = Cook(shape.vertices, shape.indices, own);
        CHECK(mesh.lodCount == 4 && mesh.NumVertices(0) == LevelOf(usual, 0).vertices.size() && mesh.NumVertices(4) == 0);
        for (uint32_t i = 1; i < mesh.lodCount; ++i) {
            const float wanted = own.share[i - 1] * float(mesh.NumVertices(0));
            CHECK(float(mesh.NumVertices(i)) <= wanted + 1 && float(mesh.NumVertices(i)) > wanted * .85f);
            CHECK(mesh.NumTriangles(i) == mesh.lods[i].indexCount / 3 && mesh.lods[i].error >= mesh.lods[i - 1].error);
        }
        own.levels = 3;
        CHECK(Cook(shape.vertices, shape.indices, own).lodCount == 3);
        own.levels = 1;
        CHECK(Cook(shape.vertices, shape.indices, own).lodCount == 1);
        own.share = {};
        own.levels = 4;
        const auto few = Cook(shape.vertices, shape.indices, own);
        CHECK(few.lodCount == 4 && few.NumTriangles(3) < few.NumTriangles(0) / 7);
    }
    // Wrong values are corrected.
    FLodSettings wrong;
    wrong.levels = 99; wrong.forcedLevel = -7; wrong.bias = NAN; wrong.maxDrawDistance = -4; wrong.share = {.2f, .9f, -1};
    const auto right = CheckLodSettings(wrong);
    CHECK(right.levels == 8 && right.forcedLevel == -1 && right.bias == 0 && right.maxDrawDistance == 0 && right.share[1] == .2f && right.share[2] == 0);
}
void Choice() {
    const auto shape = Sphere(40, 60);
    const auto mesh = Cook(shape.vertices, shape.indices);
    std::array<MeshLod, MaxMeshLods> table = mesh.lods;
    CullingView view;
    view.pixelsPerUnit = 1000;
    view.camera = {0, 0, 0, 1};
    ObjectData object;
    object.radius = 1;
    const auto at = [&](float distance, const FLodSettings& s) {
        object.position = {0, 0, -distance};
        const auto rule = MakeLodTable(mesh, ResolveLodSettings(s), table.data());
        return ChooseLod(view, object, rule, table.data());
    };
    FLodSettings s;
    CHECK(MakeLodTable(mesh, ResolveLodSettings(s), table.data()) == 0 && !std::memcmp(table.data(), mesh.lods.data(), sizeof table));
    int last = 0;
    for (float d = 1.5f; d < 3000; d *= 1.1f) { const int level = at(d, s); CHECK(level == -1 ? d > 1500 : level >= last); if (level >= 0) last = level; }
    CHECK(last == 7 && at(2, s) == 0);
    // One step of bias is half of the distance.
    s.distance = {10, 20};
    CHECK(at(9.9f, s) == 0 && at(10.1f, s) == 1 && at(20.1f, s) == 2 && at(39, s) == 2 && at(41, s) == 3);
    s.bias = 1;
    CHECK(at(4.9f, s) == 0 && at(5.1f, s) == 1);
    s.bias = 0;
    s.maxDrawDistance = 30;
    CHECK(at(29.5f, s) == 2 && at(30.5f, s) == -1);
    s.forcedLevel = 5;
    CHECK(at(2, s) == 5 && at(30.5f, s) == -1);
    // Console variables concern everything that has no value of its own.
    CHECK(FConsole::Get().Execute("r.MaxDrawDistance 15") && FConsole::Get().Execute("r.LodBias 1"));
    CHECK(at(20, {}) == -1 && at(14, {}) >= 0 && at(20, s) == 5);
    s.forcedLevel = -1;
    CHECK(at(5.1f, s) == 1);
    CHECK(FConsole::Get().Execute("r.MaxDrawDistance 0") && FConsole::Get().Execute("r.LodBias 0") && at(20, {}) >= 0);
}

// ---- Smooth transitions ----------------------------------------------------
using FCorners = std::array<std::array<float, 3>, 3>;
std::multiset<FCorners> Places(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    std::multiset<FCorners> result;
    for (size_t t = 0; t < indices.size(); t += 3) {
        FCorners c;
        for (size_t k = 0; k < 3; ++k) { const auto& p = vertices[indices[t + k]].pos; c[k] = {p.x, p.y, p.z}; }
        if (c[0] == c[1] || c[1] == c[2] || c[2] == c[0]) continue;
        std::rotate(c.begin(), std::min_element(c.begin(), c.end()), c.end());
        result.insert(c);
    }
    return result;
}
void Smooth() {
    for (const auto method : {ELodMethod::Collapse, ELodMethod::AveragePosition}) for (const auto& shape : {Sphere(40, 60), Hills(40), Flat(Sphere(12, 20))}) {
        FLodSettings s;
        s.method = method;
        auto once = s;
        once.transition = ELodTransition::Instant;
        s.transition = ELodTransition::Smooth;
        const auto mesh = Cook(shape.vertices, shape.indices, s), plain = Cook(shape.vertices, shape.indices, once);
        CHECK(mesh.lodCount == plain.lodCount && mesh.smooth == (mesh.lodCount > 1) && !plain.smooth);
        for (uint32_t i = 0; i < mesh.lodCount; ++i) {
            auto level = LevelOf(mesh, i);
            const auto expected = LevelOf(plain, i);
            CHECK(level.indices == expected.indices && level.vertices.size() == expected.vertices.size() && !std::memcmp(level.vertices.data(), expected.vertices.data(), level.vertices.size() * sizeof(Vertex)));
            if (i + 1 == mesh.lodCount) break;
            // At the end of the way both levels are the same triangles, so the change cannot be seen.
            const auto next = LevelOf(mesh, i + 1);
            const auto places = mesh.vertices.begin() + mesh.lods[i].vertexOffset + ptrdiff_t(level.vertices.size());
            const std::vector<Vertex> moved(places, places + ptrdiff_t(level.vertices.size()));
            CHECK(Places(moved, level.indices) == Places(next.vertices, next.indices));
            // Half of the way: vertices at one place stay together, so no gap opens. The first level has equal places from rounding.
            if (!i) continue;
            const int before = OpenEdges(level);
            for (size_t v = 0; v < moved.size(); ++v) level.vertices[v].pos = glm::mix(level.vertices[v].pos, moved[v].pos, .5f);
            CHECK(OpenEdges(level) == before);
        }
    }
}

// ---- Methods of a game -----------------------------------------------------
/** Keeps every n-th ring and segment of a sphere. */
FSimpleMesh Thin(const std::vector<Vertex>& vertices, const std::vector<uint32_t>&, size_t target) {
    int step = 2;
    while ((40 / step + 1) * (60 / step + 1) > int(target)) step += step == 2 ? 2 : 1;
    while (40 % step || 60 % step) ++step;
    const auto small = Sphere(40 / step, 60 / step);
    (void)vertices;
    return {small.vertices, small.indices, 0, {}};
}
void Builders() {
    const auto shape = Sphere(40, 60);
    FLodSettings s;
    s.method = ELodMethod::Custom;
    s.builder = "Thin";
    s.share = {.5f, .1f};
    // Without the method the engine uses its own.
    CHECK(LodBuilderRevision("Thin") == 0 && Cook(shape.vertices, shape.indices, s).lodCount == 3);
    std::vector<size_t> targets;
    SetLodBuilder("Thin", [&](const auto& v, const auto& i, size_t target) { CHECK(v.size() == 41 * 61 && i.size() == shape.indices.size()); targets.push_back(target); return Thin(v, i, target); });
    CHECK(LodBuilders() == std::vector<std::string>{"Thin"} && LodBuilderRevision("Thin") > 0);
    // Games from before meshes without a limit have functions with 16 bit indices.
    SetLodBuilder("Older", [](const std::vector<Vertex>& v, const std::vector<uint16_t>& i, size_t target) { return Thin(v, std::vector<uint32_t>(i.begin(), i.end()), target); });
    FSimpleMesh older;
    CHECK(RunLodBuilder("Older", shape.vertices, shape.indices, 100, older) && !older.indices.empty());
    SetLodBuilder("Older", {});
    const auto mesh = Cook(shape.vertices, shape.indices, s);
    CHECK(mesh.lodCount == 3 && targets == std::vector<size_t>({1251, 250}));
    CHECK(mesh.NumVertices(1) == 21 * 31 - 2 && mesh.lods[1].error > 1e-3f && mesh.lods[2].error > mesh.lods[1].error);
    // Automatic numbers and a smooth change also work without a table of parents.
    s.share = {};
    s.transition = ELodTransition::Smooth;
    const auto smooth = Cook(shape.vertices, shape.indices, s);
    CHECK(smooth.smooth && smooth.lodCount > 2);
    for (uint32_t v = 0; v < smooth.NumVertices(1); ++v) {
        const auto& place = smooth.vertices[smooth.lods[1].vertexOffset + smooth.NumVertices(1) + v];
        const auto next = LevelOf(smooth, 2);
        CHECK(std::any_of(next.vertices.begin(), next.vertices.end(), [&](const Vertex& o) { return o.pos == place.pos; }));
        CHECK(glm::length(place.pos - smooth.vertices[smooth.lods[1].vertexOffset + v].pos) < .7f);
    }
    // Damaged results and exceptions end the list.
    FSimpleMesh result;
    SetLodBuilder("Thin", [](const auto&, const auto&, size_t) { return FSimpleMesh{{{}, {}}, {0, 1, 2}, 0, {}}; });
    CHECK(!RunLodBuilder("Thin", shape.vertices, shape.indices, 10, result) && Cook(shape.vertices, shape.indices, s).lodCount == 1);
    SetLodBuilder("Thin", [](const auto&, const auto&, size_t) -> FSimpleMesh { throw std::runtime_error("test"); });
    CHECK(!RunLodBuilder("Thin", shape.vertices, shape.indices, 10, result) && Cook(shape.vertices, shape.indices, s).lodCount == 1);
    SetLodBuilder("Thin", {});
    CHECK(LodBuilders().empty() && !RunLodBuilder("Thin", shape.vertices, shape.indices, 10, result));
}

// ---- Caches and files ------------------------------------------------------
size_t Files() { return size_t(std::distance(std::filesystem::directory_iterator("build/Cache/meshes"), {})); }
void Caches() {
    namespace fs = std::filesystem;
    fs::remove_all("build/Cache/meshes");
    const auto shape = Torus(60, 80);
    std::vector<Object> objects(5);
    for (auto& o : objects) { o.vertices = shape.vertices; o.indices = shape.indices; }
    objects[1].lod.distance = {5};              // chooses differently between the same levels
    objects[2].lod.method = ELodMethod::AveragePosition;
    objects[3].lod = objects[2].lod;
    objects[3].lod.share = {.3f};
    objects[4].lod = objects[2].lod;
    objects[4].lod.transition = ELodTransition::Smooth;
    Library library;
    const auto meshes = library.Prepare(objects, objects.size());
    CHECK(meshes[0] == meshes[1] && std::set<const void*>({meshes[0].get(), meshes[2].get(), meshes[3].get(), meshes[4].get()}).size() == 4);
    CHECK(library.Num() == 4 && Files() == 4 && meshes[3]->lodCount == 2 && meshes[4]->smooth);
    Library second;
    const auto read = second.Prepare(objects, objects.size());
    for (size_t i = 0; i < objects.size(); ++i) CHECK(Same(*meshes[i], *read[i]));
    CHECK(read[4]->smooth && !library.Poll());
    // The console decides for objects without a method of their own.
    CHECK(FConsole::Get().Execute("r.LodMethod 1") && library.Poll());
    const auto changed = library.Prepare(objects, objects.size());
    CHECK(changed[0] == changed[2] && changed[2] == meshes[2] && !library.Poll());
    CHECK(FConsole::Get().Execute("r.LodTransition 1") && library.Poll() && library.Prepare(objects, objects.size())[0] == library.Prepare(objects, objects.size())[4]);
    CHECK(FConsole::Get().Execute("r.LodMethod 0") && FConsole::Get().Execute("r.LodTransition 0") && Same(*library.Prepare(objects, 1)[0], *meshes[0]));
    // Every version of a method in the game has its own result, which is not stored in a file.
    const size_t files = Files();
    std::atomic<int> calls{0};
    objects.resize(1);
    objects[0].lod.method = ELodMethod::Custom;
    objects[0].lod.builder = "Count";
    const auto count = [&](const auto&, const auto&, size_t) { ++calls; const auto small = Torus(20, 20); return FSimpleMesh{small.vertices, small.indices, 0, {}}; };
    library.Prepare(objects, 1);
    CHECK(!library.Poll() && calls == 0);
    SetLodBuilder("Count", count);
    CHECK(library.Poll() && library.Prepare(objects, 1)[0]->NumTriangles(1) == 800 && calls > 0 && !library.Poll());
    const int once = calls;
    library.Prepare(objects, 1);
    CHECK(calls == once);
    SetLodBuilder("Count", count);
    CHECK(library.Poll());
    // In the background as well.
    CHECK(library.Prepare(objects, 1, false)[0]->lodCount == 1);
    for (int i = 0; i < 1000 && !library.Poll(); ++i) Sleep(5);
    CHECK(library.Prepare(objects, 1, false)[0]->lodCount == 2 && calls > once && Files() == files);
    SetLodBuilder("Count", {});
    library.Clear();
    FTaskGraph::Shutdown();
    fs::remove_all("build/Cache/meshes");
}
void Scenes() {
    using namespace BPP::SceneEditor;
    Scene scene;
    scene.Initialize(1);
    scene.Add(Primitive::Sphere);
    scene.Add(Primitive::Light);
    scene.geometryDirty = false;
    FLodSettings s;
    s.maxDrawDistance = 40;
    s.distance = {10, 25, 60};
    CHECK(scene.SetLodSettings(2, s) && scene.lodDirty && !scene.geometryDirty);
    s.method = ELodMethod::Custom;
    s.builder = "my \"own\" method";
    s.transition = ELodTransition::Smooth;
    s.levels = 5; s.share = {.5f, .2f}; s.bias = -.5f; s.forcedLevel = 3; s.areaWeighted = false;
    scene.Checkpoint();
    CHECK(scene.SetLodSettings(2, s) && scene.geometryDirty && scene.GetLodSettings(2) == s);
    CHECK(!scene.SetLodSettings(3, s) && !scene.SetLodSettings(9, s) && scene.GetLodSettings(9) == FLodSettings{});
    CHECK(scene.Undo() && scene.GetLodSettings(2).method == ELodMethod::Default && scene.GetLodSettings(2).distance[1] == 25);
    CHECK(scene.Redo() && scene.GetLodSettings(2) == s);
    scene.Select(2, false);
    CHECK(scene.DuplicateSelected() == 1 && scene.GetLodSettings(4) == s);
    // Play gives the old values back.
    scene.BeginPlay();
    scene.SetLodSettings(2, {});
    CHECK(scene.StopPlay() && scene.GetLodSettings(2) == s);

    std::filesystem::create_directories("build");
    const char* path = "build/test-lod.scene";
    const auto name = [](uint32_t) { return std::string("@default"); };
    const auto resolve = [](const std::string&) { return 1u; };
    CHECK(SceneFile::Save(scene, path, name));
    Scene copy;
    CHECK(SceneFile::Load(copy, path, resolve) && copy.GetLodSettings(2) == s && copy.GetLodSettings(4) == s && copy.GetLodSettings(0) == FLodSettings{});
    std::ifstream in(path);
    std::string text((std::istreambuf_iterator<char>(in)), {});
    in.close();
    CHECK(text.rfind("BPP_SCENE_3 ", 0) == 0);
    // Scenes from before this version have no such lines, and older programs skip them because they do not know the word.
    auto old = text;
    for (size_t at; (at = old.find("\nLOD ")) != std::string::npos;) old.erase(at, old.find('\n', at + 1) - at);
    std::ofstream(path) << old;
    CHECK(SceneFile::Load(copy, path, resolve) && copy.objects.size() == 5 && copy.GetLodSettings(2) == FLodSettings{});
    auto broken = text;
    broken.replace(broken.find("\nLOD 2 ") + 5, 1, "77");
    std::ofstream(path) << broken;
    CHECK(!SceneFile::Load(copy, path, resolve));
    std::filesystem::remove(path);
}
}
int main() {
    std::cout << std::unitbuf;
    SmallGrid();
    Quality();
    Numbers();
    Choice();
    Smooth();
    Builders();
    Caches();
    Scenes();
    return Finish("Levels of detail");
}
