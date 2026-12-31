// Packages, the asset manager, and models that go through every format and back.
#include "Check.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Engine/Assets/Assets.hpp"
#include "TextureEngine/TextureChain.hpp"
#include "Core/Core.h"
#include "Gameplay/World.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
namespace fs = std::filesystem;
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
FImage Picture(uint32_t width, uint32_t height, int seed) {
    FImage image{width, height, {}};
    for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x)
        for (const int v : {int(x * 255 / width), int(y * 255 / height), (int(x / 8 + y / 8) % 2 * 120 + seed) % 256, 255}) image.Pixels.push_back(uint8_t(v));
    return image;
}
FModelData::FMesh Sphere(int rings, int segments, const char* name) {
    FModelData::FMesh mesh;
    mesh.Name = name;
    for (int y = 0; y <= rings; ++y) for (int x = 0; x <= segments; ++x) {
        const float v = float(y) / float(rings), u = float(x) / float(segments), a = v * 3.14159265f, b = u * 6.2831853f;
        const glm::vec3 n{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)};
        mesh.Vertices.push_back({n * glm::vec3(.5f, .8f, .5f), n, {u, v}});
    }
    for (int y = 0; y < rings; ++y) for (int x = 0; x < segments; ++x) {
        const auto a = uint32_t(y * (segments + 1) + x), b = a + uint32_t(segments) + 1;
        for (const auto i : {a, a + 1, b, a + 1, b + 1, b}) mesh.Indices.push_back(i);
    }
    FModelData::Finish(mesh);
    return mesh;
}
/** Two parts that share a mesh, one with a picture, and a third one of its own. */
FModelData Car() {
    FModelData model;
    model.Meshes = {Sphere(12, 20, "Body"), Sphere(6, 9, "Wheel")};
    model.Pictures.push_back({"paint", EncodePng(Picture(64, 32, 0))});
    FModelData::FMaterial paint{"Paint", {}, 0}, rubber{"Rubber", {}, -1};
    paint.Values.roughness = .25f; paint.Values.metallic = .5f; paint.Values.tiling = {2, 3}; paint.Values.offset = {.25f, .5f};
    rubber.Values.color = {.1f, .2f, .3f, .5f}; rubber.Values.roughness = .9f; rubber.Values.emission = 2.5f;
    model.Materials = {paint, rubber};
    model.Parts = {{"Body", 0, 0, {0, 1, 0}, {10, 20, 30}, {1, 1, 2}}, {"Wheel.L", 1, 1, {-1, .25f, .5f}, {0, 0, 90}, {.5f, .5f, .5f}}, {"Wheel.R", 1, 1, {1, .25f, .5f}, {-35, 60, 5}, {.5f, .25f, .5f}}};
    return model;
}
glm::mat4 Matrix(const FModelData::FPart& p) { return glm::translate(glm::mat4(1), p.Position) * glm::mat4_cast(glm::quat(glm::radians(p.Rotation))) * glm::scale(glm::mat4(1), p.Scale); }
/** All triangles at their places in the world, in a fixed order. */
std::vector<std::array<float, 8>> Corners(const FModelData& model) {
    std::vector<std::array<float, 8>> all;
    for (const auto& part : model.Parts) {
        const auto& mesh = model.Meshes[size_t(part.Mesh)];
        const auto m = Matrix(part);
        const auto normals = glm::transpose(glm::inverse(glm::mat3(m)));
        for (const auto i : mesh.Indices) {
            const auto& v = mesh.Vertices[i];
            const auto p = glm::vec3(m * glm::vec4(v.Position, 1)), n = glm::normalize(normals * v.Normal);
            all.push_back({p.x, p.y, p.z, n.x, n.y, n.z, v.UV.x, v.UV.y});
        }
    }
    return all;
}
float Difference(const FModelData& a, const FModelData& b, int values) {
    const auto x = Corners(a), y = Corners(b);
    if (x.size() != y.size()) return 1e9f;
    float worst = 0;
    for (size_t i = 0; i < x.size(); ++i) for (int k = 0; k < values; ++k) worst = std::max(worst, std::abs(x[i][size_t(k)] - y[i][size_t(k)]));
    return worst;
}

