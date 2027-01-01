#pragma once
/* The running game: all actors, time, camera, mouse, drawing for tests and saved games (Unreal UWorld and UGameplayStatics). */
#include "Gameplay/Actor.hpp"
#include "Core/Json.hpp"
#include "Core/MessageBus.hpp"
#include "Core/Systems/Memory.hpp"
#include "PWidget/Pannels.hpp"
#include <atomic>
#include <map>

class BppEngine;
class AInfo;
class UGameInstance;
class USubsystem;
using FLinearColor = BPP::FLinearColor;
struct OverlayShape;

struct FColor {
    static inline const FLinearColor White{1, 1, 1, 1}, Black{0, 0, 0, 1}, Red{1, .05f, .05f, 1}, Green{.05f, .8f, .1f, 1}, Blue{.1f, .3f, 1, 1}, Yellow{1, .85f, .05f, 1}, Orange{1, .4f, .02f, 1}, Cyan{.05f, .9f, .9f, 1}, Purple{.6f, .1f, .9f, 1}, Gray{.4f, .4f, .4f, 1};
};

struct FParticleSettings;

struct FActorSpawnParameters {
    EPrimitive Shape = EPrimitive::Cube;
    FVector Scale{1, 1, 1};
    std::string Name, Texture;
    /** Mesh asset instead of the shape, for example "Car:Wheel". */
    std::string Mesh;
    EMotion Motion = EMotion::Disabled;
    /** Seconds until it is destroyed. 0 keeps it. */
    float LifeSpan = 0;
};

class BPP_GAMEPLAY UWorld {
public:
    // ---- Actors ------------------------------------------------------------
    /** @brief New object with this class. Null when the scene is full. BeginPlay has already run. */
    template<class T> T* SpawnActor(const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {}) {
        if constexpr (std::is_same_v<T, AActor>) return SpawnActor("AActor", Location, Rotation, Parameters);
        const auto* type = BppClassRegistry::Get().FindClass(typeid(T));
        return type ? dynamic_cast<T*>(SpawnActor(type->Name, Location, Rotation, Parameters)) : nullptr;
    }
    AActor* SpawnActor(const std::string& ClassName, const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {});
    /** @brief Copy of an object with its mesh, physics and scripts, like a prefab. Put a hidden original into the scene. */
    AActor* SpawnCopy(const AActor* Original, const FVector& Location, const FRotator& Rotation = {});
    AActor* SpawnCopy(const std::string& Name, const FVector& Location, const FRotator& Rotation = {}) { return SpawnCopy(FindActor(Name), Location, Rotation); }
    /** @brief Place a model asset. Returns its first part, and all others are attached to it. */
    AActor* SpawnModel(const std::string& Asset, const FVector& Location = {}, const FRotator& Rotation = {}, const FVector& Scale = FVector(1));
    /** @brief Place an instance of a prefab. Returns its root, and all other objects are attached to it. Their scripts have begun. */
    AActor* SpawnPrefab(const std::string& Asset, const FVector& Location = {}, const FRotator& Rotation = {}, const FVector& Scale = FVector(1));
    bool DestroyActor(AActor* Actor) { if (!Actor) return false; Actor->Destroy(); return true; }
    /** @brief Object with this name. Works for objects without scripts as well. */
    AActor* FindActor(const std::string& Name);
    template<class T> T* FindActor(const std::string& Name) { const auto* object = FindActor(Name); return object ? object->template GetScript<T>() : nullptr; }
    template<class T> std::vector<T*> GetAllActorsOfClass() { std::vector<T*> found; for (auto* actor : GetActors()) if (auto* match = dynamic_cast<T*>(actor)) found.push_back(match); return found; }
    /** @brief Components of a class on all objects, also on those without a class of their own. */
    template<class T> std::vector<T*> GetAllComponents() const { std::vector<T*> all; for (const auto& actor : actors) if (!actor->bPendingKill && !actor->bPooled) for (auto* found : actor->template GetComponents<T>()) all.push_back(found); return all; }
    template<class T> T* GetActorOfClass() { const auto all = GetAllActorsOfClass<T>(); return all.empty() ? nullptr : all.front(); }
    std::vector<AActor*> GetAllActorsWithTag(const std::string& Tag);
    /** @brief Every script that belongs to an object. */
    std::vector<AActor*> GetActors() const;
    /** @brief First script of an object. An object without scripts gets a plain AActor. */
    AActor* ActorOf(int Index);
    /** @brief Global script (a class deriving from BppScript). */
    template<class T> T* GetScript() const { for (const auto& script : scripts) if (auto* found = dynamic_cast<T*>(script.get())) return found; return nullptr; }
    size_t GetNumActors() const { return actors.size(); }

