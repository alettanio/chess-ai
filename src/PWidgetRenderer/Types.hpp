#pragma once

#include <cstdint>
#include <vector>
#include <glm/glm.hpp>
#include "Core/Math.hpp"

/** Vertex layout consumed by the HUD Vulkan pipeline. */
struct Vertex_hud {
    glm::vec2 pos;
    hvec2 uv;
    glm::vec4 color;
};

/** CPU-side geometry for one rectangle. */
struct HudQuadData {
    std::vector<Vertex_hud> vertices;
    std::vector<uint16_t> indices;
};
