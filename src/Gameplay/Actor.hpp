#pragma once
/*
 * Actor: C++ code that runs on one object of the scene during Play (Unreal AActor).
 *
 *     BppClass()
 *     class Player : public AActor {
 *     public:
 *         BppProperty(Min=0, Max=30)
 *         float Speed = 6;                                 // shown in Details > Scripts
 *     protected:
 *         void SetupInput(FInputComponent& Input) override { Input.BindAction("Jump", IE_Pressed, this, &Player::Jump); }
 *         void Tick(float DeltaTime) override { AddActorWorldOffset(GetActorForwardVector() * Speed * DeltaTime); }
 *         void Jump() { AddImpulse({0, 5, 0}); }
 *     };
 */
#include "Core/Script.hpp"
#include "Gameplay/Api.hpp"
#include "Gameplay/Math.hpp"
#include "Gameplay/References.hpp"
#include "Core/Systems/Timers.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include "Engine/Renderer/MeshSimplifier.hpp"
#include "Core/ReflectionMarkers.hpp"

class AActor;
class UActorComponent;
class USceneComponent;
class UWorld;
using FMaterial = ObjectMaterial;
using FLampSettings = BPP::SceneEditor::FLampSettings;
using EMotion = BPP::Physics::Motion;
using EPrimitive = BPP::SceneEditor::Primitive;
using EBody = BPP::SceneEditor::EBodyKind;

/** @brief What a line or a collision touched. */
struct FHitResult {
    bool bBlockingHit = false;
    FVector ImpactPoint, ImpactNormal;
    float Distance = 0;
    /** Name of the surface from the physics material, for example "Metal". */
    std::string Surface;
    /** Strength of a collision. 0 for a line. */
    float Impulse = 0;
    AActor* Actor = nullptr;
    /** Part of the actor that was touched. Null for the object itself. */
    class UPrimitiveComponent* Component = nullptr;
    AActor* GetActor() const { return Actor; }
};
/** @brief The world of the running game. Null while nothing plays. */
BPP_GAMEPLAY UWorld* GetWorld();

/** @brief Base class of code for objects. Add it to an object in Details > Scripts or create it with SpawnActor. */
BppClass(Abstract)
class BPP_GAMEPLAY AActor : public BppScript {
public:
    AActor();
    ~AActor() override;
    AActor(const AActor&) = delete;
    AActor& operator=(const AActor&) = delete;

protected:
    // ---- Override these ----------------------------------------------------
    /** @brief Once at the start of the game or when the actor is spawned. */
    virtual void BeginPlay() {}
    /** @brief Every frame. DeltaTime is in seconds. */
    virtual void Tick(float DeltaTime) { (void)DeltaTime; }
    /**
     * @brief Work before Tick that may run on another thread at the same time as that of other actors.
     * Call SetParallelTick(true) to receive it. Write only members of this object, and read only things that no ParallelTick
     * changes. Spawn, Destroy, Print, timers and moving belong into Tick, which follows on the main thread.
     */
    virtual void ParallelTick(float DeltaTime) { (void)DeltaTime; }
    /**
     * @brief How important it is that this actor is up to date, from 1 (every frame) to 0 (rarely). Used by g.TickByDistance.
     * @param Distance To the camera. It is already larger for actors that are not in the view.
     */
    virtual float GetSignificance(float Distance) const;
    /** @brief The actor was taken by AcquireActor. Set health and similar values here, because BeginPlay runs only once. */
    virtual void OnAcquired() {}
    /** @brief The actor goes back to the pool: hidden, without physics and without Tick until it is taken again. */
    virtual void OnReleased() {}
    /** @brief Before every step of physics (120 times per second). The right place for forces. */
    virtual void FixedTick(float DeltaTime) { (void)DeltaTime; }
    /** @brief When the actor is destroyed or the game ends. */
    virtual void EndPlay() {}
    /** @brief Connect keys to functions. Called before BeginPlay and again after new code was loaded. */
    virtual void SetupInput(FInputComponent& Input) { (void)Input; }
    /** @brief Start timers here. Called before BeginPlay and again after new code was loaded, because that ends all timers. */
    virtual void SetupTimers() {}
    /** @brief The object started to touch another one. */
    virtual void OnHit(AActor* Other, const FHitResult& Hit) { (void)Other; (void)Hit; }
    /** @brief Something entered or left. One of both objects is a trigger. */
    /** @brief The object fell into pieces, see "Breaks" in Details and UWorld::BreakActor. It is hidden now. */
    virtual void OnBroken() {}
    virtual void OnBeginOverlap(AActor* Other) { (void)Other; }
    virtual void OnEndOverlap(AActor* Other) { (void)Other; }
    /** @brief The left mouse button was pressed over the object. */
    virtual void OnClicked() {}
    /** @brief New code was loaded while the game runs. Properties have their old values, other members start again. */
    virtual void OnReloaded() {}

public:
    // ---- Identity ----------------------------------------------------------
    /** @brief False after the object was destroyed. */
    bool IsValid() const;
    /** @brief False for null and for destroyed objects. */
    static bool IsValid(const AActor* Actor) { return Actor && Actor->IsValid(); }
    std::string GetName() const;
    bool SetName(const std::string& Name);
    std::string GetClassName() const { return Class ? Class->Name : "AActor"; }
    /** @brief True for the class itself and everything that derives from it. */
    bool IsA(const std::string& ClassName) const;
    EPrimitive GetPrimitive() const;
    bool ActorHasTag(const std::string& Tag) const;
    void AddTag(const std::string& Tag);
    void RemoveTag(const std::string& Tag);
    /** @brief Another script of the same object. */
    template<class T> T* GetScript() const { for (auto* other : Siblings()) if (auto* found = dynamic_cast<T*>(other)) return found; return nullptr; }
    UWorld* GetWorld() const { return World; }

