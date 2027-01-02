// Materials, lamps, surroundings and picture effects on a real device. Every picture is kept in build/picture-test.
#include "Systems/Check.hpp"
#include "Systems/RenderLoop.hpp"
#include "Core/Systems/Console.hpp"
#include "Engine/Renderer/ComputePass.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include "Engine/Materials/MaterialLibrary.hpp"
#include "Engine/Renderer/ViewModes.hpp"
#include "TextureEngine/TextureChain.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iomanip>

namespace {
void Set(const std::string& line) { CHECK(FConsole::Get().Execute(line)); }
struct FColor3 { double r = 0, g = 0, b = 0; double Sum() const { return r + g + b; } };
using FPicture = std::vector<uint32_t>;
constexpr int Width = 960, Height = 540;
FColor3 Average(const FPicture& p, int x0 = 0, int y0 = 0, int x1 = Width, int y1 = Height) {
    FColor3 c;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) { const auto v = p[size_t(y) * Width + size_t(x)]; c.r += v >> 16 & 255; c.g += v >> 8 & 255; c.b += v & 255; }
    const double n = double(x1 - x0) * (y1 - y0);
    return {c.r / n, c.g / n, c.b / n};
}
double Difference(const FPicture& a, const FPicture& b, int limit) {
    if (a.size() != b.size()) return 1;
    size_t count = 0;
    for (size_t i = 0; i < a.size(); ++i) { int most = 0; for (int k = 0; k < 24; k += 8) most = std::max(most, std::abs(int(a[i] >> k & 255) - int(b[i] >> k & 255))); count += most > limit; }
    return double(count) / double(a.size());
}
/** Sum of the steps between neighbours, high for noise and sharp edges. */
double Roughness(const FPicture& p) {
    double sum = 0;
    for (int y = 1; y < Height; ++y) for (int x = 1; x < Width; ++x) sum += std::abs(int(p[size_t(y) * Width + size_t(x)] >> 8 & 255) - int(p[size_t(y) * Width + size_t(x) - 1] >> 8 & 255));
    return sum / (Width * Height);
}
std::string Texture(const char* name, int size, ETextureUse use, const std::function<glm::vec4(float, float)>& color) {
    std::vector<uint8_t> rgba(size_t(size) * size_t(size) * 4);
    for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) { const auto c = glm::clamp(color((x + .5f) / size, (y + .5f) / size), 0.f, 1.f) * 255.f + .5f; for (int k = 0; k < 4; ++k) rgba[(size_t(y) * size + x) * 4 + size_t(k)] = uint8_t(c[k]); }
    const auto file = BuildTextureFile(rgba.data(), uint32_t(size), uint32_t(size), nullptr, true, use);
    const auto path = std::string("build/picture-test/") + name;
    CHECK(NwxWriteFile(path, file.data(), file.size()));
    return path;
}
Object Shape(BPP::SceneEditor::Primitive kind, glm::vec3 position, glm::vec3 scale, glm::vec3 color, float roughness, float metallic = 0) {
    static BPP::SceneEditor::Scene scene;
    const int i = scene.Create(kind);
    Object o = scene.objects[size_t(i)];
    scene.Remove(i);
    o.data.position = position;
    o.data.scale = scale;
    o.data.selected = 0;
    o.data.texturePair = UINT32_MAX;
    o.material.color = {color * 2.f, 1};    // an object without a texture is gray
    o.material.roughness = roughness;
    o.material.metallic = metallic;
    return o;
}
using BPP::SceneEditor::Primitive;
struct FTest {
    FRenderLoop loop;
    std::vector<Object> objects;
    FPicture Shot(const char* name, int frames = 6) {
        loop.Run(frames);
        loop.Save(std::string("build/picture-test/") + name + ".bmp");
        return loop.Picture();
    }
    void Upload() { loop.Rebuild(objects); }
    void Reset() {
        auto& e = loop.engine;
        e.lamps.clear(); e.probes.clear(); e.post = {}; e.skyPicture = UINT32_MAX;
        loop.look = {};
        loop.camera = {};
        loop.look.shading = {.18f, 1, .24f, 0};
        e.CutCamera();
    }
    double Time(FGpuProfiler::Pass pass) { return loop.engine.gpuProfiler.Milliseconds(pass); }
};

