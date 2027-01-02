#pragma once
/* What the assets of a package contain. Files are described in Core/Assets/Package.hpp, textures in TextureEngine. */
#include "Core/Assets/Package.hpp"
#include "Core/Json.hpp"
#include "Engine/Api.hpp"
#include "Engine/Objects/Objects.hpp"
#include "Engine/Renderer/Skinning.hpp"
#include <string>
#include <vector>

/** @brief Triangles that are ready for the graphics card. */
struct BPP_ENGINE FMeshAsset {
    std::vector<Vertex> Vertices;
    std::vector<uint32_t> Indices;
    glm::vec3 Low{0}, High{0};          ///< Box around the vertices, set by FindBounds and by reading a file.
    std::shared_ptr<const FSkinData> Skin;  ///< Bones and morph targets, or null.
    void FindBounds();
    bool IsValid() const;
};
/** @brief Look of a surface together with its textures. */
struct FMaterialAsset {
    ObjectMaterial Values;              ///< Without the maps, which are known by their names here.
    std::string Texture;                ///< Name of a texture asset, or empty.
    /** Names for every EMaterialMap. "Rust#1" reads the second channel (green) of a picture. */
    std::array<std::string, MaterialMapCount> Maps;
    /** An instance takes everything from another material and only stores its differences in Own. */
    std::string Parent;
    FJson Own;
    /** Nodes of the material, see FMaterialGraph. Null for a material that only has values. */
    FJson Graph;
    /** Values of its parameters by name that differ from the graph. */
    FJson Parameters = FJson::Object();
};
/** @brief Names of the maps for files, the editor and scripts, for example "Normal". */
BPP_ENGINE const char* MaterialMapName(EMaterialMap map);
/** @brief Values of a material by name. Usual ones are left out unless complete is true. Maps are not part of it. */
BPP_ENGINE FJson MaterialToJson(const ObjectMaterial& values, bool complete = false);
BPP_ENGINE void MaterialFromJson(const FJson& json, ObjectMaterial& values);
/** @brief What differs between two materials, for Own of an instance. */
BPP_ENGINE FJson MaterialDifference(const FMaterialAsset& parent, const FMaterialAsset& child);
/** @brief Take over what Own of an instance contains. */
BPP_ENGINE void ApplyMaterialJson(const FJson& own, FMaterialAsset& material);
/** @brief Several meshes at their places, for example a car with its wheels. */
struct FModelAsset {
    struct FPart {
        std::string Name, Mesh, Material;   ///< Names of assets. ":Name" is one of the same package.
        glm::vec3 Position{0}, Rotation{0}, Scale{1};
    };
    std::vector<FPart> Parts;
    std::string Skeleton;               ///< Skeleton asset for parts with bones, or empty.
    std::vector<std::string> Animations;///< Animation assets that came with the model.
};
/** @brief Sound with 16 bits per sample. */
struct FSoundAsset {
    uint32_t Channels = 1, Rate = 44100;
    std::vector<int16_t> Samples;
    size_t Length() const { return Samples.size() / Channels; }
};

namespace BPP {
/** @brief Vertices and indices are stored as small differences, which compress far better and are exact. */
BPP_ENGINE bool AddMesh(FPackageWriter& package, const std::string& name, const FMeshAsset& mesh);
BPP_ENGINE bool ReadMesh(const FPackageReader& package, const FAssetRecord& record, FMeshAsset& mesh);
BPP_ENGINE void AddMaterial(FPackageWriter& package, const std::string& name, const FMaterialAsset& material);
BPP_ENGINE bool ReadMaterial(const FAssetRecord& record, FMaterialAsset& material);
BPP_ENGINE bool AddModel(FPackageWriter& package, const std::string& name, const FModelAsset& model);
BPP_ENGINE bool ReadModel(const FAssetRecord& record, FModelAsset& model);
/** @param uses Names of the assets in the scene, so they can be found without reading it. */
BPP_ENGINE void AddScene(FPackageWriter& package, const std::string& name, const std::string& text, const std::vector<std::string>& uses = {});
/** @brief A prefab or data asset: JSON with the class it belongs to. */
BPP_ENGINE void AddJson(FPackageWriter& package, EAssetType type, const std::string& name, const std::string& className, const FJson& json, const std::vector<std::string>& uses = {});
BPP_ENGINE bool ReadJson(const FPackageReader& package, const FAssetRecord& record, std::string& className, FJson& json);
BPP_ENGINE bool ReadScene(const FPackageReader& package, const FAssetRecord& record, std::string& text);
BPP_ENGINE bool AddSound(FPackageWriter& package, const std::string& name, const FSoundAsset& sound);
BPP_ENGINE bool ReadSound(const FPackageReader& package, const FAssetRecord& record, FSoundAsset& sound);
/** @brief PCM with 8 to 32 bits or floating point, mono or stereo. */
BPP_ENGINE bool ParseWave(const std::string& data, FSoundAsset& sound);
}
