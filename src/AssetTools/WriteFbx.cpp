// Binary FBX 7.4. The pictures are inside of the file. The structure is the one that Blender writes, so it is widely understood.
#include "AssetTools/ModelData.hpp"
#include <algorithm>
#include <tuple>
#include <map>

namespace {
/** Properties and nested nodes in memory, because every node begins with the place where it ends. */
struct FNode {
    std::string name;
    uint32_t properties = 0;
    BPP::FByteWriter data;
    std::vector<FNode> nodes;
    explicit FNode(std::string n) : name(std::move(n)) {}
    template<class T> FNode& Value(char type, const T& value) { ++properties; data.Put(type); data.Put(value); return *this; }
    FNode& I(int32_t v) { return Value('I', v); }
    FNode& L(int64_t v) { return Value('L', v); }
    FNode& D(double v) { return Value('D', v); }
    FNode& S(const std::string& v) { ++properties; data.Put('S'); data.Text(v); return *this; }
    FNode& R(const std::vector<uint8_t>& v) { ++properties; data.Put('R'); data.List(v); return *this; }
    template<class T> FNode& Array(char type, const std::vector<T>& values) {
        ++properties;
        data.Put(type);
        for (const uint32_t v : {uint32_t(values.size()), 0u, uint32_t(values.size() * sizeof(T))}) data.Put(v);
        data.Raw(values.data(), values.size() * sizeof(T));
        return *this;
    }
    FNode& Add(const std::string& n) { nodes.emplace_back(n); return nodes.back(); }
    /** One entry of a Properties70 list. */
    FNode& P(const char* n, const char* type, const char* label, const char* flags) { return Add("P").S(n).S(type).S(label).S(flags); }
    void Color(const char* n, glm::vec3 c) { P(n, "Color", "", "A").D(c.x).D(c.y).D(c.z); }
    void Number(const char* n, double v) { P(n, "Number", "", "A").D(v); }
    void Integer(const char* n, int32_t v) { P(n, "int", "Integer", "").I(v); }
    void Write(BPP::FByteWriter& out) const {
        const auto start = out.Bytes.size();
        out.Put(uint32_t(0));
        out.Put(properties);
        out.Put(uint32_t(data.Bytes.size()));
        out.Put(uint8_t(name.size()));
        out.Raw(name.data(), name.size());
        out.Raw(data.Bytes.data(), data.Bytes.size());
        for (const auto& node : nodes) node.Write(out);
        if (!nodes.empty() || !properties) End(out);
        const auto end = uint32_t(out.Bytes.size());
        std::memcpy(&out.Bytes[start], &end, 4);
    }
    static void End(BPP::FByteWriter& out) { const uint8_t zeros[13]{}; out.Raw(zeros, sizeof zeros); }
};
std::string Named(const std::string& name, const char* kind) { return name + std::string("\0\1", 2) + kind; }
}

