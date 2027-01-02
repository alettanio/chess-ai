#pragma once
/*
 * Import and export for the editor and for scripts. Everything ends in a .bppasset, see Engine/Assets/Assets.hpp.
 *
 *     std::string Error;
 *     auto Name = UAssetTools::Import("C:/Models/Car.fbx", "Vehicles", Error);     // Content/Vehicles/Car.bppasset
 *     GetWorld()->SpawnModel(Name, {0, 0, 0});
 *     UAssetTools::Export(Name, "C:/Models/Car.glb", Error);
 */
#include "Engine/Materials/MaterialGraph.hpp"
#include "AssetTools/ModelData.hpp"
#include "SceneEditor/SceneEditor.hpp"

struct BPP_ASSET_TOOLS UAssetTools {
    /** @brief True for models, pictures and sounds that Import can read. */
    static bool CanImport(const std::string& file);
    /**
     * @brief Read a file of another program and write one package with everything in it.
     * @param folder Folder inside of Content. Empty is Content itself.
     * @param message What went wrong, or what could not be taken over although the import worked.
     * @return Name of the new asset, or empty. An asset with this name is replaced, so a changed model can be imported again.
     */
    static std::string Import(const std::string& file, const std::string& folder, std::string& message);
    /** @brief Write an asset for another program. Models and meshes: .fbx .glb .obj .stl, textures: .png, sounds: .wav. */
    static bool Export(const std::string& name, const std::string& file, std::string& message);
    /** @brief The same for objects of a scene with their modifiers. An empty list means all meshes. */
    static bool ExportObjects(const BPP::SceneEditor::Scene& scene, std::vector<int> objects, const std::string& file, std::string& message);
    /** @brief Save objects of a scene as one model. Their middle on the ground becomes the origin. Returns the name of the asset. */
    static std::string SaveObjects(const BPP::SceneEditor::Scene& scene, std::vector<int> objects, const std::string& name, std::string& message);
    /** @brief Save the color, shine and texture of an object as a material. */
    static std::string SaveMaterial(const BPP::SceneEditor::Scene& scene, int object, const std::string& name, std::string& message);
    /** @brief A material that follows another one. Values that are changed and saved later belong to it alone. Returns the name or an empty text. */
    static std::string CreateMaterialInstance(const std::string& parent, const std::string& name, std::string& message);
    /** @brief Write the nodes of a material or a material function. Other values of an existing asset stay. */
    static bool SaveMaterialGraph(const std::string& name, const FMaterialGraph& graph, std::string& message);
    /** @brief Write the parameters of a material made of nodes. An instance only stores those that differ from its parent. */
    static bool SaveMaterialParameters(const std::string& name, const FJson& parameters, std::string& message);
    /** @brief Write .bc7, .wav and .scene files of older versions as packages. The old files move to the trash of the project. Returns their number. */
    static int ConvertOldFiles(std::string& message);

    // ---- Parts of the functions above --------------------------------------
    static bool Pack(const FModelData& model, BPP::FPackageWriter& package, const std::string& name, std::string& message);
    static bool Unpack(const std::string& name, FModelData& model, std::string& message);
    static FModelData FromScene(const BPP::SceneEditor::Scene& scene, const std::vector<int>& objects);
};