    // ---- Actors that are used again ----------------------------------------
    /**
     * @brief Like SpawnActor, but takes an actor that was released before. That is much faster for bullets, effects and waves
     * of enemies, because the scene keeps its size. BeginPlay runs only for a really new actor, OnAcquired every time.
     */
    template<class T> T* AcquireActor(const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {}) {
        const auto* type = BppClassRegistry::Get().FindClass(typeid(T));
        return type ? dynamic_cast<T*>(AcquireActor(type->Name, Location, Rotation, Parameters)) : nullptr;
    }
    AActor* AcquireActor(const std::string& ClassName, const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {});
    /** @brief Put an actor back into its pool. The end of its LifeSpan does the same. One that never came from there is destroyed. */
    void ReleaseActor(AActor* Actor);
    /** @brief Create actors for later, for example while the level starts. Returns how many wait now. */
    template<class T> size_t PrepareActors(size_t Count, const FActorSpawnParameters& Parameters = {}) {
        std::vector<T*> made;
        while (made.size() < Count) if (auto* actor = AcquireActor<T>({}, {}, Parameters)) made.push_back(actor); else break;
        for (auto* actor : made) ReleaseActor(actor);
        return made.size();
    }
    size_t GetNumPooledActors() const;

    // ---- Rules and players, see Framework.hpp ------------------------------
    /** @brief New controller, state or other class deriving from AInfo. It ends with the level. */
    AInfo* CreateInfo(const std::string& ClassName);
    template<class T> T* CreateInfo() { const auto* type = BppClassRegistry::Get().FindClass(typeid(T)); return type ? dynamic_cast<T*>(CreateInfo(type->Name)) : nullptr; }
    std::vector<AInfo*> GetInfos() const;
    template<class T> T* GetInfo() const { for (auto* info : GetInfos()) if (auto* found = dynamic_cast<T*>(info)) return found; return nullptr; }
    /** @brief Lives until Stop, also while levels change. */
    static UGameInstance* GetGameInstance();
    template<class T> static T* GetGameInstance() { return dynamic_cast<T*>(GetGameInstance()); }
    /** @brief The one object of a class deriving from UWorldSubsystem or UGameInstanceSubsystem. */
    template<class T> T* GetSubsystem() const { return dynamic_cast<T*>(FindSubsystem(typeid(T))); }
    /** @brief Places and properties of all objects, destroyed and spawned ones, components and players. */
    FJson SaveState() const;
    /** @brief Return to a saved state of the same level. */
    bool LoadState(const FJson& Data);

