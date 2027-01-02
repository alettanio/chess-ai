#pragma once
/*
 * A graph that fills the world with things: points are made, sorted out by rules, moved, and become plants, objects or ground.
 *
 *     FProceduralGraph Graph;
 *     const auto Points = Graph.Add("Surface Points"), Slope = Graph.Add("Slope"), Trees = Graph.Add("Place Plants");
 *     Graph.Connect(Points, Slope, 0);
 *     Graph.Connect(Slope, Trees, 0);
 *     Scene.RunProcedural(Landscape, Graph);
 *
 * The same graph and seed always give the same world. Running it again replaces what it made before.
 */
#include "AI/BehaviorTree.hpp"
#include "Core/Json.hpp"
#include "SceneEditor/Api.hpp"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct FProceduralType {
    std::string name, category, help;
    std::vector<std::string> inputs;        ///< Each one takes points.
    bool output = true;
    std::vector<FBehaviorField> fields;
};
struct FProceduralNode { uint32_t id = 0; std::string type; FJson values = FJson::Object(); glm::vec2 place{0}; };
struct FProceduralLink { uint32_t from = 0, to = 0; int input = 0; };
/** @brief A place with everything that later nodes may use. Relative to the object that runs the graph. */
struct FProceduralPoint { glm::vec3 position{0}, normal{0, 1, 0}; float scale = 1, turn = 0; uint32_t seed = 1; };
/** @brief What a graph can ask about the world. Everything is relative to the object that runs it. */
struct FProceduralWorld {
    glm::vec2 low{-50}, high{50};           ///< Largest area.
    std::function<bool(float x, float z, float& height, glm::vec3& normal)> ground;
    std::function<float(float x, float z, int layer)> layer;
    std::function<std::vector<glm::vec3>(const std::string& tag)> objects;
    /** Places along all paths whose name begins with this. turns gets their directions. */
    std::function<std::vector<glm::vec3>(const std::string& name, float spacing, std::vector<glm::vec3>* turns)> path;
};
struct FProceduralResult {
    struct FGroup { const FProceduralNode* node = nullptr; std::vector<FProceduralPoint> points; };
    std::vector<FGroup> plants, objects, ground;
    size_t points = 0;
};
class BPP_SCENE_EDITOR FProceduralGraph {
public:
    std::vector<FProceduralNode> nodes;
    std::vector<FProceduralLink> links;
    static const std::vector<FProceduralType>& Types();
    static const FProceduralType* FindType(const std::string& name);
    const FProceduralNode* Find(uint32_t id) const;
    FProceduralNode* Find(uint32_t id) { return const_cast<FProceduralNode*>(static_cast<const FProceduralGraph*>(this)->Find(id)); }
    uint32_t Add(const std::string& type, glm::vec2 place = {});
    void Remove(uint32_t id);
    /** @brief Returns the reason when it is impossible. An input has one connection, a new one replaces the old one. */
    std::string Connect(uint32_t from, uint32_t to, int input = 0);
    std::vector<FBehaviorProblem> Check() const;
    /** @brief Calculate all points. It does not change the world, so it may run in any thread. */
    FProceduralResult Run(const FProceduralWorld& world, uint32_t seed) const;
    FJson ToJson() const;
    static FProceduralGraph FromJson(const FJson& json);
    /** @brief A small forest to begin with. */
    static FProceduralGraph Create();
    static bool Save(const std::string& asset, const FProceduralGraph& graph);
    static bool Load(const std::string& asset, FProceduralGraph& graph);
};
