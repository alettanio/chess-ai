#include "AssetTools/AssetTools.hpp"
#include "Animation/AnimationAssets.hpp"
#include "Core/Project.hpp"
#include "Core/Text.hpp"
#include "Core/Core.h"
#include "Engine/Assets/Assets.hpp"
#include "TextureEngine/TextureChain.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iterator>
#include <map>
#include <set>

namespace fs = std::filesystem;
using namespace BPP;

namespace {
bool OneOf(const std::string& extension, const char* list) { return !extension.empty() && (std::string(" ") + list + " ").find(" " + extension + " ") != std::string::npos; }
constexpr const char *Models = ".fbx .obj .gltf .glb .stl", *Pictures = ".png .jpg .jpeg .jpe .jfif .bmp .gif .tga .psd .hdr .pic .pnm .pgm .ppm .dib .tpic", *Sounds = ".wav";
/** A name that is allowed in a path and in "Package:Part". */
std::string Clean(const std::string& text, const char* fallback) {
    std::string out;
    for (const char c : text) out += static_cast<unsigned char>(c) < 32 || std::strchr("\\/:*?\"<>|", c) ? '_' : c;
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    return out.empty() ? fallback : out;
}
/** Different names for all parts of a package. */
struct FNames {
    std::set<std::string> used;
    std::string Take(const std::string& wanted, const char* fallback) {
        const auto base = Clean(wanted, fallback);
        auto name = base;
        for (int i = 1; !used.insert(name).second; ++i) name = base + "_" + std::to_string(i);
        return name;
    }
};
std::string PackageFile(const std::string& name) { return FProject::Get().Content(name) + AssetExtension; }
uint32_t PackNormal(glm::vec3 n) { const auto part = [](float v) { return uint32_t(std::clamp(std::lround((v * .5f + .5f) * 1023), 0l, 1023l)); }; return part(n.x) | part(n.y) << 10 | part(n.z) << 20 | 3u << 30; }
glm::vec3 UnpackNormal(uint32_t n) { const auto v = glm::vec3(float(n & 1023), float(n >> 10 & 1023), float(n >> 20 & 1023)) / 1023.f * 2.f - 1.f; return glm::length(v) > 1e-4f ? glm::normalize(v) : glm::vec3(0, 1, 0); }
FMeshAsset ToAsset(const FModelData::FMesh& mesh) {
    FMeshAsset asset;
    asset.Vertices.reserve(mesh.Vertices.size());
    for (const auto& v : mesh.Vertices) asset.Vertices.push_back({v.Position, PackNormal(v.Normal), PackHalf2x16Bits(v.UV)});
    asset.Indices = mesh.Indices;
    asset.Skin = FModelData::MakeSkin(mesh);
    return asset;
}
std::vector<int> Meshes(const SceneEditor::Scene& scene, std::vector<int> objects) {
    if (objects.empty()) for (int i = 0; i < int(scene.objects.size()); ++i) if (!scene.components[size_t(i)].hidden) objects.push_back(i);
    objects.erase(std::remove_if(objects.begin(), objects.end(), [&](int i) { return i < 0 || size_t(i) >= scene.objects.size() || !SceneEditor::IsMesh(scene.components[size_t(i)].kind) || scene.objects[size_t(i)].indices.empty(); }), objects.end());
    return objects;
}
bool WriteWave(const std::string& file, const FSoundAsset& sound) {
    FByteWriter out;
    const auto bytes = uint32_t(sound.Samples.size() * 2), align = sound.Channels * 2;
    out.Raw("RIFF", 4); out.Put(36 + bytes); out.Raw("WAVEfmt ", 8); out.Put(16u);
    out.Put(uint16_t(1)); out.Put(uint16_t(sound.Channels)); out.Put(sound.Rate); out.Put(sound.Rate * align); out.Put(uint16_t(align)); out.Put(uint16_t(16));
    out.Raw("data", 4); out.Put(bytes); out.Raw(sound.Samples.data(), bytes);
    return WriteBytes(file, out.Bytes);
}
}

bool UAssetTools::CanImport(const std::string& file) { const auto e = BPP::FileExtension(file); return OneOf(e, Models) || OneOf(e, Pictures) || OneOf(e, Sounds); }

