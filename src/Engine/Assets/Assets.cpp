#include "Engine/Assets/Assets.hpp"
#include "Core/Core.h"
#include "Core/Logger/Logger.hpp"
#include "Core/Project.hpp"
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace {
/** The project is searched first, then the engine and the folders of older versions. New assets are always written to the project. */
std::vector<std::string> Folders() {
    std::vector<std::string> folders{FProject::Get().Content()};
    if (FProject::Get().IsOpen()) folders.push_back("Engine/Content/");
    folders.insert(folders.end(), {"Engine/assets/texture/", "Engine/assets/sounds/"});
    return folders;
}
struct FOldFormat { const char* extension; EAssetType type; };
constexpr FOldFormat OldFormats[] = {{".bc7", EAssetType::Texture}, {".wav", EAssetType::Sound}, {".scene", EAssetType::Scene}};

EAssetType OldType(const fs::path& path) { for (const auto& format : OldFormats) if (path.extension() == format.extension) return format.type; return EAssetType::None; }
bool Exists(const std::string& path) { std::error_code error; return fs::is_regular_file(fs::u8path(path), error); }
/** Position of the colon before a part. A drive such as "C:/" has none. */
size_t PartStart(const std::string& name) { const auto at = name.rfind(':'); return at == std::string::npos || at < 2 ? std::string::npos : at; }
}

FAssets& FAssets::Get() { static FAssets assets; return assets; }

EAssetType FAssets::TypeOf(const std::string& file) {
    const auto path = fs::u8path(file);
    if (path.extension() != BPP::AssetExtension) return OldType(path);
    BPP::FPackageReader package;
    return package.Open(file) && !package.Assets().empty() ? package.Assets().front().Type : EAssetType::None;
}
std::string FAssets::NameOf(const std::string& path) {
    std::string file = path, part;
    const bool package = BPP::SplitAssetPath(path, file, part);
    std::error_code error;
    auto name = fs::u8path(file).lexically_normal();
    const auto folders = Folders();
    auto text = name.generic_u8string();
    if (name.is_absolute() && text.rfind(folders[0], 0)) if (const auto inside = name.lexically_relative(fs::current_path(error)); !inside.empty() && *inside.begin() != "..") text = inside.generic_u8string();
    for (const auto& folder : folders) if (!text.rfind(folder, 0)) { text.erase(0, folder.size()); break; }
    if (package) text.erase(text.size() - std::strlen(BPP::AssetExtension));
    return part.empty() ? text : text + ":" + part;
}
const std::vector<FAssetItem>& FAssets::Files() {
    if (listed) return files;
    listed = true;
    files.clear();
    for (const auto& folder : Folders()) {
        std::error_code error;
        for (fs::recursive_directory_iterator it(fs::u8path(folder), fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
            const auto file = it->path().generic_u8string();
            if (it->path().extension() == BPP::AssetExtension) {
                BPP::FPackageReader package;
                if (!package.Open(file)) continue;
                const auto name = NameOf(file);
                for (const auto& record : package.Assets()) { const bool main = &record == &package.Assets().front(); files.push_back({main ? name : name + ":" + record.Name, file, record.Type, main}); }
            } else if (const auto type = OldType(it->path()); type != EAssetType::None) files.push_back({NameOf(file), file, type, true});
        }
    }
    // An asset of the project hides one of the engine with the same name.
    std::stable_sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.Name < b.Name; });
    files.erase(std::unique(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.Name == b.Name && a.Type == b.Type; }), files.end());
    return files;
}
std::vector<FAssetItem> FAssets::List(EAssetType type, bool parts) {
    std::vector<FAssetItem> result;
    for (const auto& item : Files()) if ((type == EAssetType::None || item.Type == type) && (parts || item.bMain)) result.push_back(item);
    return result;
}
std::string FAssets::Find(const std::string& name, EAssetType type) {
    if (name.empty()) return {};
    const auto key = name + "|" + std::to_string(int(type));
    if (const auto known = found.find(key); known != found.end()) return known->second;
    auto& result = found[key];
    std::string file = name, part;
    if (!BPP::SplitAssetPath(name, file, part)) if (const auto at = PartStart(name); at != std::string::npos) { file = name.substr(0, at); part = name.substr(at + 1); }
    const auto extension = fs::u8path(file).extension();
    const bool complete = extension == BPP::AssetExtension || OldType(fs::u8path(file)) != EAssetType::None;
    const auto fits = [&](const std::string& path) { return Exists(path) && (type == EAssetType::None || !part.empty() || TypeOf(path) == type || (type == EAssetType::Model && TypeOf(path) == EAssetType::Mesh)); };
    const auto accept = [&](std::string path) { if (!part.empty()) path += ":" + part; return result = path; };
    auto folders = Folders();
    folders.insert(folders.begin(), "");
    for (const auto& folder : folders) {
        if (complete) { if (fits(folder + file)) return accept(folder + file); }
        else {
            if (folder.empty()) continue;
            if (fits(folder + file + BPP::AssetExtension)) return accept(folder + file + BPP::AssetExtension);
            for (const auto& format : OldFormats) if (fits(folder + file + format.extension)) return accept(folder + file + format.extension);
        }
    }
    // The old name of a file that was converted, or a name without its folder.
    const auto stem = complete ? file.substr(0, file.size() - extension.u8string().size()) : file;
    std::string only;
    for (const auto& item : Files()) {
        if (!item.bMain || (type != EAssetType::None && part.empty() && item.Type != type)) continue;
        auto short_ = fs::u8path(item.File).stem().u8string();
        if (short_ != fs::u8path(stem).stem().u8string()) continue;
        if (!only.empty()) { LOG_WARN("There are several assets " + stem + ". Use the name with its folder, such as " + item.Name, true); return result; }
        only = item.File;
    }
    return only.empty() ? result : accept(only);
}
const BPP::FAssetRecord* FAssets::Open(const std::string& name, EAssetType type, std::string& path) {
    path = Find(name, type);
    std::string file, part;
    if (path.empty() || !BPP::SplitAssetPath(path, file, part)) return nullptr;
    if (reader.Path() != file || reader.Assets().empty()) if (!reader.Open(file)) { LOG_ERR("The package " + file + " is damaged or was made by a newer version"); return nullptr; }
    return reader.Find(part);
}

