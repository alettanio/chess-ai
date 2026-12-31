// FBX and OBJ through the library ufbx.
#include "AssetTools/ModelData.hpp"
#include "ufbx/ufbx.h"
#include <algorithm>
#include <map>

namespace {
std::string Text(ufbx_string s) { return {s.data, s.length}; }
glm::vec3 Vector(ufbx_vec3 v) { return {float(v.x), float(v.y), float(v.z)}; }
glm::mat4 Matrix(const ufbx_matrix& m) {
    glm::mat4 r(1);
    for (int c = 0; c < 4; ++c) for (int row = 0; row < 3; ++row) r[c][row] = float((&m.cols[c].x)[row]);
    return r;
}
int Material(FModelData& model, const std::string& path, const ufbx_material* m) {
    FModelData::FMaterial out;
    out.Name = Text(m->name).empty() ? "Material" : Text(m->name);
    auto& v = out.Values;
    const auto& pbr = m->pbr;
    const auto& base = pbr.base_color;
    const float factor = pbr.base_factor.has_value ? float(pbr.base_factor.value_real) : 1.f;
    v.color = base.has_value ? glm::vec4(float(base.value_vec4.x), float(base.value_vec4.y), float(base.value_vec4.z), 1) * glm::vec4(glm::vec3(factor), 1) : glm::vec4(1);
    if (pbr.roughness.has_value) v.roughness = std::clamp(float(pbr.roughness.value_real), 0.f, 1.f);
    if (pbr.metalness.has_value) v.metallic = std::clamp(float(pbr.metalness.value_real), 0.f, 1.f);
    v.color.w = std::clamp(float(ufbx_find_real(&m->props, "Opacity", pbr.opacity.has_value ? pbr.opacity.value_real : 1)), 0.f, 1.f);
    if (pbr.emission_color.has_value) {
        // The engine lets a surface glow in its own color, so only the strength counts.
        const auto e = Vector(pbr.emission_color.value_vec3) * float(pbr.emission_factor.has_value ? pbr.emission_factor.value_real : 1);
        v.emission = std::max({e.x, e.y, e.z});
    }
    // Written by this engine, because the usual values of FBX do not describe metal.
    v.roughness = float(ufbx_find_real(&m->props, "BppRoughness", v.roughness));
    v.metallic = float(ufbx_find_real(&m->props, "BppMetallic", v.metallic));
    v.emission = float(ufbx_find_real(&m->props, "BppEmission", v.emission));
    if (const auto* texture = base.texture_enabled || base.texture ? base.texture : nullptr) {
        if (texture->file_textures.count) texture = texture->file_textures.data[0];
        std::string name = Text(texture->relative_filename);
        if (name.empty()) name = Text(texture->filename);
        const auto* content = static_cast<const uint8_t*>(texture->content.data);
        auto file = texture->content.size ? std::vector<uint8_t>(content, content + texture->content.size) : FindPicture(path, name);
        if (file.empty()) file = FindPicture(path, Text(texture->absolute_filename));
        if (file.empty()) model.Warn("Picture not found: " + (name.empty() ? Text(texture->name) : name));
        out.Picture = AddPicture(model, name.empty() ? Text(texture->name) : name, std::move(file));
        // With a picture most programs do not use the color at all.
        if (out.Picture >= 0 && ufbx_find_int(&m->props, "BppTint", 0) == 0) v.color = {1, 1, 1, v.color.w};
        if (out.Picture >= 0 && texture->has_uv_transform) {
            // FBX describes the size of the picture on the surface, the engine how often it repeats.
            const auto& m2 = texture->uv_to_texture;
            v.tiling = {float(m2.cols[0].x), float(m2.cols[1].y)};
            // The picture is turned upside down, see Triangles.
            v.offset = {float(m2.cols[3].x), 1 - v.tiling.y - float(m2.cols[3].y)};
        }
    }
    model.Materials.push_back(std::move(out));
    return int(model.Materials.size()) - 1;
}
FModelData::FMesh Triangles(const ufbx_mesh* mesh, const ufbx_mesh_part& part) {
    FModelData::FMesh out;
    std::vector<uint32_t> corners(mesh->max_face_triangles * 3);
    for (const auto index : part.face_indices) {
        const uint32_t count = ufbx_triangulate_face(corners.data(), corners.size(), mesh, mesh->faces.data[index]);
        for (uint32_t i = 0; i < count * 3; ++i) {
            FModelData::FVertex v;
            v.Position = Vector(ufbx_get_vertex_vec3(&mesh->vertex_position, corners[i]));
            if (mesh->vertex_normal.exists) v.Normal = Vector(ufbx_get_vertex_vec3(&mesh->vertex_normal, corners[i]));
            // The first line of a picture is at the top here and at the bottom in the file.
            if (mesh->vertex_uv.exists) { const auto uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, corners[i]); v.UV = {float(uv.x), 1 - float(uv.y)}; }
            out.Indices.push_back(uint32_t(out.Vertices.size()));
            out.Vertices.push_back(v);
        }
    }
    return out;
}
}

