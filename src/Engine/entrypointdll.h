#pragma once

#include <cstdint>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_access.hpp>

extern std::vector<Object> objects;

class Object{
public:
    ObjectData data;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    DrawIndexedIndirectCommand infocommand;
    uint32_t offsetofverites;
    uint32_t offsetofindices;

    void AddCube(glm::vec3 position, float size = 0.5f);
};

extern HWND window;

namespace BppEnigne{
    uint32_t initEngine();
}