uint32_t FAssets::Texture(const std::string& name) {
    if (name.empty()) return UINT32_MAX;
    if (const auto known = textures.find(name); known != textures.end()) return known->second;
    const auto path = Find(name, EAssetType::Texture);
    if (path.empty() || !loadTexture) { if (path.empty()) LOG_ERR("There is no texture " + name); if (loadTexture) textures[name] = UINT32_MAX; return UINT32_MAX; }
    // Several names may mean the same file.
    const auto shortest = NameOf(path);
    auto entry = textures.find(shortest);
    if (entry == textures.end()) {
        const auto id = loadTexture(path);
        entry = textures.emplace(shortest, id).first;
        if (id != UINT32_MAX) textureNames[id] = shortest;
    }
    const auto id = entry->second;
    return textures[name] = id;
}
std::string FAssets::TextureName(uint32_t texture) const {
    if (texture == UINT32_MAX) return {};
    const auto known = textureNames.find(texture & 0xFFFF);
    return known == textureNames.end() ? std::string() : known->second;
}
std::shared_ptr<const FMeshAsset> FAssets::Mesh(const std::string& name) {
    if (const auto known = meshes.find(name); known != meshes.end()) if (auto mesh = known->second.lock()) return mesh;
    std::string path;
    const auto* record = Open(name, EAssetType::Mesh, path);
    auto mesh = std::make_shared<FMeshAsset>();
    if (!record || !BPP::ReadMesh(reader, *record, *mesh)) { LOG_ERR("There is no mesh " + name); return nullptr; }
    meshes[name] = mesh;
    return mesh;
}
bool FAssets::Material(const std::string& name, FMaterialAsset& material) {
    std::string path;
    const auto* record = Open(name, EAssetType::Material, path);
    if (!record || !BPP::ReadMaterial(*record, material)) { LOG_ERR("There is no material " + name); return false; }
    material.Texture = Relative(material.Texture, NameOf(reader.Path()));
    return true;
}
bool FAssets::Model(const std::string& name, FModelAsset& model) {
    std::string path;
    const auto* record = Open(name, EAssetType::Model, path);
    if (record && record->Type == EAssetType::Mesh) {
        model = {};
        model.Parts.push_back({fs::u8path(NameOf(reader.Path())).filename().u8string(), NameOf(path), {}});
        return true;
    }
    if (!record || !BPP::ReadModel(*record, model)) { LOG_ERR("There is no model " + name); return false; }
    const auto package = NameOf(reader.Path());
    for (auto& part : model.Parts) { part.Mesh = Relative(part.Mesh, package); part.Material = Relative(part.Material, package); }
    return true;
}
bool FAssets::Scene(const std::string& name, std::string& text) {
    const auto old = Find(name, EAssetType::Scene);
    if (fs::u8path(old).extension() == ".scene") { text = NwxReadFile(old); return !text.empty(); }
    std::string path;
    const auto* record = Open(name, EAssetType::Scene, path);
    return record && BPP::ReadScene(reader, *record, text);
}
std::shared_ptr<const FSoundAsset> FAssets::Sound(const std::string& name) {
    if (const auto known = sounds.find(name); known != sounds.end()) return known->second;
    auto sound = std::make_shared<FSoundAsset>();
    std::string path = Find(name, EAssetType::Sound);
    const bool good = fs::u8path(path).extension() == ".wav" ? BPP::ParseWave(NwxReadFile(path), *sound) : [&] { const auto* record = Open(name, EAssetType::Sound, path); return record && BPP::ReadSound(reader, *record, *sound); }();
    if (!good) { LOG_ERR("There is no sound " + name); return nullptr; }
    return sounds[name] = sound;
}

bool FAssets::Save(const std::string& file, const BPP::FPackageWriter& package) {
    // Nothing may hold the old file while it is replaced.
    reader = {};
    const bool good = package.Save(file);
    Refresh();
    // Textures of the old file stay on the card for objects that use them. The name gets the new one.
    const auto name = NameOf(file);
    for (auto it = textures.begin(); it != textures.end();) it = it->first == name || !it->first.rfind(name + ":", 0) ? textures.erase(it) : std::next(it);
    for (auto it = meshes.begin(); it != meshes.end();) it = it->first == name || !it->first.rfind(name + ":", 0) ? meshes.erase(it) : std::next(it);
    sounds.erase(name);
    if (!good) LOG_ERR("The package " + file + " could not be written");
    return good;
}
void FAssets::Refresh() {
    reader = {};
    listed = false;
    found.clear();
    // Names that did not exist may exist now.
    for (auto it = textures.begin(); it != textures.end();) it = it->second == UINT32_MAX ? textures.erase(it) : std::next(it);
}
std::string FAssets::Free(const std::string& name) {
    auto free = name;
    for (int i = 1; Exists(FProject::Get().Content(free) + BPP::AssetExtension); ++i) free = name + "_" + std::to_string(i);
    return free;
}
