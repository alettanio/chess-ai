// Level of detail, its settings, textures and culling on a real device. "renderer-gpu-tests bench" prints timings of large scenes.
#include "Systems/Check.hpp"
#include "Systems/RenderLoop.hpp"
#include "Core/Systems/Console.hpp"
#include "TextureEngine/TextureChain.hpp"
#include <cstring>
#include <filesystem>
#include <iomanip>

namespace {
uint32_t Pack(glm::vec3 n) {
    n = (n * .5f + .5f) * 1023.f;
    return uint32_t(n.x) | uint32_t(n.y) << 10 | uint32_t(n.z) << 20 | 3u << 30;
}
/** A ball with waves, so simplification has something to keep. */
Object Ball(int rings, int segments, float waves, glm::vec3 position) {
    Object o;
    const auto point = [&](float v, float u) {
        const float a = 3.14159265f * v, b = 2 * 3.14159265f * u;
        return glm::vec3{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)} * (.45f + waves * std::sin(b * 8) * std::sin(a * 6) * std::sin(a));
    };
    for (int y = 0; y <= rings; ++y) for (int x = 0; x <= segments; ++x) {
        const float v = float(y) / rings, u = float(x) / segments, e = .001f;
        auto n = glm::cross(point(v, u + e) - point(v, u - e), point(v + e, u) - point(v - e, u));
        n = y == 0 ? glm::vec3(0, 1, 0) : y == rings ? glm::vec3(0, -1, 0) : glm::normalize(n);
        if (glm::dot(n, point(v, u)) < 0) n = -n;
        o.vertices.push_back({point(v, x == segments ? 0 : u), Pack(n), PackHalf2x16Bits({u * 2, v})});
    }
    for (int y = 0; y < rings; ++y) for (int x = 0; x < segments; ++x) {
        const int a = y * (segments + 1) + x, b = a + segments + 1;
        if (y) for (const int i : {a, a + 1, b}) o.indices.push_back(uint32_t(i));
        if (y + 1 < rings) for (const int i : {a + 1, b + 1, b}) o.indices.push_back(uint32_t(i));
    }
    o.data.position = position;
    o.data.radius = .56f;
    return o;
}
Object Box(glm::vec3 position, glm::vec3 scale) {
    Object o;
    o.AddCube(position, .5f);
    o.data.scale = scale;
    return o;
}
std::vector<Object> Field(int columns, int rows, float distance) {
    std::vector<Object> objects;
    for (int y = 0; y < rows; ++y) for (int x = 0; x < columns; ++x) objects.push_back(Ball(120, 200, .04f, {(x - columns / 2) * distance, 0, -y * distance}));
    return objects;
}
/** Rows of tall houses with detailed objects between them. Most of it is hidden from the street. */
std::vector<Object> City() {
    std::vector<Object> objects;
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 16; ++x) objects.push_back(Box({(x - 8) * 3.f + 1.5f, 1.5f, -y * 3.f}, {2.6f, 4, 1}));
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 48; ++x) objects.push_back(Ball(120, 200, .04f, {(x - 24) * 1.f + .5f, 0, -y * 3.f - 1.5f}));
    return objects;
}
/** Rooms seen from the front: hundreds of large surfaces of which one is visible. The order is the worst possible one. */
std::vector<Object> Walls() {
    std::vector<Object> objects;
    for (int i = 0; i < 200; ++i) objects.push_back(Box({0, 0, (i - 200) * .5f}, {120, 80, .2f}));
    return objects;
}
void Report(const char* name, FRenderLoop& loop, int frames = 240) {
    loop.Run(60);
    loop.Run(frames);
    const auto& stats = loop.engine.sceneStats;
    std::cout << "  " << std::left << std::setw(34) << name << std::right << std::fixed << std::setprecision(3)
              << " frame " << std::setw(7) << loop.total << " ms  cpu " << std::setw(6) << loop.cpu
              << "  gpu culling " << loop.engine.gpuProfiler.Milliseconds(FGpuProfiler::Culling) << "  scene " << std::setw(6) << loop.engine.gpuProfiler.Milliseconds(FGpuProfiler::Scene)
              << "  visible " << stats.visible << "/" << stats.objects << "  triangles " << stats.triangles << " of " << stats.fullTriangles << "\n";
}
void Bench(FRenderLoop& loop) {
    auto& camera = loop.camera;
    const auto view = [&](glm::vec3 target, float yaw, float pitch, float distance) { camera.target = target; camera.yaw = yaw; camera.pitch = pitch; camera.distance = distance; };
    {
        auto field = Field(32, 64, 1.2f);
        const double ms = Milliseconds([&] { loop.Rebuild(field); });
        std::cout << "  field: rebuild " << ms << " ms, vertices " << worldVertexCount << ", indices " << worldIndexCount << "\n";
        view({0, 0, -2}, 0, .35f, 6);
        Report("field, near", loop);
        view({0, 0, -38}, 0, .5f, 70);
        Report("field, far", loop);
        loop.lodPixels = 0;
        Report("field, far, no LOD", loop, 60);
        loop.lodPixels = 1;
    }
    {
        auto city = City();
        loop.Rebuild(city);
        view({0, .3f, 3}, 0, .02f, 2);
        Report("city, street", loop);
        view({0, 0, -40}, .5f, .9f, 60);
        Report("city, from above", loop);
    }
    {
        auto walls = Walls();
        loop.Rebuild(walls);
        view({0, 0, 0}, 0, .02f, 3);
        loop.lights = 8;
        Report("walls behind each other, 8 lights", loop);
        loop.lights = 0;
    }
}
/** The same scene with other settings in turns, so a changing clock of the card hits all of them. */
void Cost(FRenderLoop& loop) {
    auto field = Field(32, 64, 1.2f);
    loop.Rebuild(field);
    loop.camera.target = {0, 0, -2}; loop.camera.yaw = 0; loop.camera.pitch = .35f; loop.camera.distance = 6;
    const char* settings[]{"r.HDR 0; r.MSAA 8", "r.HDR 1; r.MSAA 8", "r.HDR 2; r.MSAA 8", "r.HDR 2; r.MSAA 4", "r.HDR 2; r.MSAA 1; r.FXAA 1", "r.TAA 1", "r.TAA 1; r.RenderScale 0.6"};
    double best[std::size(settings)];
    std::fill(std::begin(best), std::end(best), 1e9);
    for (int round = 0; round < 6; ++round) for (size_t i = 0; i < std::size(settings); ++i) {
        FConsole::Get().Execute("r.TAA 0; r.RenderScale 1");
        FConsole::Get().Execute(settings[i]);
        loop.Run(150);
        best[i] = std::min(best[i], loop.engine.gpuProfiler.Total());
    }
    for (size_t i = 0; i < std::size(settings); ++i) std::cout << "  " << std::left << std::setw(34) << settings[i] << std::fixed << std::setprecision(3) << best[i] << " ms\n";
    FConsole::Get().Execute("r.TAA 0; r.RenderScale 1; r.MSAA 8");
}
/** Share of pixels that differ visibly, and the average difference of all of them. */
struct FDifference { double share = 0, average = 0; };
FDifference Compare(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int limit) {
    FDifference result;
    if (a.size() != b.size() || a.empty()) return {1, 255};
    for (size_t i = 0; i < a.size(); ++i) {
        int largest = 0;
        for (int k = 0; k < 24; k += 8) largest = std::max(largest, std::abs(int(a[i] >> k & 255) - int(b[i] >> k & 255)));
        result.average += largest;
        result.share += largest > limit;
    }
    result.share /= double(a.size());
    result.average /= double(a.size());
    return result;
}
void Set(const char* line) { CHECK(FConsole::Get().Execute(line)); }
/** Lines and numbers of different width, so missing and wrong levels are visible. */
std::vector<uint8_t> Pattern(uint32_t size, bool holes) {
    std::vector<uint8_t> rgba(size_t(size) * size * 4);
    for (uint32_t y = 0; y < size; ++y) for (uint32_t x = 0; x < size; ++x) {
        auto* p = &rgba[(size_t(y) * size + x) * 4];
        const bool check = (x * 16 / size + y * 16 / size) % 2, line = x % 32 < 2 || y % 32 < 2;
        p[0] = uint8_t(line ? 20 : check ? 235 : 120);
        p[1] = uint8_t(line ? 20 : 60 + x * 160 / size);
        p[2] = uint8_t(line ? 40 : 60 + y * 160 / size);
        p[3] = holes && check ? 90 : 255;
    }
    return rgba;
}
std::string WriteTexture(const char* name, const std::vector<uint8_t>& file) {
    std::filesystem::create_directories("build/renderer-test");
    const auto path = std::string("build/renderer-test/") + name;
    CHECK(NwxWriteFile(path, file.data(), file.size()));
    return path;
}
void WaitForTextures(FRenderLoop& loop, int frames = 400) {
    loop.Run(3);
    for (int i = 0; i < frames && !loop.engine.textures.IsIdle(); ++i) { loop.Run(1); Sleep(1); }
    loop.Run(3);
}

