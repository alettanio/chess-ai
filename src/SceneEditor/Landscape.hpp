#pragma once
/*
 * Ground made of heights, with painted layers of materials, and the plants on it.
 *
 *     const int Ground = Scene.AddLandscape(8, 1);                     // 8 x 8 parts of 64 x 64 units
 *     auto& Land = Scene.EditLandscape(Ground);                        // a copy when undo still needs the old one
 *     Land.Generate({});                                               // hills
 *     Land.Apply({FLandscapeBrush::ETool::Raise, 8, 1}, {10, 20}, .1f);
 *
 * Heights lie at the corners of a grid around the middle of the object. They are stored in blocks that copies share until one of them
 * changes, so an undo step only costs what was touched. Scene::UpdateExtras turns changed parts into meshes for the renderer.
 */
#include "Engine/Assets/AssetData.hpp"
#include "SceneEditor/Api.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/type_precision.hpp>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

/** @brief One of four materials of a landscape. */
struct FLandscapeLayer {
    std::string Name = "Layer", Texture, Normal;    ///< Assets. Without a picture the color alone is shown.
    glm::vec3 Color{1};
    float Tiling = .25f;                            ///< Repeats of the picture per unit.
    float Roughness = .9f;
    bool operator==(const FLandscapeLayer& o) const { return Name == o.Name && Texture == o.Texture && Normal == o.Normal && Color == o.Color && Tiling == o.Tiling && Roughness == o.Roughness; }
};
struct FLandscapeBrush {
    enum class ETool : uint8_t { Raise, Lower, Smooth, Flatten, Noise, Erode, Paint };
    ETool Tool = ETool::Raise;
    float Radius = 6, Strength = 1;                 ///< Raise moves the middle by this many units per second.
    float Falloff = .6f;                            ///< Part of the radius in which the strength fades out.
    int Layer = 1;                                  ///< For Paint.
    float Target = 0;                               ///< Height for Flatten.
    uint32_t Seed = 1;
};
/** @brief Hills from a formula. */
struct FLandscapeNoise {
    uint32_t Seed = 1;
    float Height = 24, Size = 160;                  ///< Of the largest hills.
    int Octaves = 6;
    float Roughness = .5f;                          ///< How strong each smaller wave is.
    float Ridges = 0;                               ///< 0 round hills, 1 sharp mountains.
    float Terraces = 0;                             ///< Height of flat steps, 0 for none.
    float Island = 0;                               ///< 1 lowers the border.
    bool bAdd = false;                              ///< Keep what is there.
};
struct FLandscapeErosion {
    int Drops = 60000;
    uint32_t Seed = 1;
    int Steps = 48;                                 ///< Longest way of a drop.
    float Erode = .3f, Deposit = .3f, Capacity = 4, Inertia = .05f, Evaporate = .02f;
};
/** @brief Chooses layers from height and slope. */
struct FLandscapeAutoPaint { float SteepFrom = 32, SteepTo = 42; int SteepLayer = 2; float HighFrom = 1e9f, HighTo = 1e9f; int HighLayer = 3; float LowFrom = -1e9f, LowTo = -1e9f; int LowLayer = 1; int BaseLayer = 0; };
/** Changed corners, both inclusive. Empty when x1 < x0. */
struct FLandscapeArea { int x0 = 1 << 30, z0 = 1 << 30, x1 = -1, z1 = -1; bool IsEmpty() const { return x1 < x0 || z1 < z0; } void Add(int x, int z) { x0 = std::min(x0, x); z0 = std::min(z0, z); x1 = std::max(x1, x); z1 = std::max(z1, z); } };

class BPP_SCENE_EDITOR FLandscape {
public:
    static constexpr int Part = 64, MaxParts = 64, Layers = 4;
    explicit FLandscape(int parts = 4, float spacing = 1);
    std::vector<FLandscapeLayer> Materials;         ///< Always four. The first one covers everything at the beginning.
    std::string Material;                           ///< Own material asset instead of the layers. Its UV go once over the ground.

