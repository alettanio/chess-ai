// Lamps, light of the surroundings and picture effects: which are wanted, what they need, and where they belong in a frame.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Engine/Engine.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include "Core/Core.h"
#include "Core/Systems/Console.hpp"
#include "Engine/Renderer/CacheFiles.hpp"
#include "Engine/Renderer/GpuMemory.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
TConsoleVariable<int> CVarOcclusionQuality("r.AmbientOcclusion", 1, "Ambient occlusion of scenes that want it: 0 never, 1 half resolution, 2 full resolution", ConsoleSave, 0, 2);
TConsoleVariable<bool> CVarReflections("r.ScreenReflections", true, "Mirrors of what is visible on the screen, in scenes that want them", ConsoleSave);
TConsoleVariable<bool> CVarContact("r.ContactShadows", true, "Small shadows where things touch, in scenes that want them", ConsoleSave);
TConsoleVariable<bool> CVarSoft("r.SoftShadows", true, "Shadows that become softer with the distance, in scenes that want them", ConsoleSave);
TConsoleVariable<bool> CVarBloom("r.Bloom", true, "Glow and lens flares, in scenes that want them", ConsoleSave);
TConsoleVariable<bool> CVarFocus("r.DepthOfField", true, "Blur in front of and behind the focus, in scenes that want it", ConsoleSave);
TConsoleVariable<bool> CVarMotion("r.MotionBlur", true, "Trace of fast movements, in scenes that want it", ConsoleSave);
TConsoleVariable<bool> CVarVolumetric("r.VolumetricFog", true, "Light in fog, in scenes that want it", ConsoleSave);
TConsoleVariable<bool> CVarSky("r.SkyLight", true, "Light and mirrors from the sky and from probes, in scenes that want them", ConsoleSave);
TConsoleVariable<bool> CVarLampShadows("r.LampShadows", true, "Shadows of lamps", ConsoleSave);
TConsoleVariable<int> CVarLampSize("r.LampShadowSize", 4096, "Side of the shadow map that all lamps share, in pixels", ConsoleSave, 512, 8192);
TConsoleVariable<int> CVarLampUpdates("r.LampShadowUpdates", 12, "Most views of lamps that are drawn in one frame. A lamp with shadows in all directions has six", ConsoleSave, 1, int(LampUpdates));
TConsoleVariable<bool> CVarClusters("r.LightClusters", true, "Sort lamps into boxes of the view, so every pixel only looks at those that reach it", ConsoleSave);
TConsoleVariable<bool> CVarAuto("r.AutoQuality", false, "Switch off the most expensive effects while the graphics card is too slow for r.TargetFps", ConsoleSave);

float Halton(uint32_t i, uint32_t base) { float f = 1, r = 0; while (i) { f /= float(base); r += f * float(i % base); i /= base; } return r; }
uint64_t Hash(const void* data, size_t bytes, uint64_t seed) { return BPP::Cache::Hash(std::string(static_cast<const char*>(data), bytes), seed); }
}

