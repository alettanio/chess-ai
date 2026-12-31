#pragma once
/* What the assets of a package contain. Files are described in Core/Assets/Package.hpp, textures in TextureEngine. */
#include "Core/Assets/Package.hpp"
#include "Engine/Api.hpp"
#include "Engine/Objects/Objects.hpp"
#include <string>
#include <vector>

/** @brief Triangles that are ready for the graphics card. */
struct BPP_ENGINE FMeshAsset {
    std::vector<Vertex> Vertices;
    std::vector<uint16_t> Indices;
    glm::vec3 Low{0}, High{0};          ///< Box around the vertices, set by FindBounds and by reading a file.
    void FindBounds();
    bool IsValid() const;
};
/** @brief Look of a surface together with its texture. */
struct FMaterialAsset {
    ObjectMaterial Values;
    std::string Texture;                ///< Name of a texture asset, or empty.
};
/** @brief Several meshes at their places, for example a car with its wheels. */
struct FModelAsset {
    struct FPart {
        std::string Name, Mesh, Material;   ///< Names of assets. ":Name" is one of the same package.
        glm::vec3 Position{0}, Rotation{0}, Scale{1};
    };
    std::vector<FPart> Parts;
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
BPP_ENGINE void AddScene(FPackageWriter& package, const std::string& name, const std::string& text);
BPP_ENGINE bool ReadScene(const FPackageReader& package, const FAssetRecord& record, std::string& text);
BPP_ENGINE bool AddSound(FPackageWriter& package, const std::string& name, const FSoundAsset& sound);
BPP_ENGINE bool ReadSound(const FPackageReader& package, const FAssetRecord& record, FSoundAsset& sound);
/** @brief PCM with 8 to 32 bits or floating point, mono or stereo. */
BPP_ENGINE bool ParseWave(const std::string& data, FSoundAsset& sound);
}
