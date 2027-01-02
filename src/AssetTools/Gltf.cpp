// glTF 2.0: .glb with everything in one file, and .gltf with files beside it.
#include "AssetTools/ModelData.hpp"
#include "Core/Json.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <functional>
#include <map>
#include <set>

namespace {
constexpr uint32_t GlbMagic = 0x46546C67, JsonChunk = 0x4E4F534A, BinaryChunk = 0x004E4942;

std::vector<uint8_t> Base64(const std::string& text, size_t at) {
    std::vector<uint8_t> out;
    uint32_t bits = 0;
    int count = 0;
    for (; at < text.size(); ++at) {
        const char c = text[at];
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
        if (v < 0) continue;
        bits = bits << 6 | uint32_t(v);
        if ((count += 6) >= 8) out.push_back(uint8_t(bits >> (count -= 8)));
    }
    return out;
}
/** Names of files in a .gltf have the form of web addresses: %20 is a space. */
std::string Address(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] == '%' && i + 2 < text.size()) { out += char(std::strtol(text.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; } else out += text[i];
    return out;
}

struct FGltf {
    std::string path;
    FJson json;
    std::vector<std::vector<uint8_t>> buffers;
    FModelData& model;
    std::map<int, int> materials;
    std::map<std::pair<int, size_t>, int> meshes;

    int Index(const FJson& value) const { return int(value.AsNumber(-1)); }
    std::vector<uint8_t> Uri(const std::string& uri) const {
        if (!uri.rfind("data:", 0)) { const auto comma = uri.find(','); return comma == std::string::npos ? std::vector<uint8_t>() : Base64(uri, comma + 1); }
        return FindPicture(path, Address(uri));
    }
    /** Bytes of a view, or null. */
    const uint8_t* View(int index, size_t& size, size_t& stride) const {
        const auto& view = json["bufferViews"][size_t(index)];
        const auto buffer = size_t(view["buffer"].AsNumber()), offset = size_t(view["byteOffset"].AsNumber());
        size = size_t(view["byteLength"].AsNumber());
        stride = size_t(view["byteStride"].AsNumber());
        if (index < 0 || view.IsNull() || buffer >= buffers.size() || offset > buffers[buffer].size() || size > buffers[buffer].size() - offset) return nullptr;
        return buffers[buffer].data() + offset;
    }
    /** Numbers of an accessor as floats, count values for each element. False if it is damaged. */
    bool Read(int index, int count, std::vector<float>& out) const {
        const auto& accessor = json["accessors"][size_t(std::max(index, 0))];
        const int type = int(accessor["componentType"].AsNumber());
        const size_t width = type == 5120 || type == 5121 ? 1 : type == 5122 || type == 5123 ? 2 : 4, elements = size_t(accessor["count"].AsNumber()), offset = size_t(accessor["byteOffset"].AsNumber());
        const std::string kind = accessor["type"].AsString();
        const int have = kind == "SCALAR" ? 1 : kind == "VEC2" ? 2 : kind == "VEC3" ? 3 : kind == "VEC4" ? 4 : kind == "MAT4" ? 16 : 0;
        if (index < 0 || accessor.IsNull() || have < count || elements > 100000000 || !accessor["sparse"].IsNull()) return false;
        size_t size = 0, stride = 0;
        const auto* bytes = View(Index(accessor["bufferView"]), size, stride);
        if (!stride) stride = width * size_t(have);
        if (!bytes || (elements && (offset > size || (elements - 1) * stride + width * size_t(have) > size - offset))) return false;
        const bool normalized = accessor["normalized"].AsBool();
        out.resize(elements * size_t(count));
        for (size_t i = 0; i < elements; ++i) for (int c = 0; c < count; ++c) {
            const auto* p = bytes + offset + i * stride + size_t(c) * width;
            float v = 0;
            switch (type) {
                case 5120: v = float(int8_t(*p)); if (normalized) v = std::max(v / 127, -1.f); break;
                case 5121: v = float(*p); if (normalized) v /= 255; break;
                case 5122: { int16_t s; std::memcpy(&s, p, 2); v = float(s); if (normalized) v = std::max(v / 32767, -1.f); break; }
                case 5123: { uint16_t s; std::memcpy(&s, p, 2); v = float(s); if (normalized) v /= 65535; break; }
                case 5126: std::memcpy(&v, p, 4); break;
                default: return false;
            }
            out[i * size_t(count) + size_t(c)] = v;
        }
        return true;
    }
    bool Indices(int index, std::vector<uint32_t>& out) const {
        const auto& accessor = json["accessors"][size_t(std::max(index, 0))];
        const int type = int(accessor["componentType"].AsNumber());
        const size_t width = type == 5121 ? 1 : type == 5123 ? 2 : type == 5125 ? 4 : 0, elements = size_t(accessor["count"].AsNumber()), offset = size_t(accessor["byteOffset"].AsNumber());
        size_t size = 0, stride = 0;
        const auto* bytes = View(Index(accessor["bufferView"]), size, stride);
        if (index < 0 || !width || !bytes || offset > size || elements > (size - offset) / width) return false;
        out.assign(elements, 0);
        for (size_t i = 0; i < elements; ++i) std::memcpy(&out[i], bytes + offset + i * width, width);
        return true;
    }
    int Material(int index) {
        if (index < 0) return -1;
        auto [entry, fresh] = materials.try_emplace(index, 0);
        if (!fresh) return entry->second;
        const auto& m = json["materials"][size_t(index)];
        const auto& pbr = m["pbrMetallicRoughness"];
        FModelData::FMaterial out;
        out.Name = m["name"].AsString().empty() ? "Material" : m["name"].AsString();
        auto& v = out.Values;
        const auto& color = pbr["baseColorFactor"];
        for (int i = 0; i < 4 && color.Size() == 4; ++i) v.color[i] = float(color[size_t(i)].AsNumber(1));
        if (m["alphaMode"].AsString().empty() || m["alphaMode"].AsString() == "OPAQUE") v.color.w = 1;
        v.metallic = float(pbr["metallicFactor"].AsNumber(1));
        v.roughness = float(pbr["roughnessFactor"].AsNumber(1));
        const auto& glow = m["emissiveFactor"];
        for (size_t i = 0; i < glow.Size(); ++i) v.emission = std::max(v.emission, float(glow[i].AsNumber()));
        v.emission *= float(m["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"].AsNumber(1));
        const auto picture = [&](const FJson& texture) {
            if (texture.IsNull()) return -1;
            const auto& image = json["images"][size_t(json["textures"][size_t(texture["index"].AsNumber())]["source"].AsNumber(1e9))];
            const auto uri = image["uri"].AsString();
            std::vector<uint8_t> file;
            size_t size = 0, stride = 0;
            if (!uri.empty()) file = Uri(uri);
            else if (const auto* bytes = View(Index(image["bufferView"]), size, stride)) file.assign(bytes, bytes + size);
            const auto name = !image["name"].AsString().empty() ? image["name"].AsString() : uri.rfind("data:", 0) && !uri.empty() ? Address(uri) : out.Name;
            if (file.empty()) model.Warn("Picture not found: " + name);
            return AddPicture(model, name, std::move(file));
        };
        out.Picture = picture(pbr["baseColorTexture"]);
        // All pictures of a surface repeat in the same way here, so the first one decides.
        for (const auto* texture : {&pbr["baseColorTexture"], &m["normalTexture"], &pbr["metallicRoughnessTexture"], &m["emissiveTexture"]}) {
            if (texture->IsNull()) continue;
            const auto& transform = (*texture)["extensions"]["KHR_texture_transform"];
            if (transform["scale"].Size() == 2) v.tiling = {float(transform["scale"][size_t(0)].AsNumber(1)), float(transform["scale"][size_t(1)].AsNumber(1))};
            if (transform["offset"].Size() == 2) v.offset = {float(transform["offset"][size_t(0)].AsNumber()), float(transform["offset"][size_t(1)].AsNumber())};
            break;
        }
        if (const int p = picture(pbr["metallicRoughnessTexture"]); p >= 0) { out.SetMap(EMaterialMap::Roughness, p, 1); out.SetMap(EMaterialMap::Metallic, p, 2); }
        if (const int p = picture(m["normalTexture"]); p >= 0) { out.SetMap(EMaterialMap::Normal, p); v.normalStrength = float(m["normalTexture"]["scale"].AsNumber(1)); }
        if (const int p = picture(m["occlusionTexture"]); p >= 0) { out.SetMap(EMaterialMap::Occlusion, p); v.occlusionStrength = float(m["occlusionTexture"]["strength"].AsNumber(1)); }
        if (const int p = picture(m["emissiveTexture"]); p >= 0) out.SetMap(EMaterialMap::Emissive, p);
        // The strength and the color of the glow are two values here.
        if (glow.Size() == 3 && v.emission > 0) {
            glm::vec3 color;
            for (int i = 0; i < 3; ++i) color[i] = float(glow[size_t(i)].AsNumber());
            const float strength = v.emission / std::max({color.x, color.y, color.z, 1e-6f});
            color *= strength;
            // Without a picture the engine multiplies the glow with the color of the surface, and glTF does not.
            if (out.Maps[size_t(EMaterialMap::Emissive)] < 0) color /= glm::max(glm::vec3(v.color), glm::vec3(.01f));
            v.emission = std::max({color.x, color.y, color.z});
            v.glow = color / v.emission;
        }
        if (m["alphaMode"].AsString() == "MASK") { v.flags |= MaterialMasked; v.alphaCut = float(m["alphaCutoff"].AsNumber(.5)); }
        if (m["doubleSided"].AsBool()) v.flags |= MaterialTwoSided;
        const auto& coat = m["extensions"]["KHR_materials_clearcoat"];
        v.clearCoat = float(coat["clearcoatFactor"].AsNumber());
        v.clearCoatRoughness = float(coat["clearcoatRoughnessFactor"].AsNumber());
        if (coat.IsNull()) v.clearCoatRoughness = ObjectMaterial{}.clearCoatRoughness;
        const auto& specular = m["extensions"]["KHR_materials_specular"];
        if (!specular.IsNull()) v.specular = .5f * float(specular["specularFactor"].AsNumber(1));
        model.Materials.push_back(std::move(out));

        return entry->second = int(model.Materials.size()) - 1;
    }
    // ---- Bones ----
    std::map<int, int> bones;                       ///< Node to bone.
    std::map<int, int> parents;
    std::map<int, std::string> meshNodes;           ///< Mesh of a node, for the names of morph targets.
    glm::mat4 Local(const FJson& node) const {
        glm::mat4 own(1);
        if (const auto& m = node["matrix"]; m.Size() == 16) { for (int i = 0; i < 16; ++i) own[i / 4][i % 4] = float(m[size_t(i)].AsNumber()); return own; }
        const auto &t = node["translation"], &r = node["rotation"], &s = node["scale"];
        const auto part = [](const FJson& j, size_t i, double fallback) { return float(j[i].AsNumber(fallback)); };
        return glm::translate(own, {part(t, 0, 0), part(t, 1, 0), part(t, 2, 0)}) * glm::mat4_cast(glm::quat(part(r, 3, 1), part(r, 0, 0), part(r, 1, 0), part(r, 2, 0))) * glm::scale(glm::mat4(1), {part(s, 0, 1), part(s, 1, 1), part(s, 2, 1)});
    }
    void FindBones() {
        const auto& nodes = json["nodes"];
        for (size_t i = 0; i < nodes.Size(); ++i) for (const auto& child : nodes[i]["children"].Items()) if (const int c = Index(child.second); c >= 0 && size_t(c) != i) parents.try_emplace(c, int(i));
        std::set<int> wanted;
        const auto take = [&](int node) { for (int guard = 0; node >= 0 && guard < 256; ++guard) { if (!wanted.insert(node).second) break; const auto p = parents.find(node); node = p == parents.end() ? -1 : p->second; } };
        for (const auto& skin : json["skins"].Items()) for (const auto& joint : skin.second["joints"].Items()) take(Index(joint.second));
        // Without a skeleton the animated nodes themselves become bones, for example the wheels of a car.
        for (const auto& animation : json["animations"].Items()) for (const auto& channel : animation.second["channels"].Items()) if (channel.second["target"]["path"].AsString() != "weights") take(Index(channel.second["target"]["node"]));
        if (wanted.empty()) return;
        std::vector<int> open;
        for (const int n : wanted) if (!parents.count(n)) open.push_back(n);
        for (size_t at = 0; at < open.size() && at < 1024; ++at) {
            const int n = open[at];
            const auto& node = nodes[size_t(n)];
            auto name = node["name"].AsString().empty() ? "Bone " + std::to_string(n) : node["name"].AsString();
            const auto base = name;
            for (int k = 2; model.Skeleton.Find(name) >= 0; ++k) name = base + "_" + std::to_string(k);
            const auto p = parents.find(n);
            bones[n] = model.Skeleton.Add(name, p == parents.end() ? -1 : bones.count(p->second) ? bones[p->second] : -1, FBoneTransform::FromMatrix(Local(node)));
            for (const auto& child : node["children"].Items()) if (const int c = Index(child.second); wanted.count(c) && !bones.count(c) && std::find(open.begin(), open.end(), c) == open.end()) open.push_back(c);
        }
    }
    /** Bones and morph targets of a part. Vertices keep their number in the file. */
    void Bind(const FJson& node, int nodeIndex, const FJson& mesh, const FJson& primitive, FModelData::FMesh& out, const glm::mat4& world) {
        const size_t count = out.Vertices.size();
        const auto points = [&] { if (out.Source.empty()) for (size_t i = 0; i < count; ++i) out.Source.push_back(uint32_t(i)); };
        const auto& attributes = primitive["attributes"];
        if (const auto& targets = primitive["targets"]; targets.Size()) {
            for (size_t t = 0; t < targets.Size() && t < 256; ++t) {
                FModelData::FMorph morph;
                std::vector<float> p, n;
                const auto& name = mesh["extras"]["targetNames"][t].AsString();
                morph.Name = name.empty() ? "Morph " + std::to_string(t + 1) : name;
                if (!Read(Index(targets[t]["POSITION"]), 3, p)) p.assign(count * 3, 0);
                if (!Read(Index(targets[t]["NORMAL"]), 3, n)) n.assign(count * 3, 0);
                for (size_t i = 0; i < count && i * 3 + 2 < p.size() && i * 3 + 2 < n.size(); ++i) { morph.Position.push_back({p[i * 3], p[i * 3 + 1], p[i * 3 + 2]}); morph.Normal.push_back({n[i * 3], n[i * 3 + 1], n[i * 3 + 2]}); }
                out.Morphs.push_back(std::move(morph));
            }
            points();
        }
        if (model.Skeleton.Bones.empty()) return;
        const auto& skin = json["skins"][size_t(std::max(Index(node["skin"]), 0))];
        std::vector<float> joints, weights;
        if (Index(node["skin"]) >= 0 && Read(Index(attributes["JOINTS_0"]), 4, joints) && Read(Index(attributes["WEIGHTS_0"]), 4, weights) && joints.size() == count * 4 && weights.size() == count * 4) {
            std::vector<float> inverse, joints1, weights1;
            Read(Index(skin["inverseBindMatrices"]), 16, inverse);
            const bool eight = Read(Index(attributes["JOINTS_1"]), 4, joints1) && Read(Index(attributes["WEIGHTS_1"]), 4, weights1) && joints1.size() == count * 4 && weights1.size() == count * 4;
            for (size_t j = 0; j < skin["joints"].Size(); ++j) {
                const auto bone = bones.find(Index(skin["joints"][j]));
                FSkinData::FJoint joint;
                joint.Bone = bone == bones.end() || bone->second < 0 ? model.Skeleton.Bones[0].Name : model.Skeleton.Bones[size_t(bone->second)].Name;
                if (inverse.size() >= (j + 1) * 16) for (int k = 0; k < 16; ++k) joint.ToBone[k / 4][k % 4] = inverse[j * 16 + size_t(k)];
                out.Joints.push_back(std::move(joint));
            }
            for (size_t i = 0; i < count; ++i) {
                std::vector<std::pair<int, float>> list;
                for (size_t k = 0; k < 4; ++k) { list.emplace_back(int(joints[i * 4 + k]), weights[i * 4 + k]); if (eight) list.emplace_back(int(joints1[i * 4 + k]), weights1[i * 4 + k]); }
                out.Skin.push_back(FModelData::Weights(std::move(list)));
                for (auto& j : out.Skin.back().Joints) if (j >= out.Joints.size()) j = 0;
            }
        } else {
            // Something that hangs on a bone, for example a sword in a hand.
            int n = nodeIndex;
            while (n >= 0 && !bones.count(n)) { const auto p = parents.find(n); n = p == parents.end() ? -1 : p->second; }
            if (n < 0) return;
            FPose rest;
            model.Skeleton.ToObject(model.Skeleton.RestPose(), rest);
            const int bone = bones[n];
            out.Joints.push_back({model.Skeleton.Bones[size_t(bone)].Name, glm::inverse(rest[size_t(bone)].Matrix()) * world});
            out.Skin.assign(count, FSkinVertex{{}, {65535, 0, 0, 0}});
        }
        points();
    }
    void Animations() {
        const auto& list = json["animations"];
        std::set<std::string> names;
        for (size_t a = 0; a < list.Size(); ++a) {
            FAnimationClip clip;
            clip.Name = list[a]["name"].AsString().empty() ? "Animation" : list[a]["name"].AsString();
            const auto base = clip.Name;
            for (int k = 2; !names.insert(clip.Name).second; ++k) clip.Name = base + "_" + std::to_string(k);
            float begin = 1e30f, end = 0;
            const auto& samplers = list[a]["samplers"];
            for (const auto& c : list[a]["channels"].Items()) if (std::vector<float> times; Read(Index(samplers[size_t(std::max(Index(c.second["sampler"]), 0))]["input"]), 1, times) && !times.empty()) { begin = std::min(begin, times.front()); end = std::max(end, times.back()); }
            if (end <= begin) continue;
            clip.Length = end - begin;
            for (const auto& c : list[a]["channels"].Items()) {
                const auto& channel = c.second;
                const auto& sampler = samplers[size_t(std::max(Index(channel["sampler"]), 0))];
                const auto& path = channel["target"]["path"].AsString();
                const int node = Index(channel["target"]["node"]);
                const auto mode = sampler["interpolation"].AsString();
                std::vector<float> times, values;
                if (!Read(Index(sampler["input"]), 1, times) || times.empty()) continue;
                for (auto& t : times) t -= begin;
                const bool cubic = mode == "CUBICSPLINE", step = mode == "STEP";
                // Curves with tangents become short lines, which are reduced afterwards.
                const auto sample = [&](int parts, bool turn, const std::function<void(float, const float*)>& set) {
                    const size_t n = times.size(), stride = size_t(parts) * (cubic ? 3 : 1), first = cubic ? size_t(parts) : 0;
                    if (values.size() < n * stride) return;
                    const auto key = [&](size_t i) { return &values[i * stride + first]; };
                    std::vector<float> now(static_cast<size_t>(parts));
                    for (size_t i = 0; i < n; ++i) {
                        set(times[i], key(i));
                        if (i + 1 >= n) break;
                        const float length = times[i + 1] - times[i];
                        // The next value begins a moment later than the last one ends.
                        if (step) { if (length > .0005f) set(times[i + 1] - .0004f, key(i)); continue; }
                        const int steps = cubic || turn ? std::clamp(int(std::ceil(length * 30)), 1, 600) : 1;
                        if (!cubic && steps > 1) {
                            // Rotations of glTF follow the arc. Few keys far apart need places in between.
                            for (int k = 1; k < steps; ++k) { const auto *x = key(i), *y = key(i + 1); const auto q = glm::slerp(glm::quat(x[3], x[0], x[1], x[2]), glm::quat(y[3], y[0], y[1], y[2]), float(k) / float(steps)); const float v[]{q.x, q.y, q.z, q.w}; set(times[i] + length * float(k) / float(steps), v); }
                            continue;
                        }
                        for (int k = 1; k < steps; ++k) {
                            const float t = float(k) / float(steps), t2 = t * t, t3 = t2 * t;
                            for (int p = 0; p < parts; ++p) now[size_t(p)] = (2 * t3 - 3 * t2 + 1) * key(i)[p] + (t3 - 2 * t2 + t) * length * values[i * stride + size_t(parts) * 2 + size_t(p)] + (3 * t2 - 2 * t3) * key(i + 1)[p] + (t3 - t2) * length * values[(i + 1) * stride + size_t(p)];
                            set(times[i] + length * t, now.data());
                        }
                    }
                };
                if (path == "weights") {
                    const auto& mesh = json["meshes"][size_t(std::max(Index(json["nodes"][size_t(std::max(node, 0))]["mesh"]), 0))];
                    const size_t targets = mesh["primitives"][size_t(0)]["targets"].Size();
                    if (!targets || !Read(Index(sampler["output"]), 1, values)) continue;
                    std::vector<FAnimationCurve> curves(targets);
                    for (size_t t = 0; t < targets; ++t) { const auto& name = mesh["extras"]["targetNames"][t].AsString(); curves[t].Name = "Morph." + (name.empty() ? "Morph " + std::to_string(t + 1) : name); curves[t].Mode = EKeyMode::Linear; }
                    sample(int(targets), false, [&](float time, const float* v) { for (size_t t = 0; t < targets; ++t) { curves[t].Keys.Times.push_back(time); curves[t].Keys.Values.push_back(v[t]); } });
                    for (auto& curve : curves) if (!clip.Curve(curve.Name)) clip.Curves.push_back(std::move(curve));
                    continue;
                }
                const auto bone = bones.find(node);
                if (bone == bones.end() || bone->second < 0) continue;
                auto* track = clip.Track(model.Skeleton.Bones[size_t(bone->second)].Name, true);
                const bool turn = path == "rotation";
                if (!Read(Index(sampler["output"]), turn ? 4 : 3, values)) continue;
                if (turn) sample(4, true, [&](float time, const float* v) { const glm::quat q(v[3], v[0], v[1], v[2]); track->Rotation.Times.push_back(time); track->Rotation.Values.push_back(glm::length(q) > 1e-6f ? glm::normalize(q) : glm::quat(1, 0, 0, 0)); });
                else { auto& keys = path == "scale" ? track->Scale : track->Position; sample(3, false, [&](float time, const float* v) { keys.Times.push_back(time); keys.Values.push_back({v[0], v[1], v[2]}); }); }
            }
            if (clip.NumKeys()) model.Animations.push_back(std::move(clip));
        }
    }
    bool Primitive(const FJson& primitive, FModelData::FMesh& mesh, const std::function<void(FModelData::FMesh&)>& bind) {
        const auto& attributes = primitive["attributes"];
        std::vector<float> positions, normals, uvs;
        if (!Read(Index(attributes["POSITION"]), 3, positions)) return false;
        const size_t count = positions.size() / 3;
        Read(Index(attributes["NORMAL"]), 3, normals);
        Read(Index(attributes["TEXCOORD_0"]), 2, uvs);
        mesh.Vertices.resize(count);
        for (size_t i = 0; i < count; ++i) {
            auto& v = mesh.Vertices[i];
            v.Position = {positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
            if (normals.size() == positions.size()) v.Normal = {normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]};
            if (uvs.size() == count * 2) v.UV = {uvs[i * 2], uvs[i * 2 + 1]};
        }
        std::vector<uint32_t> order;
        if (primitive["indices"].IsNull()) { order.resize(count); for (size_t i = 0; i < count; ++i) order[i] = uint32_t(i); }
        else if (!Indices(Index(primitive["indices"]), order)) return false;
        const int mode = int(primitive["mode"].AsNumber(4));
        if (mode == 4) mesh.Indices = std::move(order);
        else if (mode == 5 || mode == 6) for (size_t i = 2; i < order.size(); ++i) {
            // Strips and fans share vertices between neighbouring triangles.
            const uint32_t a = mode == 6 ? order[0] : order[i - 2 + (i & 1)], b = mode == 6 ? order[i - 1] : order[i - 1 - (i & 1)];
            mesh.Indices.insert(mesh.Indices.end(), {a, b, order[i]});
        }
        bind(mesh);
        FModelData::Finish(mesh);
        return true;
    }
    bool Node(int index, const glm::mat4& parent, int depth, std::string& error) {
        const auto& node = json["nodes"][size_t(std::max(index, 0))];
        if (index < 0 || node.IsNull() || depth > 256) return true;
        const auto world = parent * Local(node);
        if (const int m = Index(node["mesh"]); m >= 0) {
            const auto& mesh = json["meshes"][size_t(m)];
            const auto name = !node["name"].AsString().empty() ? node["name"].AsString() : !mesh["name"].AsString().empty() ? mesh["name"].AsString() : std::string("Mesh");
            const auto& primitives = mesh["primitives"];
            for (size_t p = 0; p < primitives.Size(); ++p) {
                if (primitives[p]["mode"].AsNumber(4) < 4) continue;
                FModelData::FPart part;
                part.Material = Material(Index(primitives[p]["material"]));
                part.Name = primitives.Size() > 1 && part.Material >= 0 ? name + "_" + model.Materials[size_t(part.Material)].Name : name;
                bool baked = !FModelData::Place(part, world);
                const auto key = std::make_pair(m, p);
                bool bound = !node["skin"].IsNull() && !model.Skeleton.Bones.empty();
                for (int n = index, guard = 0; n >= 0 && !bound && guard < 256; ++guard) { bound = bones.count(n) != 0; const auto above = parents.find(n); n = above == parents.end() ? -1 : above->second; }
                if (bound) {
                    // All parts of a character lie at its origin, and the bones move them.
                    part.Position = part.Rotation = glm::vec3(0);
                    part.Scale = glm::vec3(1);
                    FModelData::FMesh data;
                    if (!Primitive(primitives[p], data, [&](FModelData::FMesh& out) { Bind(node, index, mesh, primitives[p], out, world); })) { error = "The mesh " + name + " is damaged or uses a compression that is not supported"; return false; }
                    data.Name = part.Name;
                    model.BindToRest(data);
                    part.Mesh = int(model.Meshes.size());
                    model.Meshes.push_back(std::move(data));
                    model.Parts.push_back(std::move(part));
                    continue;
                }
                if (const auto known = meshes.find(key); !baked && known != meshes.end()) part.Mesh = known->second;
                else {
                    FModelData::FMesh data;
                    if (!Primitive(primitives[p], data, [&](FModelData::FMesh& out) { Bind(node, index, mesh, primitives[p], out, world); })) { error = "The mesh " + name + " is damaged or uses a compression that is not supported"; return false; }
                    data.Name = part.Name;
                    if (baked) { auto linear = world; linear[3] = {0, 0, 0, 1}; FModelData::Bake(data, linear); }
                    part.Mesh = int(model.Meshes.size());
                    model.Meshes.push_back(std::move(data));
                    if (!baked) meshes[key] = part.Mesh;
                }
                model.Parts.push_back(std::move(part));
            }
        }
        for (const auto& child : node["children"].Items()) if (!Node(Index(child.second), world, depth + 1, error)) return false;
        return true;
    }
};
}

