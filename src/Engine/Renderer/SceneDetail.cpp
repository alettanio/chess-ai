// Everything that adapts the scene to what can be seen: texture levels, occlusion and quick changes of single meshes.
#include "Engine/Engine.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include "Core/Core.h"
#include "Core/Systems/Console.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glm/gtc/packing.hpp>

namespace {
TConsoleVariable<bool> CVarStreaming("r.TextureStreaming", true, "Keep only those sizes of a texture in memory that can be seen", ConsoleSave);
TConsoleVariable<int> CVarBudget("r.TextureBudgetMB", 512, "Graphics memory for textures. All of them become smaller when it is not enough", ConsoleSave, 8, 16384);
TConsoleVariable<bool> CVarAutoBudget("r.AutoTextureBudget", true, "Textures take less than r.TextureBudgetMB when Windows gives this program less graphics memory", ConsoleSave);
TConsoleVariable<float> CVarBias("r.TextureBias", 0.f, "1 halves the size of all textures, negative values make distant ones sharper", ConsoleSave, -2, 6);
TConsoleVariable<int> CVarMaxSize("r.MaxTextureSize", 0, "Largest side of a texture in pixels. 0 means no limit", ConsoleSave, 0, 16384);
TConsoleVariable<int> CVarAnisotropy("r.Anisotropy", 16, "Sharpness of textures on surfaces seen from the side, 1 to 16", ConsoleSave, 1, 16);
TConsoleVariable<int> CVarOcclusion("r.Occlusion", 1, "Skip objects hidden behind others: 0 never, 1 when it saves time, 2 always", ConsoleSave, 0, 2);
}

void BppEngine::createTextureSampler() {
    // Filtered between pixels and between levels. Fonts and other images with one level are not affected by the latter.
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceFeatures features{};
    vkGetPhysicalDeviceProperties(phyDevice, &properties);
    vkGetPhysicalDeviceFeatures(phyDevice, &features);
    samplerAnisotropy = *CVarAnisotropy;
    samplerBias = *CVarBias;
    VkSamplerCreateInfo samplerInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.maxAnisotropy = std::clamp(float(samplerAnisotropy), 1.f, properties.limits.maxSamplerAnisotropy);
    samplerInfo.anisotropyEnable = features.samplerAnisotropy && samplerInfo.maxAnisotropy > 1;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.mipLodBias = std::clamp(samplerBias, -properties.limits.maxSamplerLodBias, properties.limits.maxSamplerLodBias);
    samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
    if (vkCreateSampler(device, &samplerInfo, nullptr, &textureSampler) != VK_SUCCESS) LOG_ERR("failed to create texture sampler!");
}

uint32_t BppEngine::loadCachedTextureFromGPU(const std::string& filepath, bool numbers) { return textures.Load(filepath, numbers); }

void BppEngine::unloadTextureFromGPU(uint32_t textureID) {
    if (!textures.Release(textureID, frameCounter)) imageHeap.retire(textureID, frameCounter);
}