    // ---- Place -------------------------------------------------------------
    FVector GetActorLocation() const;
    FRotator GetActorRotation() const;
    FVector GetActorScale3D() const;
    FTransform GetActorTransform() const { return {GetActorLocation(), GetActorRotation(), GetActorScale3D()}; }
    void SetActorLocation(const FVector& Location);
    void SetActorRotation(const FRotator& Rotation);
    void SetActorScale3D(const FVector& Scale);
    void SetActorLocationAndRotation(const FVector& Location, const FRotator& Rotation) { SetActorLocation(Location); SetActorRotation(Rotation); }
    void SetActorTransform(const FTransform& Transform);
    void AddActorWorldOffset(const FVector& Offset) { SetActorLocation(GetActorLocation() + Offset); }
    /** @brief Offset along the own axes: X right, Y up, -Z forward. */
    void AddActorLocalOffset(const FVector& Offset) { AddActorWorldOffset(GetActorRotation().RotateVector(Offset)); }
    void AddActorWorldRotation(const FRotator& Rotation);
    void AddActorLocalRotation(const FRotator& Rotation);
    FVector GetActorForwardVector() const { return GetActorRotation().RotateVector(FVector::ForwardVector); }
    FVector GetActorRightVector() const { return GetActorRotation().RotateVector(FVector::RightVector); }
    FVector GetActorUpVector() const { return GetActorRotation().RotateVector(FVector::UpVector); }
    void LookAt(const FVector& Target) { SetActorRotation(FMath::FindLookAtRotation(GetActorLocation(), Target)); }
    float GetDistanceTo(const AActor* Other) const { return Other ? FVector::Dist(GetActorLocation(), Other->GetActorLocation()) : 0.f; }
    /** @brief Size of the box around the object, half of each side. */
    FVector GetActorExtent() const;
    /** @brief Move with another actor from now on. Null ends it. */
    void AttachToActor(AActor* Parent);
    AActor* GetAttachParentActor() const;
    std::vector<AActor*> GetAttachedActors() const;

    // ---- Look --------------------------------------------------------------
    void SetActorHiddenInGame(bool bHidden);
    bool IsHidden() const;
    /** @brief Texture asset, for example "grass" or "Car:paint". Empty removes the texture. See Engine/Assets/Assets.hpp for names. */
    bool SetTexture(const std::string& Asset);
    /** @brief Show another mesh, for example "Car:Wheel". */
    bool SetMesh(const std::string& Asset);
    /** @brief Take color, shine and texture from a material asset. */
    bool ApplyMaterial(const std::string& Asset);

