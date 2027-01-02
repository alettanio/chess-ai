#pragma once
#include "Gameplay/Game.hpp"

inline std::vector<std::string> GLog;

BppClass()
class TestActor : public AActor {
public:
    BppProperty(Min=0, Max=10)
    float Speed = 2;
    BppProperty()
    std::string Label = "plain";
    BppProperty()
    bool Flag = false;
    int ticks = 0, fixed = 0, hits = 0, entered = 0, left = 0, clicks = 0, rings = 0, reloads = 0;
    std::string other;
    bool crash = false, throws = false;
    BppFunction()
    void SetLabel(std::string Text) { Label = Text; }
    BppFunction()
    void Faster(float Amount) { Speed += Amount; }
protected:
    void BeginPlay() override { GLog.push_back("begin " + GetName() + " " + Label); }
    void EndPlay() override { GLog.push_back("end " + Label); }
    void SetupTimers() override { SetTimer(&TestActor::Ring, .1f, true); }
    void Tick(float) override { ++ticks; if (throws) throw std::runtime_error("on purpose"); if (crash) { volatile int* nothing = nullptr; *nothing = 1; } }
    void FixedTick(float) override { ++fixed; }
    void OnHit(AActor* Other, const FHitResult&) override { ++hits; other = Other ? Other->GetName() : ""; }
    void OnBeginOverlap(AActor* Other) override { ++entered; other = Other ? Other->GetName() : ""; }
    void OnEndOverlap(AActor*) override { ++left; }
    void OnReloaded() override { ++reloads; }
    void Ring() { ++rings; }
};
BppClass()
class TestChild : public TestActor {
public:
    BppProperty()
    int Extra = 7;
};
/** Spawns and destroys others while the game loops over all actors. */
BppClass()
class TestSpawner : public AActor {
public:
    int made = 0;
protected:
    void Tick(float) override { if (made < 20) { ++made; if (auto* child = GetWorld()->SpawnActor<TestChild>(GetActorLocation() + FVector(float(made), 0, 0))) child->SetLifeSpan(.05f); } }
};
/** Replaces a default key and adds an axis. */
BppClass()
class TestKeys : public AActor {
public:
    int used = 0;
protected:
    void SetupInput(FInputComponent& Input) override {
        Input.AddAction("Use", {EKeys::Q});
        Input.BindAction("Use", IE_Pressed, this, &TestKeys::Use);
        Input.AddAxis("Look", {{EKeys::MouseWheelAxis, -1.f}});
    }
    void Use() { ++used; }
};
BppClass()
class TestGame : public BppScript {
public:
    BppProperty()
    int Score = 0;
    int updates = 0;
    void OnStart() override { GLog.push_back("start"); }
    void OnUpdate(float) override { ++updates; }
    void OnStop() override { GLog.push_back("stop"); }
};
/** The example from the documentation: averaged vertices with own numbers and distances, and a method of the game. */
BppClass()
class TestDetail : public AActor {
public:
    BppProperty()
    bool OwnMethod = false;
protected:
    void BeginPlay() override {
        FLodSettings Lod;
        Lod.method = ELodMethod::AveragePosition;
        Lod.share = {.5f, .25f, .1f};
        Lod.distance = {10, 25, 60};
        Lod.transition = ELodTransition::Smooth;
        if (OwnMethod) {
            // All vertices inside of one cell of a grid become one in their middle.
            BPP::Mesh::SetLodBuilder("Cells", [](const std::vector<Vertex>& Vertices, const std::vector<uint32_t>& Indices, size_t TargetCount) {
                BPP::Mesh::FSimpleMesh Mesh;
                const float Size = 2.5f / std::sqrt(float(TargetCount));
                std::map<std::array<int, 3>, uint32_t> Cells;
                std::vector<float> Count;
                for (const auto& V : Vertices) {
                    const auto C = glm::ivec3(glm::floor(V.pos / Size));
                    const auto [Cell, bNew] = Cells.try_emplace({C.x, C.y, C.z}, uint32_t(Mesh.vertices.size()));
                    if (bNew) { Mesh.vertices.push_back(V); Count.push_back(1); }
                    else { Mesh.vertices[Cell->second].pos += V.pos; ++Count[Cell->second]; }
                    Mesh.parents.push_back(Cell->second);
                }
                for (size_t i = 0; i < Count.size(); ++i) Mesh.vertices[i].pos /= Count[i];
                for (size_t t = 0; t < Indices.size(); t += 3) {
                    const auto A = Mesh.parents[Indices[t]], B = Mesh.parents[Indices[t + 1]], C = Mesh.parents[Indices[t + 2]];
                    if (A != B && B != C && C != A) for (const auto I : {A, B, C}) Mesh.indices.push_back(uint32_t(I));
                }
                return Mesh;
            });
            Lod.method = ELodMethod::Custom;
            Lod.builder = "Cells";
        }
        SetLodSettings(Lod);
        SetMaxDrawDistance(200);
    }
};
