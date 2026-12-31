#include "Engine/Assets/AssetData.hpp"
#include <algorithm>
#include <cmath>

void FMeshAsset::FindBounds() {
    Low = High = Vertices.empty() ? glm::vec3(0) : Vertices[0].pos;
    for (const auto& v : Vertices) { Low = glm::min(Low, v.pos); High = glm::max(High, v.pos); }
}
bool FMeshAsset::IsValid() const {
    if (Vertices.empty() || Vertices.size() > 65535 || Indices.empty() || Indices.size() % 3) return false;
    for (const auto& v : Vertices) if (!std::isfinite(v.pos.x + v.pos.y + v.pos.z)) return false;
    return std::all_of(Indices.begin(), Indices.end(), [&](uint16_t i) { return i < Vertices.size(); });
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
std::vector<uint8_t> SplitIndices(const std::vector<uint16_t>& in) {
    std::vector<uint8_t> out(in.size() * 2);
    for (size_t i = 0; i < in.size(); ++i) {
        const auto step = int16_t(in[i] - (i ? in[i - 1] : 0));
        const auto value = uint16_t(uint16_t(step) << 1 ^ uint16_t(step >> 15));
        out[i] = uint8_t(value);
        out[in.size() + i] = uint8_t(value >> 8);
    }
    return out;
}
void JoinIndices(const std::vector<uint8_t>& in, std::vector<uint16_t>& out) {
    uint16_t last = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        const auto value = uint16_t(in[i] | in[out.size() + i] << 8);
        out[i] = last = uint16_t(last + (value >> 1 ^ uint16_t(-(value & 1))));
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
    package.Add(std::move(record), {Split(mesh.Vertices.data(), mesh.Vertices.size(), sizeof(Vertex)), SplitIndices(mesh.Indices)});
    return true;
}
bool ReadMesh(const FPackageReader& package, const FAssetRecord& record, FMeshAsset& mesh) {
    mesh = {};
    FByteReader reader(record.Meta);
    const auto meta = reader.Get<FMeshMeta>();
    if (!reader.Ok || record.Type != EAssetType::Mesh || record.Chunks.size() != 2 || record.Chunks[0].Bytes != uint64_t(meta.vertices) * sizeof(Vertex) || record.Chunks[1].Bytes != uint64_t(meta.indices) * 2) return false;
    std::vector<uint8_t> bytes;
    if (!package.Read(record, 0, 1, bytes)) return false;
    mesh.Vertices.resize(meta.vertices);
    Join(bytes, mesh.Vertices.size(), sizeof(Vertex), mesh.Vertices.data());
    if (!package.Read(record, 1, 1, bytes)) return false;
    mesh.Indices.resize(meta.indices);
    JoinIndices(bytes, mesh.Indices);
    mesh.Low = meta.low;
    mesh.High = meta.high;
    return mesh.IsValid();
}
void AddMaterial(FPackageWriter& package, const std::string& name, const FMaterialAsset& material) {
    auto record = Record(name, EAssetType::Material);
    Use(record, material.Texture);
    FByteWriter meta;
    // The size comes first, so values can be added later.
    meta.Put(uint32_t(sizeof material.Values));
    meta.Put(material.Values);
    meta.Text(material.Texture);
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
    material.Texture = reader.Text();
    return reader.Ok;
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
    return reader.Ok && record.Type == EAssetType::Model && !model.Parts.empty();
}
void AddScene(FPackageWriter& package, const std::string& name, const std::string& text) { package.Add(Record(name, EAssetType::Scene), {{text.begin(), text.end()}}); }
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
