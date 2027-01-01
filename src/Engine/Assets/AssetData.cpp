#include "Core/Core.h"
#include "Engine/Assets/AssetData.hpp"
#include <algorithm>
#include <cmath>

void FMeshAsset::FindBounds() {
    Low = High = Vertices.empty() ? glm::vec3(0) : Vertices[0].pos;
    for (const auto& v : Vertices) { Low = glm::min(Low, v.pos); High = glm::max(High, v.pos); }
}
bool FMeshAsset::IsValid() const {
    if (Vertices.empty() || Vertices.size() > 0x7FFFFFFF || Indices.empty() || Indices.size() % 3) return false;
    for (const auto& v : Vertices) if (!std::isfinite(v.pos.x + v.pos.y + v.pos.z)) return false;
    return std::all_of(Indices.begin(), Indices.end(), [&](uint32_t i) { return i < Vertices.size(); });
}

const char* MaterialMapName(EMaterialMap map) { static const char* names[]{"Normal", "Metallic", "Roughness", "Occlusion", "Height", "Emissive", "Opacity"}; return size_t(map) < MaterialMapCount ? names[size_t(map)] : ""; }
namespace {
/** Values of a material that are stored by name. */
struct FMaterialValue { const char* name; size_t offset; int parts; bool always; };
constexpr FMaterialValue MaterialValues[]{
    {"Color", offsetof(ObjectMaterial, color), 4, true}, {"Roughness", offsetof(ObjectMaterial, roughness), 1, true}, {"Metallic", offsetof(ObjectMaterial, metallic), 1, true},
    {"Emission", offsetof(ObjectMaterial, emission), 1, true}, {"Tiling", offsetof(ObjectMaterial, tiling), 4, true}, {"EmissionColor", offsetof(ObjectMaterial, glow), 3, false},
    {"AlphaCut", offsetof(ObjectMaterial, alphaCut), 1, false}, {"NormalStrength", offsetof(ObjectMaterial, normalStrength), 1, false}, {"OcclusionStrength", offsetof(ObjectMaterial, occlusionStrength), 1, false},
    {"Height", offsetof(ObjectMaterial, height), 1, false}, {"Specular", offsetof(ObjectMaterial, specular), 1, false}, {"ClearCoat", offsetof(ObjectMaterial, clearCoat), 1, false},
    {"ClearCoatRoughness", offsetof(ObjectMaterial, clearCoatRoughness), 1, false}};
const float* ValueOf(const ObjectMaterial& m, const FMaterialValue& v) { return reinterpret_cast<const float*>(reinterpret_cast<const char*>(&m) + v.offset); }
FJson ValueToJson(const ObjectMaterial& m, const FMaterialValue& v) {
    const auto* values = ValueOf(m, v);
    if (v.parts == 1) return FJson(double(*values));
    auto list = FJson::Array();
    for (int i = 0; i < v.parts; ++i) list.Add(double(values[i]));
    return list;
}
}
FJson MaterialToJson(const ObjectMaterial& values, bool complete) {
    static const ObjectMaterial usual;
    auto json = FJson::Object();
    for (const auto& v : MaterialValues) if (complete || !std::equal(ValueOf(values, v), ValueOf(values, v) + v.parts, ValueOf(usual, v))) json.Set(v.name, ValueToJson(values, v));
    if (complete || values.flags) json.Set("Flags", double(values.flags));
    return json;
}
void MaterialFromJson(const FJson& json, ObjectMaterial& values) {
    for (const auto& v : MaterialValues) {
        const auto& entry = json[v.name];
        if (entry.IsNull() || (v.parts > 1 && entry.Size() != size_t(v.parts))) continue;
        auto* target = const_cast<float*>(ValueOf(values, v));
        for (int i = 0; i < v.parts; ++i) if (const double number = v.parts == 1 ? entry.AsNumber() : entry[size_t(i)].AsNumber(); std::isfinite(number)) target[i] = float(number);
    }
    if (json.Has("Flags")) values.flags = uint32_t(json["Flags"].AsNumber());
}
FJson MaterialDifference(const FMaterialAsset& parent, const FMaterialAsset& child) {
    auto json = FJson::Object();
    for (const auto& v : MaterialValues) if (!std::equal(ValueOf(child.Values, v), ValueOf(child.Values, v) + v.parts, ValueOf(parent.Values, v))) json.Set(v.name, ValueToJson(child.Values, v));
    if (child.Values.flags != parent.Values.flags) json.Set("Flags", double(child.Values.flags));
    if (child.Texture != parent.Texture) json.Set("Texture", child.Texture);
    auto parameters = FJson::Object();
    for (const auto& [name, value] : child.Parameters.Items()) if (value.ToString(0) != parent.Parameters[name.c_str()].ToString(0)) parameters.Set(name, value);
    if (parameters.Size()) json.Set("Parameters", std::move(parameters));
    for (size_t i = 0; i < MaterialMapCount; ++i) if (child.Maps[i] != parent.Maps[i]) json.Set(std::string(MaterialMapName(EMaterialMap(i))) + "Map", child.Maps[i]);
    return json;
}
void ApplyMaterialJson(const FJson& own, FMaterialAsset& material) {
    // Maps have names of their own here, because "Height" is a number as well.
    MaterialFromJson(own, material.Values);
    if (own.Has("Texture")) material.Texture = own["Texture"].AsString();
    for (const auto& [name, value] : own["Parameters"].Items()) material.Parameters.Set(name, value);
    for (size_t i = 0; i < MaterialMapCount; ++i) { const std::string name = std::string(MaterialMapName(EMaterialMap(i))) + "Map"; if (own.Has(name)) material.Maps[i] = own[name.c_str()].AsString(); }
}

