#include "AssetTools/ModelData.hpp"
#include "Core/Text.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <unordered_map>

namespace fs = std::filesystem;

namespace {
struct FVertexKey {
    uint32_t bits[9];
    bool operator==(const FVertexKey& o) const { return !std::memcmp(bits, o.bits, sizeof bits); }
};
struct FVertexHash { size_t operator()(const FVertexKey& k) const { return size_t(BPP::HashBytes(k.bits, sizeof k.bits)); } };
}

void FModelData::Finish(FMesh& mesh) {
    const bool normals = std::all_of(mesh.Vertices.begin(), mesh.Vertices.end(), [](const auto& v) { return glm::dot(v.Normal, v.Normal) > 1e-8f; });
    std::vector<FVertex> vertices;
    std::vector<uint32_t> indices, sources;
    const bool points = mesh.Source.size() == mesh.Vertices.size() && !mesh.Source.empty();
    std::unordered_map<FVertexKey, uint32_t, FVertexHash> known;
    known.reserve(mesh.Vertices.size());
    for (size_t t = 0; t + 2 < mesh.Indices.size(); t += 3) {
        FVertex corner[3];
        bool good = true;
        for (int k = 0; k < 3; ++k) {
            good = good && mesh.Indices[t + size_t(k)] < mesh.Vertices.size();
            if (good) corner[k] = mesh.Vertices[mesh.Indices[t + size_t(k)]];
            good = good && std::isfinite(corner[k].Position.x + corner[k].Position.y + corner[k].Position.z);
        }
        const auto area = glm::cross(corner[1].Position - corner[0].Position, corner[2].Position - corner[0].Position);
        // Triangles without a surface cannot be seen. Rounding turns some of them into needles that are thinner than a millionth of their length.
        float length = 0;
        for (int k = 0; k < 3; ++k) { const auto edge = corner[(k + 1) % 3].Position - corner[k].Position; length = std::max(length, glm::dot(edge, edge)); }
        if (!good || !(glm::dot(area, area) > 1e-12f * length * length)) continue;
        for (int k = 0; k < 3; ++k) {
            auto& v = corner[k];
            v.Normal = normals ? glm::normalize(v.Normal) : glm::normalize(area);
            if (!std::isfinite(v.Normal.x + v.Normal.y + v.Normal.z)) v.Normal = glm::normalize(area);
            if (!std::isfinite(v.UV.x + v.UV.y)) v.UV = {};
            FVertexKey key;
            // Zero has two signs, which are the same place.
            const float values[8]{v.Position.x + 0.f, v.Position.y + 0.f, v.Position.z + 0.f, std::round(v.Normal.x * 1023) + 0.f, std::round(v.Normal.y * 1023) + 0.f, std::round(v.Normal.z * 1023) + 0.f, v.UV.x + 0.f, v.UV.y + 0.f};
            std::memcpy(key.bits, values, sizeof values);
            const auto source = points ? mesh.Source[mesh.Indices[t + size_t(k)]] : 0;
            key.bits[8] = source;
            const auto [entry, fresh] = known.try_emplace(key, uint32_t(vertices.size()));
            if (fresh) { vertices.push_back(v); if (points) sources.push_back(source); }
            indices.push_back(entry->second);
        }
    }
    mesh.Vertices = std::move(vertices);
    mesh.Indices = std::move(indices);
    mesh.Source = std::move(sources);
}
FSkinVertex FModelData::Weights(std::vector<std::pair<int, float>> bones) {
    FSkinVertex v;
    bones.erase(std::remove_if(bones.begin(), bones.end(), [](const auto& b) { return b.first < 0 || b.first > 65535 || !(b.second > 0) || !std::isfinite(b.second); }), bones.end());
    std::stable_sort(bones.begin(), bones.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (bones.size() > 4) bones.resize(4);
    float sum = 0;
    for (const auto& b : bones) sum += b.second;
    if (!(sum > 0)) { v.Weights[0] = 65535; return v; }
    int left = 65535;
    for (size_t i = 0; i < bones.size(); ++i) { v.Joints[i] = uint16_t(bones[i].first); v.Weights[i] = uint16_t(bones[i].second / sum * 65535); left -= v.Weights[i]; }
    // The numbers add up exactly, so a vertex never shrinks towards the origin.
    v.Weights[0] = uint16_t(v.Weights[0] + left);
    return v;
}
void FModelData::BindToRest(FMesh& mesh) const {
    if (mesh.Skin.empty() || mesh.Joints.empty()) return;
    std::vector<double> share(mesh.Joints.size(), 0);
    for (const auto& v : mesh.Skin) for (int k = 0; k < 4; ++k) if (v.Joints[size_t(k)] < share.size()) share[v.Joints[size_t(k)]] += v.Weights[size_t(k)];
    const auto most = size_t(std::max_element(share.begin(), share.end()) - share.begin());
    const int bone = Skeleton.Find(mesh.Joints[most].Bone);
    if (bone < 0) return;
    FPose object;
    Skeleton.ToObject(Skeleton.RestPose(), object);
    Bake(mesh, object[size_t(bone)].Matrix() * mesh.Joints[most].ToBone);
}
std::shared_ptr<FSkinData> FModelData::MakeSkin(const FMesh& mesh) {
    if (mesh.Source.size() != mesh.Vertices.size() || (mesh.Skin.empty() && mesh.Morphs.empty())) return nullptr;
    auto skin = std::make_shared<FSkinData>();
    skin->Joints = mesh.Joints;
    if (!mesh.Skin.empty()) for (const auto s : mesh.Source) skin->Vertices.push_back(s < mesh.Skin.size() ? mesh.Skin[s] : FSkinVertex{{}, {65535, 0, 0, 0}});
    for (const auto& m : mesh.Morphs) {
        FSkinData::FMorph out;
        out.Name = m.Name;
        for (size_t v = 0; v < mesh.Source.size(); ++v) {
            const auto s = mesh.Source[v];
            const auto p = s < m.Position.size() ? m.Position[s] : glm::vec3(0), n = s < m.Normal.size() ? m.Normal[s] : glm::vec3(0);
            if (glm::dot(p, p) + glm::dot(n, n) < 1e-12f) continue;
            out.Vertices.push_back(uint32_t(v));
            out.Position.push_back(p);
            out.Normal.push_back(n);
        }
        skin->Morphs.push_back(std::move(out));
    }
    return skin;
}
bool FModelData::Place(FPart& part, const glm::mat4& m) {
    const glm::mat3 turn(m);
    glm::vec3 scale{glm::length(turn[0]), glm::length(turn[1]), glm::length(turn[2])};
    part.Position = glm::vec3(m[3]);
    part.Rotation = {};
    part.Scale = glm::vec3(1);
    if (std::min({scale.x, scale.y, scale.z}) < 1e-4f || std::max({scale.x, scale.y, scale.z}) > 1000 || glm::determinant(turn) <= 0) return false;
    const glm::mat3 pure(turn[0] / scale.x, turn[1] / scale.y, turn[2] / scale.z);
    // The axes of a sheared matrix are not at right angles.
    if (std::abs(glm::dot(pure[0], pure[1])) + std::abs(glm::dot(pure[0], pure[2])) + std::abs(glm::dot(pure[1], pure[2])) > 1e-3f) return false;
    part.Rotation = glm::degrees(glm::eulerAngles(glm::normalize(glm::quat_cast(pure))));
    // Numbers such as 0.99999994 come from the calculation, not from the person who made the model.
    for (int i = 0; i < 3; ++i) if (std::abs(scale[i] - std::round(scale[i] * 1000) / 1000) < 2e-6f * scale[i] + 1e-7f) scale[i] = std::round(scale[i] * 1000) / 1000;
    part.Scale = scale;
    return true;
}
void FModelData::Bake(FMesh& mesh, const glm::mat4& m) {
    const glm::mat3 linear(m);
    const float size = glm::determinant(linear);
    const auto normals = std::abs(size) > 1e-20f ? glm::transpose(glm::inverse(linear)) : glm::mat3(1);
    for (auto& v : mesh.Vertices) {
        v.Position = glm::vec3(m * glm::vec4(v.Position, 1));
        const auto n = normals * v.Normal;
        v.Normal = glm::dot(n, n) > 0 ? glm::normalize(n) : v.Normal;
    }
    for (auto& morph : mesh.Morphs) { for (auto& p : morph.Position) p = linear * p; for (auto& n : morph.Normal) n = normals * n; }
    if (!mesh.Joints.empty() && std::abs(size) > 1e-20f) { const auto back = glm::inverse(m); for (auto& j : mesh.Joints) j.ToBone = j.ToBone * back; }
    if (size < 0) for (size_t t = 0; t + 2 < mesh.Indices.size(); t += 3) std::swap(mesh.Indices[t + 1], mesh.Indices[t + 2]);
}

std::vector<uint8_t> FindPicture(const std::string& modelFile, const std::string& name) {
    if (name.empty()) return {};
    auto text = name;
    std::replace(text.begin(), text.end(), '\\', '/');
    const auto folder = fs::u8path(modelFile).parent_path(), wanted = fs::u8path(text), file = wanted.filename();
    const auto stem = fs::u8path(modelFile).stem();
    // The path belongs to another computer most of the time, so the usual places around the model follow.
    for (const auto& path : {folder / wanted, folder / file, folder / "textures" / file, folder / "Textures" / file, folder / (stem.wstring() + L".fbm") / file, folder.parent_path() / "textures" / file}) {
        std::error_code error;
        if (fs::is_regular_file(path, error)) if (auto bytes = ReadBytes(path.u8string()); !bytes.empty()) return bytes;
    }
    return {};
}
int AddPicture(FModelData& model, const std::string& name, std::vector<uint8_t> file) {
    if (file.empty()) return -1;
    for (size_t i = 0; i < model.Pictures.size(); ++i) if (model.Pictures[i].File == file) return int(i);
    auto stem = name;
    std::replace(stem.begin(), stem.end(), '\\', '/');
    stem = fs::u8path(stem).stem().u8string();
    model.Pictures.push_back({stem.empty() ? "Texture" : stem, std::move(file)});
    return int(model.Pictures.size()) - 1;
}

bool ReadModelFile(const std::string& path, FModelData& model, std::string& error) {
    model = {};
    error.clear();
    const auto extension = BPP::FileExtension(path);
    bool good = false;
    if (extension == ".fbx" || extension == ".obj") good = ReadUfbx(path, model, error);
    else if (extension == ".gltf" || extension == ".glb") good = ReadGltf(path, model, error);
    else if (extension == ".stl") good = ReadStl(path, model, error);
    else error = "Files of the type " + extension + " cannot be imported";
    if (!good) return false;
    // Empty meshes, for example lines, disappear together with their parts.
    std::vector<FModelData::FPart> parts;
    for (auto& part : model.Parts) if (part.Mesh >= 0 && !model.Meshes[size_t(part.Mesh)].Indices.empty()) parts.push_back(std::move(part));
    model.Parts = std::move(parts);
    // Files with movement alone are useful for a character that exists already.
    if (model.Parts.empty() && model.Animations.empty()) { error = "The file contains no triangles"; return false; }
    for (auto& clip : model.Animations) { clip.Sort(); clip.Reduce(); }
    return true;
}
bool WriteModelFile(const std::string& path, const FModelData& model, std::string& error) {
    error.clear();
    if (model.Parts.empty()) { error = "There is nothing to export"; return false; }
    const auto extension = BPP::FileExtension(path);
    bool good;
    if (extension == ".fbx") good = WriteFbx(path, model);
    else if (extension == ".glb") good = WriteGlb(path, model);
    else if (extension == ".obj") good = WriteObj(path, model);
    else if (extension == ".stl") good = WriteStl(path, model);
    else { error = "Files of the type " + extension + " cannot be exported"; return false; }
    if (!good) error = "The file could not be written";
    return good;
}