bool ReadUfbx(const std::string& path, FModelData& model, std::string& error) {
    ufbx_load_opts options{};
    options.target_axes = ufbx_axes_right_handed_y_up;
    options.target_unit_meters = 1;
    options.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    options.geometry_transform_handling = UFBX_GEOMETRY_TRANSFORM_HANDLING_MODIFY_GEOMETRY;
    options.generate_missing_normals = true;
    options.load_external_files = true;
    options.ignore_missing_external_files = true;
    options.obj_search_mtl_by_filename = true;
    ufbx_error failure{};
    ufbx_scene* scene = ufbx_load_file_len(path.data(), path.size(), &options, &failure);
    if (!scene) {
        error = Text(failure.description);
        if (failure.info_length) error += ": " + std::string(failure.info, failure.info_length);
        if (error.empty()) error = "The file cannot be read";
        return false;
    }
    std::map<const ufbx_material*, int> materials;
    std::map<std::pair<const ufbx_mesh*, uint32_t>, int> meshes;
    for (const auto* node : scene->nodes) {
        const auto* mesh = node->mesh;
        if (!mesh || !node->visible) continue;
        if (mesh->skin_deformers.count) model.Warn("Skeletons and animations are not imported");
        const auto name = !Text(node->name).empty() ? Text(node->name) : !Text(mesh->name).empty() ? Text(mesh->name) : std::string("Mesh");
        const auto matrix = Matrix(node->geometry_to_world);
        for (uint32_t p = 0; p < mesh->material_parts.count; ++p) {
            const auto& source = mesh->material_parts.data[p];
            if (!source.num_triangles) continue;
            FModelData::FPart part;
            const auto* material = source.index < node->materials.count ? node->materials.data[source.index] : source.index < mesh->materials.count ? mesh->materials.data[source.index] : nullptr;
            if (material) {
                auto [entry, fresh] = materials.try_emplace(material, 0);
                if (fresh) entry->second = Material(model, path, material);
                part.Material = entry->second;
            }
            part.Name = mesh->material_parts.count > 1 && material && !Text(material->name).empty() ? name + "_" + Text(material->name) : name;
            const bool own = !FModelData::Place(part, matrix);
            const auto key = std::make_pair(mesh, source.index);
            // A mesh that is used several times is stored once.
            if (const auto known = meshes.find(key); !own && known != meshes.end()) part.Mesh = known->second;
            else {
                auto data = Triangles(mesh, source);
                data.Name = part.Name;
                if (own) {
                    auto linear = matrix;
                    linear[3] = {0, 0, 0, 1};
                    FModelData::Bake(data, linear);
                }
                FModelData::Finish(data);
                part.Mesh = int(model.Meshes.size());
                model.Meshes.push_back(std::move(data));
                if (!own) meshes[key] = part.Mesh;
            }
            model.Parts.push_back(std::move(part));
        }
    }
    if (scene->anim_stacks.count && std::any_of(scene->anim_curves.begin(), scene->anim_curves.end(), [](const ufbx_anim_curve* c) { return c->keyframes.count > 1; })) model.Warn("Skeletons and animations are not imported");
    ufbx_free_scene(scene);
    return true;
}
