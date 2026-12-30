#include "Engine/Renderer/LodSettings.hpp"
#include "Core/Systems/Console.hpp"
#include "Engine/Engine.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/packing.hpp>

namespace {
TConsoleVariable<int> CVarMethod("r.LodMethod", 0, "How simpler meshes are made: 0 removes the edges that are seen least, 1 joins neighbours to one vertex in their middle", ConsoleSave, 0, 1);
TConsoleVariable<int> CVarTransition("r.LodTransition", 0, "Change between levels of detail: 0 at once, 1 vertices glide to their new places", ConsoleSave, 0, 1);
TConsoleVariable<float> CVarBias("r.LodBias", 0.f, "1 uses simpler meshes at half of the distance, negative values keep detailed ones longer", ConsoleSave, -4, 4);
TConsoleVariable<float> CVarMaxDistance("r.MaxDrawDistance", 0.f, "Objects farther from the camera are not drawn, unless they have a limit of their own. 0 has no limit", ConsoleSave, 0, 60000);

// Bits of ObjectBounds::lod, the same as in compute.comp. The low four hold 1 + the forced level, the high 16 the largest distance as a half float.
constexpr uint32_t Smooth = 16, ByDistance = 32;
float Finite(float value, float low, float high) { return std::isfinite(value) ? std::clamp(value, low, high) : 0; }
}

namespace BPP::Mesh {
FLodSettings CheckLodSettings(FLodSettings s) {
    if (s.method > ELodMethod::Custom) s.method = ELodMethod::Default;
    if (s.transition > ELodTransition::Smooth) s.transition = ELodTransition::Default;
    s.levels = std::clamp(s.levels, 0, int(MaxMeshLods));
    s.forcedLevel = std::clamp(s.forcedLevel, -1, int(MaxMeshLods) - 1);
    s.bias = Finite(s.bias, -8, 8);
    s.maxDrawDistance = Finite(s.maxDrawDistance, 0, 60000);
    float last = 1;
    for (auto& share : s.share) last = share = std::min(last, Finite(share, 0, 1));
    for (auto& distance : s.distance) distance = Finite(distance, 0, 1e6f);
    return s;
}
FLodSettings ResolveLodSettings(const FLodSettings& settings) {
    auto s = CheckLodSettings(settings);
    if (s.method == ELodMethod::Default) s.method = *CVarMethod == 1 ? ELodMethod::AveragePosition : ELodMethod::Collapse;
    if (s.transition == ELodTransition::Default) s.transition = *CVarTransition == 1 ? ELodTransition::Smooth : ELodTransition::Instant;
    s.bias += *CVarBias;
    if (s.maxDrawDistance <= 0) s.maxDrawDistance = *CVarMaxDistance;
    // Levels without a distance at the start begin together with the first one that has it.
    const auto first = std::find_if(s.distance.begin(), s.distance.end(), [](float d) { return d > 0; });
    if (first == s.distance.end()) return s;
    std::fill(s.distance.begin(), first, *first);
    for (size_t i = 1; i < s.distance.size(); ++i) s.distance[i] = s.distance[i] > 0 ? std::max(s.distance[i], s.distance[i - 1]) : s.distance[i - 1] * 2;
    return s;
}
FLodGlobals LodGlobals() { return {uint32_t(*CVarMethod) | uint32_t(*CVarTransition) << 8, *CVarBias, *CVarMaxDistance}; }

uint32_t MakeLodTable(const Cooked& mesh, const FLodSettings& s, MeshLod* lods) {
    const bool byDistance = s.distance[0] > 0;
    const float scale = std::exp2(-s.bias);
    for (uint32_t i = 0; i < MaxMeshLods; ++i) {
        // Missing levels repeat the last one, also in this table.
        const uint32_t level = std::min(i, std::max(mesh.lodCount, 1u) - 1);
        lods[i].error = scale * (!byDistance ? mesh.lods[level].error : level ? s.distance[level - 1] : 0.f);
    }
    return uint32_t(s.forcedLevel + 1) | (mesh.smooth ? Smooth : 0) | (byDistance ? ByDistance : 0) | (glm::packHalf2x16({0, s.maxDrawDistance}) & 0xFFFF0000u);
}
int ChooseLod(const CullingView& view, const ObjectData& object, uint32_t rule, const MeshLod* lods) {
    const auto scale = glm::abs(object.scale);
    const float size = std::max({scale.x, scale.y, scale.z}), radius = object.radius * size, away = glm::distance(glm::vec3(view.camera), object.position);
    const float farthest = glm::unpackHalf2x16(rule).y, pixels = view.pixelsPerUnit / (view.camera.w > .5f ? std::max(away - radius, .01f) : 1.f);
    if (object.radius < 0 || (farthest > 0 && away > farthest) || (!object.selected && radius * 2 * pixels < view.minPixels)) return -1;
    if (rule & 15) return int(rule & 15) - 1;
    if (view.lodPixels <= 0) return 0;
    int level = 0;
    for (uint32_t i = 1; i < MaxMeshLods; ++i) {
        if (rule & ByDistance ? lods[i].error > away : lods[i].error * size * pixels > view.lodPixels) break;
        level = int(i);
    }
    return level;
}
}
