#pragma once
/*
 * Very large levels: the world is divided into cells, and only those near the camera are in memory.
 *
 * Scene::SplitIntoCells moves the objects of a level into one prefab per cell and makes a simple model of each cell for the distance.
 * The level itself keeps what is always needed: landscapes, cameras, the start of the player and everything with the tag "Always".
 * During a game UWorldPartition loads and removes the cells, see Gameplay/WorldPartition.hpp.
 */
#include "Core/Json.hpp"
#include "SceneEditor/Api.hpp"
#include <glm/glm.hpp>
#include <string>
#include <vector>

struct FPartitionCell {
    int x = 0, z = 0;
    std::string asset, distant;             ///< Prefab with the objects, and model for the distance. Either may be empty.
    glm::vec3 low{0}, high{0};              ///< Box around its objects.
    int objects = 0;
    bool operator==(const FPartitionCell& o) const { return x == o.x && z == o.z && asset == o.asset && distant == o.distant && low == o.low && high == o.high && objects == o.objects; }
};
struct BPP_SCENE_EDITOR FPartition {
    float Cell = 64;                        ///< Side of a cell.
    float Load = 96, Unload = 128;          ///< Distance from a source to the box of a cell.
    float Distant = 600;                    ///< Up to here cells that are not loaded show their simple model. 0 has none.
    float Detail = .15f;                    ///< Part of the triangles that the simple model keeps.
    float Budget = 2;                       ///< Milliseconds per frame for new objects.
    float Rebase = 0;                       ///< When the camera is so far from the middle, the world moves back. 0 is never.
    std::vector<FPartitionCell> Cells;
    bool IsActive() const { return !Cells.empty() || Rebase > 0; }
    bool operator==(const FPartition& o) const { return Cell == o.Cell && Load == o.Load && Unload == o.Unload && Distant == o.Distant && Detail == o.Detail && Budget == o.Budget && Rebase == o.Rebase && Cells == o.Cells; }
    FJson ToJson() const;
    static FPartition FromJson(const FJson& json);
};
namespace BPP::SceneEditor {
/** @brief A prefab that is placed in small steps, so no frame takes long. */
struct FPlacement {
    std::string asset;
    std::shared_ptr<const FJson> parts;
    glm::vec3 position{0};
    size_t next = 0;
    uint32_t instance = 0;
    std::vector<std::pair<std::string, uint32_t>> made;     ///< Name of the part and uid of its object.
    bool failed = false;
    bool IsDone() const { return failed || !parts || next >= (*parts)["Parts"].Size(); }
};
/** @brief Read the parts of a prefab in any thread. Null when it contains other prefabs or is damaged, then Scene::PrefabParts has to do it. */
BPP_SCENE_EDITOR std::shared_ptr<const FJson> ReadPrefabFile(const std::string& file);
}
