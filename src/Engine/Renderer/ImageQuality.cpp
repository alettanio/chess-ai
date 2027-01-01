// Anti-aliasing, size of the scene picture and dynamic resolution.
#include "Engine/Engine.hpp"
#include "Core/Core.h"
#include "Core/Systems/Console.hpp"
#include <algorithm>
#include <cmath>

namespace {
TConsoleVariable<int> CVarMsaa("r.MSAA", 8, "Samples per pixel for smooth edges: 1, 2, 4 or 8. A card with a lower limit uses its best number", ConsoleSave, 1, 8);
TConsoleVariable<int> CVarFxaa("r.FXAA", 1, "Smooth edges in the finished picture while r.MSAA is 1: 0 off, 1 edges, 2 edges and single pixels", ConsoleSave, 0, 2);
TConsoleVariable<float> CVarScale("r.RenderScale", 1.f, "Resolution of the scene. 2 is supersampling, 0.5 draws a quarter of the pixels", ConsoleSave, .25f, 2.f);
TConsoleVariable<float> CVarSharpen("r.Sharpen", 0.f, "Sharpen the scene, for example with a small r.RenderScale", ConsoleSave, 0, 1);
TConsoleVariable<bool> CVarDynamic("r.DynamicResolution", false, "Lower the resolution of the scene while the graphics card is too slow for r.TargetFps", ConsoleSave);
TConsoleVariable<int> CVarTarget("r.TargetFps", 60, "Frame rate that r.DynamicResolution keeps", ConsoleSave, 10, 500);
TConsoleVariable<bool> CVarTemporal("r.TAA", false, "Smooth edges and surfaces over several frames. Replaces r.MSAA and r.FXAA, and gives a small r.RenderScale more detail", ConsoleSave);
TConsoleVariable<int> CVarUpscaler("r.Upscaler", 1, "How a small r.RenderScale is enlarged: 0 evenly, 1 along edges (first part of FSR 1). r.TAA has a way of its own", ConsoleSave, 0, 1);
TConsoleVariable<int> CVarPrecision("r.HDR", 2, "Light of the scene: 0 ends at white and saves memory, 1 without a limit in 32 bits, 2 in 64 bits", ConsoleSave, 0, 2);
TConsoleVariable<float> CVarLeast("r.MinRenderScale", .5f, "Lowest scale of r.DynamicResolution, as a part of r.RenderScale", ConsoleSave, .25f, 1);
}

