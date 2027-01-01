#pragma once
/*
 * Movement that is calculated and not left to forces: characters on stairs, slopes and lifts, in water and in the air, and cars.
 *
 *     class AHero : public APawn {
 *     public:
 *         AHero() { Movement = CreateDefaultSubobject<UCharacterMovementComponent>("Movement"); }
 *         void SetupInput(FInputComponent& Input) override {
 *             Input.BindAxis("MoveForward", this, &AHero::Forward);
 *             Input.BindAction("Jump", IE_Pressed, Movement, &UCharacterMovementComponent::Jump);
 *         }
 *         void Forward(float Value) { AddMovementInput(GetControlRotation().Vector(), Value); }
 *         UCharacterMovementComponent* Movement;
 *     };
 *
 * ACharacter uses it when its property bAdvancedMovement is on.
 */
#include "Gameplay/Components.hpp"
#include "Physichs/Vehicle.hpp"
#include "Core/ReflectionMarkers.hpp"

BppEnum()
enum class EMovementMode : uint8_t { None, Walking, Falling, Swimming, Flying, Custom };

/** @brief Moves the capsule of its actor with exact collisions. */
BppClass(Category="Movement")
class BPP_GAMEPLAY UCharacterMovementComponent : public UActorComponent {
public:
    BppProperty(Min=0, Max=100, Category="Speed")
    float MaxWalkSpeed = 5;
    BppProperty(Min=0, Max=100, Category="Speed")
    float MaxSprintSpeed = 9;
    BppProperty(Min=0, Max=100, Category="Speed")
    float MaxCrouchSpeed = 2.4f;
    BppProperty(Min=0, Max=100, Category="Speed")
    float MaxSwimSpeed = 3;
    BppProperty(Min=0, Max=100, Category="Speed")
    float MaxFlySpeed = 8;
    /** Units per second that the speed grows in a second. */
    BppProperty(Min=0, Max=500, Category="Speed")
    float Acceleration = 40;
    /** The same without input. */
    BppProperty(Min=0, Max=500, Category="Speed")
    float Braking = 30;
    /** Share of the acceleration in the air. */
    BppProperty(Min=0, Max=1, Category="Jump")
    float AirControl = .3f;
    BppProperty(Min=0, Max=50, Category="Jump")
    float JumpSpeed = 5.5f;
    BppProperty(Min=0, Max=5, Category="Jump")
    int JumpMaxCount = 1;
    /** Seconds after leaving an edge in which a jump still works. */
    BppProperty(Min=0, Max=1, Category="Jump")
    float CoyoteTime = .1f;
    BppProperty(Min=-5, Max=5, Category="Jump")
    float GravityScale = 1;
    /** Highest stair. */
    BppProperty(Min=0, Max=2, Category="Ground")
    float MaxStepHeight = .4f;
    /** Steepest slope in degrees that can be walked on. */
    BppProperty(Min=0, Max=89, Category="Ground")
    float MaxSlope = 46;
    /** Height while crouching, compared with standing. */
    BppProperty(Min=.2, Max=1, Category="Ground")
    float CrouchHeight = .6f;
    /** Lifts and other moving things carry the character. */
    BppProperty(Category="Ground")
    bool bFollowPlatforms = true;
    /** Turn the actor towards its movement, in degrees per second. 0 is off. */
    BppProperty(Min=0, Max=3600, Category="Ground")
    float TurnSpeed = 0;
    /** Upward force in water. 1 floats, less sinks. */
    BppProperty(Min=0, Max=3, Category="Water")
    float Buoyancy = 1.15f;

    TMulticastDelegate<EMovementMode, EMovementMode> OnModeChanged;     ///< Old and new mode.
    TMulticastDelegate<float> OnLanded;                                 ///< Speed of the fall.

    BppFunction(Category="Movement")
    void Jump();
    /** @brief Releasing the key early gives a lower jump. */
    BppFunction(Category="Movement")
    void StopJumping();
    BppFunction(Category="Movement")
    void Crouch();
    /** @brief Stand up as soon as there is room. */
    BppFunction(Category="Movement")
    void UnCrouch();
    BppFunction(Category="Movement")
    void SetSprinting(bool bSprint) { sprinting = bSprint; }
    /** @brief Throw the character. */
    void Launch(const FVector& Speed) { launch = Speed; launched = true; }
    void SetMovementMode(EMovementMode Mode);
    EMovementMode GetMovementMode() const { return mode; }
    /** @brief Direction for the next step for actors that are no pawn. The length is at most 1. */
    void AddInput(const FVector& Direction) { input += Direction; }
    BppFunction(Category="Movement")
    bool IsWalking() const { return mode == EMovementMode::Walking; }
    BppFunction(Category="Movement")
    bool IsFalling() const { return mode == EMovementMode::Falling; }
    BppFunction(Category="Movement")
    bool IsSwimming() const { return mode == EMovementMode::Swimming; }
    BppFunction(Category="Movement")
    bool IsFlying() const { return mode == EMovementMode::Flying; }
    BppFunction(Category="Movement")
    bool IsCrouching() const { return crouched; }
    bool IsSprinting() const { return sprinting; }
    FVector GetVelocity() const { return velocity; }
    void SetVelocity(const FVector& Speed) { velocity = Speed; }
    /** @brief What the character stands on, or null. */
    AActor* GetFloorActor() const;
    FVector GetFloorNormal() const { return floorNormal; }
protected:
    void BeginPlay() override;
    void EndPlay() override;
    void FixedTick(float DeltaTime) override;
    /**
     * @brief Your own movement for the mode Custom, for example climbing. Change velocity and call MoveBy.
     * @param Input Wanted direction, at most 1 long.
     */
    virtual void MoveCustom(const FVector& Input, float DeltaTime) { (void)Input; MoveBy(velocity * DeltaTime); }
    /** @brief Move as far as possible and slide along walls. Returns the way that was made. */
    FVector MoveBy(const FVector& Way, bool bStairs = false);
    FVector velocity;
private:
    struct FFloor { bool found = false, walkable = false; float distance = 0; FVector normal{0, 1, 0}, point; uint32_t uid = 0; };
    EMovementMode mode = EMovementMode::Falling;
    FVector input, launch, position, floorNormal{0, 1, 0};
    bool sprinting = false, crouched = false, wantsCrouch = false, launched = false, jumping = false;
    int jumps = 0;
    float airTime = 0, radius = .4f, half = .9f, standing = .9f, offset = 0;
    uint32_t base = 0;
    FTransform baseBefore;
    glm::vec3 shapeCenter{0};
    FFloor FindFloor(float Reach) const;
    bool Touches(const FVector& Way, float& Distance, FVector& Normal, uint32_t* Uid = nullptr) const;
    void PushOut();
    bool StepUp(const FVector& Way);
    void Accelerate(const FVector& Wanted, float Rate, float DeltaTime, bool bVertical);
    void SetHeight(float Half);
    bool InWater() const;
};

