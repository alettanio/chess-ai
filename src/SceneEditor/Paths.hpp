#pragma once
/*
 * Curves through points, with a mesh along them: roads, rivers, rails, walls, fences, tubes or a model that is repeated.
 *
 *     const int Road = Scene.AddPath({{0, 0, 0}, {20, 0, 5}, {40, 0, 0}}, FPath::EKind::Road);
 *     Scene.LevelGround(Road);                     // the landscape below gets its height
 *     glm::vec3 Place, Direction;
 *     Scene.components[Road].path->At(12, Place, Direction);      // after 12 units, relative to the object
 */
#include "Core/Json.hpp"
#include "Engine/Objects/Objects.hpp"
#include "SceneEditor/Api.hpp"
#include <functional>
#include <string>
#include <vector>

struct BPP_SCENE_EDITOR FPath {
    enum class EKind : uint8_t { Line, Road, River, Rails, Wall, Fence, Tube, Model };
    EKind Kind = EKind::Road;
    std::vector<glm::vec3> Points;                  ///< Relative to the object.
    bool bClosed = false;
    bool bOnGround = true;                          ///< Follows the landscape below it.
    float Width = 4, Height = .12f;                 ///< Height of a wall, thickness of a road, radius of a tube is half the width.
    float Step = 1;                                 ///< Distance between two cross sections. Posts and sleepers have their own.
    float Lift = .03f;                              ///< Above the ground.
    std::string Model;                              ///< For EKind::Model: mesh asset. Its Z axis follows the path, and it is bent.
    bool operator==(const FPath& o) const { return Kind == o.Kind && Points == o.Points && bClosed == o.bClosed && bOnGround == o.bOnGround && Width == o.Width && Height == o.Height && Step == o.Step && Lift == o.Lift && Model == o.Model; }

    float Length() const;
    /** @brief Place and direction after a distance. A closed path begins again. False with less than two points. */
    bool At(float distance, glm::vec3& place, glm::vec3& direction) const;
    /** @brief Distance along the path that is nearest to a place, seen from above. away gets how far it is. */
    float Nearest(glm::vec3 place, float& away) const;
    /** @brief Places with equal distances. */
    std::vector<glm::vec3> Places(float spacing) const;
    FJson ToJson() const;
    static FPath FromJson(const FJson& json);
    /** @brief Triangles along the path. ground gives the height below a place, relative to the object. */
    void Build(const std::function<bool(float x, float z, float& height)>& ground, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const;
};
