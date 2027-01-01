#pragma once
/* Navigation of a scene: which objects take part, and areas with their costs. The mesh itself is FNavMesh in AI/NavMesh.hpp. */
#include "AI/NavMesh.hpp"
#include "Core/Json.hpp"
#include "SceneEditor/SceneEditor.hpp"

/** @brief Kind of ground. Index 0 is blocked, index 1 the usual ground. The project keeps them in Config/Navigation.json. */
struct FNavAreaType { std::string Name; float Cost = 1; glm::vec3 Color{.2f, .6f, .9f}; };
class BPP_SCENE_EDITOR FNavigationConfig {
public:
    static FNavigationConfig& Get();
    std::vector<FNavAreaType> Areas;
    FNavSettings Agent;                     ///< Size of everybody who uses the mesh.
    /** @brief Index of an area, or the usual ground when there is no such name. */
    uint8_t Find(const std::string& name) const;
    FNavFilter Filter() const;
    void Reset();
    bool Load(const std::string& file);
    bool Save(const std::string& file) const;
};
namespace BPP::SceneEditor {
BPP_SCENE_EDITOR FJson NavRoleToJson(const FNavRole& role);
BPP_SCENE_EDITOR void NavRoleFromJson(const FJson& json, FNavRole& role);
}
