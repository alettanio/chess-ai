#pragma once
/* Physics of a scene that needs more than one body per object: materials, profiles, cloth, broken pieces and ragdolls. */
#include "Core/Json.hpp"
#include "Physichs/SoftBody.hpp"
#include "Physichs/Vehicle.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <map>

/** @brief How a surface behaves. Stored as a data asset of the class PhysicsMaterial. */
struct FPhysicsMaterial {
    std::string Name;                       ///< Of the asset.
    float Friction = .5f;                   ///< While it slides.
    float StaticFriction = -1;              ///< Before it begins to slide. Below 0 the same.
    float Bounce = .35f;
    float Density = 0;                      ///< Kilograms per cubic meter. 0 leaves the mass of the object.
    std::string Surface;                    ///< Free name for games, for example "Metal" for the sound of a step.
};
BPP_SCENE_EDITOR bool LoadPhysicsMaterial(const std::string& asset, FPhysicsMaterial& material);
BPP_SCENE_EDITOR bool SavePhysicsMaterial(const std::string& asset, const FPhysicsMaterial& material);

/** @brief Named rules for what touches what. The project keeps them in Config/Physics.json. */
struct FCollisionProfile { std::string Name; uint16_t Layer = 1, Mask = 0xFFFF; bool Trigger = false; };
class BPP_SCENE_EDITOR FCollisionProfiles {
public:
    static FCollisionProfiles& Get();
    std::array<std::string, 16> Layers;     ///< Names of the 16 layers.
    std::vector<FCollisionProfile> Profiles;
    const FCollisionProfile* Find(const std::string& name) const;
    int Layer(const std::string& name) const;
    void Reset();
    bool Load(const std::string& file);
    bool Save(const std::string& file) const;
};

namespace BPP::SceneEditor {
/** @brief Cut a closed or open mesh into pieces with straight cuts. Cut surfaces are closed. */
struct FMeshPiece { std::vector<Vertex> vertices; std::vector<uint32_t> indices; glm::vec3 center{0}; };
BPP_SCENE_EDITOR std::vector<FMeshPiece> FractureMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, int pieces, uint32_t seed, const glm::vec3* impact = nullptr);
/** @brief Form of a mesh for collisions. scale is applied to the points, and center becomes the origin. */
BPP_SCENE_EDITOR std::shared_ptr<const Physics::ShapeData> MakeSolid(EBodyShape shape, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 half, glm::vec3 scale);
/** What the physics debugger draws. */
enum EPhysicsView : uint32_t { ShowColliders = 1, ShowContacts = 2, ShowVelocity = 4, ShowMass = 8, ShowJoints = 16, ShowSleeping = 32, ShowBones = 64,
    ShowNavigation = 128,       ///< Navigation mesh, areas and links.
    ShowPaths = 256,            ///< Ways of characters, only in a game.
    ShowSenses = 512,           ///< What characters see and remember, only in a game.
    ShowCells = 1024            ///< Cells of a large world.
};
}