    /** @brief Color, roughness, metal and everything else of the surface at once. */
    FMaterial GetMaterial() const;
    void SetMaterial(const FMaterial& Material);
    /** @brief Multiplied with the texture. A is the opacity. */
    void SetColor(const BPP::FLinearColor& Color);
    void SetOpacity(float Opacity);
    /** @brief 0 is polished, 1 has no highlight. */
    void SetRoughness(float Roughness);
    void SetMetallic(float Metallic);
    /** @brief The surface glows. 1 is as bright as its color. */
    void SetEmission(float Emission);
    /** @brief How often the texture repeats, and where it begins. Change the offset in Tick for flowing water. */
    void SetTextureTiling(float U, float V, float OffsetU = 0, float OffsetV = 0);
    void SetCastShadow(bool bCast);
    /**
     * @brief How the object looks from a distance: method, number of vertices and distances of the levels.
     *
     *     FLodSettings Lod;
     *     Lod.method = ELodMethod::AveragePosition;   // groups of vertices become one in their middle
     *     Lod.share = {.5f, .25f, .1f};               // vertices that are left in level 1, 2 and 3
     *     Lod.distance = {10, 25, 60};                // where these levels begin
     *     Lod.transition = ELodTransition::Smooth;
     *     SetLodSettings(Lod);
     *
     * A new method, share, transition or number of levels calculates the mesh again, so set these in BeginPlay. All other
     * values cost nothing and may change in every frame.
     */
    void SetLodSettings(const FLodSettings& Settings);
    FLodSettings GetLodSettings() const;
    /** @brief Always draw this level. 0 is the full mesh, -1 chooses by distance again. */
    void SetForcedLod(int Level);
    /** @brief Do not draw the object when the camera is farther away. 0 has no limit. */
    void SetMaxDrawDistance(float Distance);
    /** @brief Level in the last picture, 0 is the full mesh. -1 if the object is hidden, too small or too far away. */
    int GetCurrentLod() const;
    /** @brief Levels with the full mesh. New levels of large meshes appear a moment after SetLodSettings. */
    int GetNumLods() const;
    int GetNumVertices(int Level = 0) const;
    int GetNumTriangles(int Level = 0) const;
    /** @brief Only for lights. */
    void SetLightIntensity(float Power);
    float GetLightIntensity() const;
    void SetLightColor(const BPP::FLinearColor& Color);
    void SetLightRange(float Range);
    /** @brief Everything else about a lamp: cone, rectangle, shadows. For example auto L = GetLampSettings(); L.type = ELightType::Spot; L.shadows = true; SetLampSettings(L); */
    void SetLampSettings(const FLampSettings& Settings);
    FLampSettings GetLampSettings() const;
    /** @brief Use a picture for a part of the surface: EMaterialMap::Normal, Roughness, Metallic and others. "Rust#1" reads the second channel. */
    bool SetMaterialMap(EMaterialMap Map, const std::string& Texture);
    /** @brief Change a parameter of a material made of nodes, for this object alone. False if the material has no such parameter. Fast enough for every frame. */
    bool SetScalarParameter(const std::string& Name, float Value);
    bool SetVectorParameter(const std::string& Name, const BPP::FLinearColor& Value);
    bool SetTextureParameter(const std::string& Name, const std::string& Texture);
    float GetScalarParameter(const std::string& Name) const;
    BPP::FLinearColor GetVectorParameter(const std::string& Name) const;
    void SetEmissionColor(const BPP::FLinearColor& Color);
    /** @brief A thin layer of varnish, 0 to 1. */
    void SetClearCoat(float Strength, float Roughness = .1f);
    /** @brief The back of the surface is visible as well. */
    void SetTwoSided(bool bTwoSided);
    /** @brief Pixels of the texture with less opacity become holes. 0 switches it off. */
    void SetAlphaCut(float Opacity);
    /** @brief Only for cameras, in degrees. */
    void SetFieldOfView(float Degrees);