    int Parts() const { return parts; }
    /** @brief Corners along one side. */
    int Corners() const { return parts * Part + 1; }
    float Spacing() const { return spacing; }
    float Size() const { return float(parts * Part) * spacing; }
    void SetSpacing(float value);
    /** @brief Another number of parts. The middle stays where it is. */
    void Resize(int newParts);

    float Height(int x, int z) const;
    void SetHeight(int x, int z, float height);
    /** @brief Parts of the four layers, together 255. */
    glm::u8vec4 Weights(int x, int z) const;
    void SetWeights(int x, int z, glm::u8vec4 weights);
    glm::vec3 Normal(int x, int z) const;
    /** @brief Ground below a place relative to the middle. False outside. */
    bool HeightAt(float x, float z, float& height, glm::vec3* normal = nullptr) const;
    /** @brief Strength of a layer from 0 to 1. */
    float LayerAt(float x, float z, int layer) const;
    /** @brief The first place that a line touches. */
    bool Ray(glm::vec3 origin, glm::vec3 direction, float length, float& distance, glm::vec3& normal) const;
    void Limits(float& low, float& high) const;
    glm::vec3 Place(int x, int z) const { return {(float(x) - float(parts * Part) * .5f) * spacing, Height(x, z), (float(z) - float(parts * Part) * .5f) * spacing}; }

    // ---- Changes. All of them return what they have touched.
    FLandscapeArea Apply(const FLandscapeBrush& brush, glm::vec2 middle, float seconds);
    FLandscapeArea Generate(const FLandscapeNoise& noise);
    /** @brief Water that carries ground away. progress gets 0 to 1 and returns false to stop. */
    FLandscapeArea Erode(const FLandscapeErosion& erosion, const std::function<bool(float)>& progress = {});
    FLandscapeArea AutoPaint(const FLandscapeAutoPaint& rule);
    /** @brief Ground along a line gets its height, for example under a road. Points are relative to the middle. */
    FLandscapeArea Level(const std::vector<glm::vec3>& line, float width, float falloff, int layer = -1);

    // ---- Files
    /** @brief A grayscale picture (.png with 8 or 16 bits, .r16, .raw) becomes the heights between low and high. Another size is stretched. Returns the reason when it fails. */
    std::string Import(const std::string& file, float low, float high);
    /** @brief .png with 16 bits, or the plain numbers as .r16. */
    std::string Export(const std::string& file) const;
    void Write(BPP::FPackageWriter& package, const std::string& name) const;
    static std::shared_ptr<FLandscape> Read(const BPP::FPackageReader& package, const BPP::FAssetRecord& record);

    /** @brief Changes with every change of a part, also of its neighbors. Equal numbers mean equal meshes. */
    uint64_t PartRevision(int x, int z) const;
    /** @brief Of the heights, and of the layers. */
    uint64_t HeightRevision() const { return heightRevision; }
    uint64_t WeightRevision() const { return weightRevision; }
    std::vector<float> Heights() const;
    /** @brief Call it after Materials or Material was changed. */
    void LayersChanged();
    bool operator==(const FLandscape& o) const;
private:
    struct FBlock { std::array<float, size_t(Part) * Part> heights{}; std::array<glm::u8vec4, size_t(Part) * Part> weights; uint64_t revision = 0; FBlock() { weights.fill({255, 0, 0, 0}); } };
    int parts;
    float spacing;
    std::vector<std::shared_ptr<FBlock>> blocks;    ///< One more in each direction for the last corners.
    uint64_t heightRevision = 0, weightRevision = 0;
    const FBlock& Block(int x, int z) const { return *blocks[size_t(z / Part) * size_t(parts + 1) + size_t(x / Part)]; }
    FBlock& Change(int x, int z);
};