void BppEngine::writeTextures(uint32_t frame, const std::vector<uint32_t>& ids) {
    if (frame >= descriptorSets.size() || !textureSampler) return;
    std::vector<VkDescriptorImageInfo> images;
    std::vector<VkWriteDescriptorSet> writes;
    images.reserve(ids.size());
    for (const auto id : ids) {
        if (!imageHeap.isValid(id)) continue;
        images.push_back({textureSampler, imageHeap.view(id), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = descriptorSets[frame];
        write.dstBinding = 2;
        write.dstArrayElement = id;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &images.back();
        writes.push_back(write);
    }
    if (!writes.empty()) vkUpdateDescriptorSets(device, uint32_t(writes.size()), writes.data(), 0, nullptr);
}

void BppEngine::updateTextures(VkCommandBuffer commands, uint32_t frame) {
    if (samplerAnisotropy != *CVarAnisotropy || samplerBias != *CVarBias) {
        // A rare change of the settings may wait. All descriptors contain the sampler.
        vkDeviceWaitIdle(device);
        vkDestroySampler(device, textureSampler, nullptr);
        createTextureSampler();
        std::vector<uint32_t> all(size_t(imageHeap.slotCount()));
        for (uint32_t i = 0; i < all.size(); ++i) all[i] = i;
        for (uint32_t i = 0; i < descriptorSets.size(); ++i) writeTextures(i, all);
    }
    // Size of every texture on the screen, from the camera of the last frame.
    textures.BeginRequests();
    if (lastView.pixelsPerUnit > 0) for (size_t i = 0; i < objbuffers.objectData.size(); ++i) {
        const auto& object = objbuffers.objectData[i];
        if (object.radius < 0) continue;
        const auto scale = glm::abs(object.scale);
        const float size = std::max({scale.x, scale.y, scale.z}), radius = object.radius * size;
        const float distance = lastView.camera.w > .5f ? std::max(glm::length(glm::vec3(lastView.camera) - object.position) - radius, .05f) : 1.f;
        const float density = i < objbuffers.textureDensity.size() && objbuffers.textureDensity[i] > 0 ? objbuffers.textureDensity[i] : 1.f;
        bool visible = true;
        for (const auto& plane : lastView.planes) visible = visible && glm::dot(glm::vec3(plane), object.position) + plane.w >= -radius;
        // Objects beside the picture may appear at any moment, so they keep a smaller version.
        const float pixels = lastView.pixelsPerUnit / distance * size / density * (visible ? 1.f : .25f);
        if (object.texturePair != UINT32_MAX) textures.Request(object.texturePair & 0xFFFF, pixels);
        if (i < objbuffers.materials.size()) for (size_t map = 0; map < MaterialMapCount; ++map) if (const auto id = objbuffers.materials[i].MapTexture(EMaterialMap(map)); id != UINT32_MAX) textures.Request(id, pixels);
    }
    for (const auto& lamp : lamps) if (lamp.picture != UINT32_MAX) textures.Request(lamp.picture, 512);
    if (skyPicture != UINT32_MAX) textures.Request(skyPicture, 2048);
    if (objbuffers.graphs || preview.active) for (const auto id : FMaterialLibrary::Get().Textures()) textures.Request(id, 1024);
    FTextureSettings settings;
    settings.BudgetBytes = double(*CVarBudget) * 1024 * 1024;
    if (*CVarAutoBudget && features.memoryBudget) {
        // Asking the driver takes some time, and other programs do not change every frame.
        if (frameCounter % 60 == 1) {
            const auto [used, allowed] = memoryUse();
            const double reserve = double(allowed) * .08, rest = double(allowed) - reserve - (double(used) - double(textures.Stats().ResidentBytes));
            textureRoom = allowed ? std::max(rest, 32. * 1024 * 1024) : 0;
        }
        if (textureRoom > 0) settings.BudgetBytes = std::min(settings.BudgetBytes, textureRoom);
    }
    settings.Bias = *CVarBias;
    settings.MaxSize = uint32_t(*CVarMaxSize);
    settings.bStreaming = *CVarStreaming;
    textures.Update(commands, frameCounter, settings);
    writeTextures(frame, textures.TakeChanged(frame));
    if (textures.TakeOpacityChanged()) {
        markTranslucent(objbuffers.objectData);
        objbuffers.objectsPending.fill(true);
    }
    imageHeap.collect(frameCounter);
}

void BppEngine::requestInterfaceTextures() {
    // Textured surfaces have negative coordinates and the index of their texture in the red channel, see FPainter::TexturedBox.
    textures.BeginInterface();
    const auto& vertices = objbuffers.hudVertexData;
    const auto& indices = objbuffers.hudIndexData;
    const auto uv = [](const Vertex_hud& v) { return glm::unpackHalf2x16(uint32_t(v.uv.x) | uint32_t(v.uv.y) << 16); };
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const auto& a = vertices[indices[t]];
        const auto from = uv(a);
        if (from.x > -2.5f) continue;
        for (size_t k = 1; k < 3; ++k) {
            const auto& b = vertices[indices[t + k]];
            const float repeats = glm::length(uv(b) - from);
            if (repeats > 1e-3f) textures.RequestInterface(uint32_t(a.color.r + .5f), glm::length(b.pos - a.pos) / repeats);
        }
    }
}

void BppEngine::markTranslucent(std::vector<ObjectData>& objects) {
    hasTranslucent = false;
    objbuffers.special = objbuffers.masked = objbuffers.maps = objbuffers.graphs = false;
    for (size_t i = 0; i < objects.size(); ++i) {
        auto& object = objects[i];
        static const ObjectMaterial usual;
        const auto& material = i < objbuffers.materials.size() ? objbuffers.materials[i] : usual;
        const bool holes = material.flags & MaterialMasked, special = material.flags & (MaterialMasked | MaterialTwoSided);
        const uint32_t texture = object.texturePair & 0xFFFF;
        objbuffers.graphs |= material.graph != 0;
        // The opacity of a graph is not known here, so its material says how it is drawn.
        const bool clear = material.graph ? !holes && material.flags & MaterialTranslucent : !holes && (material.color.w < .999f || material.HasMap(EMaterialMap::Opacity) || (texture != 0xFFFF && textures.IsTranslucent(texture)));
        object.texturePair = !clear && !special && texture == 0xFFFF ? UINT32_MAX : texture | (clear ? 0x80000000u : 0) | (special ? 0x40000000u : 0);
        hasTranslucent |= clear;
        objbuffers.special |= special;
        objbuffers.masked |= holes;
        objbuffers.maps |= material.clearCoat > 0 || std::any_of(material.maps.begin(), material.maps.end(), [](uint16_t map) { return map != NoMaterialMap; });
    }
}

bool BppEngine::updateMesh(uint32_t index, const std::vector<Vertex>& vertices) {
    if (index >= objbuffers.places.size()) return false;
    const auto& place = objbuffers.places[index];
    if (!place.own || place.vertices != vertices.size() || vertices.empty()) return false;
    auto& box = objbuffers.bounds[index];
    box.low = box.high = vertices[0].pos;
    for (const auto& v : vertices) { box.low = glm::min(box.low, v.pos); box.high = glm::max(box.high, v.pos); }
    objbuffers.objectsPending.fill(true);
    for (auto& change : meshChanges) if (change.first == place.vertex) { change.second = vertices; return true; }
    meshChanges.emplace_back(place.vertex, vertices);
    return true;
}
void BppEngine::applyMeshChanges(VkCommandBuffer commands) {
    if (meshChanges.empty()) return;
    // Frames before this one still read the old vertices, so the copy waits for them on the GPU.
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    for (const auto& [vertex, vertices] : meshChanges) {
        const VkDeviceSize bytes = sizeof(Vertex) * vertices.size();
        const auto part = uploader.Allocate(bytes);
        if (!part.data) continue;
        std::memcpy(part.data, vertices.data(), size_t(bytes));
        const VkBufferCopy copy{part.offset, sizeof(Vertex) * VkDeviceSize(vertex), bytes};
        vkCmdCopyBuffer(commands, part.buffer, objbuffers.vertexBuffers[0], 1, &copy);
    }
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    meshChanges.clear();
}

void BppEngine::collectStats(uint32_t frame) {
    if (!objbuffers.statsMap) return;
    // Same layout as StatsBuffer in compute.comp.
    struct { uint32_t visible, triangles, hidden, hiddenTriangles, levels[MaxMeshLods]; } counters;
    auto* data = static_cast<char*>(objbuffers.statsMap) + ObjectBuffers::StatsStride * frame;
    std::memcpy(&counters, data, sizeof counters);
    std::memset(data, 0, sizeof counters);
    sceneStats.objects = objectscount;
    sceneStats.fullTriangles = objbuffers.fullTriangles;
    sceneStats.visible = counters.visible - std::min(counters.hidden, counters.visible);
    sceneStats.triangles = counters.triangles - std::min(counters.hiddenTriangles, counters.triangles);
    sceneStats.hidden = counters.hidden;
    sceneStats.hiddenTriangles = counters.hiddenTriangles;
    std::copy(std::begin(counters.levels), std::end(counters.levels), sceneStats.lods.begin());
}
void BppEngine::decideOcclusion() {
    const bool possible = aaMode == EAntiAliasingMode::Scene && objectscount > 0 && objbuffers.drawBuffer;
    const double seen = double(sceneStats.visible) + sceneStats.hidden;
    occlusion.Decide(possible ? *CVarOcclusion : 0, gpuProfiler.Milliseconds(FGpuProfiler::Scene), seen > 0 ? sceneStats.hidden / seen : 0);
}

void BppEngine::addConsoleCommands() {
    FConsole::Get().Command("r.Textures", "List textures from files with their size in memory", [this](const FConsole::FArguments&) {
        const auto& s = textures.Stats();
        char text[200];
        std::snprintf(text, sizeof text, "%u textures, %.1f MB of %.1f MB in memory, budget %d MB, %u loading, bias of the budget %.1f",
                      s.Textures, double(s.ResidentBytes) / (1 << 20), double(s.FullBytes) / (1 << 20), *CVarBudget, s.Loading, s.BudgetBias);
        FConsole::Get().Print(text);
        for (const auto& line : textures.Describe()) FConsole::Get().Print(line);
    });
    FConsole::Get().Command("r.Quality", "Set all values of the picture for a slow or a fast card: 0 low, 1 medium, 2 high, 3 ultra", [](const FConsole::FArguments& arguments) {
        if (!arguments.empty()) ApplyQuality(std::atoi(arguments[0].c_str()));
        FConsole::Get().Print("Quality " + std::to_string(CurrentQuality()) + (CurrentQuality() < 0 ? ", own values" : ""));
    });
    FConsole::Get().Command("r.Stats", "Objects, triangles, levels of detail and memory of the last frames", [this](const FConsole::FArguments&) {
        const auto& s = sceneStats;
        char text[240];
        std::snprintf(text, sizeof text, "%u of %u objects drawn, %u hidden by others, %llu of %llu triangles, occlusion test %s", s.visible, s.objects, s.hidden,
                      static_cast<unsigned long long>(s.triangles), static_cast<unsigned long long>(s.fullTriangles), occlusion.IsActive() ? "on" : "off");
        FConsole::Get().Print(text);
        for (const auto& line : describeDevice()) FConsole::Get().Print(line);
        std::string levels = "Objects per level of detail:";
        for (const auto count : s.lods) levels += " " + std::to_string(count);
        FConsole::Get().Print(levels);
        std::snprintf(text, sizeof text, "Meshes: %zu prepared, %zu in the background, %u vertices, %u indices. Images: %.1f MB used of %.1f MB", meshLibrary.Num(), meshLibrary.NumPending(),
                      worldVertexCount, worldIndexCount, double(imageHeap.usedBytes()) / (1 << 20), double(imageHeap.reservedBytes()) / (1 << 20));
        FConsole::Get().Print(text);
    });
}
void BppEngine::removeConsoleCommands() { for (const char* name : {"r.Textures", "r.Stats", "r.Quality"}) FConsole::Get().RemoveCommand(name); }