bool UAssetTools::Pack(const FModelData& model, FPackageWriter& package, const std::string& name, std::string& message) {
    FNames names;
    names.used.insert(name);
    std::vector<std::string> pictures, materials;
    std::vector<std::string> meshes;
    // The model has to be the first asset, so everything else is prepared before it.
    FPackageWriter parts;
    // Pictures with numbers are averaged in another way than colors.
    std::vector<ETextureUse> uses(model.Pictures.size(), ETextureUse::Color);
    for (const auto& material : model.Materials) for (size_t map = 0; map < MaterialMapCount; ++map)
        if (const int p = material.Maps[map]; p >= 0 && EMaterialMap(map) != EMaterialMap::Emissive && p != material.Picture) uses[size_t(p)] = EMaterialMap(map) == EMaterialMap::Normal ? ETextureUse::Normal : ETextureUse::Numbers;
    for (const auto& picture : model.Pictures) {
        FImage image;
        std::string error;
        const auto part = names.Take(picture.Name, "Texture");
        const bool good = DecodeImage(picture.File.data(), picture.File.size(), image, &error) && AddTexture(parts, part, image, true, uses[pictures.size()]);
        if (!good) message += (message.empty() ? "" : "\n") + ("The picture " + picture.Name + " cannot be used: " + error);
        pictures.push_back(good ? ":" + part : std::string());
    }
    for (const auto& material : model.Materials) {
        const auto part = names.Take(material.Name, "Material");
        FMaterialAsset out;
        out.Values = material.Values;
        if (material.Picture >= 0) out.Texture = pictures[size_t(material.Picture)];
        for (size_t map = 0; map < MaterialMapCount; ++map) if (const int p = material.Maps[map]; p >= 0 && !pictures[size_t(p)].empty()) out.Maps[map] = pictures[size_t(p)] + (material.Channels[map] ? "#" + std::to_string(material.Channels[map]) : "");
        AddMaterial(parts, part, out);
        materials.push_back(":" + part);
    }
    for (const auto& mesh : model.Meshes) {
        const auto part = names.Take(mesh.Name, "Mesh");
        meshes.push_back(AddMesh(parts, part, ToAsset(mesh)) ? ":" + part : std::string());
    }
    FModelAsset asset;
    for (const auto& part : model.Parts) if (const auto& mesh = meshes[size_t(part.Mesh)]; !mesh.empty())
        asset.Parts.push_back({Clean(part.Name, "Part"), mesh, part.Material >= 0 ? materials[size_t(part.Material)] : std::string(), part.Position, part.Rotation, part.Scale});
    std::string skeleton;
    if (!model.Skeleton.Bones.empty()) {
        const auto part = names.Take(name + " skeleton", "Skeleton");
        skeleton = ":" + part;
        AddJson(parts, EAssetType::Skeleton, part, "Skeleton", model.Skeleton.ToJson());
        asset.Skeleton = skeleton;
    }
    // A file with movement alone becomes an animation, whose first clip has the name of the file.
    const bool movement = asset.Parts.empty() && !model.Animations.empty();
    for (size_t i = 0; i < model.Animations.size(); ++i) {
        auto clip = model.Animations[i];
        clip.Skeleton = skeleton;
        const auto part = movement && !i ? name : names.Take(clip.Name, "Animation");
        AddAnimation(movement && !i ? package : parts, part, clip);
        asset.Animations.push_back(":" + part);
    }
    if (!movement && !AddModel(package, name, asset)) { message = "The model has no triangles"; return false; }
    package.Append(parts);
    return true;
}
std::string UAssetTools::Import(const std::string& file, const std::string& folder, std::string& message) {
    message.clear();
    const auto extension = BPP::FileExtension(file);
    const auto stem = Clean(fs::u8path(file).stem().u8string(), "Asset");
    const auto name = folder.empty() ? stem : folder + "/" + stem;
    FPackageWriter package;
    if (OneOf(extension, Models)) {
        FModelData model;
        if (!ReadModelFile(file, model, message) || !Pack(model, package, stem, message)) return {};
        for (const auto& warning : model.Warnings) message += (message.empty() ? "" : "\n") + warning;
    } else if (extension == ".hdr") {
        FLightImage image;
        std::string error;
        if (!LoadLightFile(file, image, &error) || !AddLightTexture(package, stem, image)) { message = "This picture is damaged: " + error; return {}; }
    } else if (OneOf(extension, Pictures)) {
        FImage image;
        std::string error;
        if (!LoadImageFile(file, image, &error) || !AddTexture(package, stem, image)) { message = "This picture is damaged or has an unknown format: " + error; return {}; }
    } else if (OneOf(extension, Sounds)) {
        const auto bytes = ReadBytes(file);
        FSoundAsset sound;
        if (!ParseWave({bytes.begin(), bytes.end()}, sound) || !AddSound(package, stem, sound)) { message = "Only .wav files without compression can be used"; return {}; }
    } else { message = "Files of the type " + extension + " cannot be imported"; return {}; }
    if (!FAssets::Get().Save(PackageFile(name), package)) { message = "The asset could not be written to Content"; return {}; }
    return name;
}

