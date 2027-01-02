// FBX and OBJ through the library ufbx.
#include "AssetTools/ModelData.hpp"
#include "ufbx/ufbx.h"
#include <algorithm>
#include <map>
#include <set>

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
    const auto load = [&](const ufbx_texture*& texture) {
        if (texture->file_textures.count) texture = texture->file_textures.data[0];
        std::string name = Text(texture->relative_filename);
        if (name.empty()) name = Text(texture->filename);
        const auto* content = static_cast<const uint8_t*>(texture->content.data);
        auto file = texture->content.size ? std::vector<uint8_t>(content, content + texture->content.size) : FindPicture(path, name);
        if (file.empty()) file = FindPicture(path, Text(texture->absolute_filename));
        if (file.empty()) model.Warn("Picture not found: " + (name.empty() ? Text(texture->name) : name));
        return AddPicture(model, name.empty() ? Text(texture->name) : name, std::move(file));
    };
    // The usual places of FBX, and those of this engine, which know the channel.
    const std::pair<EMaterialMap, const ufbx_material_map*> maps[]{{EMaterialMap::Normal, &pbr.normal_map}, {EMaterialMap::Metallic, &pbr.metalness}, {EMaterialMap::Roughness, &pbr.roughness},
        {EMaterialMap::Occlusion, &pbr.ambient_occlusion}, {EMaterialMap::Height, &pbr.displacement_map}, {EMaterialMap::Emissive, &pbr.emission_color}, {EMaterialMap::Opacity, &pbr.opacity}};
    for (const auto& [map, source] : maps) {
        const auto own = std::string("BppMap") + MaterialMapName(map);
        const ufbx_texture* texture = source->texture;
        for (size_t i = 0; i < m->textures.count; ++i) if (Text(m->textures.data[i].material_prop) == own) texture = m->textures.data[i].texture;
        if (!texture) continue;
        const int channel = int(ufbx_find_int(&m->props, (own + "Channel").c_str(), 0));
        if (const int picture = load(texture); picture >= 0) {
            out.SetMap(map, picture, channel);
            // The number beside a picture is not used by most programs.
            if (map == EMaterialMap::Metallic && v.metallic <= 0) v.metallic = 1;
            if (map == EMaterialMap::Emissive && v.emission <= 0) v.emission = 1;
        }
    }
    v.flags = uint32_t(ufbx_find_int(&m->props, "BppFlags", 0));
    if (m->features.double_sided.enabled) v.flags |= MaterialTwoSided;
    for (const auto& [name, value] : {std::pair<const char*, float*>{"BppAlphaCut", &v.alphaCut}, {"BppNormalStrength", &v.normalStrength}, {"BppOcclusionStrength", &v.occlusionStrength}, {"BppHeight", &v.height}, {"BppSpecular", &v.specular},
             {"BppClearCoat", &v.clearCoat}, {"BppClearCoatRoughness", &v.clearCoatRoughness}, {"BppGlowRed", &v.glow.x}, {"BppGlowGreen", &v.glow.y}, {"BppGlowBlue", &v.glow.z}}) *value = float(ufbx_find_real(&m->props, name, *value));
    if (const ufbx_texture* texture = base.texture_enabled || base.texture ? base.texture : nullptr) {
        out.Picture = load(texture);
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
FBoneTransform Transform(const ufbx_transform& t) { return {Vector(t.translation), glm::normalize(glm::quat(float(t.rotation.w), float(t.rotation.x), float(t.rotation.y), float(t.rotation.z))), Vector(t.scale)}; }
using FBones = std::map<const ufbx_node*, int>;
/** Bones, everything above them, and whatever moves in an animation. */
FBones FindBones(const ufbx_scene* scene, FModelData& model) {
    std::set<const ufbx_node*> wanted;
    const auto take = [&](const ufbx_node* n) { for (; n && !n->is_root; n = n->parent) wanted.insert(n); };
    for (const auto* skin : scene->skin_deformers) for (const auto* cluster : skin->clusters) take(cluster->bone_node);
    const bool characters = !wanted.empty();
    for (const auto* node : scene->nodes) if (node->bone && (characters || scene->anim_stacks.count)) take(node);
    // Things without bones that move, for example a door.
    if (!characters) for (const auto* stack : scene->anim_stacks) for (const auto* node : scene->nodes) {
        if (node->is_root || wanted.count(node)) continue;
        const auto first = ufbx_evaluate_transform(stack->anim, node, stack->time_begin);
        for (int k = 1; k <= 8; ++k) {
            const auto now = ufbx_evaluate_transform(stack->anim, node, stack->time_begin + (stack->time_end - stack->time_begin) * k / 8);
            const auto a = Transform(first), b = Transform(now);
            if (glm::length(a.Position - b.Position) > 1e-4f || std::abs(glm::dot(a.Rotation, b.Rotation)) < .999999f || glm::length(a.Scale - b.Scale) > 1e-4f) { take(node); break; }
        }
    }
    FBones bones;
    // The nodes of a scene are sorted by depth, so parents come first.
    for (const auto* node : scene->nodes) if (wanted.count(node) && bones.size() < 1024) {
        auto name = Text(node->name).empty() ? "Bone " + std::to_string(node->typed_id) : Text(node->name);
        const auto base = name;
        for (int k = 2; model.Skeleton.Find(name) >= 0; ++k) name = base + "_" + std::to_string(k);
        const auto parent = bones.find(node->parent);
        bones[node] = model.Skeleton.Add(name, parent == bones.end() ? -1 : parent->second, Transform(node->local_transform));
    }
    return bones;
}
/** Bones and morph targets of a mesh, by the points of the file. */
void Bind(const ufbx_mesh* mesh, const ufbx_node* node, const FBones& bones, const FModelData& model, FModelData::FMesh& out, const glm::mat4& world) {
    for (const auto* deformer : mesh->blend_deformers) for (const auto* channel : deformer->channels) {
        if (!channel->target_shape) continue;
        FModelData::FMorph morph;
        morph.Name = Text(channel->name).empty() ? "Morph " + std::to_string(out.Morphs.size() + 1) : Text(channel->name);
        morph.Position.resize(mesh->num_vertices);
        morph.Normal.resize(mesh->num_vertices);
        const auto* shape = channel->target_shape;
        for (size_t i = 0; i < shape->num_offsets; ++i) {
            const auto v = shape->offset_vertices.data[i];
            if (v >= mesh->num_vertices) continue;
            morph.Position[v] = Vector(shape->position_offsets.data[i]);
            if (i < shape->normal_offsets.count) morph.Normal[v] = Vector(shape->normal_offsets.data[i]);
        }
        out.Morphs.push_back(std::move(morph));
    }
    if (mesh->skin_deformers.count) {
        const auto* skin = mesh->skin_deformers.data[0];
        for (const auto* cluster : skin->clusters) {
            const auto bone = bones.find(cluster->bone_node);
            out.Joints.push_back({bone == bones.end() ? model.Skeleton.Bones[0].Name : model.Skeleton.Bones[size_t(bone->second)].Name, Matrix(cluster->geometry_to_bone)});
        }
        if (out.Joints.empty()) return;
        for (size_t v = 0; v < mesh->num_vertices; ++v) {
            std::vector<std::pair<int, float>> list;
            if (v < skin->vertices.count) { const auto& entry = skin->vertices.data[v]; for (uint32_t k = 0; k < entry.num_weights; ++k) { const auto& w = skin->weights.data[entry.weight_begin + k]; list.emplace_back(int(w.cluster_index), float(w.weight)); } }
            out.Skin.push_back(FModelData::Weights(std::move(list)));
        }
        return;
    }
    while (node && !bones.count(node)) node = node->parent;
    if (!node) return;
    FPose rest;
    model.Skeleton.ToObject(model.Skeleton.RestPose(), rest);
    const auto bone = size_t(bones.at(node));
    out.Joints.push_back({model.Skeleton.Bones[bone].Name, glm::inverse(rest[bone].Matrix()) * world});
    out.Skin.assign(mesh->num_vertices, FSkinVertex{{}, {65535, 0, 0, 0}});
}
void Animations(const ufbx_scene* scene, const FBones& bones, FModelData& model) {
    std::set<std::string> names;
    for (const auto* stack : scene->anim_stacks) {
        const double length = stack->time_end - stack->time_begin;
        if (!(length > 1e-3) || length > 3600) continue;
        FAnimationClip clip;
        clip.Name = Text(stack->name).empty() ? "Animation" : Text(stack->name);
        // Blender writes "Armature|Walk".
        if (const auto bar = clip.Name.rfind('|'); bar != std::string::npos && bar + 1 < clip.Name.size()) clip.Name = clip.Name.substr(bar + 1);
        const auto base = clip.Name;
        for (int k = 2; !names.insert(clip.Name).second; ++k) clip.Name = base + "_" + std::to_string(k);
        clip.Length = float(length);
        clip.Rate = scene->settings.frames_per_second > 1 ? std::min(float(scene->settings.frames_per_second), 120.f) : 30;
        // FBX has rotation orders, pivots and layers. The library calculates all of them, and the result is reduced to few keys.
        const int steps = std::clamp(int(std::ceil(length * std::min(clip.Rate, 60.f))), 1, 36000);
        for (const auto& [node, bone] : bones) if (bone >= 0) clip.Track(model.Skeleton.Bones[size_t(bone)].Name, true);
        for (const auto& [node, bone] : bones) {
            if (bone < 0) continue;
            auto* track = clip.Track(model.Skeleton.Bones[size_t(bone)].Name);
            for (int i = 0; i <= steps; ++i) {
                const auto t = Transform(ufbx_evaluate_transform(stack->anim, node, stack->time_begin + length * i / steps));
                const float time = float(length * i / steps);
                track->Position.Times.push_back(time); track->Position.Values.push_back(t.Position);
                track->Rotation.Times.push_back(time); track->Rotation.Values.push_back(t.Rotation);
                track->Scale.Times.push_back(time); track->Scale.Values.push_back(t.Scale);
            }
        }
        for (const auto* channel : scene->blend_channels) {
            FAnimationCurve curve;
            curve.Name = "Morph." + Text(channel->name);
            curve.Mode = EKeyMode::Linear;
            bool moves = false;
            for (int i = 0; i <= steps; ++i) { const float v = float(ufbx_evaluate_blend_weight(stack->anim, channel, stack->time_begin + length * i / steps)); moves |= std::abs(v) > 1e-4f; curve.Keys.Times.push_back(float(length * i / steps)); curve.Keys.Values.push_back(v); }
            if (moves && !clip.Curve(curve.Name)) clip.Curves.push_back(std::move(curve));
        }
        if (clip.NumKeys()) model.Animations.push_back(std::move(clip));
    }
}
FModelData::FMesh Triangles(const ufbx_mesh* mesh, const ufbx_mesh_part& part, bool points) {
    FModelData::FMesh out;
    std::vector<uint32_t> corners(mesh->max_face_triangles * 3);
    for (const auto index : part.face_indices) {
        const uint32_t count = ufbx_triangulate_face(corners.data(), corners.size(), mesh, mesh->faces.data[index]);
        for (uint32_t i = 0; i < count * 3; ++i) {
            FModelData::FVertex v;
            v.Position = Vector(ufbx_get_vertex_vec3(&mesh->vertex_position, corners[i]));
            if (mesh->vertex_normal.exists) v.Normal = Vector(ufbx_get_vertex_vec3(&mesh->vertex_normal, corners[i]));
            if (points) out.Source.push_back(mesh->vertex_position.indices.data[corners[i]]);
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
    const auto bones = FindBones(scene, model);
    if (!bones.empty()) Animations(scene, bones, model);
    std::map<const ufbx_material*, int> materials;
    std::map<std::pair<const ufbx_mesh*, uint32_t>, int> meshes;
    for (const auto* node : scene->nodes) {
        const auto* mesh = node->mesh;
        if (!mesh || !node->visible) continue;
        bool bound = mesh->skin_deformers.count && !bones.empty();
        for (const auto* n = node; n && !bound; n = n->parent) bound = bones.count(n) != 0;
        const bool points = bound || mesh->blend_deformers.count;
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
            if (bound) {
                // All parts of a character lie at its origin, and the bones move them.
                part.Position = part.Rotation = glm::vec3(0);
                part.Scale = glm::vec3(1);
                auto data = Triangles(mesh, source, true);
                data.Name = part.Name;
                Bind(mesh, node, bones, model, data, matrix);
                model.BindToRest(data);
                FModelData::Finish(data);
                part.Mesh = int(model.Meshes.size());
                model.Meshes.push_back(std::move(data));
                model.Parts.push_back(std::move(part));
                continue;
            }
            const auto key = std::make_pair(mesh, source.index);
            // A mesh that is used several times is stored once.
            if (const auto known = meshes.find(key); !own && known != meshes.end()) part.Mesh = known->second;
            else {
                auto data = Triangles(mesh, source, points);
                data.Name = part.Name;
                if (points) Bind(mesh, nullptr, bones, model, data, matrix);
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
    ufbx_free_scene(scene);
    return true;
}