    // ---- Physics -----------------------------------------------------------
    /** @brief Give the object physics like the buttons in Details, for example EBody::Dynamic or EBody::Character. */
    bool AddBody(EBody Kind);
    bool RemoveBody();
    /** @brief Disabled: no collision. Static: does not move. Dynamic: gravity and impacts. Kinematic: moves by velocity and pushes. */
    void SetMotion(EMotion Motion);
    EMotion GetMotion() const;
    void SetSimulatePhysics(bool bSimulate) { SetMotion(bSimulate ? EMotion::Dynamic : EMotion::Static); }
    bool IsSimulatingPhysics() const { return GetMotion() == EMotion::Dynamic; }
    /** @brief A trigger reports overlaps and lets everything through. */
    void SetTrigger(bool bTrigger);
    /** @brief Units per second. */
    FVector GetVelocity() const;
    void SetVelocity(const FVector& Velocity);
    /** @brief Radians per second around the world axes. */
    FVector GetAngularVelocity() const;
    void SetAngularVelocity(const FVector& Velocity);
    /** @brief Sudden push. The change of the velocity is the impulse divided by the mass. */
    void AddImpulse(const FVector& Impulse);
    /** @brief Continuous push. Call it in every FixedTick. */
    void AddForce(const FVector& Force);
    void AddTorque(const FVector& Torque);
    float GetMass() const;
    void SetMass(float Mass);
    void SetGravityScale(float Scale);
    void SetBounce(float Bounce);
    void SetFriction(float Friction);
    void SetLockRotation(bool bLock);
    /** @brief Standing on something. */
    bool IsOnGround() const;
    /** @brief Every setting of the body. */
    BPP::Physics::Body* GetBody() const;

    // ---- Life --------------------------------------------------------------
    /** @brief Remove the object at the end of the frame. */
    void Destroy();
    /** @brief The same for everything that is attached to it, for example all parts of a prefab. */
    void DestroyWithChildren();
    /** @brief Destroy the object after some seconds. 0 stops the countdown. */
    void SetLifeSpan(float Seconds) { LifeSpan = Seconds; }
    float GetLifeSpan() const { return LifeSpan; }
    bool IsPendingKill() const { return bPendingKill; }
    /** @brief False skips Tick and FixedTick. */
    void SetActorTickEnabled(bool bEnabled) { bCanEverTick = bEnabled; }

    // ---- Optimization, see Optimization.hpp --------------------------------
    /** @brief Seconds between two calls of Tick. DeltaTime is then the whole time since the last one. 0 is every frame. */
    void SetTickInterval(float Seconds);
    float GetTickInterval() const { return TickInterval; }
    /** @brief Tick every frame even if g.TickByDistance or g.TickBudgetMs would wait. Pawns begin with true. */
    void SetAlwaysTick(bool bAlways) { bAlwaysTick = bAlways; }
    /** @brief Receive ParallelTick. The threads are used while g.ParallelTick is on, otherwise it runs on the main thread. */
    void SetParallelTick(bool bParallel);
    /** @brief Waiting in the pool of AcquireActor. */
    bool IsPooled() const { return bPooled; }

    void DisableInput() { bInputEnabled = false; if (InputComponent) InputComponent->bEnabled = false; }
    void EnableInput() { bInputEnabled = true; }

    // ---- Components, see Components.hpp -------------------------------------
    /** @brief Component that every actor of this class has. Call it in the constructor. */
    template<class T> T* CreateDefaultSubobject(const std::string& Name) { return static_cast<T*>(MakeComponent(BppClassRegistry::Get().FindClass(typeid(T)), Name, true, [] { return static_cast<UActorComponent*>(new T()); })); }
    /** @brief New component while the game runs. It has begun play when this returns. Null outside of the game. */
    template<class T> T* AddComponent(const std::string& Name = {}) { return static_cast<T*>(MakeComponent(BppClassRegistry::Get().FindClass(typeid(T)), Name, false, [] { return static_cast<UActorComponent*>(new T()); })); }
    /** @brief The same with the name of a class. Null when it is no component. */
    UActorComponent* AddComponent(const std::string& ClassName, const std::string& Name);
    /** @brief First component of a class or of one that derives from it. */
    template<class T> T* GetComponentByClass() const { for (const auto& component : Components) if (auto* found = dynamic_cast<T*>(component.get()); found && !found->IsPendingKill()) return found; return nullptr; }
    template<class T> std::vector<T*> GetComponents() const { std::vector<T*> all; for (const auto& component : Components) if (auto* found = dynamic_cast<T*>(component.get()); found && !found->IsPendingKill()) all.push_back(found); return all; }
    UActorComponent* FindComponent(const std::string& Name) const;
    size_t GetNumComponents() const { return Components.size(); }
    /** @brief The object itself as a component. Everything without another parent is attached to it. */
    USceneComponent* GetRootComponent() const;