namespace BPP {
namespace {
/** The same byte of all elements stands together, each as the difference to the element before. */
std::vector<uint8_t> Split(const void* data, size_t count, size_t stride) {
    const auto* in = static_cast<const uint8_t*>(data);
    std::vector<uint8_t> out(count * stride);
    for (size_t b = 0; b < stride; ++b) for (size_t i = 0; i < count; ++i) out[b * count + i] = uint8_t(in[i * stride + b] - (i ? in[(i - 1) * stride + b] : 0));
    return out;
}
void Join(const std::vector<uint8_t>& in, size_t count, size_t stride, void* data) {
    auto* out = static_cast<uint8_t*>(data);
    for (size_t b = 0; b < stride; ++b) { uint8_t value = 0; for (size_t i = 0; i < count; ++i) out[i * stride + b] = value = uint8_t(value + in[b * count + i]); }
}
/** Indices follow each other closely, so the difference to the last one is small. Zigzag keeps negative ones small too. */
template<class T> std::vector<uint8_t> SplitIndices(const std::vector<uint32_t>& in) {
    using S = std::make_signed_t<T>;
    std::vector<uint8_t> out(in.size() * sizeof(T));
    for (size_t i = 0; i < in.size(); ++i) {
        const auto step = S(T(in[i] - (i ? in[i - 1] : 0)));
        const auto value = T(T(step) << 1 ^ T(step >> (sizeof(T) * 8 - 1)));
        for (size_t b = 0; b < sizeof(T); ++b) out[in.size() * b + i] = uint8_t(value >> b * 8);
    }
    return out;
}
template<class T> void JoinIndices(const std::vector<uint8_t>& in, std::vector<uint32_t>& out) {
    T last = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        T value = 0;
        for (size_t b = 0; b < sizeof(T); ++b) value = T(value | T(in[out.size() * b + i]) << b * 8);
        out[i] = last = T(last + T(value >> 1 ^ T(0 - (value & 1))));
    }
}
struct FMeshMeta { uint32_t vertices, indices; glm::vec3 low, high; };
FAssetRecord Record(const std::string& name, EAssetType type) { FAssetRecord r; r.Name = name; r.Type = type; return r; }
void Use(FAssetRecord& record, const std::string& name) { if (!name.empty() && std::find(record.Uses.begin(), record.Uses.end(), name) == record.Uses.end()) record.Uses.push_back(name); }
}

