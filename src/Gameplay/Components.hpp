#pragma once
/*
 * Components: parts of an actor with a life of their own (Unreal UActorComponent).
 *
 *     BppClass()
 *     class ATank : public AActor {
 *     public:
 *         ATank() {
 *             Tower = CreateDefaultSubobject<UStaticMeshComponent>("Tower");
 *             Tower->Shape = EComponentShape::Cylinder;
 *             Tower->RelativeLocation = {0, .8f, 0};
 *             Arm = CreateDefaultSubobject<USpringArmComponent>("Arm");
 *             Camera = CreateDefaultSubobject<UCameraComponent>("Camera");
 *             Camera->AttachToComponent(Arm);
 *         }
 *         void Tick(float DeltaTime) override { Tower->AddRelativeRotation({0, 90 * DeltaTime, 0}); }
 *         UStaticMeshComponent* Tower; USpringArmComponent* Arm; UCameraComponent* Camera;
 *     };
 *
 * Without code: add a component to an object in Details > Scripts. AttachTo is the name of another component there.
 * While the game runs use AddComponent and DestroyComponent.
 *
 * Order: constructor, OnRegister, InitializeComponent, BeginPlay, TickComponent and FixedTick, EndPlay, OnUnregister, destructor.
 * A component begins before its actor and ends after it.
 */
#include "Gameplay/Actor.hpp"
#include "Core/DelegateCombinations.h"
#include "Core/ReflectionMarkers.hpp"

class UPrimitiveComponent;

BppClass(Abstract, Category="Components")
class BPP_GAMEPLAY UActorComponent : public UObject {
public:
    /** Name inside of the actor. Empty takes the name of the class. */
    BppProperty(Category="Component")
    std::string ComponentName;
    /** Active from the start. */
    BppProperty(Category="Component")
    bool bAutoActivate = true;

    AActor* GetOwner() const { return Owner; }
    UWorld* GetWorld() const { return Owner ? Owner->GetWorld() : nullptr; }
    const std::string& GetName() const { return ComponentName; }
    /** @brief An inactive component does not tick and does nothing by itself. */
    BppFunction(Category="Component")
    void Activate();
    BppFunction(Category="Component")
    void Deactivate();
    void SetActive(bool bActive) { if (bActive) Activate(); else Deactivate(); }
    bool IsActive() const { return bActive; }
    bool IsRegistered() const { return bRegistered; }
    bool HasBegunPlay() const { return bBegun; }
    /** @brief Remove it from the actor at the end of the frame. */
    BppFunction(Category="Component")
    void DestroyComponent();
    bool IsPendingKill() const { return bPendingKill; }
    std::vector<std::string> ComponentTags;
    bool ComponentHasTag(const std::string& Tag) const;
    /** False skips TickComponent and FixedTick. */
    bool bCanEverTick = true;
protected:
    /** @brief The component belongs to an actor in the world now. Things in the scene are made here. */
    virtual void OnRegister() {}
    virtual void OnUnregister() {}
    /** @brief After all components of the actor are registered. */
    virtual void InitializeComponent() {}
    virtual void BeginPlay() {}
    virtual void TickComponent(float DeltaTime) { (void)DeltaTime; }
    /** @brief Before every step of physics. */
    virtual void FixedTick(float DeltaTime) { (void)DeltaTime; }
    /** @brief At the end of the frame, after everything has moved. Parents come before their children. */
    virtual void UpdateScene() {}
    /** @brief After the bones of all characters have moved. */
    virtual void AfterAnimation() {}
    /** @brief Colliders take their place before a step of physics, also while the component does not tick. */
    virtual void PrepareStep(float DeltaTime) { (void)DeltaTime; }
    virtual void EndPlay() {}
    virtual void OnActivated() {}
    virtual void OnDeactivated() {}
    /** @brief New code was loaded while the game runs. */
    virtual void OnReloaded() {}
private:
    friend class UWorld;
    friend class AActor;
    AActor* Owner = nullptr;
    size_t Slot = SIZE_MAX;
    bool bActive = false, bRegistered = false, bBegun = false, bPendingKill = false, bDefault = false;
};

