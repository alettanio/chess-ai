// Large worlds in a running game: cells that come and go, simple models in the distance, volumes, and an origin that moves.
#include "../Systems/Check.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Gameplay/Game.hpp"
#include "SceneEditor/Landscape.hpp"
#include <filesystem>
#include <iostream>
#include <set>
#include <thread>
using namespace BPP::SceneEditor;
namespace fs = std::filesystem;
namespace {
struct FFolder { fs::path start = fs::current_path(), own = fs::temp_directory_path() / ("bpp-world-test-" + std::to_string(GetCurrentProcessId())); FFolder() { fs::create_directories(own / "Engine/Content"); fs::current_path(own); FAssets::Get().Refresh(); } ~FFolder() { fs::current_path(start); std::error_code e; fs::remove_all(own, e); } };
struct FGame {
    Scene& scene;
    std::unique_ptr<UWorld> world;
    double slowest = 0;
    explicit FGame(Scene& s) : scene(s) { scene.EnsureIds(); scene.BeginPlay(); world = std::make_unique<UWorld>(scene, nullptr); world->BeginPlay({}); CHECK(world->Failure().empty()); }
    ~FGame() { world->EndPlay(); world.reset(); scene.StopPlay(); }
    void Run(int frames) { for (int i = 0; i < frames; ++i) { slowest = std::max(slowest, Milliseconds([&] { world->Tick(1.f / 60, true, true); })); for (int k = 0; k < 2; ++k) { world->FixedTick(1.f / 120); scene.Step(1.f / 120); world->AfterStep(); } } }
    /** Files are read in the background, so tests wait for them. */
    void Settle() { auto* p = UWorldPartition::Get(); for (int i = 0; i < 3000; ++i) { Run(1); if (i > 8 && !p->IsBusy()) break; std::this_thread::sleep_for(std::chrono::microseconds(300)); } CHECK(!p->IsBusy()); Run(40); }
    AActor* Actor(const char* name) { return world->ActorOf(scene.Find(name)); }
    int Boxes() { int n = 0; for (const auto& name : scene.names) n += !name.rfind("Box", 0); return n; }
};
int Box(Scene& s, const std::string& name, glm::vec3 place, glm::vec3 size, EBodyKind kind = EBodyKind::Static) { const int i = s.Create(Primitive::Cube, name); auto& d = s.objects[size_t(i)].data; d.position = place; d.scale = size; if (kind != EBodyKind::None) s.AddBody(i, kind); return i; }
void Empty(Scene& s) { s.Initialize(UINT32_MAX); s.objects.clear(); s.components.clear(); s.names.clear(); }

void Cells() {
    Scene level;
    Empty(level);
    // 1600 boxes on 2000 x 2000 units: more than could be drawn well at once, and on towers, so physics has something to do.
    for (int z = 0; z < 20; ++z) for (int x = 0; x < 20; ++x) for (int k = 0; k < 4; ++k) Box(level, "Box " + std::to_string(x) + " " + std::to_string(z) + " " + std::to_string(k), {float(x) * 100 - 950, float(k) * 2 + 1, float(z) * 100 - 950}, glm::vec3(2), k ? EBodyKind::Dynamic : EBodyKind::Static);
    Box(level, "Ground", {0, -1, 0}, {2100, 2, 2100});
    level.components.back().tags.push_back("Always");
    const int camera = level.Create(Primitive::Camera, "Traveler");
    level.objects[size_t(camera)].data.position = {-950, 3, -950};
    level.partition.Cell = 100;
    level.partition.Load = 120;
    level.partition.Unload = 160;
    level.partition.Distant = 350;
    CHECK(!level.SplitIntoCells("").empty());
    const double split = Milliseconds([&] { const auto problem = level.SplitIntoCells("World"); if (!problem.empty()) std::cout << "  " << problem << "\n"; CHECK(problem.empty()); });
    std::cout << "  400 cells in " << split << " ms, " << level.objects.size() << " objects stay\n";
    CHECK(level.partition.Cells.size() == 400 && level.objects.size() == 2 && level.partition.Cells[0].objects == 4 && level.Save("World"));
    Scene read;
    CHECK(read.Load("World") && read.partition == level.partition);
    {
        FGame g(read);
        auto* p = UWorldPartition::Get();
        auto* traveler = g.Actor("Traveler");
        traveler->AddComponent<UStreamingSourceComponent>();
        std::set<std::string> loaded;
        int gone = 0;
        p->OnCellLoaded.Add([&](const FPartitionCell& c) { loaded.insert(c.asset); });
        p->OnCellUnloaded.Add([&](const FPartitionCell&) { ++gone; });
        g.Run(1);
        CHECK(p->NumLoaded() == 3 && g.Boxes() == 12);          // at once, the level never begins empty
        g.Settle();
        int distant = 0;
        for (const auto& c : read.components) distant += c.asset.find("distant") != std::string::npos;
        std::cout << "  " << p->NumLoaded() << " cells near, " << distant << " in the distance\n";
        CHECK(distant > 5 && distant < 40);
        // A journey through the world
        g.slowest = 0;
        for (int i = 0; i < 600; ++i) { traveler->SetActorLocation({-950 + float(i) * 3, 3, -950 + float(i) * 3}); g.Run(1); if (i % 4 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        std::cout << "  journey: " << loaded.size() << " cells came, " << gone << " went, at most " << g.slowest << " ms in a frame, " << read.objects.size() << " objects\n";
        CHECK(loaded.size() > 40 && gone > 30 && read.objects.size() < 250);
        g.Settle();
        const int boxes = g.Boxes(), near_ = p->NumLoaded();
        CHECK(boxes == near_ * 4);
        // Towers of loaded cells stand.
        int high = 0;
        for (size_t i = 0; i < read.names.size(); ++i) high += !read.names[i].rfind("Box", 0) && read.objects[i].data.position.y > 6.5f;
        CHECK(high == near_);
        p->LoadNow({0, 0, 0});
        CHECK(p->NumLoaded() > near_);
    }
    CHECK(read.objects.size() == 2);                            // Stop brings back the level as it was
    // All cells become one level again.
    Scene small;
    Empty(small);
    for (int i = 0; i < 20; ++i) Box(small, "Box " + std::to_string(i), {float(i) * 30, 1, 0}, glm::vec3(1));
    const auto place = small.objects[7].data.position;
    small.Checkpoint();
    CHECK(small.SplitIntoCells("Small").empty() && small.partition.Cells.size() == 9 && small.Undo() && small.partition.Cells.empty() && small.objects.size() == 20 && small.Redo());
    CHECK(small.JoinCells().empty() && small.partition.Cells.empty() && small.Find("Box 7") >= 0 && glm::length(small.objects[size_t(small.Find("Box 7"))].data.position - place) < .01f && !small.components[size_t(small.Find("Box 7"))].parent && small.components[size_t(small.Find("Box 7"))].prefab.asset.empty());
}
void Volumes() {
    Scene s;
    Empty(s);
    const int a = Box(s, "Table", {0, 0, 0}, glm::vec3(1)), b = Box(s, "Chair", {2, 0, 0}, glm::vec3(1));
    s.SetParent(b, a);
    CHECK(s.SavePrefab("Inside", {a}).empty());
    Empty(s);
    Box(s, "House", {50, 0, 0}, {10, 5, 10}, EBodyKind::None);
    const int camera = s.Create(Primitive::Camera, "Traveler");
    s.objects[size_t(camera)].data.position = {0, 0, 0};
    FGame g(s);
    auto* house = g.Actor("House");
    auto* volume = house->AddComponent<UStreamingVolumeComponent>();
    volume->Prefab.Name = "Inside";
    auto* traveler = g.Actor("Traveler");
    traveler->AddComponent<UStreamingSourceComponent>();
    g.Settle();
    CHECK(!volume->IsLoaded() && s.Find("Table") < 0);
    traveler->SetActorLocation({50, 0, 0});
    g.Settle();
    CHECK(volume->IsLoaded() && s.Find("Table") >= 0 && glm::length(s.objects[size_t(s.Find("Chair"))].data.position - glm::vec3(52, 0, 0)) < .01f);
    traveler->SetActorLocation({58, 0, 0});
    g.Settle();
    CHECK(volume->IsLoaded());                                  // within the reserve
    traveler->SetActorLocation({0, 0, 0});
    g.Settle();
    CHECK(!volume->IsLoaded() && s.Find("Table") < 0);
}
void Origin() {
    Scene s;
    Empty(s);
    const int land = s.AddLandscape(1, 1);
    s.objects[size_t(land)].data.position = {5000, 0, 0};
    Box(s, "Tower 0", {5000, 1, 0}, glm::vec3(2), EBodyKind::Dynamic);
    Box(s, "Tower 1", {5000, 3, 0}, glm::vec3(2), EBodyKind::Dynamic);
    const int lamp = Box(s, "Pendulum", {5010, 6, 0}, glm::vec3(.5f), EBodyKind::Dynamic);
    s.Connect(BPP::Physics::JointType::Ball, lamp, -1, {5010, 9, 0});
    const int camera = s.Create(Primitive::Camera, "Traveler");
    s.objects[size_t(camera)].data.position = {5000, 2, 10};
    s.partition.Rebase = 1000;
    FGame g(s);
    g.Actor("Traveler")->AddComponent<UStreamingSourceComponent>();
    const auto tower = s.Center(s.Find("Tower 1")) - s.Center(s.Find("Traveler"));
    FVector moved;
    UWorldPartition::Get()->OnOriginShifted.Add([&](FVector by) { moved = moved + by; });
    g.Run(120);
    const auto now = s.Center(s.Find("Tower 1")) - s.Center(s.Find("Traveler"));
    std::cout << "  origin moved by " << moved.ToString() << ", tower " << glm::length(now - tower) << ", pendulum at " << s.Center(s.Find("Pendulum")).y << "\n";
    CHECK(moved.X == 5000 && std::abs(s.objects[size_t(s.Find("Traveler"))].data.position.x) < 1 && glm::length(now - tower) < .1f && std::abs(s.Center(s.Find("Pendulum")).y - 6) < .1f);
    CHECK(UWorldPartition::Get()->GetOrigin().X == 5000);
}
}
int main() {
    const auto before = UObject::Count();
    { FFolder folder; Cells(); Volumes(); Origin(); }
    CHECK(UObject::Count() == before);
    return Finish("World");
}