void Packages() {
    std::vector<uint8_t> text(100000), noise(5000), empty;
    std::mt19937 random(7);
    for (size_t i = 0; i < text.size(); ++i) text[i] = uint8_t("The quick brown fox "[i % 20]);
    for (auto& b : noise) b = uint8_t(random());
    for (const auto codec : {EPackageCodec::Fast, EPackageCodec::Small}) {
        const auto packed = PackBytes(text, codec);
        std::vector<uint8_t> back(text.size());
        CHECK(!packed.empty() && packed.size() < text.size() / 10 && UnpackBytes(packed.data(), packed.size(), codec, back.data(), back.size()) && back == text);
        CHECK(PackBytes(noise, codec).empty());
    }
    FPackageWriter writer;
    FAssetRecord record;
    record.Name = "Main"; record.Type = EAssetType::Scene; record.Uses = {"Other", ":Part"}; record.Meta = {1, 2, 3};
    writer.Add(record, {text, noise, empty});
    record.Name = "Teil ä"; record.Uses.clear();
    writer.Add(record, {noise}, EPackageCodec::Small);
    const std::string path = "build/asset-test/Zażółć/one.bppasset";
    CHECK(writer.Save(path));
    FPackageReader reader;
    CHECK(reader.Open(path) && reader.Assets().size() == 2 && reader.Find("")->Name == "Main" && reader.Find("Teil ä") && !reader.Find("x"));
    const auto& main = *reader.Find("Main");
    std::vector<uint8_t> bytes;
    CHECK(main.Uses.size() == 2 && main.Uses[1] == ":Part" && main.Meta.size() == 3 && reader.Read(main, 0, 1, bytes) && bytes == text && reader.Read(main, 1, 2, bytes) && bytes == noise && !reader.Read(main, 2, 2, bytes));
    CHECK(fs::file_size(fs::u8path(path)) < 20000);
    // Copies are not packed again, and a name that is added again is replaced.
    FPackageWriter second;
    CHECK(second.Copy(reader, main) && second.Copy(reader, *reader.Find("Teil ä")));
    record.Name = "Main";
    second.Add(record, {empty});
    CHECK(second.Num() == 2 && second.Save("build/asset-test/two.bppasset"));
    FPackageReader copy;
    CHECK(copy.Open("build/asset-test/two.bppasset") && copy.Find("")->Bytes() == 0 && copy.Read(*copy.Find("Teil ä"), 0, 1, bytes) && bytes == noise);
    // A damaged file never returns wrong data.
    std::ifstream in(fs::u8path(path), std::ios::binary);
    const std::string whole((std::istreambuf_iterator<char>(in)), {});
    in.close();
    int refused = 0;
    for (int i = 0; i < 300; ++i) {
        auto damaged = whole;
        if (i % 3 == 0) damaged.resize(size_t(random()) % whole.size());
        else damaged[size_t(random()) % whole.size()] ^= char(1 << random() % 8);
        std::ofstream("build/asset-test/bad.bppasset", std::ios::binary) << damaged;
        FPackageReader bad;
        const bool same = bad.Open("build/asset-test/bad.bppasset") && bad.Find("Main") && bad.Read(*bad.Find("Main"), 0, 1, bytes);
        refused += !same;
        CHECK(!same || bytes == text);
    }
    CHECK(refused > 80);
    std::string file, name;
    CHECK(SplitAssetPath("a/b.bppasset:c", file, name) && file == "a/b.bppasset" && name == "c" && SplitAssetPath("C:/x.bppasset", file, name) && name.empty() && !SplitAssetPath("a/b.bc7", file, name) && !SplitAssetPath("a.bppassets", file, name));
}
void Contents() {
    // Everything that is written comes back exactly.
    FMeshAsset mesh;
    const auto ball = Sphere(80, 120, "Ball");
    for (const auto& v : ball.Vertices) mesh.Vertices.push_back({v.Position, 0x12345678u ^ uint32_t(mesh.Vertices.size() * 977), PackHalf2x16Bits(v.UV)});
    for (const auto i : ball.Indices) mesh.Indices.push_back(uint16_t(i));
    FPackageWriter writer;
    CHECK(AddMesh(writer, "Ball", mesh) && !AddMesh(writer, "None", {}));
    FMaterialAsset material{{}, "grass"};
    material.Values.roughness = .3f;
    AddMaterial(writer, "Look", material);
    FSoundAsset sound{2, 22050, {}};
    for (int i = 0; i < 20000; ++i) sound.Samples.push_back(int16_t(std::sin(i * .02) * 20000));
    CHECK(AddSound(writer, "Beep", sound));
    CHECK(writer.Save("build/asset-test/contents.bppasset"));
    FPackageReader reader;
    CHECK(reader.Open("build/asset-test/contents.bppasset"));
    FMeshAsset back;
    CHECK(ReadMesh(reader, *reader.Find("Ball"), back) && back.Indices == mesh.Indices && back.Vertices.size() == mesh.Vertices.size() && !std::memcmp(back.Vertices.data(), mesh.Vertices.data(), mesh.Vertices.size() * sizeof(Vertex)));
    CHECK(std::abs(back.High.y - .8f) < 1e-5f && back.Low.x < -.49f && !ReadMesh(reader, *reader.Find("Look"), back));
    const auto& stored = *reader.Find("Ball");
    std::cout << "  mesh with " << mesh.Vertices.size() << " vertices: " << stored.Bytes() / 1024 << " KB, stored in " << stored.Stored() / 1024 << " KB\n";
    FMaterialAsset look;
    CHECK(ReadMaterial(*reader.Find("Look"), look) && look.Values == material.Values && look.Texture == "grass" && reader.Find("Look")->Uses.size() == 1);
    FSoundAsset heard;
    CHECK(ReadSound(reader, *reader.Find("Beep"), heard) && heard.Samples == sound.Samples && heard.Channels == 2 && heard.Rate == 22050);
    // Textures: the same blocks as in the old format, level by level.
    const auto image = Picture(200, 100, 3);
    FPackageWriter pictures;
    CHECK(AddTexture(pictures, "Picture", image) && pictures.Save("build/asset-test/picture.bppasset"));
    FTextureInfo info;
    CHECK(ReadTextureInfo("build/asset-test/picture.bppasset", info) && info.Version == 3 && info.Width == 200 && info.IsComplete() && !info.bTranslucent && !ReadTextureInfo("build/asset-test/contents.bppasset:Ball", info));
    CHECK(ReadTextureInfo("build/asset-test/picture.bppasset:Picture", info));
    const auto old = BuildTextureFile(image.Pixels.data(), 200, 100);
    FTextureInfo oldInfo;
    std::vector<uint8_t> blocks;
    CHECK(ParseTextureInfo(old.data(), old.size(), old.size(), oldInfo));
    for (const auto& [first, count] : {std::pair<uint32_t, uint32_t>{0, 1}, {2, 3}, {0, uint32_t(info.Levels.size())}}) {
        CHECK(ReadTextureLevels("build/asset-test/picture.bppasset", info, first, count, blocks));
        size_t at = 0;
        for (uint32_t i = first; i < first + count; ++i) { const auto& level = oldInfo.Levels[i]; CHECK(at + level.Bytes <= blocks.size() && !std::memcmp(&blocks[at], &old[level.Offset], level.Bytes)); at += level.Bytes; }
    }
    FImage loaded;
    CHECK(LoadTextureImage("build/asset-test/picture.bppasset", loaded) && loaded.Width == 200 && loaded.Height == 100);
    // PNG without losses, also with patterns that repeat over long distances.
    for (const auto& picture : {image, Picture(1, 1, 9), Picture(517, 260, 40)}) { FImage png; const auto file = EncodePng(picture); CHECK(DecodeImage(file.data(), file.size(), png) && png.Pixels == picture.Pixels && png.Width == picture.Width); }
}
void Formats() {
    const auto car = Car();
    std::string message;
    for (const char* extension : {".fbx", ".glb", ".obj", ".stl"}) {
        const std::string path = std::string("build/asset-test/Mój samochód") + extension;
        CHECK(WriteModelFile(path, car, message));
        FModelData back;
        if (!ReadModelFile(path, back, message)) std::cerr << extension << ": " << message << "\n";
        const bool stl = extension == std::string(".stl"), obj = extension == std::string(".obj");
        CHECK(back.Parts.size() == (stl ? 1 : 3) && back.Warnings.empty());
        const float place = Difference(car, back, 3), all = stl ? 0 : Difference(car, back, 8);
        std::cout << "  " << extension << ": " << fs::file_size(fs::u8path(path)) / 1024 << " KB, places differ by " << place << ", normals and texture places by " << all << "\n";
        CHECK(place < 2e-5f && all < 2e-3f);
        if (stl || back.Parts.size() != 3) continue;
        CHECK(back.Materials.size() == 2 && back.Pictures.size() == 1 && back.Pictures[0].File == car.Pictures[0].File);
        CHECK(back.Parts[0].Name == "Body" && back.Parts[1].Material == back.Parts[2].Material && (obj || back.Parts[1].Mesh == back.Parts[2].Mesh));
        const auto &paint = back.Materials[size_t(back.Parts[0].Material)], &rubber = back.Materials[size_t(back.Parts[1].Material)];
        CHECK(paint.Picture == 0 && rubber.Picture == -1 && glm::length(rubber.Values.color - car.Materials[1].Values.color) < 1e-4f);
        CHECK(std::abs(paint.Values.roughness - .25f) < .01f && std::abs(paint.Values.metallic - .5f) < .01f && std::abs(rubber.Values.emission - 2.5f) < 3);
        if (!obj) CHECK(std::abs(rubber.Values.emission - 2.5f) < .01f && glm::length(paint.Values.tiling - glm::vec2(2, 3)) < 1e-3f && glm::length(paint.Values.offset - glm::vec2(.25f, .5f)) < 1e-3f);
    }
    // Mirrored and sheared places are written into the vertices.
    FModelData::FPart part;
    CHECK(!FModelData::Place(part, glm::scale(glm::mat4(1), {-1, 1, 1})));
    auto shear = glm::mat4(1);
    shear[1][0] = .5f;
    CHECK(!FModelData::Place(part, shear) && FModelData::Place(part, Matrix(car.Parts[2])) && glm::length(part.Scale - car.Parts[2].Scale) < 1e-5f);
    auto mirrored = car.Meshes[0];
    FModelData::Bake(mirrored, glm::scale(glm::mat4(1), {-1, 1, 1}));
    float volume = 0;
    for (size_t t = 0; t < mirrored.Indices.size(); t += 3) volume += glm::dot(mirrored.Vertices[mirrored.Indices[t]].Position, glm::cross(mirrored.Vertices[mirrored.Indices[t + 1]].Position, mirrored.Vertices[mirrored.Indices[t + 2]].Position));
    CHECK(volume > 0);
    // Damaged files are refused with a message and never crash.
    std::mt19937 random(11);
    for (const char* extension : {".fbx", ".glb", ".obj", ".stl"}) {
        const auto whole = ReadBytes(std::string("build/asset-test/Mój samochód") + extension);
        for (int i = 0; i < 60; ++i) {
            auto damaged = whole;
            if (i % 2) damaged.resize(size_t(random()) % whole.size()); else for (int k = 0; k < 8; ++k) damaged[size_t(random()) % whole.size()] = uint8_t(random());
            const auto path = std::string("build/asset-test/damaged") + extension;
            WriteBytes(path, damaged);
            FModelData bad;
            const bool good = ReadModelFile(path, bad, message);
            CHECK(good ? !bad.Parts.empty() : !message.empty());
        }
    }
    FModelData none;
    CHECK(!ReadModelFile("build/asset-test/missing.fbx", none, message) && !message.empty() && !ReadModelFile("x.abc", none, message) && !WriteModelFile("x.abc", car, message));
}
void Manager() {
    auto& assets = FAssets::Get();
    std::string message;
    fs::remove_all("Engine/Content");
    // The name of a model file becomes the name of the asset.
    const auto name = UAssetTools::Import("build/asset-test/Mój samochód.fbx", "Pojazdy", message);
    CHECK(name == "Pojazdy/Mój samochód" && message.empty() && assets.Find(name) == "Engine/Content/Pojazdy/Mój samochód.bppasset");
    CHECK(assets.Find("Mój samochód") == assets.Find(name) && assets.Find("Mój samochód:Body").empty() == false && assets.Find("nothing").empty() && assets.Find(name, EAssetType::Texture).empty());
    FModelAsset model;
    CHECK(assets.Model(name, model) && model.Parts.size() == 3 && model.Parts[1].Mesh == model.Parts[2].Mesh && model.Parts[0].Mesh.rfind(name + ":", 0) == 0);
    const auto mesh = assets.Mesh(model.Parts[0].Mesh);
    CHECK(mesh && mesh->IsValid() && assets.Mesh(model.Parts[0].Mesh) == mesh);
    FMaterialAsset material;
    CHECK(assets.Material(model.Parts[0].Material, material) && material.Texture == name + ":paint" && material.Values.tiling == glm::vec2(2, 3));
    CHECK(assets.List().size() == 1 && assets.List(EAssetType::None, true).size() == 6 && assets.List(EAssetType::Mesh, true).size() == 2);
    // Textures are loaded once, whatever name is used.
    int loads = 0;
    assets.SetTextureLoader([&](const std::string& path) { FTextureInfo info; ++loads; return ReadTextureInfo(path, info) ? uint32_t(10 + loads) : UINT32_MAX; });
    const auto paint = assets.Texture("Mój samochód:paint");
    CHECK(paint == 11 && assets.Texture(name + ":paint") == paint && assets.Texture(assets.Find(name + ":paint")) == paint && loads == 1 && assets.TextureName(paint) == name + ":paint" && assets.Texture("") == UINT32_MAX);
    CHECK(assets.Texture("later") == UINT32_MAX);
    CHECK(WriteBytes("build/asset-test/later.png", EncodePng(Picture(16, 16, 0))) && UAssetTools::Import("build/asset-test/later.png", "", message) == "later" && assets.Texture("later") == 12 && FAssets::TypeOf("Engine/Content/later.bppasset") == EAssetType::Texture);
    // A file that is imported again replaces the asset.
    WriteBytes("build/asset-test/later.png", EncodePng(Picture(32, 16, 0)));
    CHECK(UAssetTools::Import("build/asset-test/later.png", "", message) == "later" && assets.Texture("later") == 13);
    for (const char* extension : {".fbx", ".glb", ".obj"}) {
        const auto path = std::string("build/asset-test/again") + extension;
        FModelData back, original;
        CHECK(UAssetTools::Export(name, path, message) && ReadModelFile(path, back, message) && ReadModelFile("build/asset-test/Mój samochód.fbx", original, message) && Difference(original, back, 8) < 6e-3f && back.Pictures.size() == 1);
    }
    CHECK(UAssetTools::Export("later", "build/asset-test/later-back.png", message) && !UAssetTools::Export("none", "build/x.fbx", message) && !message.empty());
    // A mesh with more vertices than one object can have is divided.
    FModelData large;
    large.Meshes.push_back(Sphere(300, 400, "Large"));
    large.Parts.push_back({"Large", 0, -1});
    CHECK(WriteModelFile("build/asset-test/large.glb", large, message));
    const double ms = Milliseconds([&] { CHECK(UAssetTools::Import("build/asset-test/large.glb", "", message) == "large"); });
    CHECK(assets.Model("large", model) && model.Parts.size() == 2);
    size_t triangles = 0;
    for (const auto& p : model.Parts) triangles += assets.Mesh(p.Mesh)->Indices.size() / 3;
    CHECK(triangles == large.Meshes[0].Indices.size() / 3);
    std::cout << "  import of " << triangles << " triangles: " << ms << " ms, " << fs::file_size("build/asset-test/large.glb") / 1024 << " KB become " << fs::file_size("Engine/Content/large.bppasset") / 1024 << " KB\n";
    // Objects of a scene as an asset and as a file.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Add(Primitive::Torus);
    scene.objects[2].data.position = {3, 5, 0};
    scene.objects[2].material.color = {1, 0, 0, 1};
    CHECK(UAssetTools::SaveObjects(scene, {0, 2}, "Props/Pair", message) == "Props/Pair" && assets.Model("Pair", model) && model.Parts.size() == 2 && assets.Material(model.Parts[1].Material, material) && material.Values.color.x == 1);
    CHECK(UAssetTools::ExportObjects(scene, {}, "build/asset-test/scene.fbx", message));
    FModelData back;
    CHECK(ReadModelFile("build/asset-test/scene.fbx", back, message) && back.Parts.size() == 3 && glm::length(back.Parts[2].Position - glm::vec3(3, 5, 0)) < 1e-5f);
    CHECK(UAssetTools::SaveMaterial(scene, 2, "Red", message) == "Red" && assets.Material("Red", material) && material.Values.color == glm::vec4(1, 0, 0, 1));
    // A model in a scene. The editor and scripts use these functions.
    const std::string whole = "Pojazdy/Mój samochód";
    CHECK(scene.AddModel("nothing", {}).empty());
    const auto parts = scene.AddModel("Mój samochód", {5, 0, 0}, {0, 90, 0}, glm::vec3(2));
    CHECK(parts.size() == 3 && scene.names[size_t(parts[0])] == "Body" && scene.components[size_t(parts[0])].group && scene.components[size_t(parts[0])].group == scene.components[size_t(parts[2])].group && !scene.objects[size_t(parts[0])].data.selected);
    CHECK(glm::length(scene.objects[size_t(parts[0])].data.position - glm::vec3(5, 2, 0)) < 1e-5f && glm::length(scene.objects[size_t(parts[1])].data.position - glm::vec3(6, .5f, 2)) < 1e-4f && scene.objects[size_t(parts[0])].data.scale.z == 4);
    CHECK(scene.components[size_t(parts[0])].asset == whole + ":Body" && scene.objects[size_t(parts[0])].material.metallic == .5f && scene.objects[size_t(parts[0])].data.texturePair == assets.Texture(whole + ":paint") && scene.objects[size_t(parts[1])].data.texturePair == UINT32_MAX);
    scene.SelectGroup(parts[1], false);
    CHECK(scene.active == parts[1] && scene.objects[size_t(parts[0])].data.selected && scene.objects[size_t(parts[2])].data.selected && !scene.objects[0].data.selected);
    CHECK(scene.DuplicateSelected() == 3 && scene.components.back().group && scene.components.back().group != scene.components[size_t(parts[0])].group && scene.components.back().asset == scene.components[size_t(parts[2])].asset);
    scene.SelectGroup(parts[1], false);
    CHECK(scene.GroupSelected(false) == 3 && !scene.components[size_t(parts[0])].group && scene.Undo() && scene.components[size_t(parts[0])].group);
    CHECK(scene.SetTexture(0, "later") && scene.objects[0].data.texturePair == assets.Texture("later") && !scene.SetTexture(0, "none") && scene.SetTexture(0, "") && scene.objects[0].data.texturePair == UINT32_MAX && scene.ApplyMaterial(0, "Red") && scene.objects[0].material.color.x == 1);
    CHECK(scene.SetMeshAsset(1, whole + ":Wheel.L_1") == false && scene.SetMeshAsset(1, whole + ":Wheel.L") && scene.components[1].kind == Primitive::Model && scene.objects[1].indices == scene.objects[size_t(parts[1])].indices);
    // Modifiers and Edit Mode work with imported triangles.
    CHECK(scene.AddModifier(parts[1], "Array") == 0 && scene.objects[size_t(parts[1])].indices.size() == scene.objects[size_t(parts[2])].indices.size() * 2 && scene.RemoveModifier(parts[1], 0) && scene.objects[size_t(parts[1])].indices == scene.objects[size_t(parts[2])].indices);
    CHECK(scene.SetMesh(parts[2], scene.Mesh(parts[2])) && scene.components[size_t(parts[2])].asset.empty());
    CHECK(scene.AddBody(parts[0], EBodyKind::Static));
    RayHit hit;
    CHECK(scene.Raycast({5, 20, 0}, {0, -1, 0}, 100, hit) && hit.object == parts[0]);
    CHECK(scene.Save("Levels/First") && FAssets::TypeOf("Engine/Content/Levels/First.bppasset") == EAssetType::Scene);
    Scene loadedScene;
    CHECK(loadedScene.Load("First") && loadedScene.objects.size() == scene.objects.size());
    for (size_t i = 0; i < loadedScene.objects.size(); ++i) CHECK(loadedScene.components[i].asset == scene.components[i].asset && loadedScene.components[i].group == scene.components[i].group && loadedScene.objects[i].indices.size() == scene.objects[i].indices.size() && loadedScene.objects[i].data.texturePair == scene.objects[i].data.texturePair && loadedScene.objects[i].material == scene.objects[i].material);
    // Without the model the scene opens with cubes and still knows the names.
    fs::rename("Engine/Content/Pojazdy", "Engine/Content/Weg");
    fs::rename(fs::u8path("Engine/Content/Weg/Mój samochód.bppasset"), "build/asset-test/away.bppasset");
    assets.Refresh();
    Scene poor;
    CHECK(poor.Load("Levels/First") && poor.objects.size() == scene.objects.size() && poor.components[size_t(parts[0])].asset == whole + ":Body");
    fs::create_directories("Engine/Content/Pojazdy");
    fs::rename("build/asset-test/away.bppasset", fs::u8path("Engine/Content/Pojazdy/Mój samochód.bppasset"));
    assets.Refresh();
    // Scripts.
    {
        scene.BeginPlay();
        UWorld world(scene, nullptr);
        world.BeginPlay({});
        const auto before = scene.objects.size();
        auto* car = world.SpawnModel("Mój samochód", {0, 10, 0});
        CHECK(car && scene.objects.size() == before + 3 && car->GetActorLocation() == FVector(0, 11, 0));
        if (car) {
            car->SetActorLocation({50, 11, 0});
            world.Tick(.01f, true, true);
            CHECK(std::abs(scene.objects.back().data.position.x - 51) < 1e-3f);
            CHECK(car->SetMesh("large:Large") && car->ApplyMaterial("Red") && car->SetTexture("later") && !car->SetTexture("nothing") && car->AddBody(EBody::Dynamic));
            car->AddImpulse({0, 5, 0});
            CHECK(car->GetVelocity().Y > 0 && car->RemoveBody() && car->GetMotion() == EMotion::Disabled);
        }
        FActorSpawnParameters wheel;
        wheel.Mesh = whole + ":Wheel.L";
        auto* one = world.SpawnActor<AActor>({}, {}, wheel);
        CHECK(one && one->GetPrimitive() == EPrimitive::Model && !world.SpawnModel("nothing"));
        world.EndPlay();
        scene.StopPlay();
        CHECK(scene.objects.size() == before);
    }
    // Files of older versions.
    fs::create_directories("Engine/assets/texture");
    const auto old = BuildTextureFile(Picture(16, 16, 0).Pixels.data(), 16, 16);
    WriteBytes("Engine/assets/texture/grass.bc7", old);
    WriteBytes("Engine/Content/Old.scene", {'B', 'P', 'P'});
    assets.Refresh();
    std::string text;
    CHECK(assets.Find("grass.bc7") == "Engine/assets/texture/grass.bc7" && assets.Find("grass") == "Engine/assets/texture/grass.bc7" && assets.Scene("Old", text) && text == "BPP");
    CHECK(UAssetTools::ConvertOldFiles(message) == 2 && message.empty() && !fs::exists("Engine/assets/texture/grass.bc7") && !fs::exists("Engine/Content/Old.scene"));
    CHECK(assets.Find("grass.bc7") == "Engine/Content/Textures/grass.bppasset" && assets.Find("Engine/assets/texture/grass.bc7") == assets.Find("grass") && assets.Scene("Old.scene", text) && text == "BPP" && assets.Scene("Old", text));
    assets.SetTextureLoader({});
}
}
int main(int argc, char** argv) {
    NwxSetWorkers(std::min(4u, NwxWorkerLimit()));
    // Files of other programs: asset-tests <file>...
    if (argc > 1) {
        for (int i = 1; i < argc; ++i) {
            FModelData model;
            std::string message;
            const bool good = ReadModelFile(argv[i], model, message);
            size_t triangles = 0;
            glm::vec3 low(1e9f), high(-1e9f);
            for (const auto& c : good ? Corners(model) : std::vector<std::array<float, 8>>()) { ++triangles; low = glm::min(low, {c[0], c[1], c[2]}); high = glm::max(high, {c[0], c[1], c[2]}); }
            std::cout << argv[i] << ": " << (good ? "" : message) << " parts " << model.Parts.size() << ", meshes " << model.Meshes.size() << ", triangles " << triangles / 3 << ", materials " << model.Materials.size() << ", pictures " << model.Pictures.size() << ", size " << high.x - low.x << " " << high.y - low.y << " " << high.z - low.z;
            for (const auto& w : model.Warnings) std::cout << " | " << w;
            std::cout << "\n";
        }
        return 0;
    }
    // The test writes and deletes files in Engine/Content, so it never works in the folder of a project.
    const auto own = fs::temp_directory_path() / ("bpp-asset-test-" + std::to_string(GetCurrentProcessId()));
    const auto start = fs::current_path();
    fs::create_directories(own / "build/asset-test");
    fs::current_path(own);
    Packages();
    Contents();
    Formats();
    Manager();
    fs::current_path(start);
    std::error_code ignored;
    fs::remove_all(own, ignored);
    return Finish("Assets");
}