/** @brief Component with a place. Its transform is relative to the component it is attached to, or to the actor. */
BppClass(Category="Components")
class BPP_GAMEPLAY USceneComponent : public UActorComponent {
public:
    BppProperty(Category="Transform")
    FVector RelativeLocation;
    BppProperty(Category="Transform")
    FRotator RelativeRotation;
    BppProperty(Category="Transform")
    FVector RelativeScale = FVector(1);
    /** Name of the component that carries this one. Empty is the actor itself. */
    BppProperty(Category="Transform")
    std::string AttachTo;
    BppProperty(Category="Component")
    bool bVisible = true;
    ~USceneComponent() override;

    /** @brief The component of the actor itself. Moving it moves the actor. */
    bool IsRootComponent() const { return bRoot; }
    /** @param bKeepWorldTransform It stays where it is now. Otherwise the relative transform is kept. */
    void AttachToComponent(USceneComponent* Parent, bool bKeepWorldTransform = false);
    void DetachFromComponent(bool bKeepWorldTransform = true) { AttachToComponent(nullptr, bKeepWorldTransform); }
    USceneComponent* GetAttachParent() const { return Parent; }
    const std::vector<USceneComponent*>& GetAttachChildren() const { return Children; }

    FTransform GetComponentTransform() const;
    FVector GetComponentLocation() const { return GetComponentTransform().Location; }
    FRotator GetComponentRotation() const { return GetComponentTransform().Rotation; }
    FVector GetComponentScale() const { return GetComponentTransform().Scale3D; }
    FVector GetForwardVector() const { return GetComponentRotation().RotateVector(FVector::ForwardVector); }
    FVector GetRightVector() const { return GetComponentRotation().RotateVector(FVector::RightVector); }
    FVector GetUpVector() const { return GetComponentRotation().RotateVector(FVector::UpVector); }
    FTransform GetRelativeTransform() const;
    void SetRelativeTransform(const FTransform& Transform);
    void SetRelativeLocation(const FVector& Location) { auto t = GetRelativeTransform(); t.Location = Location; SetRelativeTransform(t); }
    void SetRelativeRotation(const FRotator& Rotation) { auto t = GetRelativeTransform(); t.Rotation = Rotation; SetRelativeTransform(t); }
    void SetRelativeScale(const FVector& Scale) { auto t = GetRelativeTransform(); t.Scale3D = Scale; SetRelativeTransform(t); }
    void AddRelativeLocation(const FVector& Offset) { SetRelativeLocation(GetRelativeTransform().Location + Offset); }
    void AddRelativeRotation(const FRotator& Rotation) { SetRelativeRotation(FRotator(GetRelativeTransform().Rotation.Quaternion() * Rotation.Quaternion())); }
    void SetWorldTransform(const FTransform& Transform);
    void SetWorldLocation(const FVector& Location) { auto t = GetComponentTransform(); t.Location = Location; SetWorldTransform(t); }
    void SetWorldRotation(const FRotator& Rotation) { auto t = GetComponentTransform(); t.Rotation = Rotation; SetWorldTransform(t); }
    void SetVisibility(bool bShow) { bVisible = bShow; }
    /** @brief False when it, one of its parents or the actor is hidden. */
    bool IsVisible() const;
protected:
    /** @brief Where attached components begin. A spring arm returns its end. */
    virtual FTransform GetSocketTransform() const { return GetComponentTransform(); }
private:
    friend class AActor;
    friend class UWorld;
    USceneComponent* Parent = nullptr;
    std::vector<USceneComponent*> Children;
    bool bRoot = false;
};

BppEnum()
enum class ECollisionResponse { None, Overlap, Block };
/** Something entered or left: this component and the other actor. */
using FComponentOverlapSignature = TMulticastDelegate<UPrimitiveComponent*, AActor*>;
using FComponentHitSignature = TMulticastDelegate<UPrimitiveComponent*, AActor*, const FHitResult&>;

/** @brief Component with a form in the scene. The renderer and physics treat it like any other object. */
BppClass(Abstract, Category="Components")
class BPP_GAMEPLAY UPrimitiveComponent : public USceneComponent {
public:
    /** Overlap only reports, Block also stops moving objects. */
    BppProperty(Category="Collision")
    ECollisionResponse Collision = ECollisionResponse::None;
    BppProperty(Category="Rendering")
    bool bCastShadow = true;
    FComponentOverlapSignature OnComponentBeginOverlap, OnComponentEndOverlap;
    FComponentHitSignature OnComponentHit;