    // ---- Queries -----------------------------------------------------------
    /** @brief First object with physics between two points. */
    bool LineTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, const AActor* Ignore = nullptr);
    std::vector<AActor*> SphereOverlapActors(const FVector& Center, float Radius, const AActor* Ignore = nullptr);
    /** @brief Everything along a line, the nearest first. */
    std::vector<FHitResult> LineTraceMulti(const FVector& Start, const FVector& End, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF);
    /** @brief Move a shape along a line and find what it touches first. The half height of a capsule contains its round ends. */
    bool SphereTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, float Radius, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF);
    bool BoxTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, const FVector& HalfSize, const FRotator& Rotation = FRotator(), const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF);
    bool CapsuleTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, float Radius, float HalfHeight, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF);
    std::vector<AActor*> BoxOverlapActors(const FVector& Center, const FVector& HalfSize, const FRotator& Rotation = FRotator(), const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF);
    std::vector<AActor*> CapsuleOverlapActors(const FVector& Center, float Radius, float HalfHeight, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF);
    /** @brief Break an object into pieces, for example after an explosion. Returns how many. See "Breaks" in Details. */
    int BreakActor(AActor* Actor, const FVector& Point, const FVector& Impulse = FVector());
    // The next functions also find objects without physics. They look at the origins of objects and use a grid, so they
    // stay fast with thousands of objects. Pooled actors are left out. They may be called from ParallelTick.
    /** @brief All objects in a ball, in the order of the scene. */
    std::vector<AActor*> GetActorsInRadius(const FVector& Center, float Radius, const AActor* Ignore = nullptr);
    template<class T> std::vector<T*> GetActorsInRadius(const FVector& Center, float Radius, const AActor* Ignore = nullptr) {
        std::vector<T*> found;
        VisitNear(Center, Radius, [&](AActor& actor) { if (&actor != Ignore) if (auto* match = dynamic_cast<T*>(&actor)) found.push_back(match); });
        return found;
    }
    /** @brief Nearest object with a script of this class, or null. */
    template<class T = AActor> T* GetNearestActor(const FVector& Center, float MaxDistance = 1e6f, const AActor* Ignore = nullptr) {
        T* found = nullptr;
        FindNearest(Center, MaxDistance, [&](AActor& actor) { auto* match = &actor != Ignore ? dynamic_cast<T*>(&actor) : nullptr; if (match) found = match; return match != nullptr; });
        return found;
    }
    /** @brief Ray from the camera through the mouse. */
    void DeprojectMousePositionToWorld(FVector& Location, FVector& Direction) const;
    /** @brief Object under the mouse, also without physics. */
    AActor* GetActorUnderCursor();

    // ---- Time and rules ----------------------------------------------------
    float GetTimeSeconds() const { return time; }
    float GetDeltaSeconds() const { return delta; }
    /** @brief 0.5 is slow motion. */
    void SetGlobalTimeDilation(float Scale) { dilation = std::clamp(Scale, 0.f, 8.f); }
    float GetGlobalTimeDilation() const { return dilation; }
    void SetGravity(const FVector& Gravity) { scene.gravity = Gravity; }
    FVector GetGravity() const { return FVector(scene.gravity); }
    /** @brief Stops Tick, physics and timers. Interface pages and SetupInput bindings marked for it go on. */
    void SetGamePaused(bool bPaused) { paused = bPaused; }
    bool IsGamePaused() const { return paused; }
    /** @brief Start the scene again at the end of the frame. */
    void RestartLevel() { restart = true; }
    /** @brief Open another scene of the project, for example "Level2". */
    void OpenLevel(const std::string& Name) { nextLevel = Name; }
    /** @brief End Play. */
    void QuitGame() { quit = true; }
    FTimerManager& GetTimerManager() { return timers; }
    /** @brief Events between parts of the game that do not know each other, see Core/MessageBus.hpp. */
    FMessageBus& GetMessages() { return messagesBus; }
    /** @brief Class and function that is running now, or null. Other threads may ask, for example for reports. */
    static const char* RunningScript();
    /** @brief Number of the running call, 0 between calls. The same number for a long time means a loop without an end. */
    static uint64_t ScriptCall();
    /** @brief Memory for this frame only: TArenaVector<int> List(GetWorld()->GetFrameArena()); It is empty again at the next Tick. */
    FArena& GetFrameArena() { return frameArena; }
    /** @brief Seconds of one step of physics, 1/120 unless p.StepRate was changed. */
    static float PhysicsStep();

    // ---- Camera ------------------------------------------------------------
    /** @brief Look through a camera object, or from the place of any other object. */
    void SetViewTarget(const AActor* Actor);
    bool HasViewTarget() const;
    bool SetViewTarget(const std::string& Name) { auto* actor = FindActor(Name); if (actor) SetViewTarget(actor); return actor != nullptr; }
    /** @brief Place the view freely. Field of view 0 keeps the present one. */
    void SetCameraLocationAndRotation(const FVector& Location, const FRotator& Rotation, float FieldOfView = 0);
    /** @brief Look at a point from a distance. Yaw 0 looks along -Z. */
    void SetCameraOrbit(const FVector& Target, const FRotator& Rotation, float Distance, float FieldOfView = 0);
    FVector GetCameraLocation() const;
    FRotator GetCameraRotation() const;

    // ---- Sun, sky, fog and particles ---------------------------------------
    /** @brief Direct access to everything in Details, Scene. Stop gives the old values back. */
    BPP::SceneEditor::FEnvironment& GetEnvironment() { return scene.environment; }
    /**
     * @brief How the picture looks: glow, focus, colors, reflections and more. Changes are visible at once.
     *     GetWorld()->GetLook().Bloom = .5f;
     *     GetWorld()->GetLook().FocusDistance = 4;
     */
    FPostProcess& GetLook() { return scene.environment.look; }
    /** @brief A ready look: Neutral, Realistic, Cinematic, Night, Dream or OldFilm. With seconds it changes slowly. */
    bool SetLook(const std::string& Preset, float Seconds = 0);
    void SetLook(const FPostProcess& Look, float Seconds = 0);
    /** @brief Height above the horizon and direction around the vertical axis in degrees. */
    void SetSun(float Height, float Direction, float Strength = 1, const FLinearColor& Color = FColor::White);
    void SetSkyVisible(bool bVisible) { scene.environment.sky = bVisible; }
    void SetSkyColors(const FLinearColor& Zenith, const FLinearColor& Horizon, const FLinearColor& Ground);
    /** @brief Density 0.02 hides things after about 100 units, 0 removes the fog. */
    void SetFog(float Density, const FLinearColor& Color, float FromHeight = 0, float Falloff = 0);
    /** @brief Start a particle effect, for example FParticleSettings::Explosion(). Include Gameplay/Particles.hpp. */
    uint32_t SpawnEmitterAtLocation(const FParticleSettings& Settings, const FVector& Location, const FRotator& Rotation = {});
    /** @brief The effect follows an actor. Particles that exist already stay where they are. */
    uint32_t SpawnEmitterAttached(const FParticleSettings& Settings, AActor* Parent, const FVector& Offset = {});
    /** @brief No new particles appear. bRemove also removes the present ones. */
    void StopEmitter(uint32_t Handle, bool bRemove = false);
    bool SetEmitterLocation(uint32_t Handle, const FVector& Location, const FRotator& Rotation = {});
    bool IsEmitterActive(uint32_t Handle) const { return FindEmitter(Handle) != nullptr; }
    size_t GetNumParticles() const;

    // ---- Mouse -------------------------------------------------------------
    /** @brief Hide the mouse and keep it in the view, for games that turn the camera with it. */
    void SetMouseLocked(bool bLocked);
    bool IsMouseLocked() const { return mouseLocked; }
    /** @brief Movement since the last frame in pixels. */
    FVector2D GetMouseDelta() const { return mouseDelta; }
    /** @brief Position in the view in pixels. */
    FVector2D GetMousePositionInView() const;
    FVector2D GetViewportSize() const;

    // ---- Messages and shapes for tests -------------------------------------
    /** @brief Text in the corner of the view and in the console. The same key replaces the last text. */
    void PrintString(const std::string& Text, float Seconds = 3, const FLinearColor& Color = FColor::Cyan, int Key = -1);
    /** Seconds 0 shows a shape for one frame. */
    void DrawDebugLine(const FVector& Start, const FVector& End, const FLinearColor& Color = FColor::Green, float Seconds = 0, float Thickness = 2);
    void DrawDebugPoint(const FVector& Location, float Size = 8, const FLinearColor& Color = FColor::Green, float Seconds = 0);
    void DrawDebugSphere(const FVector& Center, float Radius, const FLinearColor& Color = FColor::Green, float Seconds = 0, float Thickness = 2);
    void DrawDebugBox(const FVector& Center, const FVector& Extent, const FRotator& Rotation = {}, const FLinearColor& Color = FColor::Green, float Seconds = 0, float Thickness = 2);
    void DrawDebugArrow(const FVector& Start, const FVector& End, const FLinearColor& Color = FColor::Yellow, float Seconds = 0, float Thickness = 2);

    // ---- Direct access -----------------------------------------------------
    BPP::SceneEditor::Scene& GetScene() const { return scene; }
    BppEngine* GetEngine() const { return engine; }

    // ---- Used by BPP Studio ------------------------------------------------
    UWorld(BPP::SceneEditor::Scene& scene, BppEngine* engine);
    ~UWorld();
    UWorld(const UWorld&) = delete;
    UWorld& operator=(const UWorld&) = delete;
    /** @brief Create all scripts and start them. The scene must already have its play state. */
    void BeginPlay(std::vector<std::unique_ptr<BppScript>> global);
    /** @param real Seconds of real time. The mouse and pages go on while the game is paused. */
    void Tick(float real, bool playing, bool focused);
    void FixedTick(float step);
    /** @brief Report touches of the last physics step. */
    void AfterStep();
    /** @brief Tell components what their animations did. */
    void AfterAnimations();
    /** @param stop False while another level follows, so the game instance stays. */
    void EndPlay(bool stop = true);
    void MousePressed();
    /** @brief Remove all script objects and remember their properties, because their code is replaced. */
    void BeginReload();
    void EndReload(std::vector<std::unique_ptr<BppScript>> global);
    /** @brief Running script of an entry in Details, or null. */
    void* Running(int object, size_t slot) const;
    /** @brief Call a reflected function on every running object of a class. */
    int CallFunction(const std::string& className, const std::string& function, const std::vector<BppValue>& arguments);
    /** @brief Why the game has to stop: a script failed. Empty while everything is fine. */
    const std::string& Failure() const { return failure; }
    float Dilation() const { return paused ? 0.f : dilation; }
    struct FMessage { std::string Text; FLinearColor Color; float Left; int Key; };
    const std::vector<FMessage>& Messages() const { return messages; }
    /** @brief Changes whenever debug shapes changed. */
    uint64_t ShapeRevision() const { return shapeRevision; }
    void CollectShapes(std::vector<OverlayShape>& out) const;
    /** @brief True after the game placed the camera, which then has to be given back. */
    bool UsesCamera() const { return cameraUsed; }
    /** Keep scripted cameras separate from the editor's inspection view. */
    void UseEditorView();
    bool WantsRestart() const { return restart; }
    bool WantsQuit() const { return quit; }
    std::string TakeNextLevel() { return std::exchange(nextLevel, {}); }
