#include "Engine/Assets/Assets.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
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
                for (const auto& record : package.Assets()) { const bool main = &record == &package.Assets().front(); files.push_back({main ? name : name + ":" + record.Name, file, record.Type, main, record.Id, record.Uses, record.Bytes(), record.Stored()}); }
            } else if (const auto type = OldType(it->path()); type != EAssetType::None) files.push_back({NameOf(file), file, type, true, {}, {}, uint64_t(it->file_size(error)), uint64_t(it->file_size(error))});
        }
    }
    // An asset of the project hides one of the engine with the same name.
    std::stable_sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.Name < b.Name; });
    files.erase(std::unique(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.Name == b.Name && a.Type == b.Type; }), files.end());
    FindMoves();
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
    if (!only.empty()) return accept(only);
    // A package that was renamed or moved.
    if (const auto now = moved.find(NameOf(stem)); now != moved.end() && now->second != stem) if (const auto path = FProject::Get().Content(now->second) + BPP::AssetExtension; fits(path)) return accept(path);
    return result;
}
const BPP::FAssetRecord* FAssets::Open(const std::string& name, EAssetType type, std::string& path) {
    path = Find(name, type);
    std::string file, part;
    if (path.empty() || !BPP::SplitAssetPath(path, file, part)) return nullptr;
    if (reader.Path() != file || reader.Assets().empty()) if (!reader.Open(file)) { LOG_ERR("The package " + file + " is damaged or was made by a newer version"); return nullptr; }
    return reader.Find(part);
}