/** @brief Kind of plant, stone or other thing that covers the ground. */
struct FFoliageType {
    std::string Mesh = "*Grass";                    ///< Mesh or model asset, or *Grass, *Bush, *Tree and *Stone.
    std::string Material;                           ///< Empty keeps the one of the model.
    float Density = 40;                             ///< Per 100 square units.
    float ScaleMin = .8f, ScaleMax = 1.25f;
    bool bRandomTurn = true;
    float Align = 0;                                ///< 1 stands at right angles to the ground.
    float Tilt = 4;                                 ///< Largest random angle in degrees.
    float SlopeMin = 0, SlopeMax = 40, HeightMin = -10000, HeightMax = 10000;
    int Layer = -1;                                 ///< Only where this layer of the landscape is strong. -1 is everywhere.
    float Distance = 0;                             ///< Units per pixel is not asked: farther away nothing is drawn. 0 is always.
    float Wind = .1f;
    bool bShadow = true;
    float Sink = .02f;                              ///< So deep in the ground.
    std::string Maker;                              ///< Node of a procedural graph that made this kind. Running the graph again replaces it.
};
/** @brief All plants of one object. Cells of 16 units are culled and drawn together. */
class BPP_SCENE_EDITOR FFoliage {
public:
    static constexpr float Cell = 16;
    struct FKey { int type, x, z; bool operator<(const FKey& o) const { return std::tie(type, x, z) < std::tie(o.type, o.x, o.z); } };
    std::vector<FFoliageType> Types;
    /** What a plant stands on. Returns false where there is no ground. Places are relative to the object. */
    using FGround = std::function<bool(float x, float z, float& height, glm::vec3& normal, const FFoliageType& type)>;
    /** @brief Fill a circle up to the density. amount is the part that is added now. Returns the number of new ones. */
    int Paint(int type, glm::vec2 middle, float radius, float amount, const FGround& ground, uint32_t seed);
    /** @brief Remove a part of the plants in a circle. type -1 removes all kinds. */
    int Erase(int type, glm::vec2 middle, float radius, float amount, uint32_t seed);
    /** @brief Remove a kind and plant it again in a rectangle. The same seed gives the same plants. */
    int Scatter(int type, glm::vec2 low, glm::vec2 high, const FGround& ground, uint32_t seed);
    void Add(int type, const FInstance& plant);
    void AddMany(int type, const std::vector<FInstance>& plants);
    /** @brief The ground was changed: everything in this box gets its new height. */
    int Settle(glm::vec2 low, glm::vec2 high, const FGround& ground);
    void RemoveType(int type);
    size_t Num(int type = -1) const;
    const std::map<FKey, std::shared_ptr<const FInstanceGroup>>& Cells() const { return cells; }
    uint64_t Revision() const { return revision; }
    void Changed();
    void Write(BPP::FPackageWriter& package, const std::string& name) const;
    static std::shared_ptr<FFoliage> Read(const BPP::FPackageReader& package, const BPP::FAssetRecord& record);
private:
    std::map<FKey, std::shared_ptr<const FInstanceGroup>> cells;
    uint64_t revision = 0;
    void Put(FKey key, std::vector<FInstance> plants);
    FInstance Make(const FFoliageType& type, glm::vec3 place, glm::vec3 normal, uint32_t random) const;
};

namespace BPP::SceneEditor {
/** @brief Mesh of one part with its levels of detail. Borders hang down a little, so different levels leave no holes. */
BPP_SCENE_EDITOR std::shared_ptr<const FSharedMesh> MakeLandscapePart(const FLandscape& land, int x, int z, glm::vec3& middle, float& radius);
/** @brief Meshes of a kind of foliage: several for a tree with leaves. */
struct FFoliageMesh { std::shared_ptr<const FSharedMesh> mesh; ObjectMaterial material; uint32_t texture = UINT32_MAX; glm::vec3 low{0}, high{0}; };
BPP_SCENE_EDITOR std::vector<FFoliageMesh> FoliageMeshes(const FFoliageType& type);
}
