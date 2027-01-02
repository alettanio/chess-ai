#pragma once
#include "Engine/Api.hpp"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <vector>

/** Kinds of FSceneLight and of lamps in a scene. */
enum class ELightType : uint8_t {
    Point,      ///< Shines in all directions.
    Spot,       ///< Shines in a cone.
    Area,       ///< A bright rectangle, for example a window.
    Probe,      ///< Not a lamp: takes a picture of its surroundings that surfaces inside of its box mirror.
    Look        ///< Not a lamp: changes the look of the picture while the camera is inside of its box.
};
/** A lamp as the renderer needs it. */
struct FSceneLight {
    glm::vec3 position{0};
    float range = 6;
    glm::vec3 color{1};
    float power = 1;
    ELightType type = ELightType::Point;
    glm::vec3 direction{0, -1, 0}, right{1, 0, 0};
    float inner = 25, outer = 35;               ///< Half angles of the cone in degrees.
    float width = 1, height = 1;
    bool shadows = false, contact = false;
    float softness = 0;                         ///< Size of the source. Shadows become softer with the distance.
    float fog = 1;                              ///< Strength in volumetric fog.
    uint32_t picture = UINT32_MAX;              ///< Texture that colors the light.
    uint32_t id = 0;                            ///< The same number for the same lamp in every frame.
};
struct FSceneProbe {
    glm::vec3 position{0}, half{5};
    float fade = 1;                             ///< Distance from the border over which the probe appears.
    uint32_t id = 0;
    bool operator==(const FSceneProbe& o) const { return position == o.position && half == o.half && fade == o.fade && id == o.id; }
};

// Same layouts as in lighting.glsl.
struct FGpuLight { glm::vec4 place, color, direction, side, more, extra; };
struct FLampView { glm::mat4 matrix{1}; glm::vec4 rect{0}; };
constexpr uint32_t MaxSceneLights = 256, MaxLampViews = 96, LampUpdates = 12, MaxProbes = 8;
constexpr uint32_t ClusterCount = 16 * 9 * 24, ClusterStride = 64;

/** Which part of the shadow map belongs to which lamp, and what has to be drawn again. */
class BPP_ENGINE FLampAtlas {
public:
    /**
     * @brief Give every lamp with shadows its place. Near and large lamps get more texels.
     * @param first Receives the first view of every lamp, or -1.
     */
    void Assign(const std::vector<FSceneLight>& lights, glm::vec3 eye, uint32_t size, std::vector<int>& first);
    /** @brief Something moved here, so lamps that reach it need a new shadow. */
    void Moved(glm::vec3 center, float radius);
    void Everything() { for (auto& v : state) v.dirty = true; }
    /** @brief Views to draw in this frame, the longest waiting first. They count as drawn afterwards. */
    std::vector<uint32_t> TakeUpdates(uint32_t most = LampUpdates);
    const std::vector<FLampView>& Views() const { return views; }
    /** @brief The view was drawn at least once. */
    bool IsReady(uint32_t view) const { return state[view].drawn > 0; }
    uint32_t NumWaiting() const { uint32_t n = 0; for (const auto& v : state) n += v.dirty; return n; }
private:
    struct FState { uint32_t light = 0, side = 0; glm::vec3 center{0}; float range = 0; glm::mat4 matrix{1}; bool dirty = true; uint64_t drawn = 0; };
    std::vector<FLampView> views;
    std::vector<FState> state;
    uint32_t atlas = 0;
    uint64_t clock = 0;
};
