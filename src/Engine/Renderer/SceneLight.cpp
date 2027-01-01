// Sun, shadows and materials: the second descriptor set of the scene and the values of each frame.
#include "Engine/Engine.hpp"
#include "Engine/Renderer/ViewModes.hpp"
#include "Core/Core.h"
#include "Core/Systems/Console.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
TConsoleVariable<bool> CVarShadows("r.Shadows", true, "Shadows of the sun", ConsoleSave);
TConsoleVariable<int> CVarShadowSize("r.ShadowSize", 2048, "Side of each shadow map in pixels", ConsoleSave, 256, 8192);
TConsoleVariable<int> CVarCascades("r.ShadowCascades", 3, "Shadow maps from near to far, 1 to 4", ConsoleSave, 1, 4);
TConsoleVariable<float> CVarShadowDistance("r.ShadowDistance", 100.f, "Objects farther from the camera have no shadows", ConsoleSave, 1, 5000);
TConsoleVariable<float> CVarSoftness("r.ShadowSoftness", 1.f, "Width of soft edges in pixels of the shadow map", ConsoleSave, 0, 4);
TConsoleVariable<int> CVarInterval("r.ShadowInterval", 1, "Draw distant shadow maps only every n-th frame. The nearest one always follows at once", ConsoleSave, 1, 16);
}