void Occlusion(FRenderLoop& loop) {
    auto objects = City();
    auto& camera = loop.camera;
    const auto look = [&](int place) {
        camera.target = place == 0 ? glm::vec3{0, .3f, 3} : place == 1 ? glm::vec3{4.2f, .2f, -20} : glm::vec3{0, 0, -40};
        camera.yaw = place == 2 ? .5f : place * .4f;
        camera.pitch = place == 2 ? .9f : .03f;
        camera.distance = place == 2 ? 60.f : 2.f;
    };
    Set("r.Occlusion 0");
    // Without levels of detail, because the choice of a level depends on the previous one.
    loop.lodPixels = 0;
    loop.Rebuild(objects);
    std::vector<std::vector<uint32_t>> expected;
    for (int place = 0; place < 3; ++place) { look(place); loop.engine.rebuildScene(objects, loop.hud); loop.Run(4); expected.push_back(loop.Picture()); }
    Set("r.Occlusion 2");
    for (int place = 0; place < 3; ++place) {
        // The first frame after a jump of the camera has to be complete already.
        look(place);
        loop.engine.objbuffers.stateChanged = place == 0;
        loop.Run(1);
        const auto first = Compare(expected[size_t(place)], loop.Picture(), 24);
        loop.Run(8);
        const auto& stats = loop.engine.sceneStats;
        const auto later = Compare(expected[size_t(place)], loop.Picture(), 24);
        std::cout << "  place " << place << ": drawn " << stats.visible << ", hidden " << stats.hidden << " objects with " << stats.hiddenTriangles << " triangles, changed pixels " << first.share << " / " << later.share << "\n";
        CHECK(loop.engine.occlusion.IsActive());
        CHECK(first.share < 2e-4 && later.share < 2e-4);
        if (place < 2) CHECK(stats.hidden > stats.visible);
        loop.Save("build/renderer-test/city" + std::to_string(place) + ".bmp");
    }
    // The same in a part of the window, after new pipelines, in a parallel projection and after a change of the size.
    look(1);
    const auto whole = loop.engine.editorViewport;
    const auto both = [&](const char* name) {
        Set("r.Occlusion 0");
        loop.Run(4);
        const auto without = loop.Picture();
        Set("r.Occlusion 2");
        loop.Run(8);
        const auto changed = Compare(without, loop.Picture(), 24).share;
        std::cout << "  " << name << ": hidden " << loop.engine.sceneStats.hidden << ", changed pixels " << changed << "\n";
        CHECK(changed < 2e-4 && loop.engine.sceneStats.hidden > 0);
    };
    loop.engine.editorViewport = {{301, 77}, {1111, 613}};
    both("part of the window");
    loop.engine.editorViewport = whole;
    CHECK(loop.engine.reloadShaders());
    both("new pipelines");
    camera.ortho = true;
    camera.distance = 12;
    both("parallel projection");
    camera.ortho = false;
    SetWindowPos(loop.engine.window, nullptr, 0, 0, 1291, 733, SWP_NOMOVE | SWP_NOZORDER);
    loop.Run(4);
    CHECK(loop.engine.swapChainExtent.width < 1400);
    both("smaller window");
    SetWindowPos(loop.engine.window, nullptr, 0, 0, 1920, 1080, SWP_NOMOVE | SWP_NOZORDER);
    loop.Run(4);
    loop.lodPixels = 1;
    auto walls = Walls();
    loop.engine.rebuildScene(walls, loop.hud);
    camera = {};
    camera.target = {0, 0, 0};
    camera.yaw = 0; camera.pitch = .02f; camera.distance = 3;
    loop.Run(8);
    CHECK(loop.engine.sceneStats.hidden >= 190);
    Set("r.Occlusion 1");
}
void Detail(FRenderLoop& loop) {
    // Simplified meshes must look like the full ones, near and far away.
    auto field = Field(16, 24, 1.2f);
    for (const float distance : {4.f, 14.f, 45.f}) {
        loop.camera = {};
        loop.camera.target = {0, 0, -4};
        loop.camera.yaw = .3f; loop.camera.pitch = .4f; loop.camera.distance = distance;
        loop.lodPixels = 0;
        loop.Rebuild(field);
        loop.Run(4);
        const auto full = loop.Picture();
        const auto triangles = loop.engine.sceneStats.triangles;
        loop.Save("build/renderer-test/full" + std::to_string(int(distance)) + ".bmp");
        loop.lodPixels = 1;
        loop.Run(4);
        const auto difference = Compare(full, loop.Picture(), 40);
        loop.Save("build/renderer-test/lod" + std::to_string(int(distance)) + ".bmp");
        std::cout << "  distance " << distance << ": " << loop.engine.sceneStats.triangles << " of " << triangles << " triangles, changed pixels " << difference.share << ", average " << difference.average << "\n";
        CHECK(loop.engine.sceneStats.triangles < triangles / 4);
        CHECK(difference.share < .01 && difference.average < 1.5);
    }
    // Every shape of the editor with a texture, from near to far. Seams, caps and tips have to stay closed.
    BPP::SceneEditor::Scene scene;
    scene.Initialize(UINT32_MAX);
    const auto rgba = Pattern(512, false);
    const uint32 texture = loop.engine.loadCachedTextureFromGPU(WriteTexture("shapes.bc7", BuildTextureFile(rgba.data(), 512, 512)));
    using BPP::SceneEditor::Primitive;
    std::vector<Object> shapes;
    for (const auto kind : {Primitive::Sphere, Primitive::Cylinder, Primitive::Cone, Primitive::Torus, Primitive::Capsule, Primitive::Cube}) CHECK(scene.Add(kind, texture));
    for (int row = 0; row < 12; ++row) for (int i = 0; i < 6; ++i) {
        shapes.push_back(scene.objects[scene.objects.size() - 6 + size_t(i)]);
        shapes.back().data.position = {(i - 2.5f) * 1.3f * (1 + row * .35f), 0, -row * row * .6f};
        shapes.back().data.rotation = {row * 30.f, i * 20.f, 0};
        shapes.back().data.selected = 0;
    }
    loop.camera = {};
    loop.camera.target = {0, 0, -1};
    loop.camera.yaw = 0; loop.camera.pitch = .3f; loop.camera.distance = 6;
    loop.lodPixels = 0;
    loop.Rebuild(shapes);
    WaitForTextures(loop);
    const auto exact = loop.Picture();
    const auto triangles = loop.engine.sceneStats.triangles;
    loop.lodPixels = 1;
    loop.Run(4);
    const auto difference = Compare(exact, loop.Picture(), 40);
    loop.Save("build/renderer-test/shapes.bmp");
    std::cout << "  shapes: " << loop.engine.sceneStats.triangles << " of " << triangles << " triangles, changed pixels " << difference.share << ", average " << difference.average << "\n";
    CHECK(difference.share < .01 && loop.engine.sceneStats.triangles < triangles);
    loop.engine.unloadTextureFromGPU(texture);
    // An object at the limit between two levels keeps its level when the camera trembles.
    std::vector<Object> one{Ball(120, 200, .04f, {0, 0, 0})};
    loop.Rebuild(one);
    int changes = 0;
    uint64_t last = 0;
    loop.camera.target = {0, 0, 0};
    for (int i = 0; i < 60; ++i) {
        loop.camera.distance = 9 + (i % 2) * .15f;
        loop.Run(3);
        if (i && loop.engine.sceneStats.triangles != last) ++changes;
        last = loop.engine.sceneStats.triangles;
    }
    CHECK(changes <= 1);
}
/** Settings of single objects: fixed levels, distances, limits, and changes that cannot be seen. */
void LodSettings(FRenderLoop& loop) {
    auto& engine = loop.engine;
    auto& camera = loop.camera;
    camera = {};
    camera.yaw = .3f; camera.pitch = .2f;
    const auto at = [&](float distance, int frames = 6) { camera.distance = distance; loop.Run(frames); };
    std::vector<Object> objects{Ball(80, 120, .04f, {0, 0, 0})};
    objects.reserve(2);
    auto& lod = objects[0].lod;
    lod.method = ELodMethod::AveragePosition;
    loop.Rebuild(objects);
    const auto* mesh = engine.drawnMesh(0);
    CHECK(mesh && mesh->lodCount == MaxMeshLods && !engine.drawnMesh(1));
    const auto drawn = [&] { return engine.sceneStats.triangles; };
    const auto level = [&](int i) { return uint64_t(mesh->NumTriangles(uint32_t(i))); };
    at(3);
    for (const int forced : {5, 0, 7}) {
        lod.forcedLevel = forced;
        CHECK(engine.updateLodSettings(objects));
        loop.Run(6);
        CHECK(drawn() == level(forced) && engine.currentLod(0) == forced && engine.sceneStats.lods[size_t(forced)] == 1);
    }
    lod.forcedLevel = -1;
    lod.distance = {5, 10, 20};
    CHECK(engine.updateLodSettings(objects));
    for (const auto& [distance, expected] : std::vector<std::pair<float, int>>{{4.9f, 0}, {5.5f, 1}, {9.8f, 1}, {11, 2}, {21.5f, 3}, {43, 4}, {19, 2}, {4.8f, 0}}) {
        at(distance);
        CHECK(drawn() == level(expected) && engine.currentLod(0) == expected);
    }
    // The level that the processor calculates is the one of the graphics card, also when the error decides.
    lod.distance = {};
    CHECK(engine.updateLodSettings(objects));
    engine.objbuffers.stateChanged = true;
    for (float distance = 1; distance < 80; distance *= 1.3f) {
        engine.objbuffers.stateChanged = true;
        at(distance);
        CHECK(drawn() == level(engine.currentLod(0)));
    }
    // Limits of the distance, of one object and of all of them.
    lod.maxDrawDistance = 12;
    objects.push_back(Ball(80, 120, .04f, {1.5f, 0, 0}));
    CHECK(!engine.updateLodSettings(objects));
    loop.Rebuild(objects);
    const auto visible = [&](float distance) { at(distance); return engine.sceneStats.visible; };
    CHECK(visible(11.5f) == 2 && visible(12.5f) == 1 && engine.currentLod(0) == -1 && engine.currentLod(1) >= 0);
    Set("r.MaxDrawDistance 20");
    CHECK(visible(18) == 1 && visible(24) == 0);
    Set("r.MaxDrawDistance 0");
    CHECK(visible(24) == 1 && visible(11) == 2);
    const auto before = drawn();
    Set("r.LodBias 2");
    CHECK(visible(11) == 2 && drawn() < before / 2);
    Set("r.LodBias 0");
    CHECK(visible(11) == 2 && drawn() == before);

    // The picture right before and right after a change. The first level has so few vertices that it is easy to see.
    objects.resize(1);
    for (const auto method : {ELodMethod::AveragePosition, ELodMethod::Collapse}) {
        double jump[2]{}, way = 0;
        for (const auto transition : {ELodTransition::Instant, ELodTransition::Smooth}) {
            lod = {};
            lod.method = method;
            lod.transition = transition;
            lod.share = {.01f};
            lod.distance = {3};
            loop.Rebuild(objects);
            mesh = engine.drawnMesh(0);
            at(2.9995f);
            CHECK(drawn() == level(0));
            const auto closer = loop.Picture();
            // Without a memory of the last frame the reserve for trembling cameras does not matter.
            engine.objbuffers.stateChanged = true;
            at(3.0005f);
            CHECK(drawn() == level(1));
            const auto farther = loop.Picture();
            const bool smooth = transition == ELodTransition::Smooth;
            jump[smooth] = Compare(closer, farther, 12).share;
            loop.Save(std::string("build/renderer-test/change-") + (method == ELodMethod::Collapse ? "collapse" : "average") + (smooth ? "-smooth.bmp" : "-instant.bmp"));
            if (!smooth) continue;
            // In between every step is small, and at the start of the way the mesh is still the full one.
            auto last = farther;
            for (int i = 1; i <= 20; ++i) {
                at(3 - float(i) * .055f, 4);
                CHECK(drawn() == level(0));
                auto now = loop.Picture();
                way = std::max(way, Compare(last, now, 40).share);
                if (i == 8) loop.Save(std::string("build/renderer-test/change-") + (method == ELodMethod::Collapse ? "collapse" : "average") + "-half.bmp");
                last = std::move(now);
            }
            at(1.9f);
            const auto start = loop.Picture();
            lod.forcedLevel = 0;
            CHECK(engine.updateLodSettings(objects));
            loop.Run(6);
            CHECK(Compare(start, loop.Picture(), 2).share == 0);
        }
        std::cout << "  " << (method == ELodMethod::Collapse ? "collapse" : "average") << ": pixels that change with the level, at once " << jump[0] << ", smooth " << jump[1] << ", largest step on the way " << way << "\n";
        CHECK(jump[1] < jump[0] / 10 && jump[1] < 2e-3);
    }
    loop.lodPixels = 0;
    lod.forcedLevel = -1;
    CHECK(engine.updateLodSettings(objects));
    at(8);
    CHECK(drawn() == level(0) && engine.currentLod(0) == 0);
    loop.lodPixels = 1;
}
void Textures(FRenderLoop& loop) {
    namespace fs = std::filesystem;
    fs::remove_all("build/Cache/textures");
    for (const auto& entry : fs::directory_iterator("build/renderer-test")) if (entry.path().extension() == ".bc7") fs::remove(entry.path());
    auto& engine = loop.engine;
    auto& textures = engine.textures;
    const auto rgba = Pattern(1024, false);
    const auto file = BuildTextureFile(rgba.data(), 1024, 1024);
    FTextureInfo info;
    CHECK(ParseTextureInfo(file.data(), file.size(), file.size(), info));
    // The old format is the size and the blocks of the first level.
    std::vector<uint8_t> old(8);
    const int32_t size[2]{1024, 1024};
    std::memcpy(old.data(), size, 8);
    old.insert(old.end(), file.begin() + ptrdiff_t(info.Levels[0].Offset), file.end());
    const auto newPath = WriteTexture("new.bc7", file), oldPath = WriteTexture("old.bc7", old);
    const auto glass = Pattern(256, true);
    const auto glassPath = WriteTexture("glass.bc7", BuildTextureFile(glass.data(), 256, 256));

    const uint32 id = engine.loadCachedTextureFromGPU(newPath);
    CHECK(id != UINT32_MAX && engine.loadCachedTextureFromGPU(newPath) == id);
    CHECK(engine.loadCachedTextureFromGPU("build/renderer-test/missing.bc7") == UINT32_MAX);
    std::vector<Object> objects{Box({0, 0, 0}, {1, 1, 1})};
    objects[0].data.texturePair = id;
    loop.camera = {};
    loop.camera.target = {0, 0, 0};
    loop.camera.yaw = .5f; loop.camera.pitch = .3f; loop.camera.distance = 1.6f;
    engine.rebuildScene(objects, loop.hud);
    CHECK(textures.ResidentLevel(id) == 2);     // the first picture needs little memory
    WaitForTextures(loop);
    CHECK(textures.ResidentLevel(id) == 0);
    const auto close = loop.Picture();
    loop.Save("build/renderer-test/texture-near.bmp");
    // The old file is shown at once and receives its levels in the background. Both look the same.
    const uint32 second = engine.loadCachedTextureFromGPU(oldPath);
    CHECK(second != UINT32_MAX && second != id && textures.Info(second)->Version == 1 && textures.IsTranslucent(second));
    objects[0].data.texturePair = second;
    engine.updateObjects(objects);
    loop.Run(3);
    CHECK(Compare(close, loop.Picture(), 40).share < .02);
    WaitForTextures(loop, 4000);
    CHECK(textures.Info(second)->IsComplete() && !textures.IsTranslucent(second) && textures.ResidentLevel(second) == 0);
    CHECK(Compare(close, loop.Picture(), 16).share < 1e-4);
    CHECK(NwxReadFile(oldPath).size() == old.size());
    // Far away a small version is enough. The larger levels are removed after some seconds.
    loop.camera.distance = 40;
    loop.Run(10);
    CHECK(textures.ResidentLevel(second) == 0);
    const auto before = textures.Stats().ResidentBytes;
    const auto farPicture = loop.Picture();
    loop.Run(200);
    WaitForTextures(loop);
    const auto after = textures.Stats().ResidentBytes;
    std::cout << "  two textures of 1024x1024: " << before / 1024 << " KB near, " << after / 1024 << " KB far away, level " << textures.ResidentLevel(second) << "\n";
    CHECK(textures.ResidentLevel(second) >= 3 && after < before / 10);
    CHECK(Compare(farPicture, loop.Picture(), 16).share < 1e-4);
    // A small budget makes textures smaller at once, and a limit of the size works without a budget.
    loop.camera.distance = 1.6f;
    WaitForTextures(loop);
    CHECK(textures.ResidentLevel(second) == 0);
    Set("r.MaxTextureSize 256");
    WaitForTextures(loop);
    CHECK(textures.ResidentLevel(second) == 2);
    Set("r.MaxTextureSize 0");
    Set("r.TextureStreaming 0");
    WaitForTextures(loop);
    CHECK(textures.ResidentLevel(id) == 0 && textures.ResidentLevel(second) == 0);
    std::vector<uint32> many;
    for (int i = 0; i < 12; ++i) {
        const auto path = "build/renderer-test/copy" + std::to_string(i) + ".bc7";
        std::filesystem::copy_file(newPath, path);
        many.push_back(engine.loadCachedTextureFromGPU(path));
    }
    Set("r.TextureBudgetMB 8");
    WaitForTextures(loop);
    std::cout << "  14 textures with a budget of 8 MB use " << double(textures.Stats().ResidentBytes) / (1 << 20) << " MB of " << double(textures.Stats().FullBytes) / (1 << 20) << " MB\n";
    CHECK(textures.Stats().ResidentBytes <= 8ull << 20 && textures.Stats().BudgetBias > 0);
    Set("r.TextureBudgetMB 512");
    Set("r.TextureStreaming 1");
    for (const auto copy : many) engine.unloadTextureFromGPU(copy);
    loop.Run(8);
    CHECK(textures.Stats().Textures == 2 && !engine.imageHeap.isValid(many[0]));
    // Settings of the sampler can change while textures are in use.
    Set("r.Anisotropy 1");
    Set("r.TextureBias 2");
    loop.Run(5);
    CHECK(Compare(close, loop.Picture(), 16).share > .01);
    Set("r.TextureBias 0");
    Set("r.Anisotropy 16");
    WaitForTextures(loop);
    CHECK(Compare(close, loop.Picture(), 16).share < 1e-4);

    // A translucent object is drawn after the solid ones, although it is first in the list.
    objects[0].data.texturePair = engine.loadCachedTextureFromGPU(glassPath);
    CHECK(textures.IsTranslucent(objects[0].data.texturePair));
    objects[0].data.scale = {2, 2, .02f};
    objects[0].data.position = {0, 0, .8f};
    objects.push_back(Box({0, 0, 0}, {1, 1, 1}));
    objects[1].data.texturePair = second;
    loop.camera.yaw = 0; loop.camera.pitch = 0; loop.camera.distance = 3;
    for (const char* mode : {"r.Occlusion 0", "r.Occlusion 2"}) {
        Set(mode);
        engine.rebuildScene(objects, loop.hud);
        WaitForTextures(loop);
        loop.Run(6);
        CHECK(engine.sceneStats.visible == 2);
    }
    loop.Save("build/renderer-test/glass.bmp");
    Set("r.Occlusion 1");
}
/** Average error on the pixels that belong to edges of the exact picture. */
double EdgeError(const std::vector<uint32_t>& exact, const std::vector<uint32_t>& picture, size_t width) {
    double sum = 0, count = 0;
    const auto green = [](uint32_t p) { return int(p >> 8 & 255); };
    for (size_t i = width + 1; i + width + 1 < exact.size(); ++i) {
        const int m = green(exact[i]);
        if (std::max({std::abs(m - green(exact[i - 1])), std::abs(m - green(exact[i + 1])), std::abs(m - green(exact[i - width])), std::abs(m - green(exact[i + width]))}) < 12) continue;
        sum += double(std::pow(m - green(picture[i]), 2));
        ++count;
    }
    return count ? std::sqrt(sum / count) : 0;
}
void Edges(FRenderLoop& loop) {
    // Flat lines that rise slowly show steps best.
    std::vector<Object> objects;
    for (int i = 0; i < 5; ++i) { objects.push_back(Box({i * 1.4f - 2.8f, i * .25f - .4f, -i * .5f}, {1, 1, 1})); objects.back().data.rotation = {i * 7.f, 15.f * i + 8, i * 3.f}; }
    loop.camera = {};
    loop.camera.target = {0, 0, -1}; loop.camera.yaw = .35f; loop.camera.pitch = .2f; loop.camera.distance = 6;
    loop.engine.rebuildScene(objects, loop.hud);
    const size_t width = loop.engine.swapChainExtent.width;
    const auto shot = [&](const char* name, const std::string& settings) { Set(settings.c_str()); loop.Run(6); loop.Save(std::string("build/renderer-test/aa-") + name + ".bmp"); return loop.Picture(); };
    const auto exact = shot("exact", "r.RenderScale 2; r.MSAA 8; r.FXAA 0");
    Set("r.RenderScale 1");
    std::vector<double> errors;
    const char* modes[][2]{{"none", "r.MSAA 1; r.FXAA 0"}, {"fxaa", "r.MSAA 1; r.FXAA 1"}, {"fxaa2", "r.MSAA 1; r.FXAA 2"}, {"msaa2", "r.MSAA 2; r.FXAA 0"}, {"msaa4", "r.MSAA 4; r.FXAA 0"},
                           {"msaa8", "r.MSAA 8; r.FXAA 0"}};
    for (const auto& mode : modes) {
        errors.push_back(EdgeError(exact, shot(mode[0], mode[1]), width));
        std::cout << "  " << std::setw(10) << mode[0] << ": error on edges " << errors.back() << ", scene " << loop.engine.gpuProfiler.Milliseconds(FGpuProfiler::Scene) << " ms\n";
    }
    CHECK(errors[1] < errors[0] * .75 && errors[4] < errors[0] * .4 && errors[5] < errors[4]);
    // Half the resolution shows the same scene, also in a part of the window and with the occlusion test.
    const auto whole = loop.engine.editorViewport;
    for (const char* occlusion : {"r.Occlusion 0", "r.Occlusion 2"}) for (const char* samples : {"r.MSAA 1", "r.MSAA 4"}) {
        Set(occlusion); Set(samples); Set("r.RenderScale 1");
        loop.engine.editorViewport = {{313, 91}, {1101, 655}};
        loop.Run(6);
        const auto full = loop.Picture();
        Set("r.RenderScale 0.5");
        loop.Run(6);
        const auto half = Compare(full, loop.Picture(), 60);
        std::cout << "  half resolution, " << occlusion << ", " << samples << ": changed pixels " << half.share << "\n";
        CHECK(half.share < .004 && loop.engine.sceneStats.visible == objects.size());
        loop.engine.editorViewport = whole;
    }
    Set("r.Occlusion 1"); Set("r.RenderScale 1"); Set("r.MSAA 8; r.FXAA 1");
    // A target that cannot be reached leads to the lowest scale, an easy one back to the full picture.
    Set("r.DynamicResolution 1; r.TargetFps 500; r.MinRenderScale 0.5");
    auto city = City();
    loop.lights = 8;
    loop.lodPixels = 0;
    loop.Rebuild(city);
    loop.camera.target = {0, 0, -40}; loop.camera.pitch = .9f; loop.camera.distance = 60;
    loop.Run(400);
    const float low = loop.engine.targets.Scale();
    const double slow = loop.engine.gpuProfiler.Milliseconds(FGpuProfiler::Scene);
    Set("r.TargetFps 10");
    loop.Run(400);
    std::cout << "  dynamic resolution: scale " << low << " with " << slow << " ms, then " << loop.engine.targets.Scale() << "\n";
    CHECK(loop.engine.targets.Scale() == 1);
    Set("r.DynamicResolution 0; r.TargetFps 60");
    loop.lights = 0;
    loop.lodPixels = 1;
}
void Light(FRenderLoop& loop) {
    // Every point of a slice of the view has to lie inside of its map, and so has everything between it and the sun.
    for (const bool ortho : {false, true}) for (int i = 0; i < 40; ++i) {
        BPP::SceneEditor::Camera camera;
        camera.yaw = float(i) * .7f; camera.pitch = std::sin(float(i)) * 1.4f; camera.distance = 1 + float(i); camera.ortho = ortho; camera.target = {i, 0, -i * 2};
        FShadowView view;
        view.view = camera.View(); view.proj = camera.Projection(1.7f);
        view.toSun = {std::cos(float(i)), .1f + i * .05f, .3f};
        view.cascades = uint32_t(1 + i % 4); view.distance = 80; view.top = 500;
        const auto fit = FShadowMaps::Fit(view);
        const auto back = glm::inverse(view.proj * view.view);
        bool inside = true, ordered = true;
        float before = -1e9f;
        for (uint32_t c = 0; c < view.cascades; ++c) {
            ordered = ordered && fit.ends[int(c)] > before;
            for (int s = 0; s < 64; ++s) {
                const auto at = [&](float z) { const auto p = back * glm::vec4((s & 7) / 3.5f - 1, (s >> 3) / 3.5f - 1, z, 1); return glm::vec3(p) / p.w; };
                const auto a = at(0), b = at(1);
                const float za = -(view.view * glm::vec4(a, 1)).z, zb = -(view.view * glm::vec4(b, 1)).z, wanted = glm::mix(c ? before : za, fit.ends[int(c)], .5f);
                const auto p = fit.matrices[c] * glm::vec4(glm::mix(a, b, (wanted - za) / (zb - za)), 1);
                inside = inside && std::abs(p.x) <= 1.01f && std::abs(p.y) <= 1.01f && p.z >= -.001f && p.z <= 1.001f;
            }
            before = fit.ends[int(c)];
        }
        CHECK(inside && ordered);
    }
    Object floor = Box({0, -1, 0}, {40, .1f, 40});
    std::vector<Object> objects{floor};
    for (int i = 0; i < 7; ++i) {
        objects.push_back(Ball(120, 200, 0, {i * 1.2f - 3.6f, -.45f, 0}));
        objects.back().material.roughness = float(i) / 6;
        objects.push_back(objects.back());
        objects.back().data.position.z = -1.5f;
        objects.back().material.metallic = 1;
        objects.back().material.color = {1, .55f, .15f, 1};
        objects.push_back(Box({i * 1.2f - 3.6f, -.6f, -3}, {.7f, .7f, .7f}));
        objects.back().material.color = glm::vec4(glm::mix(glm::vec3(.1f, .5f, 1), glm::vec3(1, .1f, .1f), float(i) / 6), 1);
        objects.back().data.rotation.y = i * 13.f;
    }
    loop.camera = {};
    loop.camera.target = {0, -.5f, -1}; loop.camera.yaw = .3f; loop.camera.pitch = .35f; loop.camera.distance = 7;
    loop.lodPixels = 0;
    loop.Rebuild(objects);
    const auto shot = [&](const char* name, const std::string& settings) { Set(settings.c_str()); loop.Run(6); loop.Save(std::string("build/renderer-test/light-") + name + ".bmp"); return loop.Picture(); };
    const auto plain = shot("none", "r.Shadows 0"), shaded = shot("shadows", "r.Shadows 1");
    size_t darker = 0, brighter = 0;
    for (size_t i = 0; i < plain.size(); ++i) { const int d = int(shaded[i] >> 8 & 255) - int(plain[i] >> 8 & 255); darker += d < -10; brighter += d > 3; }
    std::cout << "  shadows cover " << double(darker) / double(plain.size()) << " of the picture, " << loop.engine.gpuProfiler.Milliseconds(FGpuProfiler::Shadows) << " ms\n";
    CHECK(darker > plain.size() / 100 && darker < plain.size() / 4 && brighter == 0);
    // The prepass and maps that are drawn less often do not change the picture.
    CHECK(Compare(shaded, shot("prepass", "r.DepthPrepass 1"), 2).share < 1e-5);
    CHECK(Compare(shaded, shot("interval", "r.DepthPrepass 0; r.ShadowInterval 4"), 2).share < 1e-5);
    Set("r.ShadowInterval 1");
    // Sky and fog change the background and the distance.
    loop.look.skyTop.w = 1;
    const auto sky = shot("sky", "r.Shadows 1");
    CHECK(Compare(shaded, sky, 20).share > .2);
    loop.look.fogColor.w = .08f; loop.look.fogShape.z = 1;
    CHECK(Compare(sky, shot("fog", "r.Shadows 1"), 10).share > .2);
    loop.look = {};
    // Clear objects let the ones behind them through and cast no shadow.
    for (size_t i = 1; i < objects.size(); i += 3) objects[i].material.color.w = .3f;
    loop.engine.updateObjects(objects);
    CHECK(loop.engine.hasTranslucent && Compare(shaded, shot("glass", "r.Shadows 1"), 10).share > .01);
    // Seen from the sun nothing is in the shadow, also while a coarse mesh glides to the next level.
    std::vector<Object> alone{Ball(60, 90, .06f, {0, 0, 0})};
    alone[0].lod.method = ELodMethod::AveragePosition;
    alone[0].lod.transition = ELodTransition::Smooth;
    alone[0].lod.share = {.1f, .04f, .02f};
    alone[0].lod.distance = {3, 5, 8};
    loop.Rebuild(alone);
    loop.camera = {}; loop.camera.target = {0, 0, 0};
    const glm::vec3 sun = glm::normalize(glm::vec3(.5f, 1, .3f));
    loop.camera.yaw = std::atan2(sun.x, sun.z); loop.camera.pitch = std::asin(sun.y);
    for (const float distance : {2.f, 2.7f, 3.5f, 4.6f, 6.f, 7.5f, 10.f}) for (const float detail : {0.f, 1.f}) {
        loop.lodPixels = detail;
        loop.camera.distance = distance;
        const auto light = shot("sunny", "r.Shadows 0");
        const double wrong = Compare(light, shot("sunny", "r.Shadows 1"), 12).share * double(light.size());
        std::cout << "  coarse levels at " << distance << ": " << loop.engine.sceneStats.triangles << " triangles, " << wrong << " pixels in their own shadow\n";
        CHECK(wrong < 400 / distance);
    }
    loop.lodPixels = 0;
    // Glass looks the same in every order of the objects.
    std::vector<Object> glass;
    for (int i = 0; i < 6; ++i) { glass.push_back(Box({i * .15f, 0, -i * .8f}, {1.5f, 1.5f, .05f})); glass.back().material.color = {i % 3 == 0, i % 3 == 1, i % 3 == 2, .5f}; }
    loop.camera.target = {0, 0, -2}; loop.camera.yaw = .2f; loop.camera.pitch = .1f; loop.camera.distance = 5;
    loop.Rebuild(glass);
    loop.Run(6);
    const auto sorted = loop.Picture();
    loop.Save("build/renderer-test/light-panes.bmp");
    std::reverse(glass.begin(), glass.end());
    loop.Rebuild(glass);
    loop.Run(6);
    CHECK(Compare(sorted, loop.Picture(), 2).share < 1e-5);
    // Many lamps and walls: the prepass lights every pixel once.
    auto walls = Walls();
    loop.Rebuild(walls);
    loop.camera = {}; loop.camera.target = {0, 0, 0}; loop.camera.yaw = 0; loop.camera.pitch = .02f; loop.camera.distance = 3;
    loop.lights = 8;
    Set("r.Occlusion 0; r.DepthPrepass 0");
    loop.Run(60);
    const double without = loop.engine.gpuProfiler.Milliseconds(FGpuProfiler::Scene);
    Set("r.DepthPrepass 1");
    loop.Run(60);
    std::cout << "  200 walls with 8 lamps: " << without << " ms, with the depth prepass " << loop.engine.gpuProfiler.Milliseconds(FGpuProfiler::Scene) << " ms\n";
    Set("r.Occlusion 1; r.DepthPrepass 0");
    loop.lights = 0;
    loop.lodPixels = 1;
}
/** More than 65536 vertices in one mesh. The same surface in small pieces has to look the same. */
void LargeMeshes(FRenderLoop& loop) {
    constexpr int Side = 400, Piece = 100;
    const auto place = [](int x, int y) { const float u = float(x) / Side, v = float(y) / Side; return glm::vec3((u - .5f) * 6, std::sin(u * 25) * std::cos(v * 20) * .15f, (v - .5f) * 6); };
    const auto patch = [&](int left, int top, int count) {
        Object o;
        for (int y = 0; y <= count; ++y) for (int x = 0; x <= count; ++x) {
            const int px = left + x, py = top + y;
            o.vertices.push_back({place(px, py), Pack(glm::normalize(glm::cross(place(px, py + 1) - place(px, py - 1), place(px + 1, py) - place(px - 1, py)))), PackHalf2x16Bits({px * .05f, py * .05f})});
        }
        const uint32_t row = uint32_t(count) + 1;
        for (uint32_t y = 0; y + 1 < row; ++y) for (uint32_t x = 0; x + 1 < row; ++x) { const uint32_t a = y * row + x; for (const uint32_t i : {a, a + row, a + 1, a + 1, a + row, a + row + 1}) o.indices.push_back(i); }
        o.data.radius = 4.5f;
        return o;
    };
    std::vector<Object> small{Box({0, 1.2f, 0}, glm::vec3(1))}, large = small;
    for (int y = 0; y < Side; y += Piece) for (int x = 0; x < Side; x += Piece) small.push_back(patch(x, y, Piece));
    large.push_back(patch(0, 0, Side));
    CHECK(large[1].vertices.size() == 160801);
    loop.look.sunDirection = {.5f, 1, .3f, 1};
    loop.camera.target = {0, .3f, 0}; loop.camera.yaw = .5f; loop.camera.pitch = .5f; loop.camera.distance = 7;
    for (const char* occlusion : {"r.Occlusion 0", "r.Occlusion 2"}) for (const float pixels : {0.f, 1.f}) {
        Set(occlusion);
        loop.lodPixels = pixels;
        loop.Rebuild(small);
        loop.Run(8);
        const auto expected = loop.Picture();
        CHECK(!loop.engine.objbuffers.wideIndices);
        loop.Rebuild(large);
        loop.Run(8);
        CHECK(loop.engine.objbuffers.wideIndices);
        const auto difference = Compare(expected, loop.Picture(), 12);
        std::cout << "  large mesh, " << occlusion << ", error " << pixels << ": " << difference.share * 100 << "% differ, triangles " << loop.engine.sceneStats.triangles << "\n";
        CHECK(difference.share < .01 && loop.engine.sceneStats.visible == 2);
        if (pixels > 0) CHECK(loop.engine.sceneStats.triangles < 150000);
    }
    Set("r.Occlusion 1");
    const auto packed = BPP::Mesh::PackIndices(*loop.engine.objbuffers.meshes[1]);
    const auto& mesh = *loop.engine.objbuffers.meshes[1];
    CHECK(packed.lods[0].indexCount & WideIndices && !(packed.lods[mesh.lodCount - 1].indexCount & WideIndices));
}
void Editing(FRenderLoop& loop) {
    std::vector<Object> objects{Ball(120, 200, .04f, {-.7f, 0, 0}), Ball(120, 200, .04f, {.7f, 0, 0})};
    objects[1].editing = true;
    loop.camera = {};
    loop.camera.target = {0, 0, 0};
    loop.camera.yaw = 0; loop.camera.pitch = .2f; loop.camera.distance = 3;
    const double rebuild = Milliseconds([&] { loop.engine.rebuildScene(objects, loop.hud); });
    loop.Run(4);
    const auto before = loop.Picture();
    CHECK(!loop.engine.updateMesh(0, objects[0].vertices) && !loop.engine.updateMesh(7, objects[0].vertices));
    CHECK(!loop.engine.updateMesh(1, std::vector<Vertex>(3)));
    double update = 0;
    loop.Run(30, [&](int i) {
        for (auto& v : objects[1].vertices) if (v.pos.y > .2f) v.pos.y += .01f;
        const double ms = Milliseconds([&] { CHECK(loop.engine.updateMesh(1, objects[1].vertices)); });
        update += ms / 30;
        (void)i;
    });
    loop.Run(2);
    const auto after = loop.Picture();
    CHECK(Compare(before, after, 40).share > .005);
    loop.Save("build/renderer-test/edited.bmp");
    std::cout << "  24000 triangles: rebuild " << rebuild << " ms, updateMesh " << update << " ms, frame while editing " << loop.total << " ms\n";
    // A complete rebuild shows the same picture.
    loop.engine.rebuildScene(objects, loop.hud);
    loop.Run(4);
    CHECK(Compare(after, loop.Picture(), 16).share < 1e-4);
    // Adding and removing objects copies only what is new.
    objects[1].editing = false;
    loop.Rebuild(objects);
    const auto end = loop.engine.geometry.vertices;
    objects.push_back(objects[0]);
    loop.engine.rebuildScene(objects, loop.hud);
    CHECK(loop.engine.geometry.vertices == end && worldVertexCount == end);
    objects.push_back(Box({0, 1, 0}, {1, 1, 1}));
    loop.engine.rebuildScene(objects, loop.hud);
    CHECK(loop.engine.geometry.vertices == end + 24);
}
}
int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    std::vector<Object> objects{Box({0, 0, 0}, {1, 1, 1})};
    FRenderLoop loop;
    loop.Start(objects, 1920, 1080);
    std::filesystem::create_directories("build/renderer-test");
    if (argc > 1 && !std::strcmp(argv[1], "cost")) Cost(loop);
    else if (argc > 1 && !std::strcmp(argv[1], "bench")) { if (argc > 2) Set(argv[2]); Bench(loop); }
    else {
        CHECK(loop.engine.renderFinishedSemaphores.size() == loop.engine.swapChainImages.size());
        loop.Run(4);
        loop.Resize();
        CHECK(loop.engine.renderFinishedSemaphores.size() == loop.engine.swapChainImages.size());
        loop.Run(12);
        if (argc > 1 && !std::strcmp(argv[1], "large")) { LargeMeshes(loop); loop.Stop(); return Finish("Large meshes"); }
        if (argc > 1 && !std::strcmp(argv[1], "edges")) { Edges(loop); loop.Stop(); return Finish("Edges"); }
        if (argc > 1 && !std::strcmp(argv[1], "light")) { Light(loop); loop.Stop(); return Finish("Light"); }
        Edges(loop);
        Light(loop);
        Detail(loop);
        LodSettings(loop);
        Occlusion(loop);
        Textures(loop);
        Editing(loop);
        LargeMeshes(loop);
        CHECK(FConsole::Get().Execute("r.Stats") && FConsole::Get().Execute("r.Textures"));
        for (const auto& line : FConsole::Get().Output()) if (line.find("riangles") != std::string::npos || line.find("textures,") != std::string::npos) std::cout << "  " << line << "\n";
    }
    loop.Run(4);
    loop.Stop();
    return Finish("Renderer");
}
