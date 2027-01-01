// Levels of detail in the renderer: the places for smooth transitions, and changes of settings without a new scene.
#include "Engine/Renderer/LodVertices.hpp"
#include "Core/Core.h"
#include "Engine/Engine.hpp"
#include <algorithm>

static_assert(sizeof(Vertex) == 20, "shader.vert reads five values per vertex");

void FLodVertices::Create(VkDevice d) {
    device = d;
    VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.bindingCount = 1;
    info.pBindings = &binding;
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &size;
    VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocation.descriptorSetCount = 1;
    bool ok = vkCreateDescriptorSetLayout(device, &info, nullptr, &layout) == VK_SUCCESS && vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool) == VK_SUCCESS;
    allocation.descriptorPool = pool;
    allocation.pSetLayouts = &layout;
    ok = ok && vkAllocateDescriptorSets(device, &allocation, &set) == VK_SUCCESS;
    if (!ok) LOG_ERR("Could not create the descriptors for smooth levels of detail");
}
void FLodVertices::Destroy() {
    if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
    if (layout) vkDestroyDescriptorSetLayout(device, layout, nullptr);
    *this = {};
}
void FLodVertices::Bind(VkBuffer vertices) {
    if (!set || !vertices) return;
    const VkDescriptorBufferInfo info{vertices, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo = &info;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

bool BppEngine::updateLodSettings(const std::vector<Object>& objects) {
    auto& b = objbuffers;
    if (objects.size() + extras.size() + (previewIndex != UINT32_MAX) != b.lodSettings.size()) return false;
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& next = objects[i].lod;
        auto& known = b.lodSettings[i];
        if (next == known) continue;
        if (!next.SameMesh(known)) return false;
        known = next;
        b.bounds[i].lod = BPP::Mesh::MakeLodTable(*b.meshes[i], BPP::Mesh::ResolveLodSettings(next), &b.lods[i * MaxMeshLods]);
        if (objects[i].skin && next.distance[0] <= 0) SkinLevels(&b.lods[i * MaxMeshLods], b.meshes[i]->lodCount, b.meshes[i]->low, b.meshes[i]->high);
        b.lodsPending.fill(true);
        b.objectsPending.fill(true);
    }
    return true;
}
void BppEngine::refreshLods() {
    auto& b = objbuffers;
    const auto now = BPP::Mesh::LodGlobals();
    if (now.bias == b.lodGlobals.bias && now.maxDrawDistance == b.lodGlobals.maxDrawDistance) return;
    b.lodGlobals.bias = now.bias;
    b.lodGlobals.maxDrawDistance = now.maxDrawDistance;
    for (size_t i = 0; i < b.lodSettings.size(); ++i) b.bounds[i].lod = BPP::Mesh::MakeLodTable(*b.meshes[i], BPP::Mesh::ResolveLodSettings(b.lodSettings[i]), &b.lods[i * MaxMeshLods]);
    for (const auto& d : skinning.draws) if (d.object < b.meshes.size() && b.lodSettings[d.object].distance[0] <= 0) SkinLevels(&b.lods[size_t(d.object) * MaxMeshLods], b.meshes[d.object]->lodCount, b.meshes[d.object]->low, b.meshes[d.object]->high);
    b.lodsPending.fill(true);
    b.objectsPending.fill(true);
}
int BppEngine::currentLod(uint32_t index) const {
    const auto& b = objbuffers;
    if (index >= b.meshes.size() || index >= b.objectData.size()) return -1;
    // Before the first frame there is no camera yet.
    if (lastView.pixelsPerUnit <= 0) return 0;
    return std::min(BPP::Mesh::ChooseLod(lastView, b.objectData[index], b.bounds[index].lod, &b.lods[size_t(index) * MaxMeshLods]), int(b.meshes[index]->lodCount) - 1);
}
