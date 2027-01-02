#pragma once
/* A model between a file of another program and the engine. Every format is read into it and written from it. */
#include "Core/Core.h"
#include "Engine/Assets/AssetData.hpp"
#include "Animation/Clip.hpp"
#include "TextureEngine/TextureLoader.hpp"

#ifdef BPP_ASSET_TOOLS_EXPORTS
#define BPP_ASSET_TOOLS __declspec(dllexport)
#else
#define BPP_ASSET_TOOLS __declspec(dllimport)
#endif

struct FModelData {
    struct FVertex { glm::vec3 Position{0}, Normal{0}; glm::vec2 UV{0}; };
    /** Change of a mesh for every point, see FMesh::Source. */
    struct FMorph { std::string Name; std::vector<glm::vec3> Position, Normal; };
    struct FMesh {
        std::string Name;
        std::vector<FVertex> Vertices;
        std::vector<uint32_t> Indices;
        /** Point of the file for every vertex, for meshes with bones or morph targets. The lists below belong to points. */
        std::vector<uint32_t> Source;
        std::vector<FSkinVertex> Skin;
        std::vector<FSkinData::FJoint> Joints;
        std::vector<FMorph> Morphs;
    };
    struct FPicture {
        std::string Name;
        std::vector<uint8_t> File;      ///< Contents of a PNG, JPG or other image file.
    };
    /** Picture is the color. Maps are pictures with a channel for every EMaterialMap, or -1. */
    struct FMaterial {
        std::string Name;
        ObjectMaterial Values;
        int Picture = -1;
        std::array<int, MaterialMapCount> Maps;
        std::array<int, MaterialMapCount> Channels{};
        FMaterial() { Maps.fill(-1); }
        FMaterial(std::string name, const ObjectMaterial& values, int picture) : FMaterial() { Name = std::move(name); Values = values; Picture = picture; }
        void SetMap(EMaterialMap map, int picture, int channel = 0) { Maps[size_t(map)] = picture; Channels[size_t(map)] = channel; }
    };
    /** One mesh with one material at its place. */
    struct FPart { std::string Name; int Mesh = -1, Material = -1; glm::vec3 Position{0}, Rotation{0}, Scale{1}; };
    std::vector<FMesh> Meshes;
    std::vector<FPicture> Pictures;
    std::vector<FMaterial> Materials;
    std::vector<FPart> Parts;
    FSkeleton Skeleton;
    std::vector<FAnimationClip> Animations;
    /** Things that could not be taken over, for the person who imports. */
    std::vector<std::string> Warnings;
    void Warn(const std::string& text) { for (const auto& w : Warnings) if (w == text) return; Warnings.push_back(text); }
    /** @brief Join equal vertices and give a mesh without normals flat ones. */
    BPP_ASSET_TOOLS static void Finish(FMesh& mesh);
    /**
     * @brief Set place, rotation and scale of a part from a matrix.
     * @return False if they cannot describe it, for example a mirrored or sheared one. The matrix then belongs into the vertices.
     */
    BPP_ASSET_TOOLS static bool Place(FPart& part, const glm::mat4& matrix);
    /** @brief Write a matrix into the vertices. Mirrored triangles are turned around. */
    BPP_ASSET_TOOLS static void Bake(FMesh& mesh, const glm::mat4& matrix);
    /** @brief Bones and morph targets for the vertices as they are now, or null. */
    BPP_ASSET_TOOLS static std::shared_ptr<FSkinData> MakeSkin(const FMesh& mesh);
    /** @brief Keep the four strongest bones. */
    BPP_ASSET_TOOLS static FSkinVertex Weights(std::vector<std::pair<int, float>> bones);
    /** @brief Move the vertices to the place that the skeleton gives them in its rest pose, so the mesh looks right without bones as well. */
    BPP_ASSET_TOOLS void BindToRest(FMesh& mesh) const;
};

/** @brief Read .fbx, .obj, .gltf, .glb or .stl. Paths are UTF-8. The result is in meters with Y upwards. */
BPP_ASSET_TOOLS bool ReadModelFile(const std::string& path, FModelData& model, std::string& error);
/** @brief Write .fbx, .obj, .glb or .stl. Pictures are inside of .fbx and .glb, and beside an .obj. */
BPP_ASSET_TOOLS bool WriteModelFile(const std::string& path, const FModelData& model, std::string& error);

// One function per format, see the files of the same name.
bool ReadUfbx(const std::string& path, FModelData& model, std::string& error);
bool ReadGltf(const std::string& path, FModelData& model, std::string& error);
bool ReadStl(const std::string& path, FModelData& model, std::string& error);
bool WriteFbx(const std::string& path, const FModelData& model);
bool WriteGlb(const std::string& path, const FModelData& model);
bool WriteObj(const std::string& path, const FModelData& model);
bool WriteStl(const std::string& path, const FModelData& model);
/** @brief Contents of a picture that a model names, searched beside the model as well. */
std::vector<uint8_t> FindPicture(const std::string& modelFile, const std::string& name);
/** @brief ".jpg" or ".png", from the first bytes of a picture. */
inline const char* PictureExtension(const std::vector<uint8_t>& file) { return file.size() > 2 && file[0] == 0xFF && file[1] == 0xD8 ? ".jpg" : ".png"; }
inline std::vector<uint8_t> ReadBytes(const std::string& path) { const auto text = NwxReadFile(path); return {text.begin(), text.end()}; }
inline bool WriteBytes(const std::string& path, const std::vector<uint8_t>& bytes) { return NwxWriteFile(path, bytes.data(), bytes.size()); }
/** @brief Number of a picture in the model. Equal ones are stored once. -1 for no data. */
int AddPicture(FModelData& model, const std::string& name, std::vector<uint8_t> file);