    /** @brief Actors that touch it now. */
    std::vector<AActor*> GetOverlappingActors() const;
    /** @brief Place of its object in the scene arrays, or -1. */
    int GetSceneIndex() const;
protected:
    void OnRegister() override;
    void OnUnregister() override;
    void PrepareStep(float DeltaTime) override { Sync(DeltaTime); }
    void UpdateScene() override { Sync(0); }
    /** @brief Make the object of the scene. Returns its index. */
    virtual int CreateSceneObject() = 0;
    /** @brief Size of the object relative to the component. */
    virtual FVector GetShapeScale() const { return FVector(1); }
    /** @brief Give changed properties to the object. Called in every frame. */
    virtual void ApplyProperties(int Index) { (void)Index; }
    virtual bool ShowsObject() const { return true; }
    void CreateObject();
private:
    friend class UWorld;
    uint32_t Part = 0;
    mutable int Cached = -1;
    void Sync(float step);
};

/** @brief Look of a mesh. An empty texture and material keep the usual surface. */
BppClass(Abstract, Category="Components")
class BPP_GAMEPLAY UMeshComponent : public UPrimitiveComponent {
public:
    BppProperty(Category="Rendering")
    TAssetRef<EAssetType::Material> Material;
    BppProperty(Category="Rendering")
    TAssetRef<EAssetType::Texture> Texture;
    BppProperty(Category="Rendering")
    BPP::FLinearColor Color;
    /** @brief Every value of the surface. Material assets are applied before. */
    FMaterial GetSurface() const;
    void SetSurface(const FMaterial& Values);
protected:
    void ApplyProperties(int Index) override;
private:
    std::string shownMaterial, shownTexture;
    BPP::FLinearColor shownColor;
};
BppEnum()
enum class EComponentShape { Cube, Sphere, Plane, Cylinder, Cone, Torus, Capsule };
BppClass(Category="Components")
class BPP_GAMEPLAY UStaticMeshComponent : public UMeshComponent {
public:
    /** Mesh asset. Empty shows the shape. */
    BppProperty(Category="Mesh")
    TAssetRef<EAssetType::Mesh> Mesh;
    BppProperty(Category="Mesh")
    EComponentShape Shape = EComponentShape::Cube;
    /** @brief Show another mesh asset, also while the game runs. */
    void SetStaticMesh(const std::string& Asset) { Mesh = Asset; }
protected:
    int CreateSceneObject() override;
    void ApplyProperties(int Index) override;
private:
    std::string shownMesh;
    EComponentShape shownShape = EComponentShape::Cube;
};

/** @brief Invisible form for collisions and triggers. */
BppClass(Abstract, Category="Components")
class BPP_GAMEPLAY UShapeComponent : public UPrimitiveComponent {
public:
    UShapeComponent() { Collision = ECollisionResponse::Overlap; }
    /** Draw the outline while the game runs. */
    BppProperty(Category="Collision")
    bool bDrawShape = false;
protected:
    bool ShowsObject() const override { return false; }
    void TickComponent(float DeltaTime) override;
};
BppClass(Category="Components")
class BPP_GAMEPLAY UBoxComponent : public UShapeComponent {
public:
    /** Half of each side. */
    BppProperty(Category="Shape")
    FVector BoxExtent = FVector(.5f);
protected:
    int CreateSceneObject() override;
    FVector GetShapeScale() const override { return BoxExtent * 2; }
};
BppClass(Category="Components")
class BPP_GAMEPLAY USphereComponent : public UShapeComponent {
public:
    BppProperty(Min=0.001, Max=10000, Category="Shape")
    float SphereRadius = .5f;
protected:
    int CreateSceneObject() override;
    FVector GetShapeScale() const override { return FVector(SphereRadius * 2); }
};
BppClass(Category="Components")
class BPP_GAMEPLAY UCapsuleComponent : public UShapeComponent {
public:
    BppProperty(Min=0.001, Max=1000, Category="Shape")
    float CapsuleRadius = .25f;
    /** From the middle to the top, with the round end. */
    BppProperty(Min=0.001, Max=1000, Category="Shape")
    float CapsuleHalfHeight = .5f;
protected:
    int CreateSceneObject() override;
    FVector GetShapeScale() const override;
};