/** @brief One wheel of UVehicleComponent for Details and code. */
BppStruct()
struct FVehicleWheel {
    /** Middle of the wheel relative to the actor, in world units. */
    BppProperty()
    FVector Place;
    BppProperty(Min=.05, Max=5)
    float Radius = .35f;
    BppProperty()
    bool bSteers = false;
    BppProperty()
    bool bDriven = false;
    BppProperty()
    bool bHandbrake = false;
    /** Name of an object of the level that shows the wheel. It turns, steers and moves with the spring. */
    BppProperty()
    std::string Object;
};
/** @brief A car. Add it to a dynamic body and give it wheels. Without any it makes four from the size of the body. */
BppClass(Category="Movement")
class BPP_GAMEPLAY UVehicleComponent : public UActorComponent {
public:
    BppProperty(Category="Wheels")
    std::vector<FVehicleWheel> Wheels;
    /** Way of the springs. */
    BppProperty(Min=.02, Max=2, Category="Suspension")
    float SpringTravel = .25f;
    /** Swings per second. 1.2 is soft, 2.5 is a sports car. */
    BppProperty(Min=.3, Max=8, Category="Suspension")
    float SpringFrequency = 1.8f;
    BppProperty(Min=0, Max=2, Category="Suspension")
    float SpringDamping = .45f;
    BppProperty(Min=0, Max=1, Category="Suspension")
    float AntiRoll = .3f;
    BppProperty(Min=0, Max=200000, Category="Engine")
    float EngineForce = 6000;
    BppProperty(Min=0, Max=400000, Category="Engine")
    float BrakeForce = 14000;
    /** Units per second. */
    BppProperty(Min=1, Max=200, Category="Engine")
    float TopSpeed = 45;
    BppProperty(Min=0, Max=80, Category="Steering")
    float MaxSteerAngle = 34;
    BppProperty(Min=0, Max=1, Category="Steering")
    float SteeringAtTopSpeed = .35f;
    /** Friction of the tyres forwards and sideways. Ice has .1. */
    BppProperty(Min=0, Max=5, Category="Tyres")
    float Grip = 1.15f;
    BppProperty(Min=0, Max=5, Category="Tyres")
    float SideGrip = 1.1f;
    BppProperty(Min=0, Max=20, Category="Air")
    float Drag = .45f;
    BppProperty(Min=0, Max=20, Category="Air")
    float Downforce = 0;
    /** Lowers the middle of the mass, so the car does not fall over. */
    BppProperty(Min=0, Max=2, Category="Air")
    float LowWeight = .3f;
    /** Drive with the keys MoveForward, MoveRight and Jump for the handbrake. */
    BppProperty(Category="Control")
    bool bPlayerControlled = false;

    /** @brief -1 is backwards, 1 forwards. Against the movement it brakes. */
    BppFunction(Category="Vehicle")
    void SetThrottle(float Value) { vehicle.throttle = Value; }
    /** @brief 1 is right. */
    BppFunction(Category="Vehicle")
    void SetSteering(float Value) { vehicle.steering = Value; }
    BppFunction(Category="Vehicle")
    void SetBrake(float Value) { vehicle.brake = Value; }
    BppFunction(Category="Vehicle")
    void SetHandbrake(bool bPulled) { vehicle.handbrake = bPulled ? 1.f : 0.f; }
    /** @brief Forwards in units per second. */
    BppFunction(Category="Vehicle")
    float GetForwardSpeed() const { return vehicle.speed; }
    BppFunction(Category="Vehicle")
    int GetWheelsOnGround() const { return vehicle.onGround; }
    /** @brief Largest slip of all tyres. Above 1 they slide. */
    BppFunction(Category="Vehicle")
    float GetSlip() const;
    const BPP::Physics::Vehicle& GetState() const { return vehicle; }
protected:
    void BeginPlay() override;
    void TickComponent(float DeltaTime) override;
    void FixedTick(float DeltaTime) override;
private:
    BPP::Physics::Vehicle vehicle;
    std::vector<uint32_t> shown;            ///< Objects of the wheels.
    std::vector<glm::vec3> turns;           ///< Their rotation at the start, relative to the car.
    void Setup();
};
