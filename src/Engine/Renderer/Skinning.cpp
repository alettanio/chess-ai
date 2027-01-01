// Bones and morph targets on the graphics card.
#include "Engine/Renderer/Skinning.hpp"
#include "Core/Core.h"
#include "Engine/Engine.hpp"
#include "Engine/Renderer/GpuMemory.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace {
glm::vec3 Unpack(uint32_t n) { return glm::vec3(n & 1023, n >> 10 & 1023, n >> 20 & 1023) / 1023.f * 2.f - 1.f; }
uint32_t Pack(glm::vec3 n, uint32_t old) { const auto q = glm::uvec3(glm::clamp(n * .5f + .5f, 0.f, 1.f) * 1023.f + .5f); return q.x | q.y << 10 | q.z << 20 | (old & 0xC0000000u); }
/** Finds the vertex of the original mesh for every one of the prepared mesh. */
std::vector<uint32_t> Match(const std::vector<Vertex>& original, const std::vector<Vertex>& prepared) {
    std::vector<uint32_t> result(prepared.size(), 0);
    if (original.empty()) return result;
    const auto key = [](const Vertex& v) { uint64_t h = 1469598103934665603ull; const auto* p = reinterpret_cast<const uint8_t*>(&v); for (size_t i = 0; i < sizeof v; ++i) h = (h ^ p[i]) * 1099511628211ull; return h; };
    std::unordered_map<uint64_t, uint32_t> exact;
    exact.reserve(original.size());
    glm::vec3 low(1e30f), high(-1e30f);
    for (size_t i = 0; i < original.size(); ++i) { exact.try_emplace(key(original[i]), uint32_t(i)); low = glm::min(low, original[i].pos); high = glm::max(high, original[i].pos); }
    // Simpler levels may contain new places. They take the bones of the closest old one.
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    const float cell = std::max(glm::length(high - low) / 48, 1e-5f);
    const auto place = [&](glm::ivec3 c) { return uint64_t(uint32_t(c.x + 4096)) << 42 ^ uint64_t(uint32_t(c.y + 4096)) << 21 ^ uint64_t(uint32_t(c.z + 4096)); };
    const auto cellOf = [&](glm::vec3 p) { return glm::ivec3(glm::floor((p - low) / cell)); };
    for (size_t i = 0; i < prepared.size(); ++i) {
        if (const auto found = exact.find(key(prepared[i])); found != exact.end()) { result[i] = found->second; continue; }
        if (grid.empty()) for (size_t k = 0; k < original.size(); ++k) grid[place(cellOf(original[k].pos))].push_back(uint32_t(k));
        const auto center = cellOf(prepared[i].pos);
        float best = 1e30f;
        for (int ring = 0; ring < 50 && best == 1e30f; ++ring) for (int z = -ring - 1; z <= ring + 1; ++z) for (int y = -ring - 1; y <= ring + 1; ++y) for (int x = -ring - 1; x <= ring + 1; ++x) {
            if (std::max({std::abs(x), std::abs(y), std::abs(z)}) < ring) continue;
            const auto found = grid.find(place(center + glm::ivec3(x, y, z)));
            if (found != grid.end()) for (const auto k : found->second) { const auto d = original[k].pos - prepared[i].pos; if (const float l = glm::dot(d, d); l < best) { best = l; result[i] = k; } }
        }
    }
    return result;
}
}