bool ReadGltf(const std::string& path, FModelData& model, std::string& error) {
    const auto bytes = ReadBytes(path);
    FGltf file{path, {}, {}, model, {}, {}};
    std::string text(bytes.begin(), bytes.end());
    std::vector<uint8_t> binary;
    uint32_t header[3]{};
    if (bytes.size() >= 12) std::memcpy(header, bytes.data(), 12);
    if (header[0] == GlbMagic) {
        text.clear();
        for (size_t at = 12; at + 8 <= bytes.size();) {
            uint32_t chunk[2];
            std::memcpy(chunk, &bytes[at], 8);
            at += 8;
            if (chunk[0] > bytes.size() - at) break;
            if (chunk[1] == JsonChunk) text.assign(bytes.begin() + ptrdiff_t(at), bytes.begin() + ptrdiff_t(at + chunk[0]));
            else if (chunk[1] == BinaryChunk && binary.empty()) binary.assign(bytes.begin() + ptrdiff_t(at), bytes.begin() + ptrdiff_t(at + chunk[0]));
            at += chunk[0];
        }
    }
    if (!FJson::Parse(text, file.json, &error)) { error = "This is no glTF file: " + error; return false; }
    const auto version = file.json["asset"]["version"].AsString();
    if (version.empty() || version[0] != '2') { error = "Only glTF 2 is supported"; return false; }
    for (const auto& extension : file.json["extensionsRequired"].Items()) {
        const auto& name = extension.second.AsString();
        if (name != "KHR_texture_transform" && name != "KHR_materials_emissive_strength" && name != "KHR_mesh_quantization" && name.rfind("KHR_materials_", 0)) { error = "The file needs " + name + ", which is not supported. Export it again without compression"; return false; }
    }
    const auto& buffers = file.json["buffers"];
    for (size_t i = 0; i < buffers.Size(); ++i) {
        const auto& uri = buffers[i]["uri"].AsString();
        file.buffers.push_back(uri.empty() ? std::move(binary) : file.Uri(uri));
        if (file.buffers.back().size() < size_t(buffers[i]["byteLength"].AsNumber())) { error = uri.empty() ? "The file is cut off" : "The file " + uri.substr(0, 60) + " is missing"; return false; }
    }
    file.FindBones();
    file.Animations();
    const auto& scenes = file.json["scenes"];
    if (scenes.Size()) { for (const auto& root : scenes[size_t(file.json["scene"].AsNumber(0))]["nodes"].Items()) if (!file.Node(file.Index(root.second), glm::mat4(1), 0, error)) return false; }
    else for (size_t i = 0; i < file.json["nodes"].Size(); ++i) if (!file.Node(int(i), glm::mat4(1), 0, error)) return false;
    return true;
}

