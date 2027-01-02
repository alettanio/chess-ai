// Materials made of nodes: their code in the surface shader, their values, and the small picture of the material editor.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Engine/Engine.hpp"
#include "Core/Core.h"
#include "Core/Assets/Package.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include "Engine/Renderer/GpuMemory.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <cstring>
#include <atomic>
#include <thread>

namespace {
constexpr const char *SurfacePath = "src/shaders/shader.frag", *Mark = "// MATERIAL GRAPHS";
std::string WithCode(const std::string& code) {
    auto source = NwxReadFile(SurfacePath);
    std::string text(source.begin(), source.end());
    if (const auto at = text.find(Mark); at != std::string::npos && !code.empty()) text.insert(at, code);
    return text;
}
}
std::string BppEngine::surfaceSource() const { return WithCode(graphCode); }

void BppEngine::updateMaterials(uint32_t frame) {
    auto& library = FMaterialLibrary::Get();
    if (preview.active && preview.texture == UINT32_MAX) {
        // Descriptors may only change while no frame uses them. This happens once.
        vkDeviceWaitIdle(device);
        const auto id = imageHeap.create(FAssetPreview::Size, FAssetPreview::Size, VK_FORMAT_R8G8B8A8_SRGB);
        if (id == INVALID_IMAGE) { preview.active = false; preview.failed = true; }
        else { preview.texture = id; for (uint32_t i = 0; i < descriptorSets.size(); ++i) writeTextures(i, {id}); }
    }
    if (preview.active && previewIndex < objbuffers.materials.size() && objbuffers.materials[previewIndex] != preview.object.material) {
        objbuffers.materials[previewIndex] = preview.object.material;
        objbuffers.objectData[previewIndex].texturePair = preview.object.data.texturePair;
        markTranslucent(objbuffers.objectData);
        objbuffers.objectsPending.fill(true);
    }
    if (frame < graphBuffers.size() && graphBuffers[frame].data && graphBufferRevisions[frame] != library.ValueRevision()) {
        graphBufferRevisions[frame] = library.ValueRevision();
        std::memcpy(graphBuffers[frame].data, library.Values().data(), sizeof(glm::vec4) * library.Values().size());
    }
    if (aaMode == EAntiAliasingMode::MSAA) return;
    if (graphBuild) { if (graphTask.IsDone()) finishMaterials(); return; }
    if (graphRevision == library.CodeRevision() || !library.NumGraphs()) return;
    auto build = graphBuild = std::make_shared<FGraphBuild>();
    build->revision = library.CodeRevision();
    build->code = library.Code();
    std::vector<std::string> single;
    for (uint32_t id = 1; id <= library.NumGraphs(); ++id) single.push_back(library.Code({}, id));
    // A shader takes about a second, so the scene goes on with the old one until then. The results wait in the cache.
    const std::string common = std::string("#define GRAPH_MATERIALS\n") + (targets.Quality().velocity ? "#define VELOCITY\n" : "");
    graphTask = FTaskGraph::Run("Materials", [this, build, single = std::move(single), common] {
        const auto compile = [&](const std::string& code, const std::string& defines, std::string* error) { return !Shejdercompile(WithCode(code), shaderc_fragment_shader, SurfacePath, defines, error).empty(); };
        std::string message;
        if (!compile(build->code, common, &message)) {
            // Find the materials with mistakes. All others work without them.
            // Those that were part of a working shader before are not tried again.
            std::vector<std::pair<const std::string*, std::string*>> open;
            for (const auto& code : single) if (const auto [known, fresh] = checkedGraphs.try_emplace(BPP::HashBytes(code.data(), code.size())); fresh) open.emplace_back(&code, &known->second);
            std::atomic<size_t> next{0};
            std::vector<std::thread> helpers;
            for (int k = 0; k < 4; ++k) helpers.emplace_back([&] { for (size_t i; (i = next++) < open.size();) compile(*open[i].first, "#define GRAPH_MATERIALS\n#define ONE_GRAPH\n", open[i].second); });
            for (auto& t : helpers) t.join();
            for (uint32_t i = 0; i < single.size(); ++i) if (const auto& text = checkedGraphs[BPP::HashBytes(single[i].data(), single[i].size())]; !text.empty()) { build->broken.push_back(i + 1); build->errors.emplace_back(i + 1, text); }
            build->code = FMaterialLibrary::Get().Code(build->broken);
            if (!compile(build->code, common, &message)) { build->code.clear(); LOG_ERR("The materials cannot be compiled:\n" + message); return; }
        }
        else for (const auto& code : single) checkedGraphs.try_emplace(BPP::HashBytes(code.data(), code.size()));
        // The other variants of the same code at the same time.
        std::vector<std::thread> rest;
        for (const auto& defines : {common + "#define SPECIAL\n", std::string("#define GRAPH_MATERIALS\n#define PREVIEW\n#define SPECIAL\n"), std::string("#define GRAPH_MATERIALS\n#define RAW\n#define SPECIAL\n")}) rest.emplace_back([&compile, &build, defines] { std::string ignored; compile(build->code, defines, &ignored); });
        for (auto& t : rest) t.join();
    });
}
void BppEngine::finishMaterials() {
    const auto build = std::exchange(graphBuild, nullptr);
    graphRevision = build->revision;
    auto& library = FMaterialLibrary::Get();
    for (uint32_t id = 1; id <= library.NumGraphs(); ++id) {
        const auto found = std::find_if(build->errors.begin(), build->errors.end(), [&](const auto& e) { return e.first == id; });
        const std::string text = found == build->errors.end() ? std::string() : found->second;
        if (library.Error(id) != text) library.SetError(id, text);
    }
    if (build->code == graphCode) return;
    graphCode = build->code;
    vkDeviceWaitIdle(device);
    destroyScenePipelines();
    createGraphicsPipeline();
    shadows.CreatePipelines(graphicspipelineLayout, computeDescriptorSetLayout);
}