bool WriteFbx(const std::string& path, const FModelData& model) {
    // The end of the file is a check of this ID and this time, so all three belong together.
    static const uint8_t fileId[]{0x28, 0xB3, 0x2A, 0xEB, 0xB6, 0x24, 0xCC, 0xC2, 0xBF, 0xC8, 0xB0, 0x2A, 0xA9, 0x2B, 0xFC, 0xF1}, footer[]{0xFA, 0xBC, 0xAB, 0x09, 0xD0, 0xC8, 0xD4, 0x66, 0xB1, 0x76, 0xFB, 0x83, 0x1C, 0xF7, 0x26, 0x7E},
        last[]{0xF8, 0x5A, 0x8C, 0x6A, 0xDE, 0xF5, 0xD9, 0x7E, 0xEC, 0xE9, 0x0C, 0xE3, 0x75, 0x8F, 0x29, 0x0B};
    constexpr const char* creator = "BPP Engine";
    constexpr int32_t version = 7400;
    std::vector<FNode> top;
    const auto root = [&](const char* name) -> FNode& { top.emplace_back(name); return top.back(); };
    top.reserve(12);
    {
        auto& header = root("FBXHeaderExtension");
        header.Add("FBXHeaderVersion").I(1003);
        header.Add("FBXVersion").I(version);
        header.Add("EncryptionType").I(0);
        auto& stamp = header.Add("CreationTimeStamp");
        stamp.Add("Version").I(1000);
        for (const auto& [name, value] : {std::pair<const char*, int>{"Year", 1970}, {"Month", 1}, {"Day", 1}, {"Hour", 10}, {"Minute", 0}, {"Second", 0}, {"Millisecond", 0}}) stamp.Add(name).I(value);
        header.Add("Creator").S(creator);
    }
    root("FileId").R({fileId, fileId + 16});
    root("CreationTime").S("1970-01-01 10:00:00:000");
    root("Creator").S(creator);
    {
        auto& settings = root("GlobalSettings");
        settings.Add("Version").I(1000);
        auto& list = settings.Add("Properties70");
        for (const auto& [name, value] : {std::pair<const char*, int>{"UpAxis", 1}, {"UpAxisSign", 1}, {"FrontAxis", 2}, {"FrontAxisSign", 1}, {"CoordAxis", 0}, {"CoordAxisSign", 1}, {"OriginalUpAxis", 1}, {"OriginalUpAxisSign", 1}}) list.Integer(name, value);
        // Centimeters in one unit of the file. One unit of the engine is a meter.
        for (const char* name : {"UnitScaleFactor", "OriginalUnitScaleFactor"}) list.P(name, "double", "Number", "").D(100);
        list.P("AmbientColor", "ColorRGB", "Color", "").D(0).D(0).D(0);
        list.P("DefaultCamera", "KString", "", "").S("Producer Perspective");
        list.P("TimeMode", "enum", "", "").I(11);
    }
    {
        auto& documents = root("Documents");
        documents.Add("Count").I(1);
        auto& document = documents.Add("Document").L(1).S("Scene").S("Scene");
        auto& list = document.Add("Properties70");
        list.P("SourceObject", "object", "", "");
        list.P("ActiveAnimStackName", "KString", "", "").S("");
        document.Add("RootNode").L(0);
    }
    root("References");

    int64_t next = 1000;
    std::vector<int64_t> geometry, material, texture, video;
    for (size_t i = 0; i < model.Meshes.size(); ++i) geometry.push_back(next++);
    for (size_t i = 0; i < model.Materials.size(); ++i) material.push_back(next++);
    // The color of a material first, then its maps.
    constexpr size_t Kinds = 1 + MaterialMapCount;
    const auto pictureOf = [&](size_t i) { const auto& m = model.Materials[i / Kinds]; return i % Kinds ? m.Maps[i % Kinds - 1] : m.Picture; };
    for (size_t i = 0; i < model.Materials.size() * Kinds; ++i) texture.push_back(pictureOf(i) >= 0 ? next++ : 0);
    for (size_t i = 0; i < model.Pictures.size(); ++i) video.push_back(next++);
    const auto textures = int32_t(std::count_if(texture.begin(), texture.end(), [](int64_t id) { return id != 0; }));
    {
        const std::pair<const char*, int32_t> types[]{{"GlobalSettings", 1}, {"Geometry", int32_t(geometry.size())}, {"Model", int32_t(model.Parts.size())}, {"Material", int32_t(material.size())}, {"Texture", textures}, {"Video", int32_t(video.size())}};
        auto& definitions = root("Definitions");
        int32_t sum = 0;
        for (const auto& type : types) sum += type.second;
        definitions.Add("Version").I(100);
        definitions.Add("Count").I(sum);
        for (const auto& [name, count] : types) if (count) definitions.Add("ObjectType").S(name).Add("Count").I(count);
    }
    auto& objects = root("Objects");
    auto& links = root("Connections");
    for (size_t i = 0; i < model.Meshes.size(); ++i) {
        const auto& mesh = model.Meshes[i];
        auto& node = objects.Add("Geometry").L(geometry[i]).S(Named(mesh.Name, "Geometry")).S("Mesh");
        node.Add("GeometryVersion").I(124);
        // Corners at one place share a vertex, so the surface is closed in other programs as well.
        struct FLess { bool operator()(const glm::vec3& a, const glm::vec3& b) const { return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z; } };
        std::map<glm::vec3, int32_t, FLess> places;
        std::vector<int32_t> place(mesh.Vertices.size()), corners, uvIndex;
        std::vector<double> points, normals, uvs;
        for (size_t v = 0; v < mesh.Vertices.size(); ++v) {
            const auto& p = mesh.Vertices[v].Position;
            const auto [entry, fresh] = places.try_emplace(p, int32_t(places.size()));
            if (fresh) points.insert(points.end(), {double(p.x), double(p.y), double(p.z)});
            place[v] = entry->second;
            uvs.insert(uvs.end(), {double(mesh.Vertices[v].UV.x), 1 - double(mesh.Vertices[v].UV.y)});
        }
        for (size_t c = 0; c < mesh.Indices.size(); ++c) {
            const auto v = mesh.Indices[c];
            // The last corner of a face is marked by turned bits.
            corners.push_back(c % 3 == 2 ? ~place[v] : place[v]);
            uvIndex.push_back(int32_t(v));
            const auto& n = mesh.Vertices[v].Normal;
            normals.insert(normals.end(), {double(n.x), double(n.y), double(n.z)});
        }
        node.Add("Vertices").Array('d', points);
        node.Add("PolygonVertexIndex").Array('i', corners);
        auto& normal = node.Add("LayerElementNormal").I(0);
        normal.Add("Version").I(101);
        normal.Add("Name").S("");
        normal.Add("MappingInformationType").S("ByPolygonVertex");
        normal.Add("ReferenceInformationType").S("Direct");
        normal.Add("Normals").Array('d', normals);
        auto& uv = node.Add("LayerElementUV").I(0);
        uv.Add("Version").I(101);
        uv.Add("Name").S("UVMap");
        uv.Add("MappingInformationType").S("ByPolygonVertex");
        uv.Add("ReferenceInformationType").S("IndexToDirect");
        uv.Add("UV").Array('d', uvs);
        uv.Add("UVIndex").Array('i', uvIndex);
        auto& surface = node.Add("LayerElementMaterial").I(0);
        surface.Add("Version").I(101);
        surface.Add("Name").S("");
        surface.Add("MappingInformationType").S("AllSame");
        surface.Add("ReferenceInformationType").S("IndexToDirect");
        surface.Add("Materials").Array('i', std::vector<int32_t>{0});
        auto& layer = node.Add("Layer").I(0);
        layer.Add("Version").I(100);
        for (const char* type : {"LayerElementNormal", "LayerElementUV", "LayerElementMaterial"}) { auto& element = layer.Add("LayerElement"); element.Add("Type").S(type); element.Add("TypedIndex").I(0); }
    }
    for (size_t i = 0; i < model.Parts.size(); ++i) {
        const auto& part = model.Parts[i];
        const auto id = next++;
        auto& node = objects.Add("Model").L(id).S(Named(part.Name, "Model")).S("Mesh");
        node.Add("Version").I(232);
        auto& list = node.Add("Properties70");
        list.P("Lcl Translation", "Lcl Translation", "", "A").D(part.Position.x).D(part.Position.y).D(part.Position.z);
        list.P("Lcl Rotation", "Lcl Rotation", "", "A").D(part.Rotation.x).D(part.Rotation.y).D(part.Rotation.z);
        list.P("Lcl Scaling", "Lcl Scaling", "", "A").D(part.Scale.x).D(part.Scale.y).D(part.Scale.z);
        list.Integer("DefaultAttributeIndex", 0);
        list.P("InheritType", "enum", "", "").I(1);
        node.Add("MultiLayer").I(0);
        node.Add("MultiTake").I(0);
        node.Add("Shading").Value('C', uint8_t(1));
        node.Add("Culling").S("CullingOff");
        links.Add("C").S("OO").L(id).L(0);
        links.Add("C").S("OO").L(geometry[size_t(part.Mesh)]).L(id);
        if (part.Material >= 0) links.Add("C").S("OO").L(material[size_t(part.Material)]).L(id);
    }
    for (size_t i = 0; i < model.Materials.size(); ++i) {
        const auto& m = model.Materials[i];
        const auto& v = m.Values;
        auto& node = objects.Add("Material").L(material[i]).S(Named(m.Name, "Material")).S("");
        node.Add("Version").I(102);
        node.Add("ShadingModel").S("Phong");
        node.Add("MultiLayer").I(0);
        auto& list = node.Add("Properties70");
        const glm::vec3 color(v.color);
        list.Color("DiffuseColor", color);
        list.Number("DiffuseFactor", 1);
        list.Color("AmbientColor", glm::vec3(0));
        list.Color("SpecularColor", v.metallic > .5f ? color : glm::vec3(1));
        list.Number("SpecularFactor", (1 - v.roughness) * .5);
        list.Number("Shininess", (1 - v.roughness) * (1 - v.roughness) * 100);
        list.Number("ShininessExponent", (1 - v.roughness) * (1 - v.roughness) * 100);
        list.Number("ReflectionFactor", v.metallic);
        list.Color("EmissiveColor", color);
        list.Number("EmissiveFactor", v.emission);
        list.Color("TransparentColor", glm::vec3(1));
        list.Number("TransparencyFactor", 1 - v.color.w);
        list.Number("Opacity", v.color.w);
        for (const auto& [name, value] : {std::pair<const char*, float>{"BppRoughness", v.roughness}, {"BppMetallic", v.metallic}, {"BppEmission", v.emission}}) list.P(name, "Number", "", "AU").D(value);
        const ObjectMaterial usual;
        for (const auto& [name, value, normal] : {std::tuple<const char*, float, float>{"BppAlphaCut", v.alphaCut, usual.alphaCut}, {"BppNormalStrength", v.normalStrength, usual.normalStrength}, {"BppOcclusionStrength", v.occlusionStrength, usual.occlusionStrength},
                 {"BppHeight", v.height, usual.height}, {"BppSpecular", v.specular, usual.specular}, {"BppClearCoat", v.clearCoat, 0.f}, {"BppClearCoatRoughness", v.clearCoatRoughness, usual.clearCoatRoughness},
                 {"BppGlowRed", v.glow.x, 1.f}, {"BppGlowGreen", v.glow.y, 1.f}, {"BppGlowBlue", v.glow.z, 1.f}}) if (value != normal) list.P(name, "Number", "", "AU").D(value);
        if (const auto flags = v.flags & ~uint32_t(MaterialNoShadow | MaterialReceivesNoShadow)) list.P("BppFlags", "int", "Integer", "U").I(int32_t(flags));
        for (size_t map = 0; map < MaterialMapCount; ++map) if (m.Channels[map]) list.P((std::string("BppMap") + MaterialMapName(EMaterialMap(map)) + "Channel").c_str(), "int", "Integer", "U").I(m.Channels[map]);
        list.P("BppTint", "int", "Integer", "U").I(1);
        for (size_t kind = 0; kind < Kinds; ++kind) {
        const int number = pictureOf(i * Kinds + kind);
        if (number < 0) continue;
        const auto id = texture[i * Kinds + kind];
        const auto& picture = model.Pictures[size_t(number)];
        const auto file = picture.Name + PictureExtension(picture.File);
        auto& t = objects.Add("Texture").L(id).S(Named(picture.Name, "Texture")).S("");
        t.Add("Type").S("TextureVideoClip");
        t.Add("Version").I(202);
        t.Add("TextureName").S(Named(picture.Name, "Texture"));
        t.Add("Media").S(Named(picture.Name, "Video"));
        t.Add("FileName").S(file);
        t.Add("RelativeFilename").S(file);
        auto& options = t.Add("Properties70");
        options.P("UVSet", "KString", "", "").S("UVMap");
        options.P("UseMaterial", "bool", "", "").I(1);
        // Size and place of the picture on the surface, seen from its lower left corner. See ReadUfbx.cpp.
        const glm::vec2 repeat(std::abs(v.tiling.x) > 1e-6f ? v.tiling.x : 1.f, std::abs(v.tiling.y) > 1e-6f ? v.tiling.y : 1.f);
        options.P("Translation", "Vector", "", "A").D(-v.offset.x / repeat.x).D(-(1 - repeat.y - v.offset.y) / repeat.y).D(0);
        options.P("Scaling", "Vector", "", "A").D(1 / repeat.x).D(1 / repeat.y).D(1);
        // Other programs know the first two maps. The rest is for this engine.
        const std::string place = !kind ? "DiffuseColor" : EMaterialMap(kind - 1) == EMaterialMap::Normal ? "NormalMap" : EMaterialMap(kind - 1) == EMaterialMap::Emissive ? "EmissiveColor" : std::string("BppMap") + MaterialMapName(EMaterialMap(kind - 1));
        links.Add("C").S("OP").L(id).L(material[i]).S(place);
        links.Add("C").S("OO").L(video[size_t(number)]).L(id);
        }
    }
    for (size_t i = 0; i < model.Pictures.size(); ++i) {
        const auto& picture = model.Pictures[i];
        const auto file = picture.Name + PictureExtension(picture.File);
        auto& node = objects.Add("Video").L(video[i]).S(Named(picture.Name, "Video")).S("Clip");
        node.Add("Type").S("Clip");
        node.Add("Properties70").P("Path", "KString", "XRefUrl", "").S(file);
        node.Add("UseMipMap").I(0);
        node.Add("Filename").S(file);
        node.Add("RelativeFilename").S(file);
        node.Add("Content").R(picture.File);
    }
    root("Takes").Add("Current").S("");

    BPP::FByteWriter out;
    out.Raw("Kaydara FBX Binary  \0\x1A\0", 23);
    out.Put(uint32_t(version));
    for (const auto& node : top) node.Write(out);
    FNode::End(out);
    out.Raw(footer, sizeof footer);
    out.Put(uint32_t(0));
    // Always 1 to 16 bytes, so the next number is aligned.
    out.Bytes.resize(out.Bytes.size() + 16 - out.Bytes.size() % 16);
    out.Put(uint32_t(version));
    out.Bytes.resize(out.Bytes.size() + 120);
    out.Raw(last, sizeof last);
    // Places in the file have 32 bits in this version.
    return out.Bytes.size() < UINT32_MAX && WriteBytes(path, out.Bytes);
}