private:
    void UpdateLook(float Seconds);
    FPostProcess lookFrom, lookTo;
    float lookSeconds = 0, lookPassed = 0;
    friend class AActor;
    friend class UActorComponent;
    friend class UPrimitiveComponent;
    friend class UAnimationComponent;
    friend class UCameraComponent;
    friend class UWorldPartition;
    /** Objects that a cell has added become actors and begin. */
    void StartStreamed(const std::vector<uint32_t>& uids);
    void ShiftCamera(const FVector& shift);
    struct FEmitter;
    struct FSession;
    struct FFramework;
    static std::unique_ptr<FSession> session;
    std::unique_ptr<FFramework> framework;
    std::vector<uint32_t> levelUids;                        // objects that the level had at the start, and their names
    std::vector<std::string> levelNames;
    struct FIndex;
    struct FShape { std::vector<OverlayShape> parts; float left = 0; bool fresh = true; };
    struct FSaved { std::string className; uint32_t uid = 0; size_t slot = SIZE_MAX; std::vector<std::pair<std::string, BppValue>> values; bool begun = false; float life = 0; bool fromPool = false, pooled = false, always = false, parallelTick = false; float interval = 0; };
    BPP::SceneEditor::Scene& scene;
    BppEngine* engine;
    std::vector<std::unique_ptr<BppScript>> scripts;
    std::vector<std::unique_ptr<AActor>> actors;
    std::vector<FSaved> saved;
    /** Component of an actor while its code is replaced. */
    struct FSavedComponent { uint32_t uid; std::string className, name; size_t slot; bool isDefault, active; std::vector<std::pair<std::string, BppValue>> values; };
    std::vector<FSavedComponent> savedComponents;
    std::map<uint32_t, UPrimitiveComponent*> parts;         // components by the uid of their object
    std::vector<std::pair<uint32_t, uint32_t>> partOverlaps;
    FObjectHandle camera;                                   // the active UCameraComponent
    bool editorView = false;
    BPP::SceneEditor::Camera gameCamera;
    uint32_t gameTarget = 0;
    int ViewIndex() const;
    void SetViewIndex(int index);
    FMessageBus messagesBus;
    std::vector<std::pair<uint32_t, uint32_t>> overlaps;
    std::vector<FMessage> messages;
    std::vector<FShape> shapes;
    std::vector<std::shared_ptr<FEmitter>> emitters;
    uint32_t lastEmitter = 0;
    std::vector<std::string> bound;
    FTimerManager timers;
    FInputComponent keys;
    std::string failure, nextLevel;
    float time = 0, delta = 0, dilation = 1;
    uint64_t shapeRevision = 1;
    FVector2D mouseDelta;
    int mouseX = 0, mouseY = 0;
    float wheel = 0;
    bool cameraUsed = false, paused = false, restart = false, quit = false, mouseLocked = false, mouseHidden = false, running = false, focus = false;

    // Optimizations. Nothing here is used until a script or a console variable asks for it.
    std::map<std::string, std::vector<AActor*>> pools;      // waiting actors by class and shape
    std::unique_ptr<FIndex> index;                          // grid for GetActorsInRadius
    std::vector<AActor*> parallelActors, waiting;
    FArena frameArena;
    float stepRate = 120;
    bool planned = false, wasPlanned = false, parallel = false, physicsTuned = false;
    std::atomic<bool> movedInParallel{false}, indexReady{false};

    void Forget();
    void AttachChildren(const std::vector<uint32_t>& uids);
    void MoveAttached();
    USubsystem* FindSubsystem(const std::type_info& type) const;
    void BeginFramework();
    void LevelStarted();
    void TickFramework(float seconds, bool keys);
    void EndFramework(bool stop);
    void SaveFramework();
    void RestoreFramework();
    void PlanTicks();
    void Fail(const UObject& script, const char* what, const std::string& reason);
    void RunParallelTicks();
    void RunWaitingTicks(uint64_t start, float budget);
    void TunePhysics(bool restore = false);
    static std::string PoolKey(const std::string& className, EPrimitive shape) { return className + "/" + std::to_string(int(shape)); }
    void SyncIndex();
    /** @brief Bring the grid up to date before a search. */
    void PrepareIndex();
    void IndexMoved(const AActor& actor);
    void VisitNear(const FVector& center, float radius, const std::function<void(AActor&)>& visit);
    void FindNearest(const FVector& center, float distance, const std::function<bool(AActor&)>& accept);
    /** @brief Stop a script that does something in ParallelTick which only works on the main thread. */
    void OnlyMainThread(const char* what) const;
    AActor* Attach(uint32_t uid, const std::string& className, size_t slot);
    void AttachSlots(int index);
    void Start(AActor& actor);
    void StartComponents(AActor& actor);
    void RegisterComponent(AActor& actor, UActorComponent& component);
    void EndComponent(UActorComponent& component);
    void TickComponents();
    void UpdateComponents();
    void RestoreComponents();
    uint32_t OwnerOf(uint32_t uid) const { const auto part = parts.find(uid); return part == parts.end() ? uid : PartOwner(*part->second); }
    static uint32_t PartOwner(const UPrimitiveComponent& component);
    static uint32_t OwnerUid(const UActorComponent& component);
    void SetupKeys();
    FEmitter* FindEmitter(uint32_t handle) const;
    FHitResult MakeHit(const BPP::SceneEditor::RayHit& found);
    const std::string& SurfaceOf(const std::string& material);
    std::vector<AActor*> ActorsIn(const BPP::SceneEditor::FQueryShape& shape, const AActor* ignore, uint16_t mask);
    std::unordered_map<std::string, std::string> surfaces;  ///< Of physics materials that were asked for.
    void TickParticles(float seconds);
    void DrawParticles();
    void ClearParticles();
    void ForgetEmitterParent(const AActor* actor);
    void BindInstances();
    void RemoveDestroyed();
    void UpdateMouse();
    void Call(UObject& script, const char* what, const std::function<void()>& run);
    void AddShape(std::vector<OverlayShape> parts, float seconds);
    int IndexOf(uint32_t uid) const { return scene.IndexOf(uid); }
};