void BppEngine::createLightLayout() {
    // Materials, both kinds of shadow maps, lamps, their boxes and views, depth without a comparison, cubes and their light, and the last picture.
    constexpr auto Buffer = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, Image = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkDescriptorType types[]{Buffer, Image, Image, Buffer, Buffer, Buffer, Image, Image, Image, Buffer, Image, Image, Image, Image, Buffer, Buffer, Buffer};
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    for (const auto type : types) bindings.push_back({uint32_t(bindings.size()), type, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.bindingCount = uint32_t(bindings.size());
    info.pBindings = bindings.data();
    if (vkCreateDescriptorSetLayout(device, &info, nullptr, &lightSetLayout) != VK_SUCCESS) LOG_ERR("could not create the layout of the light set");
    VkPhysicalDeviceFeatures features{};
    vkGetPhysicalDeviceFeatures(phyDevice, &features);
    shadows.Create(device, phyDevice, depthFormat(), pipelineCache, features.depthClamp);
    shadows.Resize(1, 1);
    shadows.ResizeLamps(1);
}
void BppEngine::createLightSets() {
    std::vector<VkDescriptorSetLayout> layouts(ObjectBuffers::FrameSlots, lightSetLayout);
    layouts.resize(size_t(ObjectBuffers::FrameSlots) * 2, computeDescriptorSetLayout);
    std::vector<VkDescriptorSet> sets(layouts.size());
    VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    info.descriptorPool = descriptorPool;
    info.descriptorSetCount = uint32_t(sets.size());
    info.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(device, &info, sets.data()) != VK_SUCCESS) { LOG_ERR("could not create the light sets"); return; }
    lightSets.assign(sets.begin(), sets.begin() + ObjectBuffers::FrameSlots);
    shadowSets.assign(sets.begin() + ObjectBuffers::FrameSlots, sets.end());
    bindShadowMap();
    bindEffects();
}
void BppEngine::bindShadowMap() {
    constexpr auto Layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const std::pair<uint32_t, VkDescriptorImageInfo> images[]{{1, {shadows.Sampler(), shadows.View(), Layout}}, {2, {shadows.Sampler(), shadows.LampView(), Layout}}, {6, {shadows.DepthSampler(), shadows.LampView(), Layout}}, {7, {shadows.DepthSampler(), shadows.View(), Layout}}};
    for (const auto set : lightSets) for (const auto& [binding, image] : images) {
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = set;
        write.dstBinding = binding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
}

void BppEngine::setFrameUniforms(uint32_t frame, UniformBufferObject ubo) {
    updateQuality();
    updateMaterials(frame);
    writeLamps(frame, ubo);
    const glm::mat4 world = glm::inverse(ubo.view);
    ubo.eye = glm::vec4(glm::vec3(world[3]), ubo.proj[3][3] < .5f ? 1.f : 0.f);
    frameEye = glm::vec3(world[3]);
    frameForward = -glm::vec3(world[2]);
    const bool sun = ubo.sunDirection.w > 0 && (ubo.sunColor.w < .5f || ubo.sceneInfo.x == 0), wanted = *CVarShadows && sun && ubo.sceneInfo.w == 0 && objectscount > 0;
    const uint32_t size = wanted ? uint32_t(*CVarShadowSize) : shadows.Size(), count = wanted ? uint32_t(*CVarCascades) : shadows.Cascades();
    if (wanted && (size != shadowRequest.x || count != shadowRequest.y)) {
        shadowRequest = {size, count};
        vkDeviceWaitIdle(device);
        shadows.Resize(size, count);
        bindShadowMap();
    }
    shadowMask = 0;
    if (wanted) {
        FShadowView view;
        view.view = ubo.view;
        view.proj = ubo.proj;
        view.toSun = glm::vec3(ubo.sunDirection);
        view.distance = *CVarShadowDistance;
        view.cascades = shadows.Cascades();
        view.size = shadows.Size();
        const glm::vec3 direction = glm::normalize(view.toSun);
        view.top = -1e30f;
        for (const auto& o : objbuffers.objectData) if (o.radius >= 0) {
            const auto scale = glm::abs(o.scale);
            view.top = std::max(view.top, glm::dot(direction, o.position) + o.radius * std::max({scale.x, scale.y, scale.z}));
        }
        const auto next = FShadowMaps::Fit(view);
        const bool everything = shadows.IsNew() || direction != shadowSun;
        shadowSun = direction;
        for (uint32_t i = 0; i < shadows.Cascades(); ++i) {
            // Distant maps take turns, so their work is spread over the frames.
            if (i && !everything && *CVarInterval > 1 && (frameCounter + i) % uint64_t(*CVarInterval)) continue;
            cascades.matrices[i] = next.matrices[i];
            shadowMask |= 1u << i;
        }
        cascades.ends = next.ends;
        for (int i = 0; i < 4; ++i) ubo.shadowMatrix[i] = cascades.matrices[size_t(i)];
        ubo.shadowEnd = cascades.ends;
        ubo.shadowInfo = {float(shadows.Cascades()), *CVarSoftness, 1.f, 1.f / float(shadows.Size())};
    } else ubo.shadowInfo = {};
    frameValues = ubo;
    const auto& s = ubo.screenEffects;
    chooseVariant((ubo.clusterInfo.w > .5f ? FeatureLamps : 0) | (s.x > 0 || s.y > 0 || s.z > 0 ? FeatureScreen : 0) | (ubo.skyLight.w > .5f ? FeatureSurroundings : 0) |
                  (ubo.volumetric.x > .5f ? FeatureFogVolume : 0) | (objbuffers.maps ? FeatureMaps : 0) | (s.w > 0 && ubo.shadowInfo.x > 0 ? FeatureSoftSun : 0) | (objbuffers.graphs ? FeatureGraphs : 0) |
                  (ubo.sceneInfo.w == int(EViewMode::Wireframe) ? FeatureWireframe : 0) | (ubo.sceneInfo.w == int(EViewMode::XRay) ? FeatureXRay : 0));
    std::memcpy(uniformBuffersMapped[frame], &ubo, sizeof ubo);
    skyVisible = ubo.skyTop.w > .5f && ubo.sceneInfo.w == 0;
}
void BppEngine::recordShadows(VkCommandBuffer commands, uint32_t frame) {
    if (!shadowMask && !shadows.IsNew() && lampUpdates.empty() && !lampsFresh) return;
    gpuProfiler.Begin(commands, frame, FGpuProfiler::Shadows);
    const FShadowMaps::FScene scene{shadowSets[frame], {descriptorSets[frame], lightSets[frame], lodVertices.Set()}, objbuffers.vertexBuffers[0], objbuffers.indexBuffers[0], objectscount, objbuffers.wideIndices, glm::vec4(frameEye, lastView.lodPixels > 0 ? 1.f : 0.f), objbuffers.masked};
    if (shadowMask || shadows.IsNew()) {
        auto sun = scene;
        if (!shadowMask) sun.objects = 0;
        shadows.Record(commands, sun, cascades.matrices, shadowMask);
    }
    shadows.RecordLamps(commands, scene, lampAtlas.Views(), lampUpdates);
    lampsFresh = false;
    gpuProfiler.End(commands, frame, FGpuProfiler::Shadows);
}
