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
    uint32_t bits[8];
    bool operator==(const FVertexKey& o) const { return !std::memcmp(bits, o.bits, sizeof bits); }
};
struct FVertexHash { size_t operator()(const FVertexKey& k) const { return size_t(BPP::HashBytes(k.bits, sizeof k.bits)); } };
}

void FModelData::Finish(FMesh& mesh) {
    const bool normals = std::all_of(mesh.Vertices.begin(), mesh.Vertices.end(), [](const auto& v) { return glm::dot(v.Normal, v.Normal) > 1e-8f; });
    std::vector<FVertex> vertices;
    std::vector<uint32_t> indices;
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
        for (auto& v : corner) {
            v.Normal = normals ? glm::normalize(v.Normal) : glm::normalize(area);
            if (!std::isfinite(v.Normal.x + v.Normal.y + v.Normal.z)) v.Normal = glm::normalize(area);
            if (!std::isfinite(v.UV.x + v.UV.y)) v.UV = {};
            FVertexKey key;
            // Zero has two signs, which are the same place.
            const float values[8]{v.Position.x + 0.f, v.Position.y + 0.f, v.Position.z + 0.f, std::round(v.Normal.x * 1023) + 0.f, std::round(v.Normal.y * 1023) + 0.f, std::round(v.Normal.z * 1023) + 0.f, v.UV.x + 0.f, v.UV.y + 0.f};
            std::memcpy(key.bits, values, sizeof values);
            const auto [entry, fresh] = known.try_emplace(key, uint32_t(vertices.size()));
            if (fresh) vertices.push_back(v);
            indices.push_back(entry->second);
        }
    }
    mesh.Vertices = std::move(vertices);
    mesh.Indices = std::move(indices);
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
    if (model.Parts.empty()) { error = "The file contains no triangles"; return false; }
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