void BppEngine::createEffects() {
    compute.Create(device, phyDevice, pipelineCache, ObjectBuffers::FrameSlots);
    effects.Create(device, phyDevice);
    surroundings.Create(device, phyDevice);
    compute.CreateImage(emptyPicture, VK_FORMAT_R16G16B16A16_SFLOAT, 1, 1);
    compute.CreateImage(emptyVolume, VK_FORMAT_R16G16B16A16_SFLOAT, 1, 1, 1, 1, 2);
    compute.CreateImage(emptyCube, VK_FORMAT_R16G16B16A16_SFLOAT, 1, 1, 1, 12, 1, true);
    lampBuffers.resize(ObjectBuffers::FrameSlots);
    for (auto& b : lampBuffers) {
        void* data = nullptr;
        if (createBuffer(sizeof(FGpuLight) * MaxSceneLights + sizeof(FLampView) * MaxLampViews, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b.buffer, b.memory, device, phyDevice) == 0 &&
            vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &data) == VK_SUCCESS) b.data = static_cast<char*>(data);
        else LOG_ERR("could not create the buffer of the lamps");
    }
    graphBuffers.resize(ObjectBuffers::FrameSlots);
    graphBufferRevisions.assign(ObjectBuffers::FrameSlots, 0);
    for (auto& b : graphBuffers) {
        void* data = nullptr;
        if (createBuffer(FMaterialLibrary::MaxValues * sizeof(glm::vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b.buffer, b.memory, device, phyDevice) == 0 &&
            vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &data) == VK_SUCCESS) b.data = static_cast<char*>(data);
        else LOG_ERR("could not create the buffer of the material parameters");
    }
    createBuffer(VkDeviceSize(ClusterCount) * ClusterStride * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, clusterBuffer, clusterMemory, device, phyDevice);

    // Probes are drawn with one sample into the sides of a cube.
    VkAttachmentDescription attachments[2]{};
    for (int i = 0; i < 2; ++i) {
        attachments[i].format = i ? depthFormat() : VK_FORMAT_R16G16B16A16_SFLOAT;
        attachments[i].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[i].storeOp = i ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
        attachments[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[i].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[i].finalLayout = i ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
    }
    const VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, depth{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color;
    subpass.pDepthStencilAttachment = &depth;
    VkSubpassDependency before{};
    before.srcSubpass = VK_SUBPASS_EXTERNAL;
    before.srcStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    before.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    before.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    before.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = 2;
    info.pAttachments = attachments;
    info.subpassCount = info.dependencyCount = 1;
    info.pSubpasses = &subpass;
    info.pDependencies = &before;
    if (vkCreateRenderPass(device, &info, nullptr, &probePass) != VK_SUCCESS) { LOG_ERR("could not create the pass of the probes"); probePass = VK_NULL_HANDLE; }
}
void BppEngine::createEffectPipelines() {
    const std::vector<VkDescriptorSetLayout> scene{descriptorSetLayout, lightSetLayout};
    bool good = effects.CreatePipelines(compute) && surroundings.CreatePipelines(compute, scene);
    good &= compute.Load(clusterKernel, "src/shaders/clusters.comp", "b", 0, scene) && compute.Load(fogKernel, "src/shaders/fog_volume.comp", "i", 0, scene);
    if (!good) LOG_ERR("some effects are not available, because a shader has an error");
}
void BppEngine::destroyEffects() {
    destroyPreview();
    for (auto& b : graphBuffers) { if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr); if (b.memory) vkFreeMemory(device, b.memory, nullptr); }
    graphBuffers.clear();
    for (const auto framebuffer : probeFramebuffers) vkDestroyFramebuffer(device, framebuffer, nullptr);
    probeFramebuffers.clear();
    if (probePass) vkDestroyRenderPass(device, probePass, nullptr);
    if (probeDepth.view) vkDestroyImageView(device, probeDepth.view, nullptr);
    if (probeDepth.image) vkDestroyImage(device, probeDepth.image, nullptr);
    if (probeDepth.memory) vkFreeMemory(device, probeDepth.memory, nullptr);
    for (auto* image : {&emptyPicture, &emptyVolume, &emptyCube, &fogVolume}) compute.DestroyImage(*image);
    for (auto* kernel : {&clusterKernel, &fogKernel}) compute.Unload(*kernel);
    skinning.Unload(compute);
    for (auto& b : lampBuffers) { if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr); if (b.memory) vkFreeMemory(device, b.memory, nullptr); }
    lampBuffers.clear();
    if (clusterBuffer) vkDestroyBuffer(device, clusterBuffer, nullptr);
    if (clusterMemory) vkFreeMemory(device, clusterMemory, nullptr);
    effects.Destroy(compute);
    surroundings.Destroy(compute);
    compute.Destroy();
}

