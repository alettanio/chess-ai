#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Engine/Renderer/SceneLights.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
constexpr uint32_t Smallest = 128;
/** Place number n in squares of the smallest size, in the order that fills every larger square first. */
glm::uvec2 Morton(uint32_t n) { glm::uvec2 p{0}; for (uint32_t bit = 0; bit < 16; ++bit) { p.x |= (n >> (bit * 2) & 1) << bit; p.y |= (n >> (bit * 2 + 1) & 1) << bit; } return p; }
glm::mat4 Look(const FSceneLight& light, int face) {
    const float near = std::max(light.range * .004f, .02f);
    if (light.type == ELightType::Point) {
        static const glm::vec3 to[]{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, up[]{{0, 1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
        // A little wider than a quarter turn, so soft edges find their neighbours beside the border.
        return glm::perspective(glm::radians(92.f), 1.f, near, light.range) * glm::lookAt(light.position, light.position + to[face], up[face]);
    }
    const float angle = light.type == ELightType::Area ? 150.f : std::clamp(light.outer * 2 + 1, 2.f, 170.f);
    const auto side = glm::cross(light.right, light.direction);
    return glm::perspective(glm::radians(angle), 1.f, near, light.range) * glm::lookAt(light.position, light.position + light.direction, side);
}
}

void FLampAtlas::Assign(const std::vector<FSceneLight>& lights, glm::vec3 eye, uint32_t size, std::vector<int>& first) {
    first.assign(lights.size(), -1);
    struct FWish { size_t light; uint32_t side; float value; };
    std::vector<FWish> wishes;
    for (size_t i = 0; i < lights.size(); ++i) {
        const auto& l = lights[i];
        if (!l.shadows || l.range <= 0 || l.power <= 0 || l.type > ELightType::Area) continue;
        const float near = l.range / std::max(glm::length(l.position - eye) - l.range * .5f, l.range * .25f);
        uint32_t side = near > 1.5f ? size / 4 : near > .6f ? size / 8 : size / 16;
        if (l.type == ELightType::Point) side /= 2;
        // Small steps of the camera do not change the size back and forth.
        for (const auto& v : state) if (v.light == l.id && v.side && !(side >= v.side * 2 || side * 4 <= v.side)) { side = v.side; break; }
        wishes.push_back({i, std::max(side, Smallest), near});
    }
    std::stable_sort(wishes.begin(), wishes.end(), [](const FWish& a, const FWish& b) { return a.value > b.value; });
    uint32_t count = 0;
    for (size_t i = 0; i < wishes.size(); ++i) { count += lights[wishes[i].light].type == ELightType::Point ? 6 : 1; if (count > MaxLampViews) { wishes.resize(i); break; } }
    // Everything becomes smaller until it fits, and then the least important lamps lose their shadow.
    const auto cells = [&] { uint64_t sum = 0; for (const auto& w : wishes) sum += uint64_t(w.side / Smallest) * (w.side / Smallest) * (lights[w.light].type == ELightType::Point ? 6 : 1); return sum; };
    const uint64_t room = uint64_t(size / Smallest) * (size / Smallest);
    for (int i = 0; i < 6 && cells() > room; ++i) for (auto& w : wishes) w.side = std::max(w.side / 2, Smallest);
    while (!wishes.empty() && cells() > room) wishes.pop_back();
    // Large squares first, so every one begins at a multiple of its size.
    std::stable_sort(wishes.begin(), wishes.end(), [](const FWish& a, const FWish& b) { return a.side > b.side; });
    std::vector<FLampView> next;
    std::vector<FState> states;
    uint32_t cell = 0;
    for (const auto& w : wishes) {
        const auto& l = lights[w.light];
        first[w.light] = int(next.size());
        for (int face = 0; face < (l.type == ELightType::Point ? 6 : 1); ++face) {
            const auto place = Morton(cell) * Smallest;
            cell += (w.side / Smallest) * (w.side / Smallest);
            FLampView view{Look(l, face), {float(place.x) / float(size), float(place.y) / float(size), float(w.side) / float(size), 0}};
            FState s{l.id, w.side, l.position, l.range, view.matrix, true, 0};
            // An unchanged lamp at the same place keeps what was drawn before.
            const size_t i = next.size();
            if (atlas == size) for (size_t k = 0; k < state.size(); ++k) if (state[k].light == l.id && views[k].rect == view.rect && state[k].matrix == view.matrix) { s.dirty = state[k].dirty; s.drawn = state[k].drawn; break; }
            (void)i;
            next.push_back(view);
            states.push_back(s);
        }
    }
    atlas = size;
    views = std::move(next);
    state = std::move(states);
}
void FLampAtlas::Moved(glm::vec3 center, float radius) { for (auto& v : state) if (const auto d = v.center - center; glm::dot(d, d) < (v.range + radius) * (v.range + radius)) v.dirty = true; }
std::vector<uint32_t> FLampAtlas::TakeUpdates(uint32_t most) {
    std::vector<uint32_t> list;
    for (uint32_t i = 0; i < state.size(); ++i) if (state[i].dirty) list.push_back(i);
    std::stable_sort(list.begin(), list.end(), [&](uint32_t a, uint32_t b) { return state[a].drawn < state[b].drawn; });
    if (list.size() > most) list.resize(most);
    ++clock;
    for (const auto i : list) { state[i].dirty = false; state[i].drawn = clock; }
    return list;
}