bool UAssetTools::Unpack(const std::string& name, FModelData& model, std::string& message) {
    auto& assets = FAssets::Get();
    FModelAsset asset;
    model = {};
    if (!assets.Model(name, asset)) { message = "There is no model " + name; return false; }
    std::map<std::string, int> meshes, materials;
    for (const auto& part : asset.Parts) {
        const auto [mesh, freshMesh] = meshes.try_emplace(part.Mesh, int(model.Meshes.size()));
        if (freshMesh) {
            const auto data = assets.Mesh(part.Mesh);
            if (!data) { message = "The mesh " + part.Mesh + " is missing"; return false; }
            FModelData::FMesh out;
            out.Name = part.Name;
            for (const auto& v : data->Vertices) out.Vertices.push_back({v.pos, UnpackNormal(v.Normal), UnpackHalf2x16Bits(v.uv)});
            out.Indices.assign(data->Indices.begin(), data->Indices.end());
            if (data->Skin) {
                for (size_t i = 0; i < data->Vertices.size(); ++i) out.Source.push_back(uint32_t(i));
                out.Skin = data->Skin->Vertices;
                out.Joints = data->Skin->Joints;
                for (const auto& m : data->Skin->Morphs) {
                    FModelData::FMorph morph{m.Name, std::vector<glm::vec3>(data->Vertices.size(), glm::vec3(0)), std::vector<glm::vec3>(data->Vertices.size(), glm::vec3(0))};
                    for (size_t i = 0; i < m.Vertices.size(); ++i) { morph.Position[m.Vertices[i]] = m.Position[i]; morph.Normal[m.Vertices[i]] = m.Normal[i]; }
                    out.Morphs.push_back(std::move(morph));
                }
            }
            model.Meshes.push_back(std::move(out));
        }
        int material = -1;
        if (!part.Material.empty()) {
            const auto [entry, fresh] = materials.try_emplace(part.Material, int(model.Materials.size()));
            if (fresh) {
                FMaterialAsset data;
                assets.Material(part.Material, data);
                const auto at = part.Material.rfind(':');
                FModelData::FMaterial out{at == std::string::npos ? part.Material : part.Material.substr(at + 1), data.Values, -1};
                FImage image;
                if (!data.Texture.empty() && LoadTextureImage(assets.Find(data.Texture, EAssetType::Texture), image)) out.Picture = AddPicture(model, data.Texture.substr(data.Texture.rfind(':') + 1), EncodePng(image));
                for (size_t map = 0; map < MaterialMapCount; ++map) if (!data.Maps[map].empty()) {
                    const auto mark = data.Maps[map].rfind('#');
                    const auto texture = data.Maps[map].substr(0, mark);
                    FImage picture;
                    if (LoadTextureImage(assets.Find(texture, EAssetType::Texture), picture)) out.SetMap(EMaterialMap(map), AddPicture(model, texture.substr(texture.rfind(':') + 1), EncodePng(picture)), mark == std::string::npos ? 0 : std::atoi(data.Maps[map].c_str() + mark + 1));
                }
                model.Materials.push_back(std::move(out));
            }
            material = entry->second;
        }
        model.Parts.push_back({part.Name, mesh->second, material, part.Position, part.Rotation, part.Scale});
    }
    if (!asset.Skeleton.empty()) if (const auto skeleton = FAnimationAssets::Get().Skeleton(asset.Skeleton)) {
        model.Skeleton = *skeleton;
        for (const auto& name : asset.Animations) if (const auto clip = FAnimationAssets::Get().Clip(name)) { model.Animations.push_back(*clip); model.Animations.back().Name = name.substr(name.rfind(':') + 1); }
    }
    return true;
}
bool UAssetTools::Export(const std::string& name, const std::string& file, std::string& message) {
    message.clear();
    auto& assets = FAssets::Get();
    const auto extension = BPP::FileExtension(file);
    if (extension == ".png") {
        FImage image;
        const auto path = assets.Find(name, EAssetType::Texture);
        if (path.empty() || !LoadTextureImage(path, image)) { message = "There is no texture " + name; return false; }
        if (!WriteBytes(file, EncodePng(image))) { message = "The file could not be written"; return false; }
        return true;
    }
    if (extension == ".wav") {
        const auto sound = assets.Sound(name);
        if (!sound) { message = "There is no sound " + name; return false; }
        if (!WriteWave(file, *sound)) { message = "The file could not be written"; return false; }
        return true;
    }
    FModelData model;
    return Unpack(name, model, message) && WriteModelFile(file, model, message);
}

