#pragma once
/*
 * The one place that finds and loads assets. The editor, scenes, the interface and scripts all use it, so an asset has
 * the same name everywhere and is in memory once.
 *
 * Names:   "Car"             the main asset of Content/Car.bppasset
 *          "Vehicles/Car"    in a folder. The folder may be left out when no other asset has the name
 *          "Car:Wheel"       one asset inside of the package
 *          "grass.bc7"       files of older versions work as well: .bc7, .wav and .scene
 */
#include "Engine/Assets/AssetData.hpp"
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>

/** @brief One asset of the project, as listed without loading it. */
struct FAssetItem {
    std::string Name;               ///< For every function that takes a name.
    std::string File;               ///< Path of the file.
    EAssetType Type = EAssetType::None;
    bool bMain = true;              ///< False for the parts of a package.
};

/** @brief Use it on the main thread. */
class BPP_ENGINE FAssets {
public:
    static FAssets& Get();

    /** @brief Path of the file and the asset in it, for example "C:/MyGame/Content/Car.bppasset:Wheel". Empty if there is none. */
    std::string Find(const std::string& name, EAssetType type = EAssetType::None);
    /** @brief The shortest name for a path. The opposite of Find. */
    static std::string NameOf(const std::string& path);
    /** @brief Type of the main asset of a file, also for old formats. */
    static EAssetType TypeOf(const std::string& file);
    /** @brief All assets of one type, or all of them, sorted by name. */
    std::vector<FAssetItem> List(EAssetType type = EAssetType::None, bool parts = false);

    /** @brief Index of a texture on the graphics card, or UINT32_MAX. It is loaded once and then stays. An empty name is no texture. */
    uint32_t Texture(const std::string& name);
    /** @brief Name of a texture that was loaded with Texture. Empty for UINT32_MAX and unknown ones. */
    std::string TextureName(uint32_t texture) const;
    std::shared_ptr<const FMeshAsset> Mesh(const std::string& name);
    bool Material(const std::string& name, FMaterialAsset& material);
    /** @brief The parts have complete names afterwards. A single mesh is a model with one part. */
    bool Model(const std::string& name, FModelAsset& model);
    bool Scene(const std::string& name, std::string& text);
    std::shared_ptr<const FSoundAsset> Sound(const std::string& name);

    /** @brief The name, or the name with a number when an asset has it already. */
    std::string Free(const std::string& name);
    /** @brief Write a package and forget what was loaded from the old file. */
    bool Save(const std::string& file, const BPP::FPackageWriter& package);
    /** @brief Files were added, removed or changed by somebody else. */
    void Refresh();

    /** @brief How textures reach the graphics card. BppEngine sets it. Without it Texture returns UINT32_MAX. */
    void SetTextureLoader(std::function<uint32_t(const std::string& path)> load) { loadTexture = std::move(load); textures.clear(); textureNames.clear(); }
    /** @brief Give a texture that already exists a name, such as "@default". */
    void SetTexture(const std::string& name, uint32_t texture) { textures[name] = texture; textureNames[texture] = name; }
private:
    FAssets() = default;
    std::string Relative(const std::string& name, const std::string& package) const { return !name.empty() && name[0] == ':' ? package + name : name; }
    const BPP::FAssetRecord* Open(const std::string& name, EAssetType type, std::string& path);
    const std::vector<FAssetItem>& Files();
    BPP::FPackageReader reader;                     ///< The package that was used last.
    std::vector<FAssetItem> files;
    bool listed = false;
    std::unordered_map<std::string, std::string> found;
    std::function<uint32_t(const std::string&)> loadTexture;
    std::unordered_map<std::string, uint32_t> textures;
    std::unordered_map<uint32_t, std::string> textureNames;
    std::unordered_map<std::string, std::weak_ptr<const FMeshAsset>> meshes;
    std::map<std::string, std::shared_ptr<const FSoundAsset>> sounds;
};