void SkinLevels(MeshLod* levels, uint32_t count, glm::vec3 low, glm::vec3 high) {
    float error = glm::length(high - low) * .004f;
    for (uint32_t i = 1; i < count; ++i, error *= 2) levels[i].error = std::max(levels[i].error, error);
}
void FSkinData::Prepare(const std::vector<Vertex>& vertices) {
    Reach.assign(Joints.size(), 0);
    for (size_t i = 0; i < Vertices.size() && i < vertices.size(); ++i) for (int k = 0; k < 4; ++k) {
        const auto j = Vertices[i].Joints[size_t(k)];
        // Bones that hardly move a vertex do not make the box larger.
        if (Vertices[i].Weights[size_t(k)] < 2000 || j >= Joints.size()) continue;
        const auto& m = Joints[j].ToBone;
        const float size = std::max({glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])), 1e-6f});
        Reach[j] = std::max(Reach[j], glm::length(glm::vec3(m * glm::vec4(vertices[i].pos, 1))) / size);
    }
}
bool FSkinData::IsValid(size_t count) const {
    if (Joints.size() > 1024 || (!Vertices.empty() && (Vertices.size() != count || Joints.empty())) || Morphs.size() > 1024) return false;
    for (const auto& v : Vertices) for (const auto j : v.Joints) if (j >= Joints.size()) return false;
    for (const auto& m : Morphs) { if (m.Position.size() != m.Vertices.size() || m.Normal.size() != m.Vertices.size()) return false; for (const auto v : m.Vertices) if (v >= count) return false; }
    return true;
}
void SkinVertices(const FSkinData& skin, const FSkinPose& pose, const std::vector<Vertex>& from, std::vector<Vertex>& to) {
    to = from;
    std::vector<glm::vec3> normals;
    for (const auto& v : from) normals.push_back(Unpack(v.Normal));
    for (size_t m = 0; m < skin.Morphs.size() && m < pose.Morphs.size(); ++m) if (const float amount = pose.Morphs[m]; amount != 0) for (size_t i = 0; i < skin.Morphs[m].Vertices.size(); ++i) { const auto v = skin.Morphs[m].Vertices[i]; to[v].pos += amount * skin.Morphs[m].Position[i]; normals[v] += amount * skin.Morphs[m].Normal[i]; }
    for (size_t i = 0; i < to.size(); ++i) {
        auto n = normals[i];
        if (i < skin.Vertices.size() && !pose.Matrices.empty()) {
            glm::vec4 r[3]{};
            for (size_t k = 0; k < 4; ++k) for (int a = 0; a < 3; ++a) r[a] += float(skin.Vertices[i].Weights[k]) / 65535 * pose.Matrices[std::min<size_t>(skin.Vertices[i].Joints[k], pose.Matrices.size() - 1)].Rows[a];
            const glm::vec4 p(to[i].pos, 1);
            to[i].pos = {glm::dot(r[0], p), glm::dot(r[1], p), glm::dot(r[2], p)};
            const glm::vec3 a(r[0]), b(r[1]), c(r[2]);
            n = {glm::dot(glm::cross(b, c), n), glm::dot(glm::cross(c, a), n), glm::dot(glm::cross(a, b), n)};
        }
        to[i].Normal = Pack(glm::dot(n, n) > 1e-12f ? glm::normalize(n) : glm::vec3(0, 1, 0), from[i].Normal);
    }
}