BppEnum()
enum class ELampType { Point, Spot, Area };
/** @brief Lamp. It shines down in local space, so a lamp without a rotation lights the floor. A scene shows up to 256 of them. */
BppClass(Category="Components")
class BPP_GAMEPLAY ULightComponent : public UPrimitiveComponent {
public:
    BppProperty(Min=0, Max=1000, Category="Light")
    float Intensity = 6;
    BppProperty(Min=0.01, Max=1000, Category="Light")
    float Range = 6;
    BppProperty(Category="Light")
    BPP::FLinearColor LightColor{1, .82f, .58f, 1};
    /** Spot shines in a cone, Area is a bright rectangle. */
    BppProperty(Category="Light")
    ELampType LightType = ELampType::Point;
    /** Half angles of the cone in degrees. */
    BppProperty(Min=0, Max=85, Category="Light")
    float InnerConeAngle = 25;
    BppProperty(Min=1, Max=85, Category="Light")
    float OuterConeAngle = 35;
    BppProperty(Min=0.01, Max=1000, Category="Light")
    float SourceWidth = 1;
    BppProperty(Min=0.01, Max=1000, Category="Light")
    float SourceHeight = 1;
    BppProperty(Category="Light")
    bool bLightShadows = false;
    /** Small shadows where things touch, when the look of the scene allows them. */
    BppProperty(Category="Light")
    bool bContactShadows = false;
    /** Size of the source. Shadows become softer with the distance. */
    BppProperty(Min=0, Max=10, Category="Light")
    float ShadowSoftness = 0;
    /** Strength in volumetric fog. */
    BppProperty(Min=0, Max=100, Category="Light")
    float VolumetricIntensity = 1;
    /** Picture that colors the light, like a slide in a projector. */
    BppProperty(Category="Light")
    TAssetRef<EAssetType::Texture> LightPicture;
protected:
    int CreateSceneObject() override;
    void ApplyProperties(int Index) override;
};

/** @brief Takes a picture of its surroundings, which shiny surfaces inside of its box mirror. Works with a sky light or without. */
BppClass(Category="Components")
class BPP_GAMEPLAY UReflectionProbeComponent : public UPrimitiveComponent {
public:
    /** Half size of the box. */
    BppProperty(Category="Probe")
    FVector BoxExtent = FVector(5, 5, 5);
    BppProperty(Min=0, Max=1000, Category="Probe")
    float BlendDistance = 1;
protected:
    int CreateSceneObject() override;
    void ApplyProperties(int Index) override;
};

/** @brief Changes the look of the picture while the camera is inside of its box. Set Look in C++, or choose a ready one with Preset. */
BppClass(Category="Components")
class BPP_GAMEPLAY UPostProcessComponent : public UPrimitiveComponent {
public:
    /** Neutral, Realistic, Cinematic, Night, Dream or OldFilm. Empty uses Look. */
    BppProperty(Category="Look")
    std::string Preset;
    BppProperty(Category="Look")
    FVector BoxExtent = FVector(5, 5, 5);
    BppProperty(Min=0, Max=1000, Category="Look")
    float BlendDistance = 1;
    FPostProcess Look;
protected:
    int CreateSceneObject() override;
    void ApplyProperties(int Index) override;
};

/** @brief The view of the actor. The last one that was activated is used. SetViewTarget chooses the one of another actor. */
BppClass(Category="Components")
class BPP_GAMEPLAY UCameraComponent : public USceneComponent {
public:
    BppProperty(Min=5, Max=170, Category="Camera")
    float FieldOfView = 70;
    /** Look where the player looks instead of where the component points. Only on pawns. */
    BppProperty(Category="Camera")
    bool bUsePawnControlRotation = false;
    FRotator GetViewRotation() const;
protected:
    void OnActivated() override;
    void UpdateScene() override;
};