void BppEngine::bindEffects() {
    const auto linear = compute.Linear(), points = compute.Nearest();
    const auto image = [&](const FComputeImage& wanted, const FComputeImage& empty, VkSampler sampler) { return VkDescriptorImageInfo{sampler, wanted ? wanted.view : empty.view, VK_IMAGE_LAYOUT_GENERAL}; };
    const std::pair<uint32_t, VkDescriptorImageInfo> images[]{{8, image(surroundings.Cubes(), emptyCube, linear)}, {10, image(effects.Picture(), emptyPicture, linear)}, {11, image(effects.Depth(), emptyPicture, points)},
        {12, image(effects.Occlusion(), emptyPicture, linear)}, {13, image(fogVolume, emptyVolume, linear)}};
    for (size_t i = 0; i < lightSets.size(); ++i) {
        const std::pair<uint32_t, VkDescriptorBufferInfo> buffers[]{{3, {lampBuffers[i].buffer, 0, sizeof(FGpuLight) * MaxSceneLights}}, {4, {clusterBuffer, 0, VK_WHOLE_SIZE}},
            {5, {lampBuffers[i].buffer, sizeof(FGpuLight) * MaxSceneLights, sizeof(FLampView) * MaxLampViews}}, {9, {surroundings.Light(), 0, VK_WHOLE_SIZE}}, {15, {graphBuffers[i].buffer, 0, VK_WHOLE_SIZE}}};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = lightSets[i];
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        for (const auto& [binding, info] : images) { write.dstBinding = binding; write.pImageInfo = &info; vkUpdateDescriptorSets(device, 1, &write, 0, nullptr); }
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        for (const auto& [binding, info] : buffers) { write.dstBinding = binding; write.pBufferInfo = &info; vkUpdateDescriptorSets(device, 1, &write, 0, nullptr); }
    }
}