// ---- Buffers ---------------------------------------------------------------
bool FSkinning::Reserve(VkDevice device, VkPhysicalDevice physical, FBuffer& b, VkDeviceSize size) {
    if (b.buffer && b.size >= size) return true;
    Free(device, b);
    size = std::max<VkDeviceSize>(size + size / 4, 65536);
    if (createBuffer(size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b.buffer, b.memory, device, physical) != 0 || vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &b.data) != VK_SUCCESS) { LOG_ERR("There is no memory for bones"); Free(device, b); return false; }
    b.size = size;
    return true;
}
void FSkinning::Free(VkDevice device, FBuffer& b) { if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr); if (b.memory) vkFreeMemory(device, b.memory, nullptr); b = {}; }
void FSkinning::Destroy(VkDevice device) { Free(device, fixed); Free(device, poses); meshes.clear(); draws.clear(); }
void FSkinning::Begin() { draws.clear(); for (auto& m : meshes) m.second.used = false; }
void FSkinning::Add(VkDevice, VkPhysicalDevice, FDraw draw, const std::shared_ptr<const BPP::Mesh::Cooked>& mesh, const std::vector<Vertex>& vertices) {
    auto& data = meshes[{mesh.get(), draw.skin.get()}];
    if (!data.mesh) {
        data.mesh = mesh;
        data.skin = draw.skin;
        const auto& skin = *draw.skin;
        const auto match = Match(vertices, mesh->vertices);
        if (!skin.Vertices.empty()) for (const auto from : match) {
            const auto& v = skin.Vertices[from];
            for (const auto* four : {&v.Joints, &v.Weights}) for (size_t k = 0; k < 4; k += 2) data.weights.push_back(uint32_t((*four)[k]) | uint32_t((*four)[k + 1]) << 16);
        }
        if (!skin.Morphs.empty()) {
            // Sorted by vertex, so the shader only reads what changes its own one.
            std::vector<std::vector<std::pair<uint32_t, uint32_t>>> changes(vertices.size());
            for (size_t m = 0; m < skin.Morphs.size(); ++m) for (size_t i = 0; i < skin.Morphs[m].Vertices.size(); ++i) changes[skin.Morphs[m].Vertices[i]].emplace_back(uint32_t(m), uint32_t(i));
            const size_t count = match.size();
            // Entries have seven words each and begin at a multiple of seven behind the table.
            const auto first = uint32_t((count + 1 + 6) / 7);
            data.morphs.assign(size_t(first) * 7, 0);
            uint32_t entry = first;
            for (size_t v = 0; v < count; ++v) {
                data.morphs[v] = entry;
                for (const auto& [m, i] : changes[match[v]]) {
                    const auto &p = skin.Morphs[m].Position[i], &n = skin.Morphs[m].Normal[i];
                    data.morphs.push_back(m);
                    for (const float f : {p.x, p.y, p.z, n.x, n.y, n.z}) { uint32_t bits; std::memcpy(&bits, &f, 4); data.morphs.push_back(bits); }
                    ++entry;
                }
            }
            data.morphs[count] = entry;
        }
    }
    data.used = true;
    draw.pose.Matrices.resize(draw.skin->Joints.size());
    draw.pose.Morphs.resize(draw.skin->Morphs.size());
    draws.push_back(std::move(draw));
}
bool FSkinning::Upload(VkDevice device, VkPhysicalDevice physical) {
    for (auto it = meshes.begin(); it != meshes.end();) it = it->second.used ? std::next(it) : meshes.erase(it);
    if (draws.empty()) return true;
    VkDeviceSize words = 0;
    for (auto& [key, m] : meshes) { m.weightPlace = uint32_t(words); words += m.weights.size(); m.morphPlace = uint32_t(words); words += m.morphs.size(); }
    VkDeviceSize rows = 0;
    for (const auto& d : draws) rows += d.pose.Matrices.size() * 3 + (d.pose.Morphs.size() + 3) / 4;
    poseStride = (rows * 16 + 255) & ~VkDeviceSize(255);
    if (!Reserve(device, physical, fixed, words * 4) || !Reserve(device, physical, poses, poseStride * ObjectBuffers::FrameSlots)) { draws.clear(); return false; }
    auto* target = static_cast<uint32_t*>(fixed.data);
    for (auto& [key, m] : meshes) { std::copy(m.weights.begin(), m.weights.end(), target + m.weightPlace); std::copy(m.morphs.begin(), m.morphs.end(), target + m.morphPlace); }
    for (auto& d : draws) for (const auto& [key, m] : meshes) if (key.second == d.skin.get() && m.used && m.mesh->vertices.size() == d.count) { d.weights = m.weightPlace; d.morphs = m.morphs.empty() ? UINT32_MAX : m.morphPlace; }
    return true;
}
void FSkinning::Record(VkCommandBuffer commands, FComputeContext& compute, VkBuffer vertices, uint32_t frame) {
    moved = 0;
    if (draws.empty() || !vertices || !poses.data || std::none_of(draws.begin(), draws.end(), [](const auto& d) { return d.changed; })) return;
    struct FConstants { uint32_t source, target, count, weights, morphs, bones, morphWeights, joints; };
    if (!kernel.pipeline) { if (tried) return; tried = true; if (!compute.Load(kernel, "src/shaders/skin.comp", "bbb", sizeof(FConstants))) return; }
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    // The last picture may still read the old vertices.
    barrier.srcAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    auto* rows = reinterpret_cast<glm::vec4*>(static_cast<char*>(poses.data) + poseStride * frame);
    const std::vector<FPassBinding> resources{FComputeContext::Buffer(vertices), FComputeContext::Buffer(fixed.buffer), FComputeContext::Buffer(poses.buffer, poseStride * frame, poseStride)};
    uint32_t at = 0;
    for (auto& d : draws) {
        FConstants c{d.source, d.target, d.count, d.weights, d.morphs, at, 0, d.skin->Vertices.empty() ? 0 : uint32_t(d.pose.Matrices.size())};
        const auto size = uint32_t(d.pose.Matrices.size() * 3);
        c.morphWeights = at + size;
        const auto place = at;
        at += size + uint32_t(d.pose.Morphs.size() + 3) / 4;
        if (!std::exchange(d.changed, false)) continue;
        std::memcpy(rows + place, d.pose.Matrices.data(), d.pose.Matrices.size() * sizeof(FSkinMatrix));
        std::memcpy(rows + place + size, d.pose.Morphs.data(), d.pose.Morphs.size() * 4);
        compute.Dispatch(commands, kernel, resources, &c, sizeof c, (d.count + 63) / 64, 1);
        ++moved;
    }
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
}
bool BppEngine::setPose(uint32_t object, const FSkinPose& pose) {
    for (auto& d : skinning.draws) if (d.object == object) {
        std::copy_n(pose.Matrices.begin(), std::min(pose.Matrices.size(), d.pose.Matrices.size()), d.pose.Matrices.begin());
        std::copy_n(pose.Morphs.begin(), std::min(pose.Morphs.size(), d.pose.Morphs.size()), d.pose.Morphs.begin());
        d.changed = true;
        auto& b = objbuffers;
        if (object < b.bounds.size() && glm::all(glm::lessThanEqual(pose.Low, pose.High)) && pose.Low != pose.High) {
            b.bounds[object].low = pose.Low;
            b.bounds[object].high = pose.High;
            b.objectsPending.fill(true);
        }
        if (object < b.objectData.size()) { const auto& o = b.objectData[object]; const auto s = glm::abs(o.scale); lampAtlas.Moved(o.position, std::abs(o.radius) * std::max({s.x, s.y, s.z})); }
        return true;
    }
    return false;
}