/** @brief Holds a camera at a distance and pulls it closer when a wall is between. */
BppClass(Category="Components")
class BPP_GAMEPLAY USpringArmComponent : public USceneComponent {
public:
    BppProperty(Min=0, Max=1000, Category="Camera")
    float TargetArmLength = 4;
    /** Added to the end of the arm, along its axes. */
    BppProperty(Category="Camera")
    FVector SocketOffset;
    BppProperty(Category="Camera")
    bool bUsePawnControlRotation = true;
    BppProperty(Category="Camera")
    bool bDoCollisionTest = true;
    /** Speed with which the end follows. 0 follows at once. */
    BppProperty(Min=0, Max=100, Category="Camera")
    float CameraLagSpeed = 0;
protected:
    void BeginPlay() override { end = {}; valid = false; }
    void UpdateScene() override;
    FTransform GetSocketTransform() const override;
private:
    FTransform end;
    bool valid = false;
    FTransform Wanted() const;
};

/** @brief Physics of the actor itself as a component. */
BppClass(Category="Components")
class BPP_GAMEPLAY UPhysicsComponent : public UActorComponent {
public:
    /** 1 dynamic, 2 static, 3 kinematic, 4 trigger, 5 character. */
    BppProperty(Min=1, Max=5, Category="Physics")
    int Kind = 1;
    BppProperty(Min=0.001, Max=100000, Category="Physics")
    float Mass = 1;
    BppProperty(Min=0, Max=1, Category="Physics")
    float Bounce = .35f;
    BppProperty(Min=0, Max=10, Category="Physics")
    float Friction = .5f;
    BppProperty(Min=-10, Max=10, Category="Physics")
    float GravityScale = 1;
    void AddForce(const FVector& Force) { if (GetOwner()) GetOwner()->AddForce(Force); }
    void AddImpulse(const FVector& Impulse) { if (GetOwner()) GetOwner()->AddImpulse(Impulse); }
protected:
    void OnRegister() override;
};

/** @brief Particle effect that follows the component. */
BppClass(Category="Components")
class BPP_GAMEPLAY UParticleComponent : public USceneComponent {
public:
    /** 0 fire, 1 smoke, 2 sparks, 3 explosion, 4 snow. */
    BppProperty(Min=0, Max=4, Category="Effect")
    int Effect = 0;
    BppProperty(Min=0.01, Max=100, Category="Effect")
    float Size = 1;
    BppProperty(Min=0, Max=20, Category="Effect")
    float Amount = 1;
protected:
    void OnActivated() override;
    void OnDeactivated() override;
    void UpdateScene() override;
    void EndPlay() override { OnDeactivated(); }
private:
    uint32_t handle = 0;
};

/** @brief Smooth curve through points, for paths, rails and roads. The points are relative to the component. */
BppClass(Category="Components")
class BPP_GAMEPLAY USplineComponent : public USceneComponent {
public:
    BppProperty(Category="Spline")
    std::vector<FVector> Points = {FVector(0, 0, 0), FVector(0, 0, -5)};
    BppProperty(Category="Spline")
    bool bClosedLoop = false;
    /** Draw the curve while the game runs. */
    BppProperty(Category="Spline")
    bool bDrawSpline = false;
    /** @brief Length of the curve. Call UpdateSpline after changing Points. */
    float GetSplineLength() const;
    /** @brief Point of the world at a distance along the curve. A closed curve starts again at its end. */
    FVector GetLocationAtDistance(float Distance) const;
    FVector GetDirectionAtDistance(float Distance) const;
    FTransform GetTransformAtDistance(float Distance) const { return {GetLocationAtDistance(Distance), GetDirectionAtDistance(Distance).Rotation()}; }
    /** @brief Distance along the curve that is nearest to a point of the world. */
    float FindDistanceNearestTo(const FVector& Location) const;
    void UpdateSpline() { table.clear(); }
protected:
    void TickComponent(float DeltaTime) override;
private:
    static constexpr int Steps = 24;
    mutable std::vector<float> table;       ///< Length up to each step.
    size_t Segments() const { return Points.size() < 2 ? 0 : Points.size() - (bClosedLoop ? 0 : 1); }
    FVector Local(float key) const;
    void Measure() const;
    float KeyAt(float distance) const;
};

/** @brief Base of components that move their actor. */
BppClass(Abstract, Category="Movement")
class BPP_GAMEPLAY UMovementComponent : public UActorComponent {
public:
    FVector Velocity;
    virtual float GetMaxSpeed() const { return 0; }
    /** @brief Stop at once. */
    virtual void StopMovement() { Velocity = {}; }
};