uint32_t FAssets::Texture(const std::string& wanted, bool numbers) {
    if (wanted.empty()) return UINT32_MAX;
    // The same picture as colors and as numbers are two textures. A letter that no file name contains keeps them apart.
    const std::string mark = numbers ? "?" : "", name = wanted + mark;
    if (const auto known = textures.find(name); known != textures.end()) return known->second;
    const auto path = Find(wanted, EAssetType::Texture);
    if (path.empty() || !loadTexture) { if (path.empty()) LOG_ERR("There is no texture " + wanted); if (loadTexture) textures[name] = UINT32_MAX; return UINT32_MAX; }
    // Several names may mean the same file.
    const auto shortest = NameOf(path);
    auto entry = textures.find(shortest + mark);
    if (entry == textures.end()) {
        const auto id = loadTexture(path, numbers);
        entry = textures.emplace(shortest + mark, id).first;
        if (id != UINT32_MAX) textureNames[id] = shortest;
    }
    const auto id = entry->second;
    return textures[name] = id;
}
uint32_t FAssets::Picture(const std::string& name, const void* rgba, uint32_t width, uint32_t height) {
    if (!makePicture) return UINT32_MAX;
    const auto known = textures.find(name);
    const auto id = makePicture(rgba, width, height, known == textures.end() ? UINT32_MAX : known->second);
    if (id != UINT32_MAX) { textures[name] = textures[name + "?"] = id; textureNames[id] = name; }
    return id;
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
    const auto package = NameOf(reader.Path());
    material.Texture = Relative(material.Texture, package);
    for (auto& map : material.Maps) map = Relative(map, package);
    if (material.Parent.empty()) return true;
    material.Parent = Relative(material.Parent, package);
    static int depth = 0;
    FMaterialAsset parent;
    if (depth > 8) { LOG_ERR("Materials are instances of each other: " + name); return true; }
    ++depth;
    const bool good = Material(material.Parent, parent);
    --depth;
    // Without its parent an instance keeps the look it had when it was saved.
    if (!good) return true;
    auto own = parent;
    own.Parent = material.Parent;
    own.Own = material.Own;
    ApplyMaterialJson(own.Own, own);
    own.Texture = Relative(own.Texture, package);
    for (auto& map : own.Maps) map = Relative(map, package);
    material = std::move(own);
    return true;
}
bool FAssets::Graph(const std::string& name, FMaterialGraph& graph) {
    std::string path;
    FMaterialAsset material;
    if (name.empty() || Find(name, EAssetType::Material).empty()) return false;
    const auto* record = Open(name, EAssetType::Material, path);
    return record && BPP::ReadMaterial(*record, material) && !material.Graph.IsNull() && FMaterialGraph::FromJson(material.Graph, graph);
}
void FAssets::ApplyGraph(const std::string& name, const FMaterialAsset& material, ObjectMaterial& values, const FJson& own, uint64_t owner) {
    values.graph = values.parameters = 0;
    if (material.Graph.IsNull()) return;
    auto& library = FMaterialLibrary::Get();
    const auto text = material.Graph.ToString(0);
    auto& known = programs[BPP::HashBytes(text.data(), text.size())];
    FMaterialGraph graph;
    if (!FMaterialGraph::FromJson(material.Graph, graph) || graph.IsFunction) { LOG_ERR("The nodes of " + name + " are damaged"); return; }
    // Functions are files of their own, so graphs that use them are always compiled again.
    if (!known || !known->Functions.empty()) known = std::make_shared<FMaterialProgram>(CompileMaterial(graph, [this](const std::string& function, FMaterialGraph& target) { return Graph(function, target); }));
    if (!known->IsValid()) for (const auto& p : known->Problems) if (!p.Warning) { LOG_ERR("The material " + name + " has a problem: " + p.Text); return; }
    values.graph = library.Graph(name, *known);
    auto all = material.Parameters;
    for (const auto& [key, value] : own.Items()) all.Set(key, value);
    values.parameters = library.Parameters(values.graph, all, owner);
    constexpr uint32_t kinds = MaterialMasked | MaterialTranslucent | MaterialTwoSided;
    values.flags = (values.flags & ~kinds) | (graph.Blend == EMaterialBlend::Holes ? MaterialMasked : graph.Blend == EMaterialBlend::Translucent ? MaterialTranslucent : 0) | (graph.TwoSided ? MaterialTwoSided : 0);
}
bool FAssets::SetMap(ObjectMaterial& material, EMaterialMap map, const std::string& name) {
    const auto mark = name.rfind('#');
    const uint32_t channel = mark == std::string::npos ? 0 : uint32_t(std::clamp(std::atoi(name.c_str() + mark + 1), 0, 3));
    // Only the glow has colors. Everything else are numbers.
    const auto id = Texture(name.substr(0, mark), map != EMaterialMap::Emissive);
    material.SetMap(map, id, channel);
    return name.empty() || id != UINT32_MAX;
}
std::string FAssets::MapName(const ObjectMaterial& material, EMaterialMap map) const {
    const auto name = TextureName(material.MapTexture(map));
    return name.empty() || !material.MapChannel(map) ? name : name + "#" + std::to_string(material.MapChannel(map));
}
bool FAssets::IsMaterialFrom(const std::string& name, const std::string& parent) {
    std::string now = name, wanted = NameOf(Find(parent, EAssetType::Material));
    for (int i = 0; i < 9 && !now.empty(); ++i) {
        const auto path = Find(now, EAssetType::Material);
        if (path.empty()) return false;
        if (NameOf(path) == wanted) return true;
        FMaterialAsset material;
        if (!Material(now, material)) return false;
        now = material.Parent;
    }
    return false;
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
    model.Skeleton = Relative(model.Skeleton, package);
    for (auto& a : model.Animations) a = Relative(a, package);
    return true;
}
bool FAssets::Read(const std::string& name, EAssetType type, const std::function<bool(const BPP::FPackageReader&, const BPP::FAssetRecord&)>& read, std::string* package) {
    std::string path;
    const auto* record = Open(name, type, path);
    if (!record || record->Type != type) return false;
    if (package) *package = NameOf(reader.Path());
    return read(reader, *record);
}
bool FAssets::Scene(const std::string& name, std::string& text) {
    const auto old = Find(name, EAssetType::Scene);
    if (fs::u8path(old).extension() == ".scene") { text = NwxReadFile(old); return !text.empty(); }
    std::string path;
    const auto* record = Open(name, EAssetType::Scene, path);
    return record && BPP::ReadScene(reader, *record, text);
}
bool FAssets::Json(const std::string& name, EAssetType type, std::string& className, FJson& json) {
    std::string path;
    const auto* record = Open(name, type, path);
    return record && record->Type == type && BPP::ReadJson(reader, *record, className, json);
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
    ++revision;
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

// ---- Numbers and moved packages --------------------------------------------
namespace {
std::string MovesFile() { return FProject::Get().Config("Assets.json"); }
/** "Car:Wheel" belongs to the package "Car". */
std::string PackageOf(const std::string& name) { const auto at = PartStart(name); return at == std::string::npos ? name : name.substr(0, at); }
}
void FAssets::FindMoves() {
    if (!FProject::Get().IsOpen()) { moved.clear(); return; }
    // The file remembers where every asset was. One with the same number in another place was moved, also by Windows.
    FJson root;
    FJson::Load(MovesFile(), root);
    moved.clear();
    for (const auto& [old, now] : root["Moved"].Items()) moved[old] = now.AsString();
    std::map<std::string, std::string> before, present;
    for (const auto& [id, name] : root["Known"].Items()) before[id] = name.AsString();
    std::unordered_map<std::string, bool> exists;
    const auto content = FProject::Get().Content();
    for (const auto& item : files) if (item.bMain && item.Id.IsValid() && !item.File.rfind(content, 0)) { present.emplace(item.Id.ToString(), item.Name); exists[item.Name] = true; }
    bool changed = before != present;
    for (const auto& [id, name] : present) if (const auto old = before.find(id); old != before.end() && old->second != name && !exists.count(old->second)) {
        // Older moves lead to the newest place at once.
        for (auto& [unused, now] : moved) if (now == old->second) now = name;
        moved[old->second] = name;
    }
    for (auto it = moved.begin(); it != moved.end();) if (exists.count(it->first) || !exists.count(it->second)) { it = moved.erase(it); changed = true; } else ++it;
    if (!changed || FProject::Get().IsPackaged()) return;
    auto next = FJson::Object(), known = FJson::Object(), list = FJson::Object();
    for (const auto& [id, name] : present) known.Set(id, name);
    for (const auto& [old, now] : std::map<std::string, std::string>(moved.begin(), moved.end())) list.Set(old, now);
    next.Set("Known", std::move(known));
    next.Set("Moved", std::move(list));
    std::error_code error;
    fs::create_directories(fs::u8path(FProject::Get().Config()), error);
    next.Save(MovesFile());
}
std::string FAssets::NameOfId(const FUuid& id) { if (id.IsValid()) for (const auto& item : Files()) if (item.Id == id) return item.Name; return {}; }
FUuid FAssets::IdOf(const std::string& name) {
    const auto full = NameOf(Find(name));
    if (!full.empty()) for (const auto& item : Files()) if (item.Name == full) return item.Id;
    return {};
}
std::vector<std::string> FAssets::Dependencies(const std::string& name) {
    std::vector<std::string> found;
    const auto package = NameOf(Find(name));
    const bool whole = PartStart(package) == std::string::npos;
    const auto list = Files();
    for (const auto& item : list) {
        if (whole ? PackageOf(item.Name) != package : item.Name != package) continue;
        for (const auto& use : item.Uses) {
            const auto full = Relative(use, PackageOf(item.Name));
            const auto path = Find(full);
            const auto result = path.empty() ? full : NameOf(path);
            if (whole && PackageOf(result) == package) continue;
            if (std::find(found.begin(), found.end(), result) == found.end()) found.push_back(result);
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}
std::vector<std::string> FAssets::Referencers(const std::string& name) {
    std::vector<std::string> found;
    const auto wanted = NameOf(Find(name));
    const bool whole = PartStart(wanted) == std::string::npos;
    const auto list = Files();
    for (const auto& item : list) if (item.bMain && item.Name != PackageOf(wanted)) for (const auto& use : Dependencies(item.Name)) if (use == wanted || (whole && PackageOf(use) == wanted)) { found.push_back(item.Name); break; }
    return found;
}
std::vector<std::pair<std::string, std::string>> FAssets::Missing() {
    std::vector<std::pair<std::string, std::string>> found;
    const auto list = Files();
    for (const auto& item : list) for (const auto& use : item.Uses) if (const auto full = Relative(use, PackageOf(item.Name)); Find(full).empty()) found.emplace_back(item.Name, full);
    return found;
}
std::vector<std::pair<std::string, std::string>> FAssets::Damaged() {
    std::vector<std::pair<std::string, std::string>> found;
    std::error_code error;
    for (fs::recursive_directory_iterator it(fs::u8path(Folders().front()), fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() != BPP::AssetExtension) continue;
        const auto file = it->path().generic_u8string();
        BPP::FPackageReader package;
        if (!package.Open(file)) { found.emplace_back(NameOf(file), "The file is damaged, cut off or from a newer engine"); continue; }
        for (const auto& record : package.Assets()) {
            std::vector<uint8_t> bytes;
            // Every part has a checksum that Read compares.
            for (uint32_t i = 0; i < record.Chunks.size(); ++i) if (!package.Read(record, i, 1, bytes)) { found.emplace_back(NameOf(file) + (&record == &package.Assets().front() ? "" : ":" + record.Name), "Part " + std::to_string(i + 1) + " of " + std::to_string(record.Chunks.size()) + " is damaged"); break; }
        }
    }
    return found;
}
std::vector<std::string> FAssets::Unused(const std::vector<std::string>& roots) {
    std::vector<std::string> waiting, used, found;
    for (const auto& root : roots) if (const auto path = Find(root); !path.empty()) waiting.push_back(PackageOf(NameOf(path)));
    while (!waiting.empty()) {
        const auto next = waiting.back();
        waiting.pop_back();
        if (std::find(used.begin(), used.end(), next) != used.end()) continue;
        used.push_back(next);
        for (const auto& use : Dependencies(next)) waiting.push_back(PackageOf(use));
    }
    const auto content = FProject::Get().Content();
    for (const auto& item : Files()) if (item.bMain && !item.File.rfind(content, 0) && std::find(used.begin(), used.end(), item.Name) == used.end()) found.push_back(item.Name);
    return found;
}
namespace {
/** Empty when a package can be written there. */
std::string CheckTarget(const std::string& to) {
    if (to.empty() || to.find("..") != std::string::npos || to.find_first_of(":*?\"<>|\\") != std::string::npos || to.front() == '/' || to.back() == '/') return "This name cannot be used";
    std::error_code error;
    return fs::exists(fs::u8path(FProject::Get().Content(to) + BPP::AssetExtension), error) ? "There is an asset " + to + " already" : std::string();
}
}
std::string FAssets::Move(const std::string& name, const std::string& to) {
    const auto from = NameOf(Find(name));
    const auto old = FProject::Get().Content(from) + BPP::AssetExtension, target = FProject::Get().Content(to) + BPP::AssetExtension;
    if (from.empty() || PartStart(from) != std::string::npos || !Exists(old)) return "Only packages of the project can be moved";
    if (const auto problem = CheckTarget(to); !problem.empty()) return problem;
    // Files notes the present place before the file leaves it.
    Files();
    reader = {};
    std::error_code error;
    fs::create_directories(fs::u8path(target).parent_path(), error);
    fs::rename(fs::u8path(old), fs::u8path(target), error);
    if (error) return "The file is used by another program";
    Refresh();
    Files();
    const auto prefix = from + ":";
    for (auto it = meshes.begin(); it != meshes.end();) it = it->first == from || !it->first.rfind(prefix, 0) ? meshes.erase(it) : std::next(it);
    // Loaded textures stay on the card and are known by their new name.
    for (auto& [id, known] : textureNames) if (known == from) known = to; else if (!known.rfind(prefix, 0)) known = to + known.substr(from.size());
    std::vector<std::pair<std::string, uint32_t>> again;
    for (const auto& [known, id] : textures) if (known == from) again.emplace_back(to, id); else if (!known.rfind(prefix, 0)) again.emplace_back(to + known.substr(from.size()), id);
    for (auto& [known, id] : again) textures[known] = id;
    return {};
}
std::string FAssets::Duplicate(const std::string& name, const std::string& to) {
    std::string file, part;
    if (!BPP::SplitAssetPath(Find(name), file, part)) return "Only packages can be copied";
    if (const auto problem = CheckTarget(to); !problem.empty()) return problem;
    BPP::FPackageReader source;
    BPP::FPackageWriter copy;
    if (!source.Open(file)) return "The package is damaged";
    for (auto record : source.Assets()) { record.Id = {}; if (!copy.Copy(source, record)) return "The package is damaged"; }
    return Save(FProject::Get().Content(to) + BPP::AssetExtension, copy) ? std::string() : "The copy could not be written";
}
