// glTF 2.0: .glb with everything in one file, and .gltf with files beside it.
#include "AssetTools/ModelData.hpp"
#include "Core/Json.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <functional>
#include <map>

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
        const int have = kind == "SCALAR" ? 1 : kind == "VEC2" ? 2 : kind == "VEC3" ? 3 : kind == "VEC4" ? 4 : 0;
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
        const auto& texture = pbr["baseColorTexture"];
        if (!texture.IsNull()) {
            const auto& image = json["images"][size_t(json["textures"][size_t(texture["index"].AsNumber())]["source"].AsNumber(1e9))];
            const auto uri = image["uri"].AsString();
            std::vector<uint8_t> file;
            size_t size = 0, stride = 0;
            if (!uri.empty()) file = Uri(uri);
            else if (const auto* bytes = View(Index(image["bufferView"]), size, stride)) file.assign(bytes, bytes + size);
            const auto name = !image["name"].AsString().empty() ? image["name"].AsString() : uri.rfind("data:", 0) && !uri.empty() ? Address(uri) : out.Name;
            if (file.empty()) model.Warn("Picture not found: " + name);
            out.Picture = AddPicture(model, name, std::move(file));
            const auto& transform = texture["extensions"]["KHR_texture_transform"];
            if (transform["scale"].Size() == 2) v.tiling = {float(transform["scale"][size_t(0)].AsNumber(1)), float(transform["scale"][size_t(1)].AsNumber(1))};
            if (transform["offset"].Size() == 2) v.offset = {float(transform["offset"][size_t(0)].AsNumber()), float(transform["offset"][size_t(1)].AsNumber())};
        }
        // A metallic picture has no place in the engine. Its factor alone would turn everything into metal.
        if (!pbr["metallicRoughnessTexture"].IsNull()) { v.metallic = 0; v.roughness = std::max(v.roughness * .6f, .3f); model.Warn("Pictures for roughness, metal and normals are not imported"); }
        if (!m["normalTexture"].IsNull()) model.Warn("Pictures for roughness, metal and normals are not imported");
        model.Materials.push_back(std::move(out));
        return entry->second = int(model.Materials.size()) - 1;
    }
    bool Primitive(const FJson& primitive, FModelData::FMesh& mesh) {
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
        FModelData::Finish(mesh);
        return true;
    }
    bool Node(int index, const glm::mat4& parent, int depth, std::string& error) {
        const auto& node = json["nodes"][size_t(std::max(index, 0))];
        if (index < 0 || node.IsNull() || depth > 256) return true;
        glm::mat4 own(1);
        if (const auto& m = node["matrix"]; m.Size() == 16) for (int i = 0; i < 16; ++i) own[i / 4][i % 4] = float(m[size_t(i)].AsNumber());
        else {
            const auto &t = node["translation"], &r = node["rotation"], &s = node["scale"];
            const auto part = [](const FJson& j, size_t i, double fallback) { return float(j[i].AsNumber(fallback)); };
            own = glm::translate(own, {part(t, 0, 0), part(t, 1, 0), part(t, 2, 0)}) * glm::mat4_cast(glm::quat(part(r, 3, 1), part(r, 0, 0), part(r, 1, 0), part(r, 2, 0))) * glm::scale(glm::mat4(1), {part(s, 0, 1), part(s, 1, 1), part(s, 2, 1)});
        }
        const auto world = parent * own;
        if (const int m = Index(node["mesh"]); m >= 0) {
            const auto& mesh = json["meshes"][size_t(m)];
            const auto name = !node["name"].AsString().empty() ? node["name"].AsString() : !mesh["name"].AsString().empty() ? mesh["name"].AsString() : std::string("Mesh");
            if (!node["skin"].IsNull()) model.Warn("Skeletons and animations are not imported");
            const auto& primitives = mesh["primitives"];
            for (size_t p = 0; p < primitives.Size(); ++p) {
                if (primitives[p]["mode"].AsNumber(4) < 4) continue;
                FModelData::FPart part;
                part.Material = Material(Index(primitives[p]["material"]));
                part.Name = primitives.Size() > 1 && part.Material >= 0 ? name + "_" + model.Materials[size_t(part.Material)].Name : name;
                const bool baked = !FModelData::Place(part, world);
                const auto key = std::make_pair(m, p);
                if (const auto known = meshes.find(key); !baked && known != meshes.end()) part.Mesh = known->second;
                else {
                    FModelData::FMesh data;
                    if (!Primitive(primitives[p], data)) { error = "The mesh " + name + " is damaged or uses a compression that is not supported"; return false; }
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
    if (file.json["animations"].Size()) model.Warn("Skeletons and animations are not imported");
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
        out.Set("name", m.Name);
        out.Set("pbrMetallicRoughness", std::move(pbr));
        if (v.color.w < .999f) out.Set("alphaMode", "BLEND");
        if (v.emission > 0) {
            const float strength = std::max(1.f, v.emission), glow = v.emission / strength;
            out.Set("emissiveFactor", list({glow, glow, glow}));
            auto extensions = FJson::Object(), value = FJson::Object();
            value.Set("emissiveStrength", double(strength));
            extensions.Set("KHR_materials_emissive_strength", std::move(value));
            if (strength > 1) out.Set("extensions", std::move(extensions));
        }
        materials.Add(std::move(out));
    }
    // One mesh of the file contains its material, so the same triangles with another one are a new mesh.
    std::map<int, FJson> shared;
    std::map<std::pair<int, int>, int> written;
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
            written[key] = int(meshes.Size());
            meshes.Add(std::move(out));
        }
        const auto q = glm::quat(glm::radians(part.Rotation));
        auto node = FJson::Object();
        node.Set("name", part.Name);
        node.Set("mesh", written[key]);
        node.Set("translation", list({part.Position.x, part.Position.y, part.Position.z}));
        node.Set("rotation", list({q.x, q.y, q.z, q.w}));
        node.Set("scale", list({part.Scale.x, part.Scale.y, part.Scale.z}));
        roots.Add(int(nodes.Size()));
        nodes.Add(std::move(node));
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
