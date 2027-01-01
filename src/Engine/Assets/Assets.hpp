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
#include "Engine/Materials/MaterialGraph.hpp"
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
    FUuid Id;                       ///< The same after renaming and moving. Not valid for old formats.
    std::vector<std::string> Uses;  ///< Names of other assets as they are written in the file.
    uint64_t Bytes = 0, Stored = 0; ///< Size in memory and in the file.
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
    /** @brief Name of the asset with this number, or empty. */
    std::string NameOfId(const FUuid& id);
    /** @brief Number of an asset, not valid for old formats and missing ones. */
    FUuid IdOf(const std::string& name);

    // ---- Relations between assets ------------------------------------------
    /** @brief Assets that this one needs, with complete names. "Car" asks for the whole package. */
    std::vector<std::string> Dependencies(const std::string& name);
    /** @brief Packages that need this one. */
    std::vector<std::string> Referencers(const std::string& name);
    /** @brief Every use of something that does not exist: the user and the missing name. */
    std::vector<std::pair<std::string, std::string>> Missing();
    /** @brief Packages of the project that cannot be read completely: name and reason. Unpacks everything, so it takes a moment. */
    std::vector<std::pair<std::string, std::string>> Damaged();
    /** @brief Packages of the project that none of these needs, directly or through others. Names that only scripts know cannot be seen. */
    std::vector<std::string> Unused(const std::vector<std::string>& roots);
    /** @brief Rename a package of the project or move it to another folder. Everything that uses the old name still finds it. Returns the reason when it fails. */
    std::string Move(const std::string& name, const std::string& to);
    /** @brief Copy a package. The copy has numbers of its own. Returns the reason when it fails. */
    std::string Duplicate(const std::string& name, const std::string& to);

    /** @brief All assets of one type, or all of them, sorted by name. */
    std::vector<FAssetItem> List(EAssetType type = EAssetType::None, bool parts = false);

    /** @brief Index of a texture on the graphics card, or UINT32_MAX. It is loaded once and then stays. An empty name is no texture. */
    uint32_t Texture(const std::string& name) { return Texture(name, false); }
    /** @param numbers For normals, roughness and other pictures that contain no colors. */
    uint32_t Texture(const std::string& name, bool numbers);
    /** @brief Name of a texture that was loaded with Texture. Empty for UINT32_MAX and unknown ones. */
    std::string TextureName(uint32_t texture) const;
    std::shared_ptr<const FMeshAsset> Mesh(const std::string& name);
    /** @brief An instance has the values of its parent with its own changes. Its Parent and Own stay visible. */
    bool Material(const std::string& name, FMaterialAsset& material);
    /** @brief Use a picture as a map of a material, for example "Rust" or "Rust#1" for its second channel. An empty name removes it. False if there is none. */
    bool SetMap(ObjectMaterial& material, EMaterialMap map, const std::string& name);
    /** @brief The opposite: the name with its channel, or empty. */
    std::string MapName(const ObjectMaterial& material, EMaterialMap map) const;
    /**
     * @brief Prepare a material made of nodes and write its numbers into values. Does nothing for others.
     * @param own Parameters that differ from the asset, for one object.
     * @param owner Number of that object, or 0 when many share the values.
     */
    void ApplyGraph(const std::string& name, const FMaterialAsset& material, ObjectMaterial& values, const FJson& own = {}, uint64_t owner = 0);
    /** @brief Read the graph of a material or material function. */
    bool Graph(const std::string& name, FMaterialGraph& graph);
    /** @brief The material uses this one or an instance of it. */
    bool IsMaterialFrom(const std::string& name, const std::string& parent);
    /** @brief The parts have complete names afterwards. A single mesh is a model with one part. */
    bool Model(const std::string& name, FModelAsset& model);
    bool Scene(const std::string& name, std::string& text);
    /** @brief Prefab or data asset. className is empty for a prefab. */
    bool Json(const std::string& name, EAssetType type, std::string& className, FJson& json);
    std::shared_ptr<const FSoundAsset> Sound(const std::string& name);
    /** @brief Read an asset that another module knows. package gets the name that stands before ":Name". */
    bool Read(const std::string& name, EAssetType type, const std::function<bool(const BPP::FPackageReader&, const BPP::FAssetRecord&)>& read, std::string* package = nullptr);
    /** @brief Changes whenever files may have changed. */
    uint64_t Revision() const { return revision; }

    /** @brief The name, or the name with a number when an asset has it already. */
    std::string Free(const std::string& name);
    /** @brief Write a package and forget what was loaded from the old file. */
    bool Save(const std::string& file, const BPP::FPackageWriter& package);
    /** @brief Files were added, removed or changed by somebody else. */
    void Refresh();

    /** @brief How textures reach the graphics card. BppEngine sets it. Without it Texture returns UINT32_MAX. */
    void SetTextureLoader(std::function<uint32_t(const std::string& path, bool numbers)> load) { loadTexture = std::move(load); textures.clear(); textureNames.clear(); }
    /** @brief How pixels that the program has calculated reach the graphics card. BppEngine sets it. */
    void SetPictureMaker(std::function<uint32_t(const void* rgba, uint32_t width, uint32_t height, uint32_t old)> make) { makePicture = std::move(make); }
    /** @brief A texture made of pixels (RGBA, 8 bits each), under a name that begins with "@". Calling it again replaces the pixels. UINT32_MAX without a renderer. */
    uint32_t Picture(const std::string& name, const void* rgba, uint32_t width, uint32_t height);
    /** @brief Give a texture that already exists a name, such as "@default". */
    void SetTexture(const std::string& name, uint32_t texture) { textures[name] = texture; textureNames[texture] = name; }
private:
    uint64_t revision = 1;
    FAssets() = default;
    std::string Relative(const std::string& name, const std::string& package) const { return !name.empty() && name[0] == ':' ? package + name : name; }
    const BPP::FAssetRecord* Open(const std::string& name, EAssetType type, std::string& path);
    const std::vector<FAssetItem>& Files();
    BPP::FPackageReader reader;                     ///< The package that was used last.
    std::vector<FAssetItem> files;
    bool listed = false;
    std::unordered_map<std::string, std::string> moved;     ///< Old names of packages and the present ones.
    void FindMoves();
    std::unordered_map<std::string, std::string> found;
    std::function<uint32_t(const std::string&, bool)> loadTexture;
    std::function<uint32_t(const void*, uint32_t, uint32_t, uint32_t)> makePicture;
    std::unordered_map<std::string, uint32_t> textures;
    std::unordered_map<uint64_t, std::shared_ptr<FMaterialProgram>> programs;   ///< Results of graphs by their text.
    std::unordered_map<uint32_t, std::string> textureNames;
    std::unordered_map<std::string, std::weak_ptr<const FMeshAsset>> meshes;
    std::map<std::string, std::shared_ptr<const FSoundAsset>> sounds;
};