    // ---- Shortcuts ---------------------------------------------------------
    /** @brief Timers stop by themselves together with the game. */
    FTimerManager& GetWorldTimerManager() const;
    /** @brief Call a member function later. The timer ends when the actor is destroyed. */
    template<class T> FTimerHandle SetTimer(void (T::*Function)(), float Seconds, bool bLoop = false) { return StartTimer([this, Function] { (static_cast<T*>(this)->*Function)(); }, Seconds, bLoop); }
    FTimerHandle SetTimer(std::function<void()> Function, float Seconds, bool bLoop = false) { return StartTimer(std::move(Function), Seconds, bLoop); }
    void ClearTimer(FTimerHandle& Handle);

    bool bCanEverTick = true;
    /** Bindings of this actor. They are removed together with it. */
    std::unique_ptr<FInputComponent> InputComponent;

    /** @brief Place of the object in the scene arrays, or -1. It changes when other objects are removed. */
    int GetIndex() const;
private:
    friend class UWorld;
    friend BPP_GAMEPLAY std::vector<AActor*> BPP::Gameplay::ScriptsOf(AActor* actor);
    UWorld* World = nullptr;
    AActor* Parent = nullptr;
    FTransform Attachment;
    uint32_t Uid = 0;
    mutable int Cached = -1;
    size_t Slot = SIZE_MAX;                 ///< Entry in Component::scripts. SIZE_MAX for scripts added by code.
    float LifeSpan = 0;
    bool bInputEnabled = true, bBegun = false, bPendingKill = false, bPlain = false;
    bool bAlwaysTick = false, bParallelTick = false, bFromPool = false, bPooled = false;
    float TickInterval = 0, TickWait = -1, TickElapsed = 0, TickStep = 0;
    uint32_t TickDeferred = 0;
    std::vector<FTimerHandle> Timers;
    std::vector<std::unique_ptr<UActorComponent>> Components;
    mutable std::unique_ptr<USceneComponent> Root;

    UActorComponent* MakeComponent(const BppClass* Class, const std::string& Name, bool bDefault, UActorComponent* (*Create)());
    std::vector<AActor*> Siblings() const;
    FTimerHandle StartTimer(std::function<void()> Function, float Seconds, bool bLoop);
    BPP::SceneEditor::Component* Component() const;
    ObjectData* Data() const;
    void Moved() const;
    // The editor calls every script through these functions.
    void OnStart() final { BeginPlay(); }
    void OnUpdate(float Seconds) final { Tick(Seconds); }
    void OnFixedUpdate(float Seconds) final { FixedTick(Seconds); }
    void OnStop() final { EndPlay(); }
};

/** @brief Object with another type, or null. */
template<class T> T* Cast(AActor* Actor) { return dynamic_cast<T*>(Actor); }
template<class T> const T* Cast(const AActor* Actor) { return dynamic_cast<const T*>(Actor); }
inline bool IsValid(const AActor* Actor) { return Actor && Actor->IsValid(); }

namespace BPP::Gameplay {
/** @brief True for classes that can be added to an object. */
BPP_GAMEPLAY bool IsActorClass(const BppClass& Class);
/** @brief True for components, which can be added to an object in the same way. */
BPP_GAMEPLAY bool IsComponentClass(const BppClass& Class);
/** @brief All properties with the values of a new object, by name. */
BPP_GAMEPLAY std::vector<std::pair<std::string, BppValue>> DefaultValues(const BppClass& Class);
}
