// Parents and children, prefabs with instances, overrides, variants and prefabs in prefabs, and assets that keep their number.
#include "Check.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Gameplay/World.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/SceneFile.hpp"
#include <filesystem>
#include <sstream>
namespace fs = std::filesystem;
using namespace BPP::SceneEditor;

namespace {
bool Close(glm::vec3 a, glm::vec3 b, float tolerance = .01f) { return glm::length(a - b) < tolerance; }
ObjectData& At(Scene& scene, const std::string& name) { return scene.objects[size_t(scene.Find(name))].data; }
int Make(Scene& scene, const std::string& name, glm::vec3 position, Primitive kind = Primitive::Cube) { const int i = scene.Create(kind, name); scene.objects[size_t(i)].data.position = position; return i; }

void Hierarchy() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    const int car = Make(scene, "Car", {10, 0, 0}), wheel = Make(scene, "Wheel", {12, 0, 0}), cap = Make(scene, "Cap", {13, 0, 0});
    CHECK(scene.SetParent(wheel, car) && scene.SetParent(cap, wheel));
    CHECK(!scene.SetParent(car, cap) && !scene.SetParent(car, car) && scene.ParentOf(cap) == wheel && scene.ParentOf(car) == -1);
    CHECK((scene.TreeOf(car) == std::vector<int>{car, wheel, cap}) && scene.ChildrenOf(car).size() == 1);
    At(scene, "Car").position = {0, 5, 0};
    At(scene, "Car").rotation = {0, 90, 0};
    scene.UpdateHierarchy();
    CHECK(Close(At(scene, "Wheel").position, {0, 5, -2}) && Close(At(scene, "Cap").position, {0, 5, -3}));
    At(scene, "Wheel").position = {0, 5, -4};
    scene.UpdateHierarchy();
    CHECK(Close(At(scene, "Cap").position, {0, 5, -5}));
    // Child and parent moved together: nothing moves twice.
    for (const char* name : {"Car", "Wheel", "Cap"}) At(scene, name).position += glm::vec3(1, 0, 0);
    scene.UpdateHierarchy();
    scene.UpdateHierarchy();
    CHECK(Close(At(scene, "Cap").position, {1, 5, -5}));
    At(scene, "Car").scale = glm::vec3(2);
    scene.UpdateHierarchy();
    CHECK(Close(At(scene, "Wheel").position, {1, 5, -8}) && Close(At(scene, "Cap").scale, glm::vec3(2)));
    // Saved with the scene, copied as a whole, and children move up when their parent is removed.
    std::stringstream text;
    SceneFile::Write(scene, text, [](uint32_t) { return std::string(); });
    Scene read;
    CHECK(SceneFile::Read(read, text, [](const std::string&) { return UINT32_MAX; }) && read.ParentOf(read.Find("Cap")) == read.Find("Wheel"));
    for (const int i : scene.TreeOf(car)) scene.Select(i, true);
    CHECK(scene.DuplicateSelected() == 3);
    const int copy = scene.Find("Cap.1");
    CHECK(copy >= 0 && scene.ParentOf(copy) == scene.Find("Wheel.1") && scene.ParentOf(scene.Find("Wheel.1")) == scene.Find("Car.1"));
    scene.Remove(scene.Find("Wheel"));
    CHECK(scene.ParentOf(scene.Find("Cap")) == scene.Find("Car"));
}
void Prefabs() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    const int lamp = Make(scene, "Lamp", {5, 0, 5}, Primitive::Cylinder), bulb = Make(scene, "Bulb", {5, 2, 5}, Primitive::Light);
    scene.SetParent(bulb, lamp);
    scene.components[size_t(lamp)].scripts.push_back({"Blink", true, {{"Speed", BppValue(2.0)}, {"Label", BppValue("a \"b\"")}}});
    scene.AddBody(lamp, EBodyKind::Static);
    scene.objects[size_t(lamp)].material.roughness = .2f;
    CHECK(scene.SavePrefab("Things/Lamp", {lamp}).empty() && scene.components[size_t(bulb)].prefab.asset == "Things/Lamp" && FAssets::TypeOf(FAssets::Get().Find("Things/Lamp")) == EAssetType::Prefab);
    const auto second = scene.AddPrefab("Things/Lamp", {0, 0, -5}, {0, 90, 0});
    CHECK(second.size() == 2 && Close(scene.objects[size_t(second[1])].data.position, {0, 2, -5}) && scene.ParentOf(second[1]) == second[0]);
    if (second.size() != 2) return;
    const auto& script = scene.components[size_t(second[0])].scripts;
    CHECK(script.size() == 1 && script[0].values.size() == 2 && script[0].values[1].second.AsString() == "a \"b\"" && scene.components[size_t(second[0])].body.motion == BPP::Physics::Motion::Static && scene.objects[size_t(second[0])].material.roughness == .2f);
    CHECK(scene.PrefabOverrides(second[0]).IsNull() && scene.PrefabOverrides(second[1]).IsNull() && scene.PrefabOverrides(lamp).IsNull());

    // One instance gets a change of its own, then the prefab changes.
    scene.components[size_t(second[1])].power = 50;
    scene.components[size_t(second[0])].scripts[0].values[0].second = BppValue(9.0);
    CHECK(scene.PrefabOverrides(second[1]).Size() == 1 && scene.PrefabOverrides(second[0])["Scripts"]["Blink"]["Values"]["Speed"].AsNumber() == 9);
    scene.components[size_t(bulb)].power = 20;
    scene.components[size_t(bulb)].range = 33;
    scene.components[size_t(lamp)].scripts[0].values[1].second = BppValue("new");
    scene.objects[size_t(bulb)].data.position = {5, 3, 5};
    scene.UpdateHierarchy();
    CHECK(scene.ApplyToPrefab(bulb).empty());
    CHECK(scene.components[size_t(second[1])].power == 50 && scene.components[size_t(second[1])].range == 33 && Close(scene.objects[size_t(second[1])].data.position, {0, 3, -5}));
    CHECK(scene.components[size_t(second[0])].scripts[0].values[0].second.AsFloat() == 9 && scene.components[size_t(second[0])].scripts[0].values[1].second.AsString() == "new");

    // A scene stores only the differences, and takes over what changed in the prefab meanwhile.
    CHECK(scene.Save("Level"));
    Scene other;
    other.Initialize(UINT32_MAX);
    const auto alone = other.AddPrefab("Things/Lamp", {});
    other.components[size_t(alone[0])].body.friction = .9f;
    const int shade = Make(other, "Shade", {0, 4, 0}, Primitive::Cone);
    other.SetParent(shade, alone[0]);
    CHECK(other.SavePrefab("Things/Lamp", {alone[0]}).empty());
    Scene again;
    CHECK(again.Load("Level"));
    size_t shades = 0, links = 0;
    for (size_t i = 0; i < again.components.size(); ++i) { shades += again.components[i].kind == Primitive::Cone; links += again.components[i].prefab.asset == "Things/Lamp"; if (again.components[i].kind == Primitive::Cylinder) CHECK(again.components[i].body.friction == .9f); }
    CHECK(shades == 2 && links == 6);
    const int bright = again.Find(scene.names[size_t(second[1])]);
    CHECK(bright >= 0 && again.components[size_t(bright)].power == 50);
    CHECK(again.RevertToPrefab(bright) && again.components[size_t(bright)].power == 20 && again.PrefabOverrides(bright).IsNull());
    CHECK(again.UnpackPrefab(bright) && again.components[size_t(bright)].prefab.asset.empty() && !again.UnpackPrefab(bright));
    // A part that the prefab loses disappears from its instances.
    other.Remove(other.Find("Shade"));
    CHECK(other.ApplyToPrefab(alone[0]).empty());
    again.UpdatePrefabs("Things/Lamp", FJson());
    CHECK(again.Load("Level"));
    shades = 0;
    for (const auto& component : again.components) shades += component.kind == Primitive::Cone;
    CHECK(shades == 0);
}
void Nested() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    // A street with two lamps, one of them brighter.
    const int street = Make(scene, "Street", {0, 0, 0}, Primitive::Plane);
    const auto a = scene.AddPrefab("Things/Lamp", {-3, 0, 0}), b = scene.AddPrefab("Things/Lamp", {3, 0, 0});
    scene.SetParent(a[0], street);
    scene.SetParent(b[0], street);
    scene.components[size_t(b[1])].power = 70;
    CHECK(scene.SavePrefab("Things/Street", {street}).empty() && scene.components[size_t(b[1])].prefab.asset == "Things/Street");
    CHECK(FAssets::Get().Dependencies("Things/Street") == std::vector<std::string>{"Things/Lamp"} && FAssets::Get().Referencers("Things/Lamp") == (std::vector<std::string>{"Level", "Things/Street"}));
    // The lamp changes, so every street does.
    Scene lamps;
    lamps.Initialize(UINT32_MAX);
    const auto lamp = lamps.AddPrefab("Things/Lamp", {});
    lamps.components[size_t(lamp[1])].range = 77;
    lamps.components[size_t(lamp[1])].power = 21;
    lamps.SetParent(Make(lamps, "Hat", {0, 6, 0}, Primitive::Sphere), lamp[0]);
    CHECK(lamps.ApplyToPrefab(lamp[0]).empty());
    Scene town;
    town.Initialize(UINT32_MAX);
    const auto placed = town.AddPrefab("Things/Street", {100, 0, 0});
    CHECK(placed.size() == 7);
    float powers = 0;
    size_t hats = 0;
    for (const int i : placed) { const auto& c = town.components[size_t(i)]; if (c.kind == Primitive::Light) { powers += c.power; CHECK(c.range == 77); } if (c.kind == Primitive::Sphere) { ++hats; CHECK(std::abs(std::abs(town.objects[size_t(i)].data.position.x - 100) - 3) < .01f && std::abs(town.objects[size_t(i)].data.position.y - 6) < .01f); } }
    CHECK(powers == 91 && hats == 2);
    // Applying keeps the connection to the inner prefab.
    CHECK(town.ApplyToPrefab(placed[0]).empty() && FAssets::Get().Dependencies("Things/Street") == std::vector<std::string>{"Things/Lamp"});
    // A variant: an instance that is saved as a prefab of its own.
    const auto base = town.AddPrefab("Things/Lamp", {0, 0, 50});
    town.objects[size_t(base[0])].material.metallic = 1;
    CHECK(town.SavePrefab("Things/GoldLamp", {base[0]}).empty());
    lamps.components[size_t(lamp[1])].range = 5;
    CHECK(lamps.ApplyToPrefab(lamp[0]).empty());
    const auto gold = town.AddPrefab("Things/GoldLamp", {0, 0, 60});
    CHECK(gold.size() == 3 && town.objects[size_t(gold[0])].material.metallic == 1);
    for (const int i : gold) if (town.components[size_t(i)].kind == Primitive::Light) CHECK(town.components[size_t(i)].range == 5);
    CHECK(town.AddPrefab("Things/None", {}).empty() && !town.SavePrefab("Things/X", {}).empty());
}
void Shapes() {
    // An edited mesh, modifiers and joints travel with the prefab.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    const int box = Make(scene, "Box", {0, 0, 0}), ball = Make(scene, "Ball", {0, 2, 0}, Primitive::Sphere);
    auto mesh = std::make_shared<EditMesh>(*scene.Mesh(box));
    for (auto& v : mesh->vertices) v.pos.x *= 3;
    CHECK(scene.SetMesh(box, mesh));
    scene.AddModifier(box, "Array");
    scene.SetModifierOption(box, 0, "Count", 4);
    scene.AddBody(box, EBodyKind::Dynamic);
    scene.AddBody(ball, EBodyKind::Dynamic);
    scene.SetParent(ball, box);
    CHECK(scene.Connect(BPP::Physics::JointType::Hinge, box, ball, {0, 1, 0}, {1, 0, 0}) != 0);
    CHECK(scene.SavePrefab("Machine", {box}).empty());
    const auto copy = scene.AddPrefab("Machine", {0, 0, 20});
    CHECK(copy.size() == 2 && scene.objects[size_t(copy[0])].vertices.size() == scene.objects[size_t(box)].vertices.size() && scene.world.JointCount() == 2 && scene.PrefabOverrides(copy[0]).IsNull());
    CHECK(scene.ModifierOption(copy[0], 0, "Count").AsInt() == 4);
}
void Sizes() {
    // The cubes of a new scene are smaller than the ones that are added later.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    CHECK(scene.SavePrefab("Small", {0}).empty());
    const auto copy = scene.AddPrefab("Small", {0, 5, 0});
    CHECK(copy.size() == 1 && scene.components[size_t(copy[0])].half == scene.components[0].half && scene.PrefabOverrides(copy[0]).IsNull());
    float widest = 0;
    for (const auto& vertex : scene.objects[size_t(copy[0])].vertices) widest = std::max(widest, vertex.pos.x);
    CHECK_NEAR(widest, scene.components[0].half.x, 1e-4);
}
void Spawning() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.gravity = {};
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.BeginPlay({});
    auto* street = world.SpawnPrefab("Things/Street", {0, 0, 30});
    CHECK(street && street->GetClassName() == "AActor" && street->GetAttachedActors().size() == 2);
    if (street) {
        auto* lamp = street->GetAttachedActors()[0];
        const auto place = lamp->GetActorLocation();
        street->SetActorLocation({0, 10, 30});
        world.Tick(1.f / 60, true, true);
        CHECK(lamp->GetActorLocation().Equals(place + FVector(0, 10, 0), .01f));
        const auto count = scene.objects.size();
        street->DestroyWithChildren();
        world.Tick(1.f / 60, true, true);
        CHECK(scene.objects.size() == count - 7);
    }
    CHECK(!world.SpawnPrefab("Nothing", {}));
    world.EndPlay();
    scene.StopPlay();
}
void Numbers() {
    auto& assets = FAssets::Get();
    const auto id = assets.IdOf("Things/Lamp");
    CHECK(id.IsValid() && assets.NameOfId(id) == "Things/Lamp" && assets.IdOf("Level") != id && !assets.IdOf("Nothing").IsValid());
    // Saving again keeps the number.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    const auto lamp = scene.AddPrefab("Things/Lamp", {});
    CHECK(scene.ApplyToPrefab(lamp[0]).empty() && assets.IdOf("Things/Lamp") == id);
    // Renamed: old names still work, in scenes and in other prefabs.
    CHECK(assets.Move("Things/Lamp", "Lights/Tall lamp").empty() && assets.IdOf("Lights/Tall lamp") == id && assets.NameOf(assets.Find("Things/Lamp")) == "Lights/Tall lamp");
    CHECK(!assets.Move("Nothing", "X").empty() && !assets.Move("Level", "Machine").empty() && !assets.Move("Level", "../X").empty() && !assets.Move("Level", "a:b").empty());
    Scene town;
    town.Initialize(UINT32_MAX);
    CHECK(town.AddPrefab("Things/Street", {}).size() == 7 && town.Load("Level") && assets.Missing().empty());
    // Moved by Windows while nobody looked, and once more.
    fs::rename(fs::u8path(FProject::Get().Content("Lights/Tall lamp.bppasset")), fs::u8path(FProject::Get().Content("Moved.bppasset")));
    assets.Refresh();
    CHECK(assets.NameOf(assets.Find("Things/Lamp")) == "Moved" && assets.NameOf(assets.Find("Lights/Tall lamp")) == "Moved" && assets.IdOf("Moved") == id);
    // A new asset with the old name wins.
    CHECK(assets.Duplicate("Moved", "Things/Lamp").empty() && assets.NameOf(assets.Find("Things/Lamp")) == "Things/Lamp" && assets.IdOf("Things/Lamp") != id && !assets.Duplicate("Moved", "Things/Lamp").empty());
    const auto unused = assets.Unused({"Level"});
    CHECK(std::find(unused.begin(), unused.end(), "Machine") != unused.end() && std::find(unused.begin(), unused.end(), "Things/Lamp") == unused.end() && std::find(unused.begin(), unused.end(), "Level") == unused.end());
    fs::remove(fs::u8path(FProject::Get().Content("Things/Lamp.bppasset")));
    fs::remove(fs::u8path(FProject::Get().Content("Moved.bppasset")));
    assets.Refresh();
    const auto missing = assets.Missing();
    CHECK(!missing.empty() && missing[0].second == "Things/Lamp");
    // Without the prefab the objects stay as they were saved.
    CHECK(town.Load("Level") && town.Find("Lamp") >= 0);
}
/** Several levels and a prefab are open at the same time. */
void Documents() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    const int post = Make(scene, "Post", {0, 0, 0}, Primitive::Cylinder), sign = Make(scene, "Sign", {0, 2, 0});
    scene.SetParent(sign, post);
    CHECK(scene.SavePrefab("Sign", {post}).empty());
    const auto other = scene.AddPrefab("Sign", {5, 0, 0});
    CHECK(other.size() == 2);
    if (other.size() != 2) return;
    scene.objects[size_t(other[1])].data.rotation = {0, 45, 0};     // a change of its own
    scene.camera.distance = 17;
    scene.environment.fog = .25f;
    scene.Checkpoint();
    At(scene, "Post").position = {-3, 0, 0};
    scene.UpdateHierarchy();
    const auto changes = scene.changes;
    const size_t count = scene.objects.size();
    auto level = scene.Stash();
    CHECK(scene.objects.empty() && scene.environment.fog == FEnvironment{}.fog && !scene.Undo());
    // The prefab alone. Its sign becomes wider and gets a lamp.
    const auto parts = scene.AddPrefab("Sign", {});
    CHECK(parts.size() == 2);
    if (parts.size() != 2) return;
    scene.objects[size_t(parts[1])].data.scale = {3, 1, 1};
    const int lamp = Make(scene, "SignLamp", {0, 3, 0}, Primitive::Light);
    scene.SetParent(lamp, parts[0]);
    CHECK(scene.SavePrefab("Sign", {parts[0]}).empty());
    auto prefab = scene.Stash();
    // The level is the same again, and its instances have the new parts.
    scene.Unstash(level);
    CHECK(scene.camera.distance == 17 && scene.environment.fog == .25f && scene.changes == changes && scene.objects.size() == count + 2);
    CHECK(Close(At(scene, "Post").position, {-3, 0, 0}) && At(scene, "Sign").scale.x == 3 && Close(At(scene, "SignLamp").position, {-3, 3, 0}));
    const int second = scene.IndexOf(scene.components[size_t(other[1])].uid);
    CHECK(second >= 0 && scene.objects[size_t(second)].data.scale.x == 3 && scene.objects[size_t(second)].data.rotation.y == 45);
    CHECK(scene.Undo() && Close(At(scene, "Post").position, {0, 0, 0}));
    CHECK(prefab != nullptr);
    // Differences reach other objects without the numbers that stayed.
    const int a = Make(scene, "First", {1, 1, 1}), b = Make(scene, "Second", {9, 8, 7}, Primitive::Sphere);
    const auto before = scene.ObjectToJson(a);
    scene.objects[size_t(a)].data.position.y = 4;
    scene.objects[size_t(a)].material.roughness = .15f;
    scene.AddBody(a, EBodyKind::Dynamic);
    scene.components[size_t(a)].body.mass = 6;
    CHECK(scene.ApplyDifference(b, before, scene.ObjectToJson(a)));
    CHECK(Close(scene.objects[size_t(b)].data.position, {9, 4, 7}) && scene.objects[size_t(b)].material.roughness == .15f && scene.components[size_t(b)].body.mass == 6 && scene.names[size_t(b)] == "Second" && scene.components[size_t(b)].kind == Primitive::Sphere);
    // Folders and locks are saved.
    scene.components[size_t(a)].folder = "Street/Left side";
    scene.components[size_t(b)].locked = true;
    std::stringstream text;
    SceneFile::Write(scene, text, [](uint32_t) { return std::string(); });
    Scene read;
    CHECK(SceneFile::Read(read, text, [](const std::string&) { return UINT32_MAX; }) && read.components[size_t(read.Find("First"))].folder == "Street/Left side" && read.components[size_t(read.Find("Second"))].locked);
    read.Select(read.Find("Second"), false);
    CHECK(!read.Begin(Transform::Move, {}) && read.SelectionLocked());
}
}
int main() {
    std::string file, error;
    // A project of its own that every run makes again.
    const auto folder = fs::absolute("build/test-run/prefabs");
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::create_directories(folder, ignored);
    CHECK(FProject::Create({"Prefabs", folder.u8string(), "", false, false}, file, error) && FProject::Get().Open(file, error));
    // Without it the assets would go to the folders of the engine.
    if (!FProject::Get().IsOpen()) return Finish("prefab-tests");
    Hierarchy();
    Prefabs();
    Nested();
    Shapes();
    Sizes();
    Spawning();
    Numbers();
    Documents();
    return Finish("prefab-tests");
}
