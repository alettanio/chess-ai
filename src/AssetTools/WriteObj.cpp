// OBJ with its materials (.mtl) and pictures beside it.
#include "AssetTools/ModelData.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdio>
#include <filesystem>

namespace {
/** Spaces separate values in these files. */
std::string Word(std::string text) { for (auto& c : text) if (c == ' ' || c == '\t' || c == '\n' || c == '\r') c = '_'; return text.empty() ? "Unnamed" : text; }
}
bool WriteObj(const std::string& path, const FModelData& model) {
    const auto file = std::filesystem::u8path(path);
    const auto stem = file.stem().u8string();
    std::string obj = "# BPP Engine\nmtllib " + Word(stem) + ".mtl\n", mtl = "# BPP Engine\n";
    char line[256];
    const auto print = [&](std::string& out, const char* format, auto... values) { std::snprintf(line, sizeof line, format, values...); out += line; };
    std::vector<std::string> names;
    for (size_t i = 0; i < model.Materials.size(); ++i) {
        const auto& m = model.Materials[i];
        // Names have to be different here.
        names.push_back(Word(m.Name) + "_" + std::to_string(i));
        const auto& v = m.Values;
        print(mtl, "\nnewmtl %s\n", names.back().c_str());
        print(mtl, "Kd %.6g %.6g %.6g\nd %.6g\nillum 2\nKs %.6g %.6g %.6g\nNs %.6g\n", v.color.x, v.color.y, v.color.z, v.color.w, 1 - v.roughness, 1 - v.roughness, 1 - v.roughness, (1 - v.roughness) * (1 - v.roughness) * 1000);
        print(mtl, "Pr %.6g\nPm %.6g\nKe %.6g %.6g %.6g\n", v.roughness, v.metallic, v.color.x * v.emission, v.color.y * v.emission, v.color.z * v.emission);
        if (m.Picture >= 0) {
            const auto picture = Word(stem) + "_" + Word(model.Pictures[size_t(m.Picture)].Name) + PictureExtension(model.Pictures[size_t(m.Picture)].File);
            print(mtl, "map_Kd %s\n", picture.c_str());
            if (!WriteBytes((file.parent_path() / std::filesystem::u8path(picture)).u8string(), model.Pictures[size_t(m.Picture)].File)) return false;
        }
    }
    size_t base = 1;
    for (const auto& part : model.Parts) {
        const auto& mesh = model.Meshes[size_t(part.Mesh)];
        const auto matrix = glm::translate(glm::mat4(1), part.Position) * glm::mat4_cast(glm::quat(glm::radians(part.Rotation))) * glm::scale(glm::mat4(1), part.Scale);
        const auto normals = glm::transpose(glm::inverse(glm::mat3(matrix)));
        print(obj, "o %s\n", Word(part.Name).c_str());
        for (const auto& v : mesh.Vertices) { const auto p = glm::vec3(matrix * glm::vec4(v.Position, 1)); print(obj, "v %.9g %.9g %.9g\n", p.x, p.y, p.z); }
        for (const auto& v : mesh.Vertices) print(obj, "vt %.9g %.9g\n", v.UV.x, 1 - v.UV.y);
        for (const auto& v : mesh.Vertices) { const auto n = glm::normalize(normals * v.Normal); print(obj, "vn %.6g %.6g %.6g\n", n.x, n.y, n.z); }
        if (part.Material >= 0) print(obj, "usemtl %s\n", names[size_t(part.Material)].c_str());
        for (size_t t = 0; t + 2 < mesh.Indices.size(); t += 3) {
            const size_t a = base + mesh.Indices[t], b = base + mesh.Indices[t + 1], c = base + mesh.Indices[t + 2];
            print(obj, "f %zu/%zu/%zu %zu/%zu/%zu %zu/%zu/%zu\n", a, a, a, b, b, b, c, c, c);
        }
        base += mesh.Vertices.size();
    }
    return WriteBytes(path, {obj.begin(), obj.end()}) && WriteBytes((file.parent_path() / std::filesystem::u8path(Word(stem) + ".mtl")).u8string(), {mtl.begin(), mtl.end()});
}