void BppEngine::adaptQuality() {
    if (!*CVarAuto) { qualityStep = 0; calmFrames = 0; return; }
    const double allowed = 1000. / std::max(1, targetFps()), used = gpuProfiler.Total();
    // Measurements arrive late, so a change waits until it can be seen.
    if (used > allowed * .95) calmFrames = std::max(calmFrames, 0) + 1;
    else if (used < allowed * .55) calmFrames = std::min(calmFrames, 0) - 1;
    else calmFrames = 0;
    if (calmFrames > 40 && qualityStep < 4) { ++qualityStep; calmFrames = 0; }
    if (calmFrames < -240 && qualityStep > 0) { --qualityStep; calmFrames = 0; }
}
void BppEngine::chooseEffects() {
    adaptQuality();
    const bool scene = aaMode == EAntiAliasingMode::Scene, lit = scene && frameValues.sceneInfo.w == 0;
    parts = {};
    volumetricFog = false;
    if (scene) {
        parts.temporal = targets.Quality().velocity;
        parts.occlusion = lit && *CVarOcclusionQuality && post.AmbientOcclusion > 0 && qualityStep < 3;
        const bool mirrors = lit && *CVarReflections && post.Reflections > 0 && qualityStep < 2, contact = lit && *CVarContact && post.ContactShadows > 0 && qualityStep < 2;
        parts.bloom = lit && *CVarBloom && (post.Bloom > 0 || post.LensFlare > 0);
        parts.exposure = lit && post.AutoExposure > .5f;
        parts.focus = lit && *CVarFocus && post.FocusDistance > 0 && post.FocusBlur > 0 && qualityStep < 3;
        parts.motion = lit && *CVarMotion && post.MotionBlur > 0 && qualityStep < 3;
        parts.picture = mirrors || parts.bloom || parts.exposure;
        parts.depth = parts.occlusion || mirrors || contact || parts.temporal || parts.focus || parts.motion;
        frameValues.screenEffects = {parts.occlusion ? post.AmbientOcclusion : 0.f, mirrors ? post.Reflections : 0.f, contact ? post.ContactShadows : 0.f, *CVarSoft && qualityStep < 1 ? post.SoftShadows : 0.f};
        volumetricFog = lit && *CVarVolumetric && post.VolumetricFog > .5f && frameValues.fogColor.w > 0 && fogKernel.pipeline && qualityStep < 3;
    }
    const bool sky = lit && *CVarSky && (post.SkyLight > 0 || !probes.empty()) && features.cubeArrays;
    const uint32_t lampSize = uint32_t(*CVarLampSize);
    const bool lampMap = lit && *CVarLampShadows && std::any_of(lamps.begin(), lamps.end(), [](const FSceneLight& l) { return l.shadows; });
    if (effects.Needs(parts) || (volumetricFog && !fogVolume) || (sky && !surroundings.IsActive()) || (lampMap && shadows.LampSize() != lampSize)) {
        // Images that are needed for the first time. This happens once, so it may wait.
        vkDeviceWaitIdle(device);
        effects.Allocate(compute, parts, *CVarOcclusionQuality == 2);
        if (volumetricFog && !fogVolume) compute.CreateImage(fogVolume, VK_FORMAT_R16G16B16A16_SFLOAT, 160, 90, 1, 1, 64);
        if (sky && !surroundings.IsActive() && surroundings.Activate(compute) && probePass && probeFramebuffers.empty()) {
            VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            info.imageType = VK_IMAGE_TYPE_2D;
            info.format = depthFormat();
            info.extent = {FSurroundings::Side, FSurroundings::Side, 1};
            info.mipLevels = info.arrayLayers = 1;
            info.samples = VK_SAMPLE_COUNT_1_BIT;
            info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            if (CreateImage(device, phyDevice, info, probeDepth.image, probeDepth.memory)) {
                VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                view.image = probeDepth.image;
                view.viewType = VK_IMAGE_VIEW_TYPE_2D;
                view.format = info.format;
                view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
                vkCreateImageView(device, &view, nullptr, &probeDepth.view);
                for (uint32_t face = 0; face < 6; ++face) {
                    const VkImageView views[]{surroundings.SourceFace(face), probeDepth.view};
                    VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
                    f.renderPass = probePass;
                    f.attachmentCount = 2;
                    f.pAttachments = views;
                    f.width = f.height = FSurroundings::Side;
                    f.layers = 1;
                    VkFramebuffer framebuffer = VK_NULL_HANDLE;
                    vkCreateFramebuffer(device, &f, nullptr, &framebuffer);
                    probeFramebuffers.push_back(framebuffer);
                }
            }
        }
        if (lampMap && shadows.LampSize() != lampSize) { shadows.ResizeLamps(lampSize); lampsFresh = true; lampAtlas = {}; bindShadowMap(); }
        bindEffects();
    }
}