VkRect2D BppEngine::sceneArea() const {
    return editorViewport.extent.width && editorViewport.extent.height ? editorViewport : VkRect2D{{0, 0}, swapChainExtent};
}
void BppEngine::resizeTargets() {
    const bool temporal = *CVarTemporal && features.independentBlend && features.storageFormats;
    targets.Resize(swapChainExtent, swapChainImageViews, {temporal ? 1u : uint32_t(*CVarMsaa), *CVarScale, temporal, *CVarPrecision});
    effects.Resize(compute, targets.Size(), swapChainExtent);
    const auto size = targets.SceneSize(swapChainExtent);
    occlusion.Resize(targets.DepthImage(), targets.DepthView(), size, targets.Samples() != VK_SAMPLE_COUNT_1_BIT);
    scaleFrames = 0;
}
void BppEngine::updateQuality() {
    if (aaMode != EAntiAliasingMode::Scene) return;
    const auto& now = targets.Quality();
    const bool temporal = *CVarTemporal && features.independentBlend && features.storageFormats;
    const uint32_t samples = temporal ? 1 : targets.Supported(uint32_t(*CVarMsaa));
    if (samples != now.samples || std::abs(*CVarScale - now.scale) > 1e-4f || temporal != now.velocity || *CVarPrecision != now.precision) {
        // A rare change of the settings may wait.
        vkDeviceWaitIdle(device);
        resizeTargets();
        bindDepthPyramid();
        bindEffects();
        if (!temporal && targets.Quality().samples != uint32_t(*CVarMsaa)) CVarMsaa.Set(BppValue(int(targets.Quality().samples)));
        if (targets.Quality().scale != *CVarScale) CVarScale.Set(BppValue(targets.Quality().scale));
        if (targets.Quality().precision != *CVarPrecision) CVarPrecision.Set(BppValue(targets.Quality().precision));
        // Pipelines contain the number of samples.
        overlay.ResetPipelines(device);
        destroyScenePipelines();
        createGraphicsPipeline();
        shadows.CreatePipelines(graphicspipelineLayout, computeDescriptorSetLayout);
    }
    if (!*CVarDynamic) { targets.SetScale(targets.Quality().scale); return; }
    // The time of the scene follows the number of pixels. Measurements arrive late and are averaged, so changes wait for them.
    const double scene = gpuProfiler.Milliseconds(FGpuProfiler::Scene), rest = gpuProfiler.Total() - scene;
    if (++scaleFrames < 20 || scene <= 0) return;
    const double allowed = std::max(1000. / *CVarTarget * .9 - rest, .1), load = scene / allowed;
    if (load < 1 && load > .75) return;
    const float most = targets.Quality().scale;
    const float wanted = std::clamp(targets.Scale() * float(std::sqrt(.88 / load)), most * *CVarLeast, most);
    // Going up in small steps avoids a picture that jumps between two sizes.
    const float next = std::min(wanted, targets.Scale() + most * .1f);
    if (std::abs(next - targets.Scale()) < most * .02f) return;
    targets.SetScale(next);
    scaleFrames = 0;
}
int BppEngine::targetFps() { return *CVarTarget; }
void BppEngine::drawSceneOutput(VkCommandBuffer commands, VkRect2D area, uint32_t frame) {
    FSceneTargets::FOutputInput in;
    const bool lit = frameValues.sceneInfo.w == 0;
    const float scale = targets.Scale();
    in.picture = shown;
    const auto& glow = parts.bloom ? effects.Bloom() : emptyPicture;
    in.glow = {glow.view, compute.Linear()};
    in.exposure = effects.Exposure();
    // Edges with averaged samples are right already. Smoothing them once more makes them worse, see the test Edges.
    in.smooth = targets.Samples() == VK_SAMPLE_COUNT_1_BIT && scale < 1.4f && !parts.temporal ? float(*CVarFxaa) : 0.f;
    in.sharpen = *CVarSharpen;
    auto& look = in.look;
    // 0 cut off, 1 ACES, 2 film, 3 neutral.
    const int curve = !lit ? 0 : post.ToneCurve > .5f ? int(post.ToneCurve + .5f) - 1 : frameValues.shading.w > .5f ? 1 : 0;
    look.film = {lit ? post.Grain : 0.f, float(frameCounter % 1024), lit ? std::exp2(post.Exposure) : 1.f, float(curve)};
    look.glowPlace = {effects.Used(), float(area.extent.width) / float(std::max(area.extent.height, 1u)), *CVarUpscaler && scale < .99f && !parts.temporal && in.smooth < .5f ? 1.f : 0.f};
    look.gain = {1, 1, 1, parts.exposure ? 1.f : 0.f};
    if (lit) {
        look.lens = {parts.bloom ? post.Bloom : 0.f, parts.bloom ? post.LensFlare : 0.f, post.ChromaticAberration, post.Vignette};
        look.lift = {post.Lift, post.Saturation};
        look.gamma = {post.Gamma, post.Contrast};
        look.gain = {post.Gain, look.gain.w};
        // Warmer light has more red and less blue, and keeps its brightness.
        glm::vec3 balance(1 + post.Temperature * .25f + post.Tint * .06f, 1 - post.Tint * .12f, 1 - post.Temperature * .3f + post.Tint * .06f);
        balance /= glm::dot(balance, glm::vec3(.2126f, .7152f, .0722f));
        const FPostProcess usual;
        const bool changed = post.Lift != usual.Lift || post.Gamma != usual.Gamma || post.Gain != usual.Gain || post.Saturation != 1 || post.Contrast != 1 || post.Temperature != 0 || post.Tint != 0;
        look.balance = {balance, changed ? 1.f : 0.f};
    }
    targets.DrawOutput(commands, area, in, frame);
}

// ---- Quality ---------------------------------------------------------------
namespace {
struct FQualityValue { const char* name; double level[4]; };
constexpr FQualityValue QualityValues[]{
    // name                    low   medium high   ultra
    {"r.TAA",                 {0,    0,     0,     0}},
    {"r.MSAA",                {1,    2,     4,     8}},
    {"r.FXAA",                {1,    1,     1,     1}},
    {"r.RenderScale",         {.75,  1,     1,     1}},
    {"r.HDR",                 {1,    1,     2,     2}},
    {"r.AmbientOcclusion",    {0,    1,     1,     2}},
    {"r.ScreenReflections",   {0,    0,     1,     1}},
    {"r.ContactShadows",      {0,    0,     1,     1}},
    {"r.SoftShadows",         {0,    0,     1,     1}},
    {"r.VolumetricFog",       {0,    1,     1,     1}},
    {"r.Bloom",               {1,    1,     1,     1}},
    {"r.DepthOfField",        {0,    1,     1,     1}},
    {"r.MotionBlur",          {0,    1,     1,     1}},
    {"r.SkyLight",            {1,    1,     1,     1}},
    {"r.LampShadows",         {1,    1,     1,     1}},
    {"r.LampShadowSize",      {1024, 2048,  4096,  8192}},
    {"r.ShadowSize",          {1024, 1536,  2048,  4096}},
    {"r.ShadowCascades",      {2,    3,     3,     4}},
    {"r.Anisotropy",          {2,    8,     16,    16}}};
}
void BppEngine::ApplyQuality(int level) {
    level = std::clamp(level, 0, 3);
    for (const auto& v : QualityValues) if (auto* variable = FConsole::Get().Find(v.name)) variable->Set(BppValue(v.level[level]));
}
int BppEngine::CurrentQuality() {
    for (int level = 0; level < 4; ++level) {
        bool same = true;
        for (const auto& v : QualityValues) if (const auto* variable = FConsole::Get().Find(v.name)) same &= std::abs(variable->Value().AsFloat() - v.level[level]) < 1e-3;
        if (same) return level;
    }
    return -1;
}