FModelData UAssetTools::FromScene(const SceneEditor::Scene& scene, const std::vector<int>& objects) {
    auto& assets = FAssets::Get();
    FModelData model;
    for (const int i : objects) {
        const auto& object = scene.objects[size_t(i)];
        FModelData::FMesh mesh;
        mesh.Name = scene.names[size_t(i)];
        for (const auto& v : object.vertices) mesh.Vertices.push_back({v.pos, UnpackNormal(v.Normal), UnpackHalf2x16Bits(v.uv)});
        mesh.Indices.assign(object.indices.begin(), object.indices.end());
        FModelData::FPart part{scene.names[size_t(i)], -1, -1, object.data.position, object.data.rotation, object.data.scale};
        // Copies of an object use one mesh.
        for (size_t m = 0; m < model.Meshes.size() && part.Mesh < 0; ++m) {
            const auto& other = model.Meshes[m];
            if (other.Indices == mesh.Indices && other.Vertices.size() == mesh.Vertices.size() && !std::memcmp(other.Vertices.data(), mesh.Vertices.data(), mesh.Vertices.size() * sizeof(FModelData::FVertex))) part.Mesh = int(m);
        }
        if (part.Mesh < 0) { part.Mesh = int(model.Meshes.size()); model.Meshes.push_back(std::move(mesh)); }
        FModelData::FMaterial material{scene.names[size_t(i)], object.material, -1};
        const auto texture = object.data.texturePair == UINT32_MAX ? std::string() : assets.TextureName(object.data.texturePair & 0xFFFF);
        FImage image;
        if (!texture.empty() && LoadTextureImage(assets.Find(texture, EAssetType::Texture), image)) material.Picture = AddPicture(model, fs::u8path(texture.substr(texture.rfind(':') + 1)).stem().u8string(), EncodePng(image));
        // Without a texture the renderer uses a middle gray.
        else material.Values.color = glm::vec4(glm::vec3(object.material.color) * .5f, object.material.color.w);
        for (size_t map = 0; map < MaterialMapCount; ++map) {
            const auto name = assets.TextureName(object.material.MapTexture(EMaterialMap(map)));
            FImage picture;
            if (!name.empty() && LoadTextureImage(assets.Find(name, EAssetType::Texture), picture)) material.SetMap(EMaterialMap(map), AddPicture(model, fs::u8path(name.substr(name.rfind(':') + 1)).stem().u8string(), EncodePng(picture)), int(object.material.MapChannel(EMaterialMap(map))));
        }
        for (size_t m = 0; m < model.Materials.size() && part.Material < 0; ++m) if (const auto& other = model.Materials[m]; other.Values == material.Values && other.Picture == material.Picture && other.Maps == material.Maps && other.Channels == material.Channels) part.Material = int(m);
        if (part.Material < 0) { part.Material = int(model.Materials.size()); model.Materials.push_back(std::move(material)); }
        model.Parts.push_back(std::move(part));
    }
    return model;
}
bool UAssetTools::ExportObjects(const SceneEditor::Scene& scene, std::vector<int> objects, const std::string& file, std::string& message) {
    return WriteModelFile(file, FromScene(scene, Meshes(scene, std::move(objects))), message);
}
std::string UAssetTools::SaveObjects(const SceneEditor::Scene& scene, std::vector<int> objects, const std::string& name, std::string& message) {
    message.clear();
    objects = Meshes(scene, std::move(objects));
    if (objects.empty()) { message = "Select a mesh first"; return {}; }
    auto model = FromScene(scene, objects);
    // Gray objects keep their own color here, because the engine reads the file again.
    for (size_t i = 0; i < objects.size(); ++i) model.Materials[size_t(model.Parts[i].Material)].Values = scene.objects[size_t(objects[i])].material;
    glm::vec3 low(1e30f), high(-1e30f);
    for (const int i : objects) {
        const auto& d = scene.objects[size_t(i)].data;
        const auto turn = glm::quat(glm::radians(d.rotation));
        for (const auto& v : scene.objects[size_t(i)].vertices) { const auto p = d.position + turn * (v.pos * d.scale); low = glm::min(low, p); high = glm::max(high, p); }
    }
    const glm::vec3 origin((low.x + high.x) / 2, low.y, (low.z + high.z) / 2);
    for (auto& part : model.Parts) part.Position -= origin;
    FPackageWriter package;
    const auto stem = Clean(fs::u8path(name).filename().u8string(), "Model");
    if (!Pack(model, package, stem, message)) return {};
    const auto target = (fs::u8path(name).parent_path() / fs::u8path(stem)).generic_u8string();
    if (!FAssets::Get().Save(PackageFile(target), package)) { message = "The asset could not be written to Content"; return {}; }
    return target;
}
std::string UAssetTools::SaveMaterial(const SceneEditor::Scene& scene, int object, const std::string& name, std::string& message) {
    message.clear();
    if (object < 0 || size_t(object) >= scene.objects.size() || !SceneEditor::IsMesh(scene.components[size_t(object)].kind)) { message = "Select a mesh first"; return {}; }
    const auto& o = scene.objects[size_t(object)];
    FPackageWriter package;
    const auto stem = Clean(fs::u8path(name).filename().u8string(), "Material");
    auto& assets = FAssets::Get();
    const auto target = (fs::u8path(name).parent_path() / fs::u8path(stem)).generic_u8string();
    FMaterialAsset material;
    material.Values = o.material;
    material.Values.flags &= ~uint32_t(MaterialNoShadow | MaterialReceivesNoShadow);
    if (o.data.texturePair != UINT32_MAX) material.Texture = assets.TextureName(o.data.texturePair & 0xFFFF);
    for (size_t map = 0; map < MaterialMapCount; ++map) material.Maps[map] = assets.MapName(o.material, EMaterialMap(map));
    // Nodes stay nodes, with the parameters that the object changed.
    if (const auto& component = scene.components[size_t(object)]; o.material.graph && !component.material.empty()) if (FMaterialAsset source; assets.Material(component.material, source)) {
        material.Graph = source.Graph;
        material.Parameters = source.Parameters;
        for (const auto& [key, value] : component.parameters.Items()) material.Parameters.Set(key, value);
    }
    // An instance stays one and only stores what differs from its parent.
    FMaterialAsset old, parent;
    if (!assets.Find(target, EAssetType::Material).empty() && assets.Material(target, old) && !old.Parent.empty() && assets.Material(old.Parent, parent)) {
        material.Parent = old.Parent;
        material.Own = MaterialDifference(parent, material);
        material.Graph = {};
        material.Parameters = FJson::Object();
    }
    AddMaterial(package, stem, material);
    if (!FAssets::Get().Save(PackageFile(target), package)) { message = "The asset could not be written to Content"; return {}; }
    return target;
}