/** Three rows of balls: roughness from left to right for plastic, metal and varnish. */
void Materials(FTest& t) {
    t.Reset();
    t.objects = {Shape(Primitive::Cube, {0, -1.05f, 0}, {14, .1f, 8}, {.3f, .3f, .32f}, .7f)};
    for (int row = 0; row < 3; ++row) for (int i = 0; i < 7; ++i) {
        auto o = Shape(Primitive::Sphere, {(i - 3) * 1.15f, row * 1.1f - .5f, -row * .6f}, glm::vec3(1), row == 1 ? glm::vec3(.95f, .64f, .3f) : glm::vec3(.6f, .05f, .05f), float(i) / 6, row == 1 ? 1.f : 0.f);
        if (row == 2) { o.material.clearCoat = 1; o.material.clearCoatRoughness = .05f; }
        t.objects.push_back(o);
    }
    t.Upload();
    auto& look = t.loop.look;
    look.skyTop.w = 1;
    look.sunDirection = {.5f, .8f, .6f, 3};
    t.loop.camera.target = {0, .5f, 0}; t.loop.camera.yaw = 0; t.loop.camera.pitch = .12f; t.loop.camera.distance = 8;
    t.loop.engine.post.ToneCurve = 4;
    const auto simple = t.Shot("materials-simple");
    t.loop.engine.post.SkyLight = 1;
    const auto real = t.Shot("materials-sky-light");
    CHECK(Difference(simple, real, 6) > .1);
    // A polished ball of metal mirrors the sky: blue above and the ground below.
    const auto project = [&](glm::vec3 p) { const auto q = t.loop.camera.Projection(float(Width) / Height) * t.loop.camera.View() * glm::vec4(p, 1); return glm::ivec2((q.x / q.w * .5f + .5f) * Width, (q.y / q.w * .5f + .5f) * Height); };
    const auto ball = project({-3 * 1.15f, .6f, -.6f});
    const auto above = Average(real, ball.x - 6, ball.y - 26, ball.x + 6, ball.y - 18), below = Average(real, ball.x - 6, ball.y + 16, ball.x + 6, ball.y + 24);
    CHECK(above.b / above.r > below.b / below.r + .05);
    // Rough metal has no sharp highlight, polished plastic has one.
    const auto brightest = [&](glm::ivec2 c) { int most = 0; for (int y = -30; y < 30; ++y) for (int x = -30; x < 30; ++x) most = std::max(most, int(real[size_t(c.y + y) * Width + size_t(c.x + x)] >> 8 & 255)); return most; };
    CHECK(brightest(project({-2 * 1.15f, -.5f, 0})) > brightest(project({3 * 1.15f, -.5f, 0})) + 40);
}
void Maps(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    const auto wave = [](float u, float v) { return .5f + .25f * std::sin(u * 50.27f) + .25f * std::sin(v * 50.27f); };
    const auto normal = e.loadCachedTextureFromGPU(Texture("normal.bc7", 512, ETextureUse::Normal, [&](float u, float v) {
        const float d = .002f; const auto n = glm::normalize(glm::vec3((wave(u - d, v) - wave(u + d, v)) * 5, (wave(u, v + d) - wave(u, v - d)) * 5, 1)); return glm::vec4(n * .5f + .5f, 1); }), true);
    const auto height = e.loadCachedTextureFromGPU(Texture("height.bc7", 512, ETextureUse::Numbers, [&](float u, float v) { return glm::vec4(glm::vec3(wave(u, v)), 1); }), true);
    // Three numbers in one picture, as glTF does it: occlusion, roughness and metal.
    const auto parts = e.loadCachedTextureFromGPU(Texture("parts.bc7", 256, ETextureUse::Numbers, [](float u, float v) { return glm::vec4(v < .5f ? .2f : 1, u < .5f ? .15f : .9f, v < .5f ? 1 : 0, 1); }), true);
    const auto leaf = e.loadCachedTextureFromGPU(Texture("leaf.bc7", 256, ETextureUse::Color, [](float u, float v) { const bool in = glm::length(glm::vec2(u, v) - .5f) < .4f; return glm::vec4(.2f, .7f, .2f, in ? 1 : 0); }));
    const auto glow = e.loadCachedTextureFromGPU(Texture("glow.bc7", 256, ETextureUse::Color, [](float u, float) { return glm::vec4(u < .5f ? glm::vec3(1, .3f, 0) : glm::vec3(0), 1); }));
    const auto numbers = e.loadCachedTextureFromGPU("build/picture-test/glow.bc7", true);
    CHECK(normal != UINT32_MAX && height != UINT32_MAX && parts != UINT32_MAX && leaf != UINT32_MAX && glow != UINT32_MAX && numbers != glow);
    CHECK(e.textures.Info(normal)->bNumbers && !e.textures.Info(glow)->bNumbers);
    auto wall = [&](float x) { auto o = Shape(Primitive::Cube, {x, 0, 0}, {1.8f, 1.8f, .1f}, {.55f, .5f, .45f}, .6f); return o; };
    t.objects = {wall(-3), wall(-1), wall(1), wall(3)};
    t.Upload();
    auto& camera = t.loop.camera;
    camera.target = {0, 0, 0}; camera.yaw = .5f; camera.pitch = .1f; camera.distance = 8;
    t.loop.look.sunDirection = {-.9f, .35f, .5f, 3};
    const auto flat = t.Shot("maps-none");
    t.objects[0].material.SetMap(EMaterialMap::Normal, normal);
    t.objects[1].material.SetMap(EMaterialMap::Normal, normal);
    t.objects[1].material.SetMap(EMaterialMap::Height, height);
    t.objects[1].material.height = .08f;
    t.objects[2].material.metallic = t.objects[2].material.roughness = 1;
    t.objects[2].material.SetMap(EMaterialMap::Occlusion, parts, 0);
    t.objects[2].material.SetMap(EMaterialMap::Roughness, parts, 1);
    t.objects[2].material.SetMap(EMaterialMap::Metallic, parts, 2);
    t.objects[3].material.SetMap(EMaterialMap::Emissive, glow);
    t.objects[3].material.emission = 1;
    t.loop.engine.updateObjects(t.objects);
    for (int i = 0; i < 300 && !e.textures.IsIdle(); ++i) { t.loop.Run(1); Sleep(1); }
    const auto maps = t.Shot("maps");
    CHECK(Difference(flat, maps, 8) > .1 && Roughness(maps) > Roughness(flat) * 1.5);
    // Metal is 1 in the upper half of the third wall. Its number was multiplied with the map.
    const auto polished = Average(maps, 500, 205, 540, 255), rough = Average(maps, 575, 205, 615, 255), plastic = Average(maps, 500, 295, 615, 335);
    CHECK(rough.r > polished.r + 40 && plastic.r > rough.r + 60);
    // Bumps that were made for DirectX are turned around.
    t.objects[0].material.flags |= MaterialFlipGreen;
    e.updateObjects(t.objects);
    CHECK(Difference(maps, t.Shot("maps-directx"), 8) > .01);

    // Holes, a visible back, and shadows with holes.
    t.objects = {Shape(Primitive::Cube, {0, -1.2f, 0}, {8, .1f, 8}, {.6f, .6f, .6f}, .9f), Shape(Primitive::Cube, {0, .2f, 0}, {2, 2, .02f}, glm::vec3(.5f), .8f)};
    t.objects[1].data.texturePair = leaf;
    t.objects[1].material.color = glm::vec4(1);
    t.objects[1].material.flags = MaterialMasked;
    t.loop.look.sunDirection = {.2f, .8f, .9f, 2};
    t.Upload();
    camera.yaw = .3f; camera.pitch = .3f; camera.distance = 6;
    CHECK(e.objbuffers.special && e.objbuffers.masked && !e.hasTranslucent);
    const auto holes = t.Shot("holes", 12);
    t.objects[1].material.flags = 0;
    e.updateObjects(t.objects);
    CHECK(e.hasTranslucent && !e.objbuffers.special);
    CHECK(Difference(holes, t.Shot("holes-glass", 12), 8) > .005);
    for (const char* occlusion : {"r.Occlusion 0", "r.Occlusion 2"}) {
        Set(occlusion);
        t.objects[1].material.flags = MaterialMasked | MaterialTwoSided;
        e.updateObjects(t.objects);
        CHECK(Difference(holes, t.Shot("holes-both", 12), 8) < .002);
    }
    Set("r.Occlusion 1");
}
std::vector<Object> Room() {
    std::vector<Object> o{Shape(Primitive::Cube, {0, -1, 0}, {12, .1f, 12}, {.5f, .5f, .5f}, .5f), Shape(Primitive::Cube, {0, 1, -4}, {12, 4, .1f}, {.6f, .55f, .5f}, .8f), Shape(Primitive::Cube, {-4, 1, 0}, {.1f, 4, 12}, {.6f, .2f, .15f}, .8f)};
    for (int i = 0; i < 5; ++i) o.push_back(Shape(i % 2 ? Primitive::Sphere : Primitive::Cube, {i * 1.4f - 2.6f, -.45f, (i % 3) * 1.f - 1.5f}, glm::vec3(1), glm::vec3(.35f + i * .1f, .5f, .7f - i * .1f), .3f + i * .1f));
    return o;
}
void Lamps(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    t.objects = Room();
    t.Upload();
    auto& camera = t.loop.camera;
    camera.target = {0, 0, -1}; camera.yaw = .5f; camera.pitch = .35f; camera.distance = 8;
    t.loop.look.sunDirection.w = 0;
    t.loop.look.shading.x = .03f;
    FSceneLight point;
    point.position = {.5f, 1.6f, .5f}; point.range = 9; point.power = 2.5f; point.id = 1;
    e.lamps = {point};
    const auto open = t.Shot("lamp-point");
    e.lamps[0].shadows = true;
    const auto shaded = t.Shot("lamp-point-shadow", 8);
    CHECK(Difference(open, shaded, 8) > .02 && Average(shaded).Sum() < Average(open).Sum());
    CHECK(e.lampAtlas.Views().size() == 6 && e.lampAtlas.NumWaiting() == 0);
    e.lamps[0].softness = .35f;
    CHECK(Difference(shaded, t.Shot("lamp-point-soft", 8), 5) > .005);

    // Nothing is drawn again while nothing moves, and everything that the lamp reaches when something does.
    auto spot = point;
    spot.type = ELightType::Spot; spot.shadows = true; spot.direction = glm::normalize(glm::vec3(-.2f, -1, -.4f)); spot.right = glm::normalize(glm::cross(spot.direction, glm::vec3(0, 0, 1)));
    spot.position = {0, 3, .6f}; spot.power = 6; spot.inner = 20; spot.outer = 30; spot.id = 2;
    e.lamps = {spot};
    const auto cone = t.Shot("lamp-spot", 8);
    CHECK(e.lampAtlas.Views().size() == 1 && Average(cone, 0, 0, 100, 100).Sum() < Average(cone).Sum());
    t.objects[5].data.position.y += 1;
    e.updateObjects(t.objects);
    CHECK(e.lampAtlas.NumWaiting() == 1);
    CHECK(Difference(cone, t.Shot("lamp-spot-moved", 4), 8) > .004 && e.lampAtlas.NumWaiting() == 0);
    const auto stripes = e.loadCachedTextureFromGPU(Texture("stripes.bc7", 128, ETextureUse::Color, [](float u, float) { return glm::vec4(glm::vec3(int(u * 8) % 2 ? 1.f : .05f), 1); }));
    e.lamps[0].picture = stripes;
    CHECK(Difference(cone, t.Shot("lamp-spot-picture", 8), 12) > .02);

    FSceneLight area;
    area.type = ELightType::Area; area.position = {0, 2.4f, 1}; area.direction = {0, -1, 0}; area.width = 3; area.height = .4f; area.range = 9; area.power = 3; area.id = 3;
    e.lamps = {area};
    const auto window = t.Shot("lamp-area");
    CHECK(Average(window).Sum() > 40);
    e.lamps[0].shadows = true; e.lamps[0].softness = .5f;
    CHECK(Difference(window, t.Shot("lamp-area-shadow", 8), 6) > .02);

    // Many lamps: sorted into boxes of the view, the picture is the same and faster.
    e.lamps.clear();
    for (int i = 0; i < 200; ++i) { auto l = point; l.position = {(i % 20) * .6f - 5.7f, -.6f + (i % 3) * .5f, (i / 20) * .9f - 3.8f}; l.range = 1.3f; l.power = .8f; l.id = uint32_t(10 + i); l.color = {.3f + .7f * float(i % 3 == 0), .3f + .7f * float(i % 3 == 1), .3f + .7f * float(i % 3 == 2)}; e.lamps.push_back(l); }
    Set("r.LightClusters 0");
    const auto all = t.Shot("lamps-all", 60);
    const double slow = t.Time(FGpuProfiler::Scene);
    Set("r.LightClusters 1");
    const auto sorted = t.Shot("lamps-sorted", 60);
    std::cout << "  200 lamps: " << slow << " ms, sorted " << t.Time(FGpuProfiler::Scene) + t.Time(FGpuProfiler::Effects) << " ms, " << Difference(all, sorted, 2) * 100 << "% differ\n";
    CHECK(Difference(all, sorted, 2) < 1e-4 && t.Time(FGpuProfiler::Scene) + t.Time(FGpuProfiler::Effects) < slow);
    // More shadows than the map has room for.
    for (auto& l : e.lamps) l.shadows = true;
    t.loop.Run(20);
    CHECK(e.lampAtlas.Views().size() <= MaxLampViews && !e.lampAtlas.Views().empty());
}
void Surroundings(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    // Bright light from one side, far above white.
    constexpr int W = 256, H = 128;
    std::vector<float> rgb(size_t(W) * H * 3);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { const bool sun = std::abs(x - 192) < 12 && std::abs(y - 40) < 12; const auto c = sun ? glm::vec3(40, 30, 15) : y < H / 2 ? glm::vec3(.25f, .4f, .8f) : glm::vec3(.2f, .15f, .1f); for (int k = 0; k < 3; ++k) rgb[(size_t(y) * W + x) * 3 + size_t(k)] = c[k]; }
    const auto file = BuildLightFile(rgb.data(), W, H);
    CHECK(NwxWriteFile("build/picture-test/light.bc7", file.data(), file.size()));
    FTextureInfo info;
    std::vector<uint8_t> blocks;
    std::vector<float> back;
    CHECK(ReadTextureInfo("build/picture-test/light.bc7", info) && info.bLight && ReadTextureLevels("build/picture-test/light.bc7", info, 0, 1, blocks) && UnpackLight(blocks.data(), W, H, back));
    double error = 0;
    for (size_t i = 0; i < rgb.size(); ++i) error = std::max(error, std::abs(double(back[i]) - rgb[i]) / (rgb[i] + .05));
    std::cout << "  light in BC6H: largest error " << error * 100 << "%\n";
    CHECK(error < .08);
    t.objects = Room();
    for (auto& o : t.objects) if (&o > &t.objects[2]) { o.material.roughness = .1f; o.material.metallic = 1; }
    t.Upload();
    auto& camera = t.loop.camera;
    camera.target = {0, 0, -1}; camera.yaw = .5f; camera.pitch = .3f; camera.distance = 7;
    t.loop.look.sunDirection.w = 0;
    t.loop.look.skyTop.w = 1;
    e.post.SkyLight = 1;
    const auto painted = t.Shot("surroundings-sky", 8);
    e.skyPicture = e.loadCachedTextureFromGPU("build/picture-test/light.bc7");
    CHECK(e.skyPicture != UINT32_MAX);
    e.post.ToneCurve = 4;
    const auto picture = t.Shot("surroundings-picture", 12);
    CHECK(Difference(painted, picture, 10) > .3);
    // A probe shows the red wall in the mirrors, which the sky does not know.
    FSceneProbe probe;
    probe.position = {0, .5f, 0}; probe.half = {4, 1.6f, 4}; probe.fade = .3f; probe.id = 1;
    e.probes = {probe};
    CHECK(e.NumProbesWaiting() == 1);
    const auto mirrored = t.Shot("surroundings-probe", 8);
    CHECK(e.NumProbesWaiting() == 0 && Difference(picture, mirrored, 10) > .02);
    e.probes[0].position.y = .8f;
    t.loop.Run(1);
    CHECK(e.NumProbesWaiting() == 0);
}
void Effects(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    t.objects = Room();
    t.objects[0].material.roughness = .08f;
    t.objects[4].material.emission = 6;
    t.Upload();
    auto& camera = t.loop.camera;
    camera.target = {0, 0, -1}; camera.yaw = .5f; camera.pitch = .3f; camera.distance = 7;
    t.loop.look.skyTop.w = 1;
    t.loop.look.sunDirection = {.6f, .7f, .7f, 2};
    e.post.ToneCurve = 4;
    e.post.SkyLight = 1;
    const auto plain = t.Shot("effects-none", 12);
    const double scene = t.Time(FGpuProfiler::Scene);
    const struct { const char* name; std::function<void(FPostProcess&)> set; double least; const char* off; } effects[]{
        {"occlusion", [](FPostProcess& p) { p.AmbientOcclusion = 2; }, .03, "r.AmbientOcclusion 0"}, {"reflections", [](FPostProcess& p) { p.Reflections = 1; }, .01, "r.ScreenReflections 0"},
        {"soft", [](FPostProcess& p) { p.SoftShadows = .15f; }, .002, "r.SoftShadows 0"},
        {"bloom", [](FPostProcess& p) { p.Bloom = 1; }, .03, "r.Bloom 0"}, {"flare", [](FPostProcess& p) { p.LensFlare = 2; }, .01, "r.Bloom 0"}, {"focus", [](FPostProcess& p) { p.FocusDistance = 3; p.FocusRange = .5f; }, .02, "r.DepthOfField 0"},
        {"vignette", [](FPostProcess& p) { p.Vignette = 1; }, .1, nullptr}, {"grain", [](FPostProcess& p) { p.Grain = 1; }, .05, nullptr}, {"fringes", [](FPostProcess& p) { p.ChromaticAberration = 2; }, .005, nullptr},
        {"colors", [](FPostProcess& p) { p.Saturation = 0; p.Contrast = 1.3f; p.Temperature = .4f; }, .3, nullptr}, {"exposure", [](FPostProcess& p) { p.Exposure = 1.5f; }, .5, nullptr}};
    const auto usual = e.post;
    for (const auto& effect : effects) {
        e.post = usual;
        effect.set(e.post);
        const auto with = t.Shot((std::string("effect-") + effect.name).c_str(), 24);
        const double share = Difference(plain, with, 4);
        std::cout << "  " << std::left << std::setw(12) << effect.name << std::right << std::fixed << std::setprecision(2) << share * 100 << "% changed, scene " << t.Time(FGpuProfiler::Scene) << " ms (" << scene << " without), picture " << t.Time(FGpuProfiler::Picture) << " ms\n";
        CHECK(share > effect.least);
        if (!effect.off) continue;
        // Without the permission of the computer the picture is the same as before.
        const std::string line = effect.off, name = line.substr(0, line.find(' '));
        Set(line);
        CHECK(Difference(plain, t.Shot("effect-off", 12), 4) < .002);
        Set(name + " 1");
    }
    e.post = usual;
    // Contact shadows are most visible where the shadow map is off.
    Set("r.Shadows 0");
    const auto bare = t.Shot("contact-none", 12);
    e.post.ContactShadows = .5f;
    const auto contact = t.Shot("contact", 12);
    std::cout << "  contact shadows " << Difference(bare, contact, 6) * 100 << "%\n";
    CHECK(Difference(bare, contact, 6) > .001 && Average(contact).Sum() < Average(bare).Sum());
    Set("r.Shadows 1");
    e.post = usual;
    // Black and white has no colors.
    e.post.Saturation = 0;
    const auto gray = Average(t.Shot("effect-gray"));
    CHECK(std::abs(gray.r - gray.b) < 1.5 && std::abs(gray.r - gray.g) < 1.5);
    // The eye finds the same brightness for a dark and a bright scene.
    e.post = usual;
    e.post.AutoExposure = 1; e.post.ExposureSpeed = 20; e.post.MinExposure = -8; e.post.MaxExposure = 8;
    t.loop.engine.frameSeconds = .1f;
    double brightness[2];
    for (int i = 0; i < 2; ++i) { t.loop.look.shading.y = i ? 4.f : .25f; brightness[i] = Average(t.Shot(i ? "eye-bright" : "eye-dark", 80)).Sum(); }
    std::cout << "  eye: " << brightness[0] << " and " << brightness[1] << "\n";
    CHECK(std::abs(brightness[0] - brightness[1]) < 25 && brightness[0] > 100);
    t.loop.look.shading.y = 1;
    e.post = usual;
    // Rays of light in fog, with and without the volume.
    t.loop.look.fogColor = {.7f, .75f, .8f, .06f};
    const auto fog = t.Shot("fog-simple");
    e.post.VolumetricFog = 1;
    e.post.FogDistance = 30;
    const auto rays = t.Shot("fog-volume", 12);
    std::cout << "  fog volume: " << t.Time(FGpuProfiler::Effects) << " ms\n";
    CHECK(Difference(fog, rays, 6) > .1);
    t.loop.look.fogColor.w = 0;
    e.frameSeconds = 1 / 60.f;
    // Movement leaves a trace only while the camera moves.
    e.post = usual;
    e.post.MotionBlur = 1;
    CHECK(Difference(plain, t.Shot("motion-still", 12), 4) < .002);
    t.loop.Run(4, [&](int) { camera.yaw += .03f; });
    const auto moving = t.loop.Picture();
    t.loop.Save("build/picture-test/motion.bmp");
    t.loop.Run(3);
    const auto still = t.loop.Picture();
    std::cout << "  motion blur: " << Difference(moving, still, 6) * 100 << "% differ, edges " << Roughness(moving) << " and " << Roughness(still) << "\n";
    // The picture with the trace shows the same moment, so only its edges are different.
    CHECK(Difference(moving, still, 6) > .01 && Roughness(moving) < Roughness(still));
}
void Temporal(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    t.objects = Room();
    t.Upload();
    auto& camera = t.loop.camera;
    camera.target = {0, 0, -1}; camera.yaw = .5f; camera.pitch = .3f; camera.distance = 7;
    t.loop.look.skyTop.w = 1;
    e.post.ToneCurve = 4;
    Set("r.MSAA 1; r.FXAA 0; r.RenderScale 2");
    // The best picture: every pixel of the window from four of the scene, averaged by eight samples.
    Set("r.MSAA 8");
    const auto best = t.Shot("edges-best", 8);
    Set("r.RenderScale 1; r.MSAA 1");
    const auto error = [&](const FPicture& p) { double sum = 0; for (size_t i = 0; i < p.size(); ++i) for (int k = 0; k < 24; k += 8) { const double d = double(p[i] >> k & 255) - double(best[i] >> k & 255); sum += d * d; } return std::sqrt(sum / double(p.size()) / 3); };
    const double none = error(t.Shot("edges-none", 8));
    Set("r.TAA 1");
    const double temporal = error(t.Shot("edges-temporal", 60));
    CHECK(e.targets.Quality().velocity && e.targets.Samples() == VK_SAMPLE_COUNT_1_BIT);
    std::cout << "  error of edges: " << none << " without, " << temporal << " temporal, " << t.Time(FGpuProfiler::Picture) << " ms\n";
    CHECK(temporal < none * .7);
    // Half of the pixels per side: the temporal way has more detail than both others.
    Set("r.RenderScale 0.5");
    const double half = error(t.Shot("half-temporal", 90));
    Set("r.TAA 0; r.Upscaler 0");
    const double even = error(t.Shot("half-even", 8));
    Set("r.Upscaler 1");
    const double along = error(t.Shot("half-along-edges", 8));
    std::cout << "  half resolution: evenly " << even << ", along edges " << along << ", temporal " << half << "\n";
    CHECK(along < even && half < along);
    // A moving object does not leave a trace behind.
    Set("r.RenderScale 1; r.TAA 1");
    t.loop.Run(20);
    t.loop.Run(20, [&](int) { t.objects[4].data.position.x += .05f; e.updateObjects(t.objects); });
    const auto moving = t.loop.Picture();
    t.loop.Save("build/picture-test/temporal-moving.bmp");
    e.CutCamera();
    const auto still = t.Shot("temporal-arrived", 40);
    std::cout << "  behind a moving object " << Difference(moving, still, 24) * 100 << "% differ\n";
    CHECK(Difference(moving, still, 24) < .012);
    Set("r.TAA 0; r.MSAA 8; r.FXAA 1");
}
/** Materials made of nodes on the graphics card. */
void Graphs(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    auto& library = FMaterialLibrary::Get();
    const auto ready = [&] { const auto start = std::chrono::steady_clock::now(); for (int i = 0; i < 14000; ++i) { t.loop.Run(1); if (i > 1 && !e.isCompilingMaterials()) { std::cout << "  compiled in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n"; return true; } Sleep(3); } return false; };
    const auto surface = [](FMaterialGraph& g) { return g.Nodes[0].Id; };
    const auto color = [](double r, double g, double b) { auto a = FJson::Array(); for (const double v : {r, g, b}) a.Add(v); return a; };
    // Checker of red and a parameter, and a hole in the middle of nothing.
    auto checker = FMaterialGraph::Create();
    const auto squares = checker.Add("Checker", {0, 0}), tint = checker.Add("Vector Parameter", {0, 200}), mix = checker.Add("Lerp", {300, 0});
    checker.Find(tint)->Values.Set("Name", "Tint");
    checker.Find(tint)->Values.Set("Value", color(0, 0, 1));
    checker.Find(mix)->Values.Set("A", color(1, 0, 0));
    CHECK(checker.Connect(squares, 0, mix, 2).empty() && checker.Connect(tint, 0, mix, 1).empty() && checker.Connect(mix, 0, surface(checker), 0).empty());
    const auto program = CompileMaterial(checker);
    CHECK(program.IsValid());
    const auto id = library.Graph("Checker", program);
    t.objects = {Shape(Primitive::Cube, {-1.2f, 0, 0}, {2, 2, .1f}, glm::vec3(.3f), .9f), Shape(Primitive::Cube, {1.2f, 0, 0}, {2, 2, .1f}, glm::vec3(.3f), .9f)};
    t.loop.camera.yaw = 0; t.loop.camera.pitch = 0; t.loop.camera.distance = 6; t.loop.camera.target = {0, 0, 0};
    t.loop.look.sunDirection = {.1f, .3f, 1, 2};
    t.Upload();
    const auto plain = t.Shot("graph-none");
    for (auto& o : t.objects) { o.material.graph = id; o.material.parameters = library.Parameters(id, {}); }
    t.objects[1].material.parameters = library.Parameters(id, [&] { auto j = FJson::Object(); j.Set("Tint", color(0, 1, 0)); return j; }(), 77);
    e.updateObjects(t.objects);
    CHECK(e.objbuffers.graphs && ready());
    CHECK(library.Error(id).empty());
    const auto drawn = t.Shot("graph-checker");
    CHECK(Difference(plain, drawn, 10) > .1);
    const auto left = Average(drawn, 280, 180, 440, 360), right = Average(drawn, 520, 180, 680, 360);
    CHECK(left.r > left.g * 2 && left.b > left.g * 2 && right.r > right.b * 2 && right.g > right.b * 2);
    // Another value of a parameter needs no new shader.
    const auto revision = library.CodeRevision();
    library.Parameters(id, [&] { auto j = FJson::Object(); j.Set("Tint", color(0, 0, 0)); return j; }(), 77);
    CHECK(library.CodeRevision() == revision);
    const auto dark = Average(t.Shot("graph-parameter"), 520, 180, 680, 360);
    CHECK(dark.g < right.g * .7 && dark.r > dark.g * 1.5);
    // Moving coordinates change the picture without any input.
    auto moving = checker;
    const auto panner = moving.Add("Panner", {-200, 0});
    moving.Find(panner)->Values.Set("Speed U", 1.0);
    CHECK(moving.Connect(panner, 0, squares, 0).empty());
    const auto second = library.Graph("Moving", CompileMaterial(moving));
    t.objects[0].material.graph = second; t.objects[0].material.parameters = library.Parameters(second, {});
    e.updateObjects(t.objects);
    e.frameSeconds = .02f;
    CHECK(library.IsAnimated() && ready());
    const auto first = t.Shot("graph-moving-1", 3);
    CHECK(Difference(first, t.Shot("graph-moving-2", 3), 10) > .02);
    // Own code with a mistake is pink, and the other materials stay as they are.
    auto broken = FMaterialGraph::Create();
    const auto code = broken.Add("Custom Code", {0, 0});
    broken.Find(code)->Values.Set("Code", "return vec3(nothing);");
    CHECK(broken.Connect(code, 0, surface(broken), 0).empty());
    const auto third = library.Graph("Broken", CompileMaterial(broken));
    t.objects[0].material.graph = third; t.objects[0].material.parameters = 0;
    e.updateObjects(t.objects);
    CHECK(ready() && library.Error(third).find("nothing") != std::string::npos && library.Error(id).empty());
    const auto pink = t.Shot("graph-broken");
    const auto wrong = Average(pink, 280, 180, 440, 360), fine = Average(pink, 520, 180, 680, 360);
    CHECK(wrong.r > wrong.g * 2 && std::abs(fine.r - dark.r) < 3);
    // Every kind of node becomes working code, also with the changing numbers of an editor.
    for (const bool live : {false, true}) for (const auto& type : MaterialNodeTypes()) {
        if (type.Outputs.empty() || type.Name == "Function" || type.Name == "Function Input") continue;
        auto one = FMaterialGraph::Create();
        const auto node = one.Add(type.Name, {0, 0}), wave = one.Add("World Position", {-200, 0});
        if (type.Name == "Custom Code") one.Find(node)->Values.Set("Code", "if (a.x > 0.5) { return b.xyz; }\nreturn i.normal;");
        if (type.Name == "Texture Sample" || type.Name == "Normal Map") one.Find(node)->Values.Set("Name", "Picture");
        for (int i = 0; i < int(type.Inputs.size()); i += 2) one.Connect(wave, 0, node, i);
        one.Connect(node, 0, surface(one), type.Name == "Normal Map" ? 6 : 0);
        const auto result = CompileMaterial(one, {}, live);
        CHECK(result.IsValid());
        t.objects[0].material.graph = library.Graph(type.Name, result);
    }
    e.updateObjects(t.objects);
    CHECK(ready());
    for (uint32_t i = 1; i <= library.NumGraphs(); ++i) if (i != third && !library.Error(i).empty()) { std::cout << library.NameOf(i) << ": " << library.Error(i) << "\n"; CHECK(false); }
    // Holes and glass.
    auto holes = FMaterialGraph::Create();
    const auto pattern = holes.Add("Checker", {0, 0});
    int opacity = 0;
    for (const auto& pins = FindMaterialNode("Surface")->Inputs; opacity < int(pins.size()) && pins[size_t(opacity)].Name != "Opacity";) ++opacity;
    CHECK(holes.Connect(pattern, 0, surface(holes), opacity).empty());
    const auto open = library.Graph("Holes", CompileMaterial(holes));
    for (auto& o : t.objects) { o.material.graph = open; o.material.parameters = 0; o.material.flags = MaterialMasked; }
    t.objects[1].material.flags = MaterialTranslucent;
    e.updateObjects(t.objects);
    CHECK(e.hasTranslucent && ready());
    CHECK(Difference(plain, t.Shot("graph-holes"), 10) > .05);
    // The picture of an editor.
    e.preview.object = Shape(Primitive::Sphere, {}, glm::vec3(1), glm::vec3(.5f), .4f);
    e.preview.object.material.graph = library.Preview(CompileMaterial(checker, {}, true));
    e.preview.object.material.parameters = library.Parameters(e.preview.object.material.graph, {}, 5);
    e.preview.active = true;
    t.Upload();
    CHECK(ready() && e.preview.texture != UINT32_MAX && !e.preview.failed);
    const auto scene = t.Shot("graph-preview");
    e.preview.active = false;
    t.Upload();
    CHECK(Difference(scene, t.Shot("graph-preview-off"), 4) < .001);
}
/** Views that show the parts of a scene instead of its light. */
void Views(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    t.loop.camera.yaw = .3f; t.loop.camera.pitch = .3f; t.loop.camera.distance = 7;
    auto ball = Shape(Primitive::Sphere, {-1.5f, 0, 0}, glm::vec3(1.4f), {.8f, .2f, .2f}, .5f), box = Shape(Primitive::Cube, {1.5f, 0, 0}, glm::vec3(1.6f), {.2f, .7f, .2f}, .5f), behind = Shape(Primitive::Cube, {4.2f, 0, -9}, glm::vec3(1.2f), {.2f, .2f, .8f}, .5f);
    t.objects = {ball, box, behind};
    t.Upload();
    for (int i = 0; i < 3; ++i) { FSceneLight lamp; lamp.position = {1.5f, 2.f + float(i) * .2f, 2}; lamp.range = 3.4f; lamp.power = 2; e.lamps.push_back(lamp); }
    const auto lit = t.Shot("view-lit", 10);
    std::vector<FPicture> pictures;
    for (int mode = 1; mode < ViewModeCount; ++mode) {
        t.loop.look.sceneInfo.w = mode;
        pictures.push_back(t.Shot((std::string("view-") + std::to_string(mode)).c_str(), 8));
        CHECK(Difference(lit, pictures.back(), 8) > .02);
        for (size_t i = 0; i + 1 < pictures.size(); ++i) CHECK(Difference(pictures[i], pictures.back(), 8) > .01);
    }
    const auto of = [&](EViewMode mode) -> const FPicture& { return pictures[size_t(mode) - 1]; };
    // Lines leave most of a surface free, and glass shows what is behind the first box.
    const auto wire = Average(of(EViewMode::Wireframe), 560, 200, 700, 340), full = Average(of(EViewMode::Unlit), 560, 200, 700, 340);
    std::cout << "  wire " << wire.Sum() << " full " << full.Sum() << " lamps " << Average(of(EViewMode::Lights), 280, 220, 380, 320).Sum() << " / " << Average(of(EViewMode::Lights), 580, 180, 680, 230).Sum() << "\n";
    CHECK(wire.g < full.g * .7);
    // The near box is brighter than the far one.
    CHECK(Average(of(EViewMode::Depth), 580, 220, 660, 300).g > 60);
    // Only the box is near the lamps.
    CHECK(Average(of(EViewMode::Lights), 580, 180, 680, 230).Sum() > Average(of(EViewMode::Lights), 280, 220, 380, 320).Sum() + 30);
    // White is the full mesh. With a large tolerance the ball gets simpler and another color.
    const auto simple = Average(of(EViewMode::Levels), 300, 230, 360, 290);
    CHECK(std::abs(simple.r - simple.g) < 6 && std::abs(simple.g - simple.b) < 6);
    t.loop.look.sceneInfo.w = 0;
    CHECK(Difference(lit, t.Shot("view-lit-again", 10), 6) < .002);
}
/** Bones and morph targets: the graphics card and the processor have to agree. */
void Skins(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    auto tube = Shape(Primitive::Cylinder, {-1.2f, 0, 0}, {.6f, 2, .6f}, {.5f, .4f, .3f}, .7f);
    // More rings, so it can bend.
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    constexpr int Rings = 24, Sides = 32;
    for (int y = 0; y <= Rings; ++y) for (int s = 0; s <= Sides; ++s) {
        const float a = float(s) / Sides * 6.2831853f;
        const glm::uvec3 n(glm::clamp(glm::vec3(std::cos(a), 0, std::sin(a)) * .5f + .5f, 0.f, 1.f) * 1023.f + .5f);
        vertices.push_back({{std::cos(a) * .35f, float(y) / Rings * 2 - 1, std::sin(a) * .35f}, n.x | n.y << 10 | n.z << 20, tube.vertices[0].uv});
    }
    for (uint32_t y = 0; y < Rings; ++y) for (uint32_t s = 0; s < Sides; ++s) { const uint32_t a = y * (Sides + 1) + s, b = a + 1, c = a + Sides + 1, d = c + 1; for (const auto i : {a, c, b, b, c, d}) indices.push_back(i); }
    tube.vertices = vertices;
    tube.indices = indices;
    tube.data.scale = glm::vec3(1);
    auto skin = std::make_shared<FSkinData>();
    skin->Joints = {{"Low", glm::translate(glm::mat4(1), glm::vec3(0, 1, 0))}, {"High", glm::mat4(1)}};
    for (const auto& v : vertices) { const auto w = uint16_t(glm::clamp(v.pos.y * 2 + .5f, 0.f, 1.f) * 65535); skin->Vertices.push_back({{0, 1, 0, 0}, {uint16_t(65535 - w), w, 0, 0}}); }
    FSkinData::FMorph fat;
    fat.Name = "Fat";
    for (uint32_t i = 0; i < vertices.size(); ++i) if (vertices[i].pos.y < 0) { fat.Vertices.push_back(i); fat.Position.push_back({vertices[i].pos.x * .6f, 0, vertices[i].pos.z * .6f}); fat.Normal.push_back(glm::vec3(0)); }
    skin->Morphs.push_back(fat);
    skin->Prepare(vertices);
    CHECK(skin->IsValid(vertices.size()) && skin->Reach.size() == 2 && skin->Reach[1] > .9f);
    FSkinPose pose;
    pose.Morphs = {.8f};
    pose.Matrices = {FSkinMatrix(glm::translate(glm::mat4(1), glm::vec3(0, -1, 0)) * skin->Joints[0].ToBone), FSkinMatrix(glm::rotate(glm::mat4(1), 1.f, glm::vec3(0, 0, 1)) * skin->Joints[1].ToBone)};
    pose.Low = {-1.5f, -1.2f, -.7f};
    pose.High = {1, 1.2f, .7f};
    // The same result as an ordinary mesh.
    auto expected = tube;
    SkinVertices(*skin, pose, vertices, expected.vertices);
    auto floor = Shape(Primitive::Cube, {0, -1.1f, 0}, {8, .1f, 8}, {.6f, .6f, .6f}, .9f);
    t.loop.camera.yaw = .4f; t.loop.camera.pitch = .25f; t.loop.camera.distance = 7; t.loop.camera.target = {0, 0, 0};
    t.loop.look.sunDirection = {.5f, .8f, .6f, 2};
    t.objects = {floor, expected};
    t.Upload();
    const auto wanted = t.Shot("skin-expected", 10);
    tube.skin = skin;
    t.objects = {floor, tube};
    t.Upload();
    const auto straight = t.Shot("skin-straight", 10);
    CHECK(Difference(wanted, straight, 10) > .01);
    CHECK(e.setPose(1, pose) && !e.setPose(0, pose));
    const auto bent = t.Shot("skin-bent", 10);
    std::cout << "  processor and graphics card: " << Difference(wanted, bent, 12) * 100 << "% differ\n";
    CHECK(Difference(wanted, bent, 12) < .003);
    // Two characters share the mesh and have different poses. The scene is built again, and the poses are given again.
    auto second = tube;
    second.data.position.x = 1.2f;
    t.objects.push_back(second);
    t.Upload();
    CHECK(e.skinning.draws.size() == 2 && e.setPose(1, pose));
    const auto pair = t.Shot("skin-two", 10);
    CHECK(Difference(pair, bent, 12) > .02);
    // Many characters: only those that moved are calculated.
    t.objects = {floor};
    for (int i = 0; i < 100; ++i) { auto o = tube; o.data.position = {(i % 10) * .9f - 4, 0, (i / 10) * -.9f + 2}; t.objects.push_back(o); }
    t.Upload();
    for (int k = 0; k < 40; ++k) { for (uint32_t i = 1; i <= 100; ++i) e.setPose(i, pose); t.loop.Run(1); }
    CHECK(e.skinning.NumMoved() == 100);
    std::cout << "  100 characters of " << vertices.size() << " vertices: whole picture " << e.gpuProfiler.Total() << " ms\n";
    t.loop.Run(3);
    CHECK(e.skinning.NumMoved() == 0);
    // The levels of detail follow as well.
    t.loop.camera.distance = 60;
    CHECK(Average(t.Shot("skin-far", 10)).Sum() > 10);
}
void Quality(FTest& t) {
    t.Reset();
    auto& e = t.loop.engine;
    t.objects = Room();
    t.Upload();
    t.loop.look.skyTop.w = 1;
    CHECK(PostPreset("Cinematic", e.post) && !PostPreset("Nothing", e.post));
    FSceneLight lamp;
    lamp.position = {0, 2, 0}; lamp.shadows = true; lamp.id = 1; lamp.range = 8;
    e.lamps = {lamp};
    t.loop.camera.distance = 7;
    const auto before = BppEngine::CurrentQuality();
    for (int level = 0; level < 4; ++level) {
        BppEngine::ApplyQuality(level);
        CHECK(BppEngine::CurrentQuality() == level);
        const auto p = t.Shot(("quality-" + std::to_string(level)).c_str(), 40);
        const auto memory = e.memoryUse();
        std::cout << "  quality " << level << ": " << e.gpuProfiler.Total() << " ms, " << memory.first / (1 << 20) << " MB of " << memory.second / (1 << 20) << "\n";
        CHECK(Average(p).Sum() > 20);
    }
    (void)before;
    for (const int precision : {0, 1, 2}) { Set("r.HDR " + std::to_string(precision)); CHECK(Average(t.Shot("precision", 6)).Sum() > 20); }
    // Too slow on purpose: the effects are given up one after another, and come back.
    Set("r.AutoQuality 1; r.TargetFps 500");
    const double full = e.gpuProfiler.Total();
    if (full > 2) { t.loop.Run(170); const double less = e.gpuProfiler.Total(); std::cout << "  automatic: " << full << " ms become " << less << " ms\n"; CHECK(less < full); }
    Set("r.AutoQuality 0; r.TargetFps 60");
    BppEngine::ApplyQuality(3);
    CHECK(e.reloadShaders());
    t.loop.Run(4);
    t.loop.Resize();
    t.loop.Run(6);
    CHECK(Average(t.loop.Picture()).Sum() > 20);
    // Settings survive a file, and nonsense in it does no harm.
    FPostProcess a, b;
    PostPreset("Night", a);
    FJson json;
    CHECK(FJson::Parse(PostToJson(a).ToString(0), json));
    PostFromJson(json, b);
    CHECK(a == b && PostToJson(FPostProcess{}).Size() == 0);
    CHECK(FJson::Parse("{\"Bloom\": 1e9, \"Lift\": [1], \"Unknown\": 3, \"Contrast\": \"x\"}", json));
    PostFromJson(json, b);
    CHECK(b.Bloom <= 4 && std::isfinite(b.Contrast) && MixPost(a, b, 0) == a && MixPost(a, b, 1) == b);
}
}

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    std::filesystem::create_directories("build/picture-test");
    FTest t;
    t.objects = {Shape(Primitive::Cube, {}, glm::vec3(1), {.5f, .5f, .5f}, 1)};
    t.loop.Start(t.objects, Width, Height);
    // The test measures the real size of the picture, which may differ from the wanted one on a small screen.
    CHECK(t.loop.engine.swapChainExtent.width == Width && t.loop.engine.swapChainExtent.height == Height);
    const std::pair<const char*, void (*)(FTest&)> parts[]{{"materials", Materials}, {"maps", Maps}, {"lamps", Lamps}, {"surroundings", Surroundings}, {"effects", Effects}, {"temporal", Temporal}, {"graphs", Graphs}, {"skins", Skins}, {"views", Views}, {"quality", Quality}};
    for (const auto& [name, run] : parts) if (argc < 2 || std::any_of(argv + 1, argv + argc, [name = name](const char* wanted) { return !std::strcmp(wanted, name); })) { std::cout << name << "\n"; run(t); }
    for (const auto& line : t.loop.engine.describeDevice()) std::cout << "  " << line << "\n";
    t.loop.Stop();
    return Finish("Pictures");
}
