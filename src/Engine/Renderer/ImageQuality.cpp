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
TConsoleVariable<float> CVarLeast("r.MinRenderScale", .5f, "Lowest scale of r.DynamicResolution, as a part of r.RenderScale", ConsoleSave, .25f, 1);
}

VkRect2D BppEngine::sceneArea() const {
    return editorViewport.extent.width && editorViewport.extent.height ? editorViewport : VkRect2D{{0, 0}, swapChainExtent};
}
void BppEngine::resizeTargets() {
    targets.Resize(swapChainExtent, swapChainImageViews, {uint32_t(*CVarMsaa), *CVarScale});
    const auto size = targets.SceneSize(swapChainExtent);
    occlusion.Resize(targets.DepthImage(), targets.DepthView(), size, targets.Samples() != VK_SAMPLE_COUNT_1_BIT);
    scaleFrames = 0;
}
void BppEngine::updateQuality() {
    if (aaMode != EAntiAliasingMode::Scene) return;
    const auto& now = targets.Quality();
    const uint32_t samples = targets.Supported(uint32_t(*CVarMsaa));
    if (samples != now.samples || std::abs(*CVarScale - now.scale) > 1e-4f) {
        // A rare change of the settings may wait.
        vkDeviceWaitIdle(device);
        resizeTargets();
        bindDepthPyramid();
        if (targets.Quality().samples != uint32_t(*CVarMsaa)) CVarMsaa.Set(BppValue(int(targets.Quality().samples)));
        if (targets.Quality().scale != *CVarScale) CVarScale.Set(BppValue(targets.Quality().scale));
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
void BppEngine::drawSceneOutput(VkCommandBuffer commands, VkRect2D area) {
    // Edges with averaged samples are right already. Smoothing them once more makes them worse, see the test Edges.
    const float smooth = targets.Samples() == VK_SAMPLE_COUNT_1_BIT && targets.Scale() < 1.4f ? float(*CVarFxaa) : 0.f;
    targets.DrawOutput(commands, area, smooth, *CVarSharpen);
}