bool UAssetTools::SaveMaterialGraph(const std::string& name, const FMaterialGraph& graph, std::string& message) {
    message.clear();
    auto& assets = FAssets::Get();
    const auto stem = Clean(fs::u8path(name).filename().u8string(), "Material");
    const auto target = (fs::u8path(name).parent_path() / fs::u8path(stem)).generic_u8string();
    FMaterialAsset material;
    if (!assets.Find(target, EAssetType::Material).empty() && !assets.Material(target, material)) { message = "The old material cannot be read"; return false; }
    if (!material.Parent.empty()) { message = target + " is an instance and has no nodes of its own"; return false; }
    material.Graph = graph.ToJson();
    // Values of parameters that no longer exist are not kept.
    const auto program = CompileMaterial(graph, [&](const std::string& function, FMaterialGraph& other) { return assets.Graph(function, other); });
    auto parameters = FJson::Object();
    for (const auto& p : program.Parameters) if (p.Shown && material.Parameters.Has(p.Name)) parameters.Set(p.Name, material.Parameters[p.Name.c_str()]);
    material.Parameters = std::move(parameters);
    material.Values.graph = material.Values.parameters = 0;
    FPackageWriter package;
    AddMaterial(package, stem, material);
    if (!assets.Save(PackageFile(target), package)) { message = "The asset could not be written to Content"; return false; }
    return true;
}
bool UAssetTools::SaveMaterialParameters(const std::string& name, const FJson& parameters, std::string& message) {
    message.clear();
    auto& assets = FAssets::Get();
    FMaterialAsset material;
    if (!assets.Material(name, material)) { message = "There is no material " + name; return false; }
    if (material.Parent.empty()) material.Parameters = parameters;
    else {
        FMaterialAsset parent;
        if (!assets.Material(material.Parent, parent)) { message = "Its parent " + material.Parent + " is missing"; return false; }
        material.Parameters = parent.Parameters;
        for (const auto& [key, value] : parameters.Items()) material.Parameters.Set(key, value);
        material.Own = MaterialDifference(parent, material);
        material.Graph = {};
        material.Parameters = FJson::Object();
    }
    FPackageWriter package;
    AddMaterial(package, fs::u8path(name).filename().u8string(), material);
    if (!assets.Save(PackageFile(name), package)) { message = "The asset could not be written to Content"; return false; }
    return true;
}

