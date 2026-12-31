#pragma once
/* A model between a file of another program and the engine. Every format is read into it and written from it. */
#include "Core/Core.h"
#include "Engine/Assets/AssetData.hpp"
#include "TextureEngine/TextureLoader.hpp"

#ifdef BPP_ASSET_TOOLS_EXPORTS
#define BPP_ASSET_TOOLS __declspec(dllexport)
#else
#define BPP_ASSET_TOOLS __declspec(dllimport)
#endif

struct FModelData {
    struct FVertex { glm::vec3 Position{0}, Normal{0}; glm::vec2 UV{0}; };
    struct FMesh { std::string Name; std::vector<FVertex> Vertices; std::vector<uint32_t> Indices; };
    struct FPicture {
        std::string Name;
        std::vector<uint8_t> File;      ///< Contents of a PNG, JPG or other image file.
    };
    struct FMaterial { std::string Name; ObjectMaterial Values; int Picture = -1; };
    /** One mesh with one material at its place. */
    struct FPart { std::string Name; int Mesh = -1, Material = -1; glm::vec3 Position{0}, Rotation{0}, Scale{1}; };
    std::vector<FMesh> Meshes;
    std::vector<FPicture> Pictures;
    std::vector<FMaterial> Materials;
    std::vector<FPart> Parts;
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