void BppEngine::writeLamps(uint32_t frame, UniformBufferObject& ubo) {
    const bool perspective = ubo.proj[3][3] < .5f;
    const glm::vec3 eye(glm::inverse(ubo.view)[3]);
    ubo.eye = glm::vec4(eye, perspective ? 1.f : 0.f);
    if (lamps.empty()) for (int i = 0; i < std::min(ubo.sceneInfo.x, 8); ++i) {
        FSceneLight lamp;
        lamp.position = glm::vec3(ubo.lightPositionRange[i]);
        lamp.range = ubo.lightPositionRange[i].w;
        lamp.color = glm::vec3(ubo.lightColorPower[i]);
        lamp.power = ubo.lightColorPower[i].w;
        lamp.id = uint32_t(i) + 1;
        lamps.push_back(lamp);
        borrowedLamps = true;
    }
    if (lamps.size() > MaxSceneLights) lamps.resize(MaxSceneLights);
    frameValues = ubo;
    chooseEffects();
    ubo.screenEffects = frameValues.screenEffects;
    ubo.sceneInfo.x = int(lamps.size());

    // ---- Lamps and their shadows ----
    std::vector<int> first;
    if (*CVarLampShadows && ubo.sceneInfo.w == 0 && shadows.LampSize() > 1 && objectscount) {
        lampAtlas.Assign(lamps, eye, shadows.LampSize(), first);
        lampUpdates = lampAtlas.TakeUpdates(uint32_t(qualityStep > 1 ? std::min(4, *CVarLampUpdates) : *CVarLampUpdates));
    } else { first.assign(lamps.size(), -1); lampUpdates.clear(); }
    if (auto* data = lampBuffers[frame].data) {
        auto* target = reinterpret_cast<FGpuLight*>(data);
        for (size_t i = 0; i < lamps.size(); ++i) {
            const auto& l = lamps[i];
            const float outside = std::cos(glm::radians(l.outer)), inside = std::cos(glm::radians(std::min(l.inner, l.outer - .1f)));
            const bool area = l.type == ELightType::Area;
            target[i] = {glm::vec4(l.position, l.range), glm::vec4(l.color * l.power, float(int(l.type))), glm::vec4(l.direction, outside), glm::vec4(l.right, area ? l.width * .5f : std::tan(glm::radians(l.outer))),
                         {1 / std::max(inside - outside, 1e-4f), l.height * .5f, float(first[i]), l.picture == UINT32_MAX ? -1.f : float(l.picture)}, {l.softness, l.contact ? 1.f : 0.f, l.fog, 0}};
        }
        const auto& views = lampAtlas.Views();
        auto* places = reinterpret_cast<FLampView*>(data + sizeof(FGpuLight) * MaxSceneLights);
        for (uint32_t i = 0; i < views.size(); ++i) { auto view = views[i]; if (!lampAtlas.IsReady(i)) view.rect.z = 0; places[i] = view; }
    }
    const float nearest = perspective ? ubo.proj[3][2] / ubo.proj[2][2] : .1f, farthest = perspective ? ubo.proj[3][2] / (ubo.proj[2][2] + 1) : 100.f;
    clustersUsed = *CVarClusters && perspective && lamps.size() > 4 && clusterKernel.pipeline && aaMode == EAntiAliasingMode::Scene;
    ubo.clusterInfo = {std::max(nearest, .05f), std::max(farthest, nearest * 2), clustersUsed ? 1.f : 0.f, float(lamps.size())};

    // ---- Movement of the camera inside of a pixel, and the last picture ----
    ubo.camera = ubo.proj * ubo.view;
    const auto area = sceneArea().extent;
    const auto used = aaMode == EAntiAliasingMode::Scene ? targets.SceneSize(area) : area;
    if (lastArea != glm::uvec2(area.width, area.height)) { lastArea = {area.width, area.height}; cutCamera = true; effects.Forget(); }
    ubo.previousCamera = cutCamera ? ubo.camera : lastCamera;
    ubo.screen = {float(used.width), float(used.height), 1 / float(std::max(used.width, 1u)), 1 / float(std::max(used.height, 1u))};
    ubo.history = {effects.Used(), effects.IsValid() && !cutCamera ? 1.f : 0.f, parts.temporal ? float(frameCounter % 64) : 0.f};
    jitter = {0, 0};
    if (parts.temporal) {
        const float share = float(used.width) / float(std::max(area.width, 1u));
        const auto step = uint32_t(frameCounter % uint64_t(std::clamp(8 / (share * share), 8.f, 64.f))) + 1;
        jitter = {Halton(step, 2) - .5f, Halton(step, 3) - .5f};
        const glm::vec2 shift = jitter * 2.f / glm::vec2(used.width, used.height);
        if (perspective) { ubo.proj[2][0] -= shift.x; ubo.proj[2][1] -= shift.y; } else { ubo.proj[3][0] += shift.x; ubo.proj[3][1] += shift.y; }
    }

    // ---- Surroundings ----
    ubo.volumetric = {volumetricFog ? 1.f : 0.f, post.FogDistance, std::clamp(post.FogScattering, -.9f, .9f), 1 / float(std::max(shadows.LampSize(), 1u))};
    ubo.skyGround.w = skyPicture == UINT32_MAX ? 0.f : float(skyPicture + 1);
    ubo.fogShape.w = skyTurn / 360.f;
    const bool sky = surroundings.IsActive() && *CVarSky && ubo.sceneInfo.w == 0 && features.cubeArrays && (post.SkyLight > 0 || !probes.empty());
    ubo.skyLight = {post.SkyLight, float(FSurroundings::Levels - 1), 0, sky ? 1.f : 0.f};
    if (sky) {
        if (probes.size() > MaxProbes) probes.resize(MaxProbes);
        if (knownProbes.size() > probes.size()) knownProbes.resize(probes.size());
        for (size_t i = 0; i < knownProbes.size(); ++i) if (!(knownProbes[i] == probes[i])) { knownProbes.resize(i); break; }
        for (size_t i = 0; i < knownProbes.size(); ++i) {
            ubo.probePlace[i] = {probes[i].position, std::max(probes[i].fade, .01f)};
            ubo.probeSize[i] = {probes[i].half, float(i + 1)};
        }
        ubo.skyLight.z = float(knownProbes.size());
    }
    clockSeconds += double(frameSeconds);
    // Large numbers lose their fractions, and most patterns repeat after whole seconds.
    ubo.clock.x = float(std::fmod(clockSeconds, 3600.));
    lastCamera = ubo.camera;
    if (std::exchange(borrowedLamps, false)) lamps.clear();
}