/** @brief Text on the screen of the game and in the console. */
BPP_GAMEPLAY void PrintString(const std::string& Text, float Seconds = 3, const FLinearColor& Color = FColor::Cyan);
template<class T> void Print(const T& Value) {
    if constexpr (std::is_convertible_v<T, std::string>) PrintString(Value);
    else if constexpr (std::is_same_v<T, bool>) PrintString(Value ? "true" : "false");
    else if constexpr (std::is_arithmetic_v<T>) PrintString(BppValue(Value).AsString());
    else PrintString(Value.ToString());
}

/** @brief Functions without an object, with the names of Unreal Engine. */
struct BPP_GAMEPLAY UGameplayStatics {
    static float GetTimeSeconds() { return GetWorld() ? GetWorld()->GetTimeSeconds() : 0; }
    static void SetGamePaused(bool bPaused) { if (auto* world = GetWorld()) world->SetGamePaused(bPaused); }
    static void SetGlobalTimeDilation(float Scale) { if (auto* world = GetWorld()) world->SetGlobalTimeDilation(Scale); }
    static void OpenLevel(const std::string& Name) { if (auto* world = GetWorld()) world->OpenLevel(Name); }
    static void QuitGame() { if (auto* world = GetWorld()) world->QuitGame(); }
    /** @brief Write data to Saved/<Slot>.json in the project. */
    static bool SaveGameToSlot(const FJson& Data, const std::string& Slot);
    /** @brief Save or load the whole level: every object with its properties, see UWorld::SaveState. */
    static bool SaveLevelToSlot(const std::string& Slot);
    static bool LoadLevelFromSlot(const std::string& Slot);
    static bool LoadGameFromSlot(FJson& Data, const std::string& Slot);
    static bool DoesSaveGameExist(const std::string& Slot);
    static bool DeleteGameInSlot(const std::string& Slot);
    /** @brief Every BppProperty of an object as data, and back. */
    static FJson SaveProperties(const BppScript& Script);
    static void LoadProperties(BppScript& Script, const FJson& Data);
    /** @brief Play a sound asset. Several sounds may play at once. Returns a handle or 0. */
    static uint32_t PlaySound2D(const std::string& Asset, float Volume = 1, float Pitch = 1, bool bLoop = false);
    /** @brief Quieter with the distance to the camera. */
    static uint32_t PlaySoundAtLocation(const std::string& Asset, const FVector& Location, float Volume = 1, float Pitch = 1);
    static void StopSound(uint32_t Handle);
    static void StopAllSounds();
    static void SetMasterVolume(float Volume);
};