bool AddMesh(FPackageWriter& package, const std::string& name, const FMeshAsset& mesh) {
    if (!mesh.IsValid()) return false;
    auto exact = mesh;
    exact.FindBounds();
    auto record = Record(name, EAssetType::Mesh);
    FByteWriter meta;
    meta.Put(FMeshMeta{uint32_t(mesh.Vertices.size()), uint32_t(mesh.Indices.size()), exact.Low, exact.High});
    record.Meta = std::move(meta.Bytes);
    static_assert(sizeof(Vertex) == 20, "Files contain the vertices as they are");
    std::vector<std::vector<uint8_t>> chunks{Split(mesh.Vertices.data(), mesh.Vertices.size(), sizeof(Vertex)), mesh.Vertices.size() > 65536 ? SplitIndices<uint32_t>(mesh.Indices) : SplitIndices<uint16_t>(mesh.Indices)};
    if (mesh.Skin && mesh.Skin->IsValid(mesh.Vertices.size())) {
        FByteWriter skin;
        skin.Put(uint32_t(1));
        skin.Put(uint32_t(mesh.Skin->Joints.size()));
        for (const auto& j : mesh.Skin->Joints) { skin.Text(j.Bone); skin.Put(j.ToBone); }
        skin.List(Split(mesh.Skin->Vertices.data(), mesh.Skin->Vertices.size(), sizeof(FSkinVertex)));
        skin.Put(uint32_t(mesh.Skin->Morphs.size()));
        for (const auto& m : mesh.Skin->Morphs) { skin.Text(m.Name); skin.List(m.Vertices); skin.List(m.Position); skin.List(m.Normal); }
        chunks.push_back(std::move(skin.Bytes));
    }
    package.Add(std::move(record), chunks);
    return true;
}
bool ReadSkin(const std::vector<uint8_t>& bytes, FMeshAsset& mesh) {
    FByteReader r(bytes);
    if (r.Get<uint32_t>() != 1) return false;
    auto skin = std::make_shared<FSkinData>();
    auto count = r.Get<uint32_t>();
    if (!r.Ok || count > 1024) return false;
    skin->Joints.resize(count);
    for (auto& j : skin->Joints) { j.Bone = r.Text(); j.ToBone = r.Get<glm::mat4>(); }
    const auto weights = r.List<uint8_t>();
    if (!weights.empty()) {
        if (weights.size() != mesh.Vertices.size() * sizeof(FSkinVertex)) return false;
        skin->Vertices.resize(mesh.Vertices.size());
        Join(weights, skin->Vertices.size(), sizeof(FSkinVertex), skin->Vertices.data());
    }
    count = r.Get<uint32_t>();
    if (!r.Ok || count > 1024) return false;
    skin->Morphs.resize(count);
    for (auto& m : skin->Morphs) { m.Name = r.Text(); m.Vertices = r.List<uint32_t>(); m.Position = r.List<glm::vec3>(); m.Normal = r.List<glm::vec3>(); }
    if (!r.Ok || !skin->IsValid(mesh.Vertices.size())) return false;
    skin->Prepare(mesh.Vertices);
    mesh.Skin = std::move(skin);
    return true;
}
bool ReadMesh(const FPackageReader& package, const FAssetRecord& record, FMeshAsset& mesh) {
    mesh = {};
    FByteReader reader(record.Meta);
    const auto meta = reader.Get<FMeshMeta>();
    const bool wide = meta.vertices > 65536;
    if (!reader.Ok || record.Type != EAssetType::Mesh || record.Chunks.size() < 2 || record.Chunks[0].Bytes != uint64_t(meta.vertices) * sizeof(Vertex) || record.Chunks[1].Bytes != uint64_t(meta.indices) * (wide ? 4 : 2)) return false;
    std::vector<uint8_t> bytes;
    if (!package.Read(record, 0, 1, bytes)) return false;
    mesh.Vertices.resize(meta.vertices);
    Join(bytes, mesh.Vertices.size(), sizeof(Vertex), mesh.Vertices.data());
    if (!package.Read(record, 1, 1, bytes)) return false;
    mesh.Indices.resize(meta.indices);
    if (wide) JoinIndices<uint32_t>(bytes, mesh.Indices);
    else JoinIndices<uint16_t>(bytes, mesh.Indices);
    mesh.Low = meta.low;
    mesh.High = meta.high;
    if (!mesh.IsValid()) return false;
    // A mesh with damaged bones can still be shown.
    if (record.Chunks.size() > 2 && (!package.Read(record, 2, 1, bytes) || !ReadSkin(bytes, mesh))) LOG_ERR("The bones of the mesh " + record.Name + " cannot be used");
    return true;
}
void AddMaterial(FPackageWriter& package, const std::string& name, const FMaterialAsset& material) {
    auto record = Record(name, EAssetType::Material);
    Use(record, material.Texture);
    for (const auto& map : material.Maps) Use(record, map.substr(0, map.find('#')));
    Use(record, material.Parent);
    auto values = material.Values;
    values.maps.fill(NoMaterialMap);
    FByteWriter meta;
    // The size comes first, so values can be added later.
    meta.Put(uint32_t(sizeof values));
    meta.Put(values);
    meta.Text(material.Texture);
    auto more = FJson::Object(), maps = FJson::Object();
    for (size_t i = 0; i < MaterialMapCount; ++i) if (!material.Maps[i].empty()) maps.Set(MaterialMapName(EMaterialMap(i)), material.Maps[i]);
    if (maps.Size()) more.Set("Maps", std::move(maps));
    if (!material.Parent.empty()) { more.Set("Parent", material.Parent); more.Set("Own", material.Own); }
    if (!material.Graph.IsNull()) {
        more.Set("Graph", material.Graph);
        // Pictures and functions of nodes are assets as well.
        for (const auto& n : material.Graph["Nodes"].Items()) for (const char* key : {"Texture", "Function"}) Use(record, n.second["Values"][key].AsString());
    }
    if (material.Parameters.Size()) { more.Set("Parameters", material.Parameters); for (const auto& p : material.Parameters.Items()) Use(record, p.second.AsString()); }
    if (more.Size()) meta.Text(more.ToString(0));
    record.Meta = std::move(meta.Bytes);
    package.Add(std::move(record), {});
}
bool ReadMaterial(const FAssetRecord& record, FMaterialAsset& material) {
    material = {};
    FByteReader reader(record.Meta);
    const auto size = reader.Get<uint32_t>();
    const auto* values = reader.Take(size);
    if (record.Type != EAssetType::Material || !values) return false;
    std::memcpy(static_cast<void*>(&material.Values), values, std::min<size_t>(size, sizeof material.Values));
    material.Values.maps.fill(NoMaterialMap);
    material.Texture = reader.Text();
    if (!reader.Ok) return false;
    // Files of older versions end here.
    const auto text = reader.Text();
    FJson more;
    if (reader.Ok && !text.empty() && FJson::Parse(text, more)) {
        for (size_t i = 0; i < MaterialMapCount; ++i) material.Maps[i] = more["Maps"][MaterialMapName(EMaterialMap(i))].AsString();
        material.Parent = more["Parent"].AsString();
        material.Own = more["Own"];
        material.Graph = more["Graph"];
        if (more["Parameters"].IsObject()) material.Parameters = more["Parameters"];
    }
    return true;
}
bool AddModel(FPackageWriter& package, const std::string& name, const FModelAsset& model) {
    if (model.Parts.empty()) return false;
    auto record = Record(name, EAssetType::Model);
    FByteWriter meta;
    meta.Put(uint32_t(model.Parts.size()));
    for (const auto& part : model.Parts) {
        for (const auto* text : {&part.Name, &part.Mesh, &part.Material}) meta.Text(*text);
        for (const auto& v : {part.Position, part.Rotation, part.Scale}) meta.Put(v);
        Use(record, part.Mesh);
        Use(record, part.Material);
    }
    if (!model.Skeleton.empty()) {
        meta.Text(model.Skeleton);
        Use(record, model.Skeleton);
        meta.Put(uint32_t(model.Animations.size()));
        for (const auto& a : model.Animations) { meta.Text(a); Use(record, a); }
    }
    record.Meta = std::move(meta.Bytes);
    package.Add(std::move(record), {});
    return true;
}
bool ReadModel(const FAssetRecord& record, FModelAsset& model) {
    model = {};
    FByteReader reader(record.Meta);
    const auto count = reader.Get<uint32_t>();
    for (uint32_t i = 0; i < count && reader.Ok; ++i) {
        FModelAsset::FPart part;
        for (auto* text : {&part.Name, &part.Mesh, &part.Material}) *text = reader.Text();
        for (auto* v : {&part.Position, &part.Rotation, &part.Scale}) *v = reader.Get<glm::vec3>();
        model.Parts.push_back(std::move(part));
    }
    if (reader.Ok && reader.Left()) {
        model.Skeleton = reader.Text();
        const auto animations = reader.Get<uint32_t>();
        for (uint32_t i = 0; i < animations && reader.Ok; ++i) model.Animations.push_back(reader.Text());
    }
    return reader.Ok && record.Type == EAssetType::Model && !model.Parts.empty();
}
void AddScene(FPackageWriter& package, const std::string& name, const std::string& text, const std::vector<std::string>& uses) {
    auto record = Record(name, EAssetType::Scene);
    for (const auto& use : uses) Use(record, use);
    package.Add(std::move(record), {{text.begin(), text.end()}});
}
void AddJson(FPackageWriter& package, EAssetType type, const std::string& name, const std::string& className, const FJson& json, const std::vector<std::string>& uses) {
    auto record = Record(name, type);
    for (const auto& use : uses) Use(record, use);
    FByteWriter meta;
    meta.Text(className);
    record.Meta = std::move(meta.Bytes);
    const auto text = json.ToString(0);
    package.Add(std::move(record), {{text.begin(), text.end()}});
}
bool ReadJson(const FPackageReader& package, const FAssetRecord& record, std::string& className, FJson& json) {
    std::vector<uint8_t> bytes;
    const auto t = record.Type;
    if ((t != EAssetType::Prefab && t != EAssetType::Data && t != EAssetType::Skeleton && t != EAssetType::AnimationGraph && t != EAssetType::BehaviorTree && t != EAssetType::Procedural) || !package.Read(record, 0, 1, bytes)) return false;
    FByteReader meta(record.Meta);
    className = meta.Text();
    return meta.Ok && FJson::Parse({bytes.begin(), bytes.end()}, json);
}
bool ReadScene(const FPackageReader& package, const FAssetRecord& record, std::string& text) {
    std::vector<uint8_t> bytes;
    if (record.Type != EAssetType::Scene || !package.Read(record, 0, 1, bytes)) return false;
    text.assign(bytes.begin(), bytes.end());
    return true;
}
bool AddSound(FPackageWriter& package, const std::string& name, const FSoundAsset& sound) {
    if (sound.Channels < 1 || sound.Channels > 2 || sound.Samples.empty() || sound.Samples.size() % sound.Channels) return false;
    auto record = Record(name, EAssetType::Sound);
    FByteWriter meta;
    meta.Put(sound.Channels);
    meta.Put(sound.Rate);
    record.Meta = std::move(meta.Bytes);
    // Neighbouring samples of one channel are similar.
    package.Add(std::move(record), {Split(sound.Samples.data(), sound.Samples.size() / sound.Channels, 2 * size_t(sound.Channels))});
    return true;
}
bool ReadSound(const FPackageReader& package, const FAssetRecord& record, FSoundAsset& sound) {
    sound = {};
    FByteReader reader(record.Meta);
    sound.Channels = reader.Get<uint32_t>();
    sound.Rate = reader.Get<uint32_t>();
    std::vector<uint8_t> bytes;
    if (!reader.Ok || record.Type != EAssetType::Sound || sound.Channels < 1 || sound.Channels > 2 || sound.Rate < 1000 || !package.Read(record, 0, 1, bytes) || bytes.empty() || bytes.size() % (2 * sound.Channels)) return false;
    sound.Samples.resize(bytes.size() / 2);
    Join(bytes, sound.Samples.size() / sound.Channels, 2 * size_t(sound.Channels), sound.Samples.data());
    return true;
}
bool ParseWave(const std::string& data, FSoundAsset& sound) {
    sound = {};
    const auto read32 = [&](size_t at) { uint32_t v; std::memcpy(&v, &data[at], 4); return v; };
    const auto read16 = [&](size_t at) { uint16_t v; std::memcpy(&v, &data[at], 2); return v; };
    if (data.size() < 44 || data.compare(0, 4, "RIFF") || data.compare(8, 4, "WAVE")) return false;
    uint32_t format = 0, channels = 0, rate = 0, bits = 0;
    for (size_t at = 12; at + 8 <= data.size();) {
        const size_t size = read32(at + 4), body = at + 8;
        if (!data.compare(at, 4, "fmt ") && size >= 16 && body + size <= data.size()) {
            format = read16(body); channels = read16(body + 2); rate = read32(body + 4); bits = read16(body + 14);
            if (format == 0xFFFE && size >= 26) format = read16(body + 24);
        } else if (!data.compare(at, 4, "data")) {
            const size_t bytes = std::min(size, data.size() - body), width = bits / 8;
            if ((format != 1 && format != 3) || channels < 1 || channels > 2 || rate < 1000 || !width || width > 4 || (format == 3 && bits != 32)) return false;
            sound.Channels = channels;
            sound.Rate = rate;
            sound.Samples.resize(bytes / width / channels * channels);
            for (size_t i = 0; i < sound.Samples.size(); ++i) {
                const auto* p = reinterpret_cast<const unsigned char*>(&data[body + i * width]);
                if (format == 3) { float v; std::memcpy(&v, p, 4); sound.Samples[i] = int16_t(std::lround(std::clamp(v, -1.f, 1.f) * 32767)); }
                else if (width == 1) sound.Samples[i] = int16_t((int(p[0]) - 128) * 256);
                else sound.Samples[i] = int16_t(uint16_t(p[width - 2]) | uint16_t(p[width - 1]) << 8);
            }
            return !sound.Samples.empty();
        }
        at = body + size + (size & 1);
    }
    return false;
}
}