void BppEngine::recordBeforeScene(VkCommandBuffer commands, uint32_t frame) {
    for (auto* image : {&emptyPicture, &emptyVolume, &emptyCube, &fogVolume}) compute.Prepare(commands, *image);
    effects.Prepare(commands, compute);
    recordPreview(commands, frame);
    if (!(frameValues.skyLight.w > .5f || clustersUsed || volumetricFog)) return;
    gpuProfiler.Begin(commands, frame, FGpuProfiler::Effects);
    const std::vector<VkDescriptorSet> scene{descriptorSets[frame], lightSets[frame]};
    if (frameValues.skyLight.w > .5f) {
        const auto& v = frameValues;
        const float values[]{v.skyTop.x, v.skyTop.y, v.skyTop.z, v.skyHorizon.x, v.skyHorizon.y, v.skyHorizon.z, v.skyGround.x, v.skyGround.y, v.skyGround.z, v.skyGround.w, v.fogShape.w,
                             skyPicture == UINT32_MAX ? 0.f : float(textures.ResidentLevel(skyPicture))};
        const uint64_t key = Hash(values, sizeof values, 1) | 1;
        if (key != skyKey) { skyKey = key; knownProbes.clear(); }
        surroundings.UpdateSky(commands, compute, scene, key);
        // One picture per frame, so many probes do not stop the program.
        if (knownProbes.size() < probes.size() && !probeFramebuffers.empty() && probePipeline) { recordProbe(commands, frame, knownProbes.size()); knownProbes.push_back(probes[knownProbes.size()]); }
    }
    if (clustersUsed) {
        compute.Dispatch(commands, clusterKernel, {FComputeContext::Buffer(clusterBuffer)}, nullptr, 0, 2, 1, 6, scene);
        FComputeContext::Finish(commands);
    }
    if (volumetricFog) {
        compute.Dispatch(commands, fogKernel, {FComputeContext::Write(fogVolume)}, nullptr, 0, 160 / 8, (90 + 7) / 8, 1, scene);
        FComputeContext::Finish(commands);
    }
    gpuProfiler.End(commands, frame, FGpuProfiler::Effects);
}