std::string UAssetTools::CreateMaterialInstance(const std::string& parent, const std::string& name, std::string& message) {
    message.clear();
    auto& assets = FAssets::Get();
    FMaterialAsset material;
    const auto path = assets.Find(parent, EAssetType::Material);
    if (path.empty() || !assets.Material(parent, material)) { message = "There is no material " + parent; return {}; }
    material.Parent = FAssets::NameOf(path);
    material.Own = FJson::Object();
    material.Graph = {};
    material.Parameters = FJson::Object();
    FPackageWriter package;
    const auto stem = Clean(fs::u8path(name).filename().u8string(), "Material");
    const auto target = (fs::u8path(name).parent_path() / fs::u8path(stem)).generic_u8string();
    AddMaterial(package, stem, material);
    if (!assets.Save(PackageFile(target), package)) { message = "The asset could not be written to Content"; return {}; }
    return target;
}

int UAssetTools::ConvertOldFiles(std::string& message) {
    message.clear();
    auto& assets = FAssets::Get();
    int count = 0;
    for (const auto& item : assets.List()) {
        const auto old = fs::u8path(item.File);
        if (old.extension() == AssetExtension) continue;
        const auto stem = old.stem().u8string();
        // Files of the old folders move into a folder of Content, all others stay where they are.
        const bool inside = !item.File.rfind(FProject::Get().Content(), 0);
        // The engine is used by all projects, so its files stay when a project is open.
        if (!inside && FProject::Get().IsOpen()) continue;
        const auto target = inside ? fs::path(old).replace_extension(AssetExtension) : fs::u8path(FProject::Get().Content(item.Type == EAssetType::Texture ? "Textures/" : "Sounds/") + stem + AssetExtension);
        std::error_code error;
        if (fs::exists(target, error)) { message += (message.empty() ? "" : "\n") + item.File + " stays, because " + target.generic_u8string() + " exists already"; continue; }
        FPackageWriter package;
        const auto bytes = ReadBytes(item.File);
        bool good = false;
        if (item.Type == EAssetType::Texture) {
            FTextureInfo info;
            if (ParseTextureInfo(bytes.data(), bytes.size(), bytes.size(), info)) {
                // The oldest files have only the full size.
                const auto complete = info.IsComplete() ? bytes : CompleteTextureFile(bytes.data(), bytes.size());
                good = AddTextureFile(package, stem, complete.data(), complete.size());
            }
        } else if (item.Type == EAssetType::Sound) { FSoundAsset sound; good = ParseWave({bytes.begin(), bytes.end()}, sound) && AddSound(package, stem, sound); }
        else if (item.Type == EAssetType::Scene) { good = !bytes.empty(); AddScene(package, stem, {bytes.begin(), bytes.end()}); }
        FPackageReader check;
        good = good && package.Save(target.u8string()) && check.Open(target.u8string());
        if (!good) { message += (message.empty() ? "" : "\n") + item.File + " cannot be converted"; continue; }
        // The old file is only moved after the new one was read again.
        const auto trash = fs::u8path(FProject::Get().Trash(std::to_string(GetTickCount64()) + "_" + std::to_string(count))) / old.filename();
        fs::create_directories(trash.parent_path(), error);
        fs::rename(old, trash, error);
        if (error) message += (message.empty() ? "" : "\n") + item.File + " could not be moved to the trash";
        ++count;
    }
    assets.Refresh();
    return count;
}
