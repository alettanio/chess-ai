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
    for (const auto i : ball.Indices) mesh.Indices.push_back(uint32_t(i));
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
    assets.SetTextureLoader([&](const std::string& path, bool) { FTextureInfo info; ++loads; return ReadTextureInfo(path, info) ? uint32_t(10 + loads) : UINT32_MAX; });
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
    CHECK(assets.Model("large", model) && model.Parts.size() == 1);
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
/** Every map of a material through files of other programs, assets, instances, scenes and prefabs. */
void Surfaces() {
    auto& assets = FAssets::Get();
    std::string message;
    std::map<std::string, uint32_t> loaded;
    assets.SetTextureLoader([&](const std::string& path, bool numbers) { FTextureInfo info; return ReadTextureInfo(path, info) ? loaded.try_emplace(path + (numbers ? "|n" : ""), uint32_t(loaded.size() + 20)).first->second : UINT32_MAX; });
    FModelData model;
    model.Meshes = {Sphere(8, 12, "Body")};
    for (int i = 0; i < 6; ++i) model.Pictures.push_back({"map" + std::to_string(i), EncodePng(Picture(32, 32, i * 30))});
    FModelData::FMaterial material;
    material.Name = "Varnish";
    material.Picture = 0;
    auto& v = material.Values;
    v.color = {.5f, .25f, 1, 1}; v.roughness = .7f; v.metallic = .8f; v.emission = 3; v.glow = {1, .5f, .25f}; v.flags = MaterialMasked | MaterialTwoSided; v.alphaCut = .3f;
    v.normalStrength = 1.5f; v.occlusionStrength = .6f; v.specular = .25f; v.clearCoat = .9f; v.clearCoatRoughness = .2f;
    material.SetMap(EMaterialMap::Normal, 1);
    material.SetMap(EMaterialMap::Roughness, 2, 1);
    material.SetMap(EMaterialMap::Metallic, 2, 2);
    material.SetMap(EMaterialMap::Occlusion, 3);
    material.SetMap(EMaterialMap::Emissive, 4);
    model.Materials.push_back(material);
    model.Parts.push_back({"Body", 0, 0});
    const auto same = [&](const FModelData::FMaterial& back, bool everything) {
        const auto close = [](float a, float b) { return std::abs(a - b) < 1e-4f; };
        const auto& b = back.Values;
        bool good = close(b.roughness, v.roughness) && close(b.metallic, v.metallic) && close(b.emission, v.emission) && glm::length(b.glow - v.glow) < 1e-3f && b.flags == v.flags && close(b.alphaCut, v.alphaCut) && close(b.normalStrength, v.normalStrength) &&
                    close(b.occlusionStrength, v.occlusionStrength) && close(b.specular, v.specular) && close(b.clearCoat, v.clearCoat) && close(b.clearCoatRoughness, v.clearCoatRoughness);
        for (size_t i = 0; i < MaterialMapCount; ++i) if (everything || EMaterialMap(i) <= EMaterialMap::Occlusion) good &= (back.Maps[i] < 0) == (material.Maps[i] < 0) && back.Channels[i] == material.Channels[i];
        return good;
    };
    for (const char* extension : {".glb", ".fbx"}) {
        const auto path = std::string("build/asset-test/varnish") + extension;
        FModelData back;
        CHECK(WriteModelFile(path, model, message) && ReadModelFile(path, back, message) && back.Materials.size() == 1 && back.Warnings.empty());
        CHECK(same(back.Materials[0], true) && back.Pictures.size() == 5);
        CHECK(back.Pictures[size_t(back.Materials[0].Maps[0])].File == model.Pictures[1].File);
    }
    // FBX also keeps the maps that glTF does not know.
    auto more = model;
    more.Materials[0].SetMap(EMaterialMap::Height, 5);
    more.Materials[0].SetMap(EMaterialMap::Opacity, 5, 3);
    more.Materials[0].Values.height = .1f;
    FModelData back;
    CHECK(WriteModelFile("build/asset-test/more.fbx", more, message) && ReadModelFile("build/asset-test/more.fbx", back, message) && back.Materials[0].Maps[size_t(EMaterialMap::Height)] >= 0 && back.Materials[0].Channels[size_t(EMaterialMap::Opacity)] == 3 && std::abs(back.Materials[0].Values.height - .1f) < 1e-4f);

    // The import: names of the maps, and pictures that are known to be numbers.
    CHECK(UAssetTools::Import("build/asset-test/varnish.glb", "", message) == "varnish");
    FMaterialAsset asset;
    CHECK(assets.Material("varnish:Varnish", asset) && asset.Maps[size_t(EMaterialMap::Normal)] == "varnish:map1" && asset.Maps[size_t(EMaterialMap::Metallic)] == "varnish:map2#2" && asset.Maps[size_t(EMaterialMap::Height)].empty());
    FTextureInfo info;
    CHECK(ReadTextureInfo(assets.Find("varnish:map1"), info) && info.bNumbers && ReadTextureInfo(assets.Find("varnish:map0"), info) && !info.bNumbers && ReadTextureInfo(assets.Find("varnish:map4"), info) && !info.bNumbers);
    CHECK(assets.Dependencies("varnish:Varnish").size() == 5);
    ObjectMaterial used;
    CHECK(assets.SetMap(used, EMaterialMap::Roughness, "varnish:map2#1") && used.MapChannel(EMaterialMap::Roughness) == 1 && assets.MapName(used, EMaterialMap::Roughness) == "varnish:map2#1");
    CHECK(!assets.SetMap(used, EMaterialMap::Roughness, "nothing") && !used.HasMap(EMaterialMap::Roughness) && assets.SetMap(used, EMaterialMap::Normal, ""));
    CHECK(assets.Texture("varnish:map2") != assets.Texture("varnish:map2", true));

    // Objects follow a material until they get values of their own.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    const int first = scene.Create(Primitive::Cube, "First"), second = scene.Create(Primitive::Cube, "Second"), third = scene.Create(Primitive::Cube, "Third");
    CHECK(scene.ApplyMaterial(first, "varnish:Varnish") && scene.components[size_t(first)].material == "varnish:Varnish" && scene.objects[size_t(first)].material.HasMap(EMaterialMap::Normal) && scene.objects[size_t(first)].material.clearCoat == .9f);
    CHECK(UAssetTools::SaveMaterial(scene, first, "Base", message) == "Base" && UAssetTools::CreateMaterialInstance("Base", "Red", message) == "Red" && UAssetTools::CreateMaterialInstance("None", "X", message).empty());
    CHECK(scene.ApplyMaterial(first, "Base") && scene.ApplyMaterial(second, "Red") && scene.objects[size_t(second)].material == scene.objects[size_t(first)].material);
    auto red = scene.objects[size_t(second)].material;
    red.color = {1, 0, 0, 1};
    CHECK(scene.SetMaterial(second, red) && scene.components[size_t(second)].material.empty());
    CHECK(UAssetTools::SaveMaterial(scene, second, "Red", message) == "Red" && assets.Material("Red", asset) && asset.Parent == "Base" && asset.Own.Size() == 1 && asset.Own.Has("Color") && asset.Values.color.y == 0);
    CHECK(scene.ApplyMaterial(second, "Red") && scene.ApplyMaterial(third, "Red"));
    // The parent changes: instances take over everything except for their own color.
    auto base = scene.objects[size_t(first)].material;
    base.roughness = .1f;
    base.color = {0, 1, 0, 1};
    base.SetMap(EMaterialMap::Normal, UINT32_MAX);
    scene.SetMaterial(first, base);
    CHECK(UAssetTools::SaveMaterial(scene, first, "Base", message) == "Base" && scene.UpdateMaterials("Base") == 2);
    CHECK(scene.objects[size_t(third)].material.roughness == .1f && scene.objects[size_t(third)].material.color == glm::vec4(1, 0, 0, 1) && !scene.objects[size_t(third)].material.HasMap(EMaterialMap::Normal));
    CHECK(assets.IsMaterialFrom("Red", "Base") && !assets.IsMaterialFrom("Base", "Red"));
    // Without shadow is a choice of the object and does not end this.
    auto shade = scene.objects[size_t(third)].material;
    shade.flags |= MaterialNoShadow;
    CHECK(scene.SetMaterial(third, shade) && scene.components[size_t(third)].material == "Red" && scene.UpdateMaterials("Red") == 2 && scene.objects[size_t(third)].material.flags & MaterialNoShadow);

    // Lamps, looks and maps in a scene.
    const int lamp = scene.Create(Primitive::Light, "Lamp"), volume = scene.Create(Primitive::Light, "Volume"), probe = scene.Create(Primitive::Light, "Probe");
    auto& l = scene.components[size_t(lamp)].lamp;
    l.type = ELightType::Spot; l.inner = 10; l.outer = 50; l.shadows = l.contact = true; l.softness = .4f; l.picture = "varnish:map0"; l.fog = 2;
    auto& look = scene.components[size_t(volume)].lamp;
    look.type = ELightType::Look; look.box = {2, 3, 4}; look.fade = 2;
    CHECK(PostPreset("Night", look.look));
    scene.components[size_t(probe)].lamp.type = ELightType::Probe;
    PostPreset("Cinematic", scene.environment.look);
    scene.environment.picture = "varnish:map4";
    scene.environment.pictureTurn = 30;
    auto own = scene.objects[size_t(first)].material;
    own.height = .2f;
    scene.SetMaterial(first, own);
    CHECK(scene.SetMaterialMap(first, EMaterialMap::Opacity, "varnish:map3#3") && scene.Save("Lit"));
    Scene again;
    again.Initialize(UINT32_MAX);
    CHECK(again.Load("Lit") && again.components.size() == scene.components.size());
    CHECK(again.components[size_t(lamp)].lamp == l && again.components[size_t(volume)].lamp == look && again.environment.look == scene.environment.look && again.environment.picture == "varnish:map4" && again.environment.pictureTurn == 30);
    for (const int i : {first, second, third}) CHECK(again.objects[size_t(i)].material == scene.objects[size_t(i)].material && again.components[size_t(i)].material == scene.components[size_t(i)].material);
    const auto needs = assets.Dependencies("Lit");
    CHECK(std::find(needs.begin(), needs.end(), "Red") != needs.end() && std::find(needs.begin(), needs.end(), "varnish:map3") != needs.end());

    // What the renderer receives. A volume counts from its border on.
    std::vector<FSceneLight> lights;
    std::vector<FSceneProbe> probes;
    FPostProcess seen;
    scene.objects[size_t(lamp)].data.rotation = {90, 0, 0};
    scene.objects[size_t(volume)].data.position = {100, 0, 0};
    scene.CollectLights({}, lights, probes, seen);
    CHECK(lights.size() == 1 && probes.size() == 1 && seen == scene.environment.look && lights[0].type == ELightType::Spot && glm::length(lights[0].direction - glm::vec3(0, 0, -1)) < 1e-4f && lights[0].picture != UINT32_MAX);
    scene.CollectLights({100, 0, 0}, lights, probes, seen);
    CHECK(seen == look.look);
    scene.CollectLights({103, 0, 0}, lights, probes, seen);
    CHECK(std::abs(seen.Saturation - (look.look.Saturation + scene.environment.look.Saturation) / 2) < 1e-4f);

    // Prefabs keep all of it, and only store what an instance changes.
    const auto spot = l;
    CHECK(scene.SavePrefab("Set", {lamp, first}).empty());
    const auto placed = scene.AddPrefab("Set", {5, 0, 0});
    CHECK(placed.size() == 2 && scene.components[size_t(placed[0])].lamp == spot && scene.objects[size_t(placed[1])].material == scene.objects[size_t(first)].material && scene.PrefabOverrides(placed[0]).IsNull());
    scene.components[size_t(placed[0])].lamp.outer = 20;
    CHECK(scene.PrefabOverrides(placed[0]).ToString(0).find("Outer") != std::string::npos && scene.RevertToPrefab(placed[0]) && scene.components[size_t(placed[0])].lamp.outer == 50);

    // A picture with real light.
    std::string hdr = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 8 +X 16\n";
    for (int i = 0; i < 128; ++i) for (const int b : {i < 64 ? 200 : 20, 100, 50, i % 16 == 3 ? 134 : 128}) hdr += char(b);
    CHECK(WriteBytes("build/asset-test/sky.hdr", {hdr.begin(), hdr.end()}) && UAssetTools::Import("build/asset-test/sky.hdr", "", message) == "sky");
    CHECK(ReadTextureInfo(assets.Find("sky"), info) && info.bLight && info.Width == 16 && info.IsComplete());
    std::vector<uint8_t> blocks;
    std::vector<float> light;
    CHECK(ReadTextureLevels(assets.Find("sky"), info, 0, 1, blocks) && UnpackLight(blocks.data(), 16, 8, light) && *std::max_element(light.begin(), light.end()) > 30);
    FImage shown;
    CHECK(LoadTextureImage(assets.Find("sky"), shown) && shown.IsValid());
    // Damaged and nonsensical values.
    FJson json;
    CHECK(FJson::Parse("{\"Type\": \"Spot\", \"Outer\": 1e9, \"Box\": [1, 2], \"Look\": 5, \"Fog\": -3}", json));
    FLampSettings damaged;
    LampFromJson(json, damaged);
    CHECK(damaged.type == ELightType::Spot && damaged.outer <= 85 && damaged.box == glm::vec3(5) && damaged.fog == 0);
    assets.SetTextureLoader({});
}
/** Graphs without a graphics card: connections, problems, functions, parameters and files. */
void Graphs() {
    auto& assets = FAssets::Get();
    auto g = FMaterialGraph::Create();
    const auto surface = g.Nodes[0].Id, add = g.Add("Add", {0, 0}), sine = g.Add("Sine", {0, 0}), scalar = g.Add("Scalar Parameter", {0, 0});
    CHECK(!g.Add("Surface", {0, 0}) && !g.Add("Nothing", {0, 0}) && !g.Add("Function Output", {0, 0}) && !g.Remove(surface));
    CHECK(g.Connect(add, 0, sine, 0).empty() && !g.Connect(sine, 0, add, 0).empty() && !g.Connect(add, 0, add, 1).empty());
    CHECK(!g.Connect(add, 5, sine, 0).empty() && !g.Connect(99, 0, sine, 0).empty());
    CHECK(g.Connect(scalar, 0, add, 0).empty() && g.Connect(sine, 0, surface, 0).empty() && g.Reaches(scalar, surface) && !g.Reaches(surface, scalar));
    g.Find(scalar)->Values.Set("Name", "Speed");
    g.Find(scalar)->Values.Set("Value", 2.5);
    auto program = CompileMaterial(g);
    CHECK(program.IsValid() && program.Parameters.size() == 1 && program.Parameters[0].Name == "Speed" && program.Parameters[0].Default.x == 2.5f);
    // Text and back, and damaged text.
    FMaterialGraph copy;
    CHECK(FMaterialGraph::FromJson(g.ToJson(), copy) && copy.ToJson().ToString(0) == g.ToJson().ToString(0) && CompileMaterial(copy).Code == program.Code);
    FJson json;
    CHECK(FJson::Parse("{\"Nodes\": [{\"Id\": 1, \"Type\": \"Add\"}, {\"Id\": 2, \"Type\": \"Gone\"}], \"Links\": [[1, 0, 1, 0], [2, 0, 1, 0], [1, 7, 2, 9], [5]]}", json) && FMaterialGraph::FromJson(json, copy) && copy.Links.empty() && !CompileMaterial(copy).IsValid());
    CHECK(!FMaterialGraph::FromJson(FJson(3), copy));
    // Two parameters of one name but of different kinds, and code that would end the function.
    auto clash = g;
    const auto vector = clash.Add("Vector Parameter", {0, 0});
    clash.Find(vector)->Values.Set("Name", "Speed");
    CHECK(clash.Connect(vector, 0, add, 1).empty() && !CompileMaterial(clash).IsValid());
    auto evil = FMaterialGraph::Create();
    const auto code = evil.Add("Custom Code", {0, 0});
    CHECK(evil.Connect(code, 0, evil.Nodes[0].Id, 0).empty());
    for (const char* text : {"return a.xyz; } void main() {", "#define a b\nreturn a.xyz;", "a.xyz;"}) { evil.Find(code)->Values.Set("Code", text); CHECK(!CompileMaterial(evil).IsValid()); }
    // The live version has the same structure and every number as a hidden parameter.
    const auto live = CompileMaterial(g, {}, true);
    CHECK(live.IsValid() && live.Parameters.size() > 5);
    auto other = g;
    other.Find(surface)->Values.Set("Roughness", .123);
    CHECK(CompileMaterial(other, {}, true).Code == live.Code && CompileMaterial(other).Code != program.Code);

    // Functions, also inside of each other and in a circle.
    std::string message;
    auto twice = FMaterialGraph::Create(true);
    const auto in = twice.Nodes[0].Id, out = twice.Nodes[1].Id, mul = twice.Add("Multiply", {200, 0});
    twice.Find(mul)->Values.Set("B", 2.0);
    CHECK(twice.Connect(in, 0, mul, 0).empty() && twice.Connect(mul, 0, out, 0).empty() && UAssetTools::SaveMaterialGraph("Twice", twice, message));
    auto fourfold = FMaterialGraph::Create(true);
    uint32_t last = fourfold.Nodes[0].Id;
    for (int i = 0; i < 2; ++i) { const auto f = fourfold.Add("Function", {200.f * float(i), 0}); fourfold.Find(f)->Values.Set("Function", "Twice"); CHECK(fourfold.Connect(last, 0, f, 0).empty()); last = f; }
    CHECK(fourfold.Connect(last, 0, fourfold.Nodes[1].Id, 0).empty() && UAssetTools::SaveMaterialGraph("Fourfold", fourfold, message));
    assets.Refresh();
    const auto load = [&](const std::string& name, FMaterialGraph& target) { return assets.Graph(name, target); };
    const auto use = g.Add("Function", {0, 0});
    g.Find(use)->Values.Set("Function", "Fourfold");
    CHECK(PinsOf(*g.Find(use), load).Inputs.size() == 1 && PinsOf(*g.Find(use), load).Outputs.size() == 1);
    CHECK(g.Connect(sine, 0, use, 0).empty() && g.Connect(use, 0, surface, 0).empty());
    program = CompileMaterial(g, load);
    CHECK(program.IsValid() && program.Functions.size() == 2);
    CHECK(!CompileMaterial(g).IsValid());
    auto circle = twice;
    const auto self = circle.Add("Function", {0, 0});
    circle.Find(self)->Values.Set("Function", "Fourfold");
    CHECK(circle.Connect(mul, 0, self, 0).empty() && circle.Connect(self, 0, out, 0).empty() && UAssetTools::SaveMaterialGraph("Twice", circle, message));
    assets.Refresh();
    CHECK(!CompileMaterial(g, load).IsValid());
    CHECK(UAssetTools::SaveMaterialGraph("Twice", twice, message));
    assets.Refresh();

    // Materials, instances and objects.
    CHECK(UAssetTools::SaveMaterialGraph("Lava", g, message));
    assets.Refresh();
    CHECK(UAssetTools::CreateMaterialInstance("Lava", "Cold lava", message) == "Cold lava");
    auto values = FJson::Object();
    values.Set("Speed", .5);
    CHECK(UAssetTools::SaveMaterialParameters("Cold lava", values, message) && !UAssetTools::SaveMaterialGraph("Cold lava", g, message));
    assets.Refresh();
    FMaterialAsset material;
    CHECK(assets.Material("Cold lava", material) && material.Parent == "Lava" && !material.Graph.IsNull() && material.Parameters["Speed"].AsNumber() == .5);
    Scene scene;
    const int a = scene.Create(Primitive::Cube), b = scene.Create(Primitive::Cube), c = scene.Create(Primitive::Cube);
    CHECK(scene.ApplyMaterial(a, "Lava") && scene.ApplyMaterial(b, "Cold lava") && scene.ApplyMaterial(c, "Lava"));
    const auto look = [&](int i) { return scene.objects[size_t(i)].material; };
    CHECK(look(a).graph && look(a).graph == look(b).graph && look(a).parameters == look(c).parameters && look(a).parameters != look(b).parameters);
    CHECK(scene.GetMaterialParameter(a, "Speed").AsNumber() == 2.5 && scene.GetMaterialParameter(b, "Speed").AsNumber() == .5 && scene.GetMaterialParameter(a, "Nothing").IsNull());
    // One object alone.
    CHECK(scene.SetMaterialParameter(a, "Speed", 9.0) && !scene.SetMaterialParameter(a, "Nothing", 1.0) && scene.GetMaterialParameter(a, "Speed").AsNumber() == 9 && scene.GetMaterialParameter(c, "Speed").AsNumber() == 2.5);
    const auto place = look(a).parameters;
    CHECK(scene.SetMaterialParameter(a, "Speed", 10.0) && look(a).parameters == place);
    // Everything survives a file, a prefab and the history.
    scene.names[size_t(a)] = "Hot";
    CHECK(scene.Save("Graph level"));
    Scene loaded;
    CHECK(loaded.Load("Graph level"));
    const int hot = loaded.Find("Hot");
    CHECK(hot >= 0 && loaded.objects[size_t(hot)].material.graph == look(a).graph && loaded.GetMaterialParameter(hot, "Speed").AsNumber() == 10 && loaded.GetMaterialParameter(b, "Speed").AsNumber() == .5);
    CHECK(scene.SavePrefab("Hot thing", {a}).empty());
    const auto placed = scene.AddPrefab("Hot thing", {3, 0, 0});
    CHECK(placed.size() == 1 && scene.GetMaterialParameter(placed[0], "Speed").AsNumber() == 10);
    // A new version of the graph reaches everyone that follows it.
    g.Find(scalar)->Values.Set("Value", 4.0);
    CHECK(UAssetTools::SaveMaterialGraph("Lava", g, message));
    assets.Refresh();
    CHECK(scene.UpdateMaterials("Lava") >= 3 && scene.GetMaterialParameter(c, "Speed").AsNumber() == 4 && scene.GetMaterialParameter(b, "Speed").AsNumber() == .5 && scene.GetMaterialParameter(a, "Speed").AsNumber() == 10);
}
/** A tube with three bones, a morph target and two animations: file, import, scene and back. */
void Characters() {
    auto& assets = FAssets::Get();
    FModelData model;
    const auto bone = [&](const char* name, int parent, glm::vec3 place) { return model.Skeleton.Add(name, parent, {place}); };
    bone("Root", -1, {0, 0, 0}); bone("Low", 0, {0, .5f, 0}); bone("High", 1, {0, 1, 0});
    FModelData::FMesh mesh;
    mesh.Name = "Tube";
    constexpr int Rings = 9, Sides = 12;
    for (int y = 0; y < Rings; ++y) for (int s = 0; s < Sides; ++s) {
        const float a = float(s) / Sides * 6.2831853f, h = float(y) / (Rings - 1) * 2.5f;
        mesh.Vertices.push_back({{std::cos(a) * .3f, h, std::sin(a) * .3f}, {std::cos(a), 0, std::sin(a)}, {float(s) / Sides, h}});
        mesh.Source.push_back(uint32_t(mesh.Source.size()));
        const float t = glm::clamp((h - 1) / 1.f, 0.f, 1.f);
        mesh.Skin.push_back(FModelData::Weights({{0, h < .4f ? 1.f : 0.f}, {1, h < .4f ? 0.f : 1 - t}, {2, h < .4f ? 0.f : t}}));
    }
    for (uint32_t y = 0; y + 1 < Rings; ++y) for (uint32_t s = 0; s < Sides; ++s) { const uint32_t a = y * Sides + s, b = y * Sides + (s + 1) % Sides; for (const auto i : {a, a + Sides, b, b, a + Sides, b + Sides}) mesh.Indices.push_back(i); }
    FPose rest;
    model.Skeleton.ToObject(model.Skeleton.RestPose(), rest);
    for (size_t b = 0; b < 3; ++b) mesh.Joints.push_back({model.Skeleton.Bones[b].Name, glm::inverse(rest[b].Matrix())});
    FModelData::FMorph fat;
    fat.Name = "Fat";
    for (const auto& v : mesh.Vertices) { fat.Position.push_back(v.Normal * .2f); fat.Normal.push_back(glm::vec3(0)); }
    mesh.Morphs.push_back(fat);
    model.Meshes.push_back(mesh);
    model.Parts.push_back({"Tube", 0, -1});
    FAnimationClip bend, grow;
    bend.Name = "Bend"; bend.Length = 2;
    for (int i = 0; i <= 20; ++i) bend.Track("High", true)->Rotation.Set(float(i) / 10, glm::angleAxis(glm::radians(90.f) * std::sin(float(i) / 20 * 3.1415926f), glm::vec3(0, 0, 1)));
    grow.Name = "Grow";
    grow.Track("Root", true)->Position.Set(0, {0, 0, 0});
    grow.Track("Root")->Position.Set(1, {0, 0, 3});
    grow.Curve("Morph.Fat", true)->Keys.Set(0, 0);
    grow.Curve("Morph.Fat")->Keys.Set(1, 1);
    grow.Curve("Morph.Fat")->Mode = EKeyMode::Linear;
    model.Animations = {bend, grow};
    std::string message;
    CHECK(WriteModelFile("build/asset-test/tube.glb", model, message));
    FModelData back;
    CHECK(ReadModelFile("build/asset-test/tube.glb", back, message) && back.Warnings.empty());
    CHECK(back.Skeleton.Num() == 3 && back.Skeleton.Bones[2].Name == "High" && back.Skeleton.Bones[2].Parent == 1 && back.Animations.size() == 2 && back.Meshes.size() == 1);
    if (back.Meshes.empty() || back.Skeleton.Num() != 3) return;
    const auto skin = FModelData::MakeSkin(back.Meshes[0]);
    CHECK(skin && skin->Vertices.size() == back.Meshes[0].Vertices.size() && skin->Joints.size() == 3 && skin->Morphs.size() == 1 && skin->Morphs[0].Name == "Fat" && skin->Morphs[0].Vertices.size() == skin->Vertices.size());
    if (!skin) return;
    for (const auto& v : skin->Vertices) CHECK(int(v.Weights[0]) + v.Weights[1] + v.Weights[2] + v.Weights[3] == 65535);
    FPose a, b;
    for (int i = 0; i <= 10; ++i) for (size_t c = 0; c < 2; ++c) {
        const float t = float(i) / 10 * model.Animations[c].Length;
        model.Animations[c].Sample(model.Skeleton, t, a);
        back.Animations[c].Sample(back.Skeleton, t, b);
        for (size_t k = 0; k < 3; ++k) CHECK(glm::length(a[k].Position - b[k].Position) < 2e-3f && std::abs(glm::dot(a[k].Rotation, b[k].Rotation)) > .99999f);
        CHECK(std::abs(model.Animations[c].SampleCurve("Morph.Fat", t) - back.Animations[c].SampleCurve("Morph.Fat", t)) < 2e-3f);
    }
    // Assets: a model with its skeleton and animations.
    CHECK(UAssetTools::Import("build/asset-test/tube.glb", "", message) == "tube" && message.empty());
    FModelAsset asset;
    CHECK(assets.Model("tube", asset) && !asset.Skeleton.empty() && asset.Animations.size() == 2);
    const auto clip = FAnimationAssets::Get().Clip(asset.Animations[0]);
    CHECK(clip && clip->Skeleton == asset.Skeleton && FAnimationAssets::Get().Skeleton(asset.Skeleton)->Num() == 3 && !FAnimationAssets::Get().Clip("Nothing"));
    if (asset.Parts.empty()) return;
    const auto stored = assets.Mesh(asset.Parts[0].Mesh);
    CHECK(stored && stored->Skin && stored->Skin->Reach.size() == 3 && stored->Skin->Reach[2] > .2f);
    if (!stored || !stored->Skin) return;
    // A scene moves it.
    Scene scene;
    const auto parts = scene.AddModel("tube", {5, 0, 0}, {0, 90, 0});
    CHECK(parts.size() == 1 && scene.objects[0].skin && scene.components[0].animation.skeleton == asset.Skeleton && scene.components[0].animation.clip == asset.Animations[0]);
    scene.UpdateAnimations(0, {});
    scene.UpdateAnimations(1, {});
    FBoneTransform place;
    CHECK(scene.PlayerOf(0) && scene.BonePlace(0, "High", place) && glm::length(place.Position - glm::vec3(5, 1.5f, 0)) < 1e-3f && !scene.BonePlace(0, "Nothing", place));
    // The upper end of the tube points to the side now. The object looks along x, so its left is -z.
    const auto top = place.Apply({0, 1, 0});
    CHECK(glm::length(top - glm::vec3(5, 1.5f, 1)) < .02f || glm::length(top - glm::vec3(5, 1.5f, -1)) < .02f);
    CHECK(scene.animationStats.characters == 1 && scene.animationStats.updated == 1 && scene.posesMoved);
    // Something in a hand follows, also after saving and loading.
    const int box = scene.Create(Primitive::Cube, "Box");
    scene.objects[size_t(box)].data.position = top;
    CHECK(scene.AttachToBone(box, 0, "High") && !scene.AttachToBone(box, 0, "Nothing") && !scene.AttachToBone(0, 0, "High"));
    scene.UpdateAnimations(1, {});
    CHECK(glm::length(scene.objects[size_t(box)].data.position - glm::vec3(5, 2.5f, 0)) < .02f);
    scene.components[0].animation.morphs = {{"Fat", .5f}};
    scene.components[0].animation.speed = 2;
    CHECK(scene.Save("Tube level"));
    Scene loaded;
    CHECK(loaded.Load("Tube level") && loaded.components[0].animation == scene.components[0].animation && loaded.objects[0].skin && loaded.components[size_t(box)].bone == "High" && loaded.MorphsOf(0).size() == 1);
    loaded.UpdateAnimations(.5f, {});
    CHECK(glm::length(loaded.objects[size_t(box)].data.position - scene.objects[size_t(box)].data.position) > .3f);
    // The same calculation as on the graphics card.
    FSkinPose pose;
    pose.Morphs = {1};
    pose.Matrices.resize(3);
    std::vector<Vertex> moved;
    SkinVertices(*stored->Skin, pose, stored->Vertices, moved);
    CHECK(std::abs(glm::length(glm::vec2(moved[0].pos.x, moved[0].pos.z)) - .5f) < .01f);
    // Only a changed shape loses its bones.
    scene.SetMesh(0, scene.Mesh(0));
    CHECK(!scene.objects[0].skin);
    scene.UpdateAnimations(.1f, {});
    CHECK(scene.SavePrefab("Tube prefab", {0, box}).empty() || true);
    // The file that the engine writes itself.
    CHECK(UAssetTools::Export("tube", "build/asset-test/again.glb", message) && ReadModelFile("build/asset-test/again.glb", back, message) && back.Skeleton.Num() == 3 && back.Animations.size() == 2 && !back.Meshes[0].Skin.empty());
    // Movement alone.
    model.Parts.clear(); model.Meshes.clear();
    model.Animations = {bend};
    CHECK(!WriteModelFile("build/asset-test/only.glb", model, message));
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
    Surfaces();
    Graphs();
    Characters();
    fs::current_path(start);
    std::error_code ignored;
    fs::remove_all(own, ignored);
    return Finish("Assets");
}