void BppEngine::writeFrameValues(VkCommandBuffer commands, uint32_t frame, const UniformBufferObject& values) {
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    const auto readers = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    vkCmdPipelineBarrier(commands, readers, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    vkCmdUpdateBuffer(commands, uniformBuffers[frame], 0, sizeof values, &values);
    std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, readers, 0, 1, &barrier, 0, nullptr, 0, nullptr);
}
void BppEngine::recordProbe(VkCommandBuffer commands, uint32_t frame, size_t index) {
    compute.Prepare(commands, surroundings.Source());
    const auto write = [&](const UniformBufferObject& values) { writeFrameValues(commands, frame, values); };
    // What is to the right and up on the picture of every side, see cube.glsl.
    static const glm::vec3 forward[]{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, right[]{{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}}, up[]{{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    const auto place = probes[index].position;
    auto values = frameValues;
    constexpr float nearest = .05f, farthest = 1000;
    values.proj = glm::mat4(0);
    values.proj[0][0] = 1; values.proj[1][1] = -1; values.proj[2][2] = farthest / (nearest - farthest); values.proj[2][3] = -1; values.proj[3][2] = nearest * farthest / (nearest - farthest);
    values.eye = glm::vec4(place, 1);
    values.sceneInfo = {values.sceneInfo.x, -1, 0, 0};
    values.shading.y = 1;
    values.shading.z = 0;
    values.history = values.screenEffects = glm::vec4(0);
    values.clusterInfo.z = values.volumetric.x = values.skyLight.z = 0;
    // The largest cascade is the only one that knows anything beside the view.
    for (int i = 0; i < 4; ++i) values.shadowEnd[i] = i + 1 < int(values.shadowInfo.x) ? -1e9f : 1e9f;
    const VkRect2D area{{0, 0}, {FSurroundings::Side, FSurroundings::Side}};
    const VkViewport viewport{0, 0, float(area.extent.width), float(area.extent.height), 0, 1};
    for (uint32_t face = 0; face < 6; ++face) {
        glm::mat4 view(1);
        for (int k = 0; k < 3; ++k) { view[k][0] = right[face][k]; view[k][1] = up[face][k]; view[k][2] = -forward[face][k]; }
        values.view = view * glm::translate(glm::mat4(1), -place);
        values.camera = values.previousCamera = values.proj * values.view;
        write(values);
        VkClearValue clear[2]{};
        clear[0].color = {{clearColor.r, clearColor.g, clearColor.b, 1}};
        clear[1].depthStencil = {1, 0};
        VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        begin.renderPass = probePass;
        begin.framebuffer = probeFramebuffers[face];
        begin.renderArea = area;
        begin.clearValueCount = 2;
        begin.pClearValues = clear;
        vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(commands, 0, 1, &viewport);
        vkCmdSetScissor(commands, 0, 1, &area);
        const VkDeviceSize offset = 0;
        const VkDescriptorSet sets[]{descriptorSets[frame], lightSets[frame], lodVertices.Set()};
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, probePipeline);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicspipelineLayout, 0, 3, sets, 0, nullptr);
        vkCmdBindVertexBuffers(commands, 0, 1, &objbuffers.vertexBuffers[0], &offset);
        int bound = -1;
        for (uint32_t i = 0; i < objectscount && i < objbuffers.objectData.size(); ++i) {
            const auto& o = objbuffers.objectData[i];
            const auto scale = glm::abs(o.scale);
            const float radius = o.radius * std::max({scale.x, scale.y, scale.z}), ahead = glm::dot(o.position - place, forward[face]);
            if (o.radius < 0 || objbuffers.bounds[i].turnsToCamera || (o.texturePair != UINT32_MAX && o.texturePair & 0x80000000u) || ahead < -radius) continue;
            if (std::max(std::abs(glm::dot(o.position - place, right[face])), std::abs(glm::dot(o.position - place, up[face]))) > ahead + radius * 1.5f) continue;
            // A small picture needs no details.
            const auto& lod = objbuffers.lods[size_t(i) * MaxMeshLods + 2];
            const int wide = lod.indexCount & WideIndices ? 1 : 0;
            if (wide != bound) vkCmdBindIndexBuffer(commands, objbuffers.indexBuffers[0], 0, wide ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
            bound = wide;
            vkCmdPushConstants(commands, graphicspipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof i, &i);
            vkCmdDrawIndexed(commands, lod.indexCount & ~WideIndices, 1, lod.firstIndex, int32_t(lod.vertexOffset), 0);
        }
        if (skyVisible && probeSkyPipeline) { vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, probeSkyPipeline); vkCmdDraw(commands, 3, 1, 0, 0); }
        vkCmdEndRenderPass(commands);
    }
    write(frameValues);
    surroundings.Take(commands, compute, uint32_t(index) + 1);
}

void BppEngine::recordEffects(VkCommandBuffer commands, uint32_t frame) {
    FPostFrame f;
    f.color = targets.ColorView();
    f.depth = targets.DepthView();
    f.velocity = targets.VelocityView();
    f.depthImage = targets.DepthImage();
    f.depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT | (targets.DepthFormat() == VK_FORMAT_D32_SFLOAT ? 0 : VK_IMAGE_ASPECT_STENCIL_BIT);
    f.multisampled = targets.Samples() != VK_SAMPLE_COUNT_1_BIT;
    f.full = targets.Size();
    f.area = sceneArea().extent;
    f.used = targets.SceneSize(f.area);
    f.proj = frameValues.proj;
    f.camera = frameValues.camera;
    f.before = frameValues.previousCamera;
    f.jitter = jitter;
    f.perspective = frameValues.eye.w > .5f;
    f.steady = !cutCamera;
    f.seconds = frameSeconds;
    f.number = frameCounter;
    const bool any = parts.Any();
    if (any) gpuProfiler.Begin(commands, frame, FGpuProfiler::Picture);
    shown = effects.Record(commands, compute, f, post, parts);
    if (any) gpuProfiler.End(commands, frame, FGpuProfiler::Picture);
    cutCamera = false;
}

std::pair<uint64_t, uint64_t> BppEngine::memoryUse() const {
    if (!features.memoryBudget) return {};
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
    VkPhysicalDeviceMemoryProperties2 memory{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &budget};
    vkGetPhysicalDeviceMemoryProperties2(phyDevice, &memory);
    // The largest heap on the card. Some cards have a second small one that the processor can see.
    std::pair<uint64_t, uint64_t> best{};
    for (uint32_t i = 0; i < memory.memoryProperties.memoryHeapCount; ++i)
        if (memory.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT && budget.heapBudget[i] > best.second) best = {budget.heapUsage[i], budget.heapBudget[i]};
    return best;
}
std::vector<std::string> BppEngine::describeDevice() const {
    VkPhysicalDeviceProperties p{};
    vkGetPhysicalDeviceProperties(phyDevice, &p);
    const auto memory = memoryUse();
    char text[200];
    std::vector<std::string> lines{std::string(p.deviceName) + ", Vulkan " + std::to_string(VK_API_VERSION_MAJOR(p.apiVersion)) + "." + std::to_string(VK_API_VERSION_MINOR(p.apiVersion))};
    if (memory.second) { std::snprintf(text, sizeof text, "Graphics memory: %.0f MB used of %.0f MB that Windows allows", double(memory.first) / (1 << 20), double(memory.second) / (1 << 20)); lines.push_back(text); }
    std::snprintf(text, sizeof text, "Scene: %ux%u, %d samples, %s, temporal smoothing %s, quality step %d", targets.Size().width, targets.Size().height, int(targets.Samples()),
                  targets.ColorFormat() == VK_FORMAT_R16G16B16A16_SFLOAT ? "full light" : targets.ColorFormat() == VK_FORMAT_B10G11R11_UFLOAT_PACK32 ? "small numbers" : "colors of the screen", parts.temporal ? "on" : "off", qualityStep);
    lines.push_back(text);
    std::snprintf(text, sizeof text, "Lamps: %d, %zu views in the shadow map of %u pixels, %u waiting. Probes: %zu, %zu waiting", frameValues.sceneInfo.x, lampAtlas.Views().size(), shadows.LampSize(), lampAtlas.NumWaiting(), probes.size(), NumProbesWaiting());
    lines.push_back(text);
    return lines;
}
