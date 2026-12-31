// STL: only triangles, for 3D printers. Z points upwards in these files.
#include "AssetTools/ModelData.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdlib>
#include <filesystem>

bool ReadStl(const std::string& path, FModelData& model, std::string& error) {
    const auto bytes = ReadBytes(path);
    FModelData::FMesh mesh;
    mesh.Name = std::filesystem::u8path(path).stem().u8string();
    const auto add = [&](glm::vec3 p) { FModelData::FVertex v; v.Position = {p.x, p.z, -p.y}; mesh.Indices.push_back(uint32_t(mesh.Vertices.size())); mesh.Vertices.push_back(v); };
    uint32_t count = 0;
    if (bytes.size() >= 84) std::memcpy(&count, &bytes[80], 4);
    if (bytes.size() >= 84 && bytes.size() == 84 + uint64_t(count) * 50) {
        for (uint32_t t = 0; t < count; ++t) for (int k = 0; k < 3; ++k) { glm::vec3 p; std::memcpy(&p, &bytes[84 + size_t(t) * 50 + 12 + size_t(k) * 12], 12); add(p); }
    } else {
        const std::string text(bytes.begin(), bytes.end());
        for (size_t at = text.find("vertex"); at != std::string::npos; at = text.find("vertex", at)) {
            char* end = nullptr;
            const char* from = text.c_str() + at + 6;
            glm::vec3 p;
            for (int i = 0; i < 3; ++i) { p[i] = std::strtof(from, &end); if (end == from) { error = "This is no STL file"; return false; } from = end; }
            add(p);
            at = size_t(from - text.c_str());
        }
        if (mesh.Indices.empty() || mesh.Indices.size() % 3) { error = "This is no STL file"; return false; }
    }
    FModelData::Finish(mesh);
    FModelData::FPart part;
    part.Name = mesh.Name;
    part.Mesh = 0;
    model.Meshes.push_back(std::move(mesh));
    model.Parts.push_back(part);
    return true;
}
bool WriteStl(const std::string& path, const FModelData& model) {
    BPP::FByteWriter out;
    out.Bytes.assign(80, 0);
    std::memcpy(out.Bytes.data(), "BPP Engine", 10);
    uint32_t count = 0;
    out.Put(count);
    for (const auto& part : model.Parts) {
        const auto& mesh = model.Meshes[size_t(part.Mesh)];
        const auto matrix = glm::translate(glm::mat4(1), part.Position) * glm::mat4_cast(glm::quat(glm::radians(part.Rotation))) * glm::scale(glm::mat4(1), part.Scale);
        for (size_t t = 0; t + 2 < mesh.Indices.size(); t += 3) {
            glm::vec3 p[3];
            for (size_t k = 0; k < 3; ++k) { const auto w = glm::vec3(matrix * glm::vec4(mesh.Vertices[mesh.Indices[t + k]].Position, 1)); p[k] = {w.x, -w.z, w.y}; }
            const auto area = glm::cross(p[1] - p[0], p[2] - p[0]);
            out.Put(glm::dot(area, area) > 0 ? glm::normalize(area) : glm::vec3(0));
            for (const auto& corner : p) out.Put(corner);
            out.Put(uint16_t(0));
            ++count;
        }
    }
    std::memcpy(&out.Bytes[80], &count, 4);
    return WriteBytes(path, out.Bytes);
}