namespace {
glm::mat4 PreviewView(const BppEngine::FAssetPreview& p) { return glm::lookAt(p.Eye(), p.target, glm::vec3(0, 1, 0)); }
glm::mat4 PreviewProjection(const BppEngine::FAssetPreview& p) { auto m = glm::perspective(glm::radians(40.f), 1.f, std::max(p.distance * .01f, .001f), std::max(p.distance * 40, 10.f)); m[1][1] *= -1; return m; }
}
glm::mat4 BppEngine::FAssetPreview::Matrix() const { return PreviewProjection(*this) * PreviewView(*this); }

void BppEngine::destroyPreview() {
    if (previewFramebuffer) vkDestroyFramebuffer(device, previewFramebuffer, nullptr);
    previewFramebuffer = VK_NULL_HANDLE;
    compute.DestroyImage(previewColor);
    if (previewDepthImage.view) vkDestroyImageView(device, previewDepthImage.view, nullptr);
    if (previewDepthImage.image) vkDestroyImage(device, previewDepthImage.image, nullptr);
    if (previewDepthImage.memory) vkFreeMemory(device, previewDepthImage.memory, nullptr);
    previewDepthImage = {};
}
void BppEngine::recordPreview(VkCommandBuffer commands, uint32_t frame) {
    if (!preview.active || preview.texture == UINT32_MAX || previewIndex >= objectscount || !previewPipeline || !probePass || aaMode == EAntiAliasingMode::MSAA) return;
    // Twice the size, so the smaller picture has smooth edges.
    constexpr uint32_t Side = FAssetPreview::Size * 2;
    if (!previewFramebuffer) {
        if (!compute.CreateImage(previewColor, VK_FORMAT_R16G16B16A16_SFLOAT, Side, Side)) { preview.active = false; preview.failed = true; return; }
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = depthFormat();
        info.extent = {Side, Side, 1};
        info.mipLevels = info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        if (!CreateImage(device, phyDevice, info, previewDepthImage.image, previewDepthImage.memory)) { preview.active = false; preview.failed = true; return; }
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = previewDepthImage.image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = info.format;
        view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        vkCreateImageView(device, &view, nullptr, &previewDepthImage.view);
        const VkImageView views[]{previewColor.view, previewDepthImage.view};
        VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        f.renderPass = probePass;
        f.attachmentCount = 2;
        f.pAttachments = views;
        f.width = f.height = Side;
        f.layers = 1;
        vkCreateFramebuffer(device, &f, nullptr, &previewFramebuffer);
    }
    auto values = frameValues;
    const glm::vec3 eye = preview.Eye();
    values.view = PreviewView(preview);
    values.proj = PreviewProjection(preview);
    values.camera = values.previousCamera = values.proj * values.view;
    values.eye = glm::vec4(eye, 1);
    values.sceneInfo = {0, -1, 0, 0};
    values.shading = {.25f, 1, 0, 1};
    values.history = values.screenEffects = glm::vec4(0);
    values.clusterInfo.z = values.clusterInfo.w = values.volumetric.x = values.skyLight.z = values.fogColor.w = 0;
    values.shadowInfo = glm::vec4(0);
    values.sunDirection = {.5f, .75f, .6f, 2.2f};
    values.sunColor = {1, .97f, .92f, 0};
    values.skyTop.w = 1;
    values.skyLight.x = std::max(values.skyLight.x, 1.f);
    writeFrameValues(commands, frame, values);
    compute.Prepare(commands, previewColor);
    VkClearValue clear[2]{};
    clear[0].color = {{preview.background.r, preview.background.g, preview.background.b, 1}};
    clear[1].depthStencil = {1, 0};
    VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    begin.renderPass = probePass;
    begin.framebuffer = previewFramebuffer;
    begin.renderArea = {{0, 0}, {Side, Side}};
    begin.clearValueCount = 2;
    begin.pClearValues = clear;
    vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{0, 0, float(Side), float(Side), 0, 1};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &begin.renderArea);
    const VkDeviceSize offset = 0;
    const VkDescriptorSet sets[]{descriptorSets[frame], lightSets[frame], lodVertices.Set()};
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, previewPipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicspipelineLayout, 0, 3, sets, 0, nullptr);
    vkCmdBindVertexBuffers(commands, 0, 1, &objbuffers.vertexBuffers[0], &offset);
    const auto& lod = objbuffers.lods[size_t(previewIndex) * MaxMeshLods];
    vkCmdBindIndexBuffer(commands, objbuffers.indexBuffers[0], 0, lod.indexCount & WideIndices ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
    vkCmdPushConstants(commands, graphicspipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof previewIndex, &previewIndex);
    vkCmdDrawIndexed(commands, lod.indexCount & ~WideIndices, 1, lod.firstIndex, int32_t(lod.vertexOffset), 0);
    vkCmdEndRenderPass(commands);
    writeFrameValues(commands, frame, frameValues);

    VkImageMemoryBarrier to{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    to.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    to.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    to.srcQueueFamilyIndex = to.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to.image = imageHeap.image(preview.texture);
    to.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkMemoryBarrier drawn{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    drawn.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    drawn.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &drawn, 0, nullptr, 1, &to);
    VkImageBlit blit{};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {int32_t(Side), int32_t(Side), 1};
    blit.dstOffsets[1] = {int32_t(FAssetPreview::Size), int32_t(FAssetPreview::Size), 1};
    vkCmdBlitImage(commands, previewColor.image, VK_IMAGE_LAYOUT_GENERAL, to.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    to.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    to.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    to.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    to.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &to);
}