bool WriteGlb(const std::string& path, const FModelData& model) {
    auto json = FJson::Object();
    BPP::FByteWriter binary;
    auto views = FJson::Array(), accessors = FJson::Array(), meshes = FJson::Array(), nodes = FJson::Array(), roots = FJson::Array(), materials = FJson::Array(), textures = FJson::Array(), images = FJson::Array();
    const auto list = [](std::initializer_list<float> values) { auto a = FJson::Array(); for (const float v : values) a.Add(double(v)); return a; };
    const auto view = [&](const void* data, size_t size, int target) {
        while (binary.Bytes.size() % 4) binary.Put(uint8_t(0));
        auto v = FJson::Object();
        v.Set("buffer", 0); v.Set("byteOffset", double(binary.Bytes.size())); v.Set("byteLength", double(size));
        if (target) v.Set("target", target);
        binary.Raw(data, size);
        views.Add(std::move(v));
        return int(views.Size()) - 1;
    };
    const auto accessor = [&](int from, size_t count, int type, const char* kind) {
        auto a = FJson::Object();
        a.Set("bufferView", from); a.Set("componentType", type); a.Set("count", double(count)); a.Set("type", kind);
        return a;
    };
    for (size_t i = 0; i < model.Pictures.size(); ++i) {
        auto image = FJson::Object(), texture = FJson::Object();
        const auto& file = model.Pictures[i].File;
        image.Set("name", model.Pictures[i].Name);
        image.Set("mimeType", std::string(PictureExtension(file)) == ".jpg" ? "image/jpeg" : "image/png");
        image.Set("bufferView", view(file.data(), file.size(), 0));
        texture.Set("source", int(i));
        images.Add(std::move(image));
        textures.Add(std::move(texture));
    }
    for (const auto& m : model.Materials) {
        const auto& v = m.Values;
        auto out = FJson::Object(), pbr = FJson::Object();
        pbr.Set("baseColorFactor", list({v.color.x, v.color.y, v.color.z, v.color.w}));
        pbr.Set("metallicFactor", double(v.metallic));
        pbr.Set("roughnessFactor", double(v.roughness));
        if (m.Picture >= 0) {
            auto texture = FJson::Object();
            texture.Set("index", m.Picture);
            if (v.tiling != glm::vec2(1) || v.offset != glm::vec2(0)) {
                auto transform = FJson::Object(), extensions = FJson::Object();
                transform.Set("scale", list({v.tiling.x, v.tiling.y}));
                transform.Set("offset", list({v.offset.x, v.offset.y}));
                extensions.Set("KHR_texture_transform", std::move(transform));
                texture.Set("extensions", std::move(extensions));
            }
            pbr.Set("baseColorTexture", std::move(texture));
        }
        // glTF has one picture for both: green is roughness and blue is metal. Others cannot be written.
        const int rough = m.Maps[size_t(EMaterialMap::Roughness)], metal = m.Maps[size_t(EMaterialMap::Metallic)];
        if (rough >= 0 && m.Channels[size_t(EMaterialMap::Roughness)] == 1 && (metal < 0 || (metal == rough && m.Channels[size_t(EMaterialMap::Metallic)] == 2))) {
            auto texture = FJson::Object();
            texture.Set("index", rough);
            pbr.Set("metallicRoughnessTexture", std::move(texture));
        }
        out.Set("name", m.Name);
        out.Set("pbrMetallicRoughness", std::move(pbr));
        if (v.flags & MaterialMasked) { out.Set("alphaMode", "MASK"); out.Set("alphaCutoff", double(v.alphaCut)); }
        else if (v.color.w < .999f) out.Set("alphaMode", "BLEND");
        if (v.flags & MaterialTwoSided) out.Set("doubleSided", true);
        const auto map = [&](FJson& target, const char* name, EMaterialMap kind, const char* factor, float value) {
            if (m.Maps[size_t(kind)] < 0) return;
            auto texture = FJson::Object();
            texture.Set("index", m.Maps[size_t(kind)]);
            if (factor && value != 1) texture.Set(factor, double(value));
            target.Set(name, std::move(texture));
        };
        map(out, "normalTexture", EMaterialMap::Normal, "scale", v.normalStrength);
        map(out, "occlusionTexture", EMaterialMap::Occlusion, "strength", v.occlusionStrength);
        map(out, "emissiveTexture", EMaterialMap::Emissive, nullptr, 1);
        auto extensions = FJson::Object();
        if (v.emission > 0) {
            const auto glow = v.glow * v.emission * (m.Maps[size_t(EMaterialMap::Emissive)] < 0 ? glm::vec3(v.color) : glm::vec3(1));
            const float strength = std::max({1.f, glow.x, glow.y, glow.z});
            out.Set("emissiveFactor", list({glow.x / strength, glow.y / strength, glow.z / strength}));
            auto value = FJson::Object();
            value.Set("emissiveStrength", double(strength));
            if (strength > 1) extensions.Set("KHR_materials_emissive_strength", std::move(value));
        }
        if (v.clearCoat > 0) { auto coat = FJson::Object(); coat.Set("clearcoatFactor", double(v.clearCoat)); coat.Set("clearcoatRoughnessFactor", double(v.clearCoatRoughness)); extensions.Set("KHR_materials_clearcoat", std::move(coat)); }
        if (v.specular < .5f) { auto specular = FJson::Object(); specular.Set("specularFactor", double(v.specular * 2)); extensions.Set("KHR_materials_specular", std::move(specular)); }
        if (extensions.Size()) out.Set("extensions", std::move(extensions));
        materials.Add(std::move(out));
    }
    // One mesh of the file contains its material, so the same triangles with another one are a new mesh.
    std::map<int, FJson> shared;
    std::map<std::pair<int, int>, int> written;
    std::map<int, int> skins;
    auto skinList = FJson::Array();
    const bool bones = !model.Skeleton.Bones.empty();
    for (const auto& part : model.Parts) {
        const auto& mesh = model.Meshes[size_t(part.Mesh)];
        const auto key = std::make_pair(part.Mesh, part.Material);
        if (!written.count(key)) {
            if (!shared.count(part.Mesh)) {
                std::vector<glm::vec3> positions, normals;
                std::vector<glm::vec2> uvs;
                glm::vec3 low(mesh.Vertices[0].Position), high = low;
                for (const auto& v : mesh.Vertices) { positions.push_back(v.Position); normals.push_back(v.Normal); uvs.push_back(v.UV); low = glm::min(low, v.Position); high = glm::max(high, v.Position); }
                auto primitive = FJson::Object(), attributes = FJson::Object();
                auto place = accessor(view(positions.data(), positions.size() * 12, 34962), positions.size(), 5126, "VEC3");
                place.Set("min", list({low.x, low.y, low.z}));
                place.Set("max", list({high.x, high.y, high.z}));
                const int first = int(accessors.Size());
                accessors.Add(std::move(place));
                accessors.Add(accessor(view(normals.data(), normals.size() * 12, 34962), normals.size(), 5126, "VEC3"));
                accessors.Add(accessor(view(uvs.data(), uvs.size() * 8, 34962), uvs.size(), 5126, "VEC2"));
                accessors.Add(accessor(view(mesh.Indices.data(), mesh.Indices.size() * 4, 34963), mesh.Indices.size(), 5125, "SCALAR"));
                attributes.Set("POSITION", first); attributes.Set("NORMAL", first + 1); attributes.Set("TEXCOORD_0", first + 2);
                const bool points = mesh.Source.size() == mesh.Vertices.size();
                if (points && !mesh.Skin.empty()) {
                    std::vector<uint16_t> joints, weights;
                    for (const auto s : mesh.Source) { const auto v = s < mesh.Skin.size() ? mesh.Skin[s] : FSkinVertex{{}, {65535, 0, 0, 0}}; for (size_t k = 0; k < 4; ++k) { joints.push_back(v.Weights[k] ? v.Joints[k] : uint16_t(0)); weights.push_back(v.Weights[k]); } }
                    attributes.Set("JOINTS_0", int(accessors.Size()));
                    accessors.Add(accessor(view(joints.data(), joints.size() * 2, 34962), mesh.Source.size(), 5123, "VEC4"));
                    attributes.Set("WEIGHTS_0", int(accessors.Size()));
                    auto w = accessor(view(weights.data(), weights.size() * 2, 34962), mesh.Source.size(), 5123, "VEC4");
                    w.Set("normalized", true);
                    accessors.Add(std::move(w));
                }
                if (points && !mesh.Morphs.empty()) {
                    auto targets = FJson::Array();
                    for (const auto& m : mesh.Morphs) {
                        std::vector<glm::vec3> p, n;
                        glm::vec3 least(1e30f), most(-1e30f);
                        for (const auto s : mesh.Source) { p.push_back(s < m.Position.size() ? m.Position[s] : glm::vec3(0)); n.push_back(s < m.Normal.size() ? m.Normal[s] : glm::vec3(0)); least = glm::min(least, p.back()); most = glm::max(most, p.back()); }
                        auto target = FJson::Object();
                        auto change = accessor(view(p.data(), p.size() * 12, 34962), p.size(), 5126, "VEC3");
                        change.Set("min", list({least.x, least.y, least.z}));
                        change.Set("max", list({most.x, most.y, most.z}));
                        target.Set("POSITION", int(accessors.Size()));
                        accessors.Add(std::move(change));
                        target.Set("NORMAL", int(accessors.Size()));
                        accessors.Add(accessor(view(n.data(), n.size() * 12, 34962), n.size(), 5126, "VEC3"));
                        targets.Add(std::move(target));
                    }
                    primitive.Set("targets", std::move(targets));
                }
                primitive.Set("attributes", std::move(attributes));
                primitive.Set("indices", first + 3);
                shared[part.Mesh] = std::move(primitive);
            }
            auto primitive = shared[part.Mesh];
            if (part.Material >= 0) primitive.Set("material", part.Material);
            auto primitives = FJson::Array(), out = FJson::Object();
            primitives.Add(std::move(primitive));
            out.Set("name", mesh.Name);
            out.Set("primitives", std::move(primitives));
            if (!mesh.Morphs.empty()) { auto names = FJson::Array(), extras = FJson::Object(); for (const auto& m : mesh.Morphs) names.Add(m.Name); extras.Set("targetNames", std::move(names)); out.Set("extras", std::move(extras)); }
            written[key] = int(meshes.Size());
            meshes.Add(std::move(out));
        }
        const auto q = glm::quat(glm::radians(part.Rotation));
        auto node = FJson::Object();
        node.Set("name", part.Name);
        node.Set("mesh", written[key]);
        if (const auto& mesh = model.Meshes[size_t(part.Mesh)]; bones && !mesh.Skin.empty()) {
            auto [entry, fresh] = skins.try_emplace(part.Mesh, int(skinList.Size()));
            if (fresh) {
                auto skin = FJson::Object(), joints = FJson::Array();
                std::vector<glm::mat4> inverse;
                for (const auto& j : mesh.Joints) { joints.Add(int(model.Parts.size()) + std::max(0, model.Skeleton.Find(j.Bone))); inverse.push_back(j.ToBone); }
                skin.Set("inverseBindMatrices", int(accessors.Size()));
                accessors.Add(accessor(view(inverse.data(), inverse.size() * 64, 0), inverse.size(), 5126, "MAT4"));
                skin.Set("joints", std::move(joints));
                skinList.Add(std::move(skin));
            }
            node.Set("skin", entry->second);
        }
        node.Set("translation", list({part.Position.x, part.Position.y, part.Position.z}));
        node.Set("rotation", list({q.x, q.y, q.z, q.w}));
        node.Set("scale", list({part.Scale.x, part.Scale.y, part.Scale.z}));
        roots.Add(int(nodes.Size()));
        nodes.Add(std::move(node));
    }
    // ---- Bones and their movement ----
    for (size_t b = 0; b < model.Skeleton.Bones.size(); ++b) {
        const auto& bone = model.Skeleton.Bones[b];
        auto node = FJson::Object(), children = FJson::Array();
        node.Set("name", bone.Name);
        const auto& r = bone.Rest;
        node.Set("translation", list({r.Position.x, r.Position.y, r.Position.z}));
        node.Set("rotation", list({r.Rotation.x, r.Rotation.y, r.Rotation.z, r.Rotation.w}));
        node.Set("scale", list({r.Scale.x, r.Scale.y, r.Scale.z}));
        for (size_t c = b + 1; c < model.Skeleton.Bones.size(); ++c) if (model.Skeleton.Bones[c].Parent == int(b)) children.Add(int(model.Parts.size() + c));
        if (children.Size()) node.Set("children", std::move(children));
        if (bone.Parent < 0) roots.Add(int(nodes.Size()));
        nodes.Add(std::move(node));
    }
    auto animations = FJson::Array();
    for (const auto& clip : model.Animations) {
        auto out = FJson::Object(), channels = FJson::Array(), samplers = FJson::Array();
        out.Set("name", clip.Name);
        const auto channel = [&](int node, const char* path, std::vector<float> times, const std::vector<float>& values, const char* kind, size_t parts, bool step) {
            if (times.empty() || node < 0) return;
            auto sampler = FJson::Object(), c = FJson::Object(), target = FJson::Object();
            auto input = accessor(view(times.data(), times.size() * 4, 0), times.size(), 5126, "SCALAR");
            input.Set("min", list({times.front()}));
            input.Set("max", list({times.back()}));
            sampler.Set("input", int(accessors.Size()));
            accessors.Add(std::move(input));
            sampler.Set("output", int(accessors.Size()));
            accessors.Add(accessor(view(values.data(), values.size() * 4, 0), values.size() / parts, 5126, kind));
            sampler.Set("interpolation", step ? "STEP" : "LINEAR");
            target.Set("node", node);
            target.Set("path", path);
            c.Set("sampler", int(samplers.Size()));
            c.Set("target", std::move(target));
            samplers.Add(std::move(sampler));
            channels.Add(std::move(c));
        };
        for (const auto& t : clip.Tracks) {
            const int bone = model.Skeleton.Find(t.Bone), node = bone < 0 ? -1 : int(model.Parts.size()) + bone;
            const auto rest = bone < 0 ? FBoneTransform{} : model.Skeleton.Bones[size_t(bone)].Rest;
            // Soft curves are written as many short lines, because glTF describes them in another way.
            const auto times = [&](const std::vector<float>& keys) { if (t.Mode != EKeyMode::Smooth || keys.size() < 3) return keys; std::vector<float> all; for (float at = keys.front(); at < keys.back(); at += 1 / 30.f) all.push_back(at); all.push_back(keys.back()); return all; };
            std::vector<float> p, r, s;
            for (const float at : times(t.Position.Times)) { const auto v = clip.SampleBone(t, at, rest).Position; p.insert(p.end(), {v.x, v.y, v.z}); }
            for (const float at : times(t.Rotation.Times)) { const auto v = clip.SampleBone(t, at, rest).Rotation; r.insert(r.end(), {v.x, v.y, v.z, v.w}); }
            for (const float at : times(t.Scale.Times)) { const auto v = clip.SampleBone(t, at, rest).Scale; s.insert(s.end(), {v.x, v.y, v.z}); }
            channel(node, "translation", times(t.Position.Times), p, "VEC3", 3, t.Mode == EKeyMode::Step);
            channel(node, "rotation", times(t.Rotation.Times), r, "VEC4", 4, t.Mode == EKeyMode::Step);
            channel(node, "scale", times(t.Scale.Times), s, "VEC3", 3, t.Mode == EKeyMode::Step);
        }
        // All morph targets of a mesh are one channel.
        for (size_t part = 0; part < model.Parts.size(); ++part) {
            const auto& morphs = model.Meshes[size_t(model.Parts[part].Mesh)].Morphs;
            if (std::none_of(morphs.begin(), morphs.end(), [&](const auto& m) { return const_cast<FAnimationClip&>(clip).Curve("Morph." + m.Name) != nullptr; })) continue;
            std::vector<float> times, values;
            for (float at = 0; at < clip.Length; at += 1 / 30.f) times.push_back(at);
            times.push_back(clip.Length);
            for (const float at : times) for (const auto& m : morphs) values.push_back(clip.SampleCurve("Morph." + m.Name, at));
            channel(int(part), "weights", times, values, "SCALAR", 1, false);
        }
        if (!channels.Size()) continue;
        out.Set("channels", std::move(channels));
        out.Set("samplers", std::move(samplers));
        animations.Add(std::move(out));
    }
    while (binary.Bytes.size() % 4) binary.Put(uint8_t(0));
    auto asset = FJson::Object(), scene = FJson::Object(), scenes = FJson::Array(), buffer = FJson::Object(), buffers = FJson::Array(), used = FJson::Array();
    asset.Set("version", "2.0");
    asset.Set("generator", "BPP Engine");
    scene.Set("nodes", std::move(roots));
    scenes.Add(std::move(scene));
    buffer.Set("byteLength", double(binary.Bytes.size()));
    buffers.Add(std::move(buffer));
    used.Add("KHR_texture_transform");
    used.Add("KHR_materials_emissive_strength");
    json.Set("asset", std::move(asset));
    json.Set("extensionsUsed", std::move(used));
    json.Set("scene", 0);
    json.Set("scenes", std::move(scenes));
    json.Set("nodes", std::move(nodes));
    json.Set("meshes", std::move(meshes));
    json.Set("accessors", std::move(accessors));
    json.Set("bufferViews", std::move(views));
    json.Set("buffers", std::move(buffers));
    // Empty lists are not allowed.
    if (materials.Size()) json.Set("materials", std::move(materials));
    if (skinList.Size()) json.Set("skins", std::move(skinList));
    if (animations.Size()) json.Set("animations", std::move(animations));
    if (textures.Size()) { json.Set("textures", std::move(textures)); json.Set("images", std::move(images)); }
    auto text = json.ToString(0);
    while (text.size() % 4) text += ' ';
    BPP::FByteWriter out;
    for (const uint32_t v : {GlbMagic, 2u, uint32_t(12 + 8 + text.size() + 8 + binary.Bytes.size()), uint32_t(text.size()), JsonChunk}) out.Put(v);
    out.Raw(text.data(), text.size());
    out.Put(uint32_t(binary.Bytes.size()));
    out.Put(BinaryChunk);
    out.Raw(binary.Bytes.data(), binary.Bytes.size());
    return WriteBytes(path, out.Bytes);
}
