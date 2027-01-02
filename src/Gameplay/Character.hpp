#pragma once
#include "Gameplay/World.hpp"
#include "Core/ReflectionMarkers.hpp"

class AController;
class UCharacterMovementComponent;

/** @brief Actor that is moved by a player or by code. */
BppClass(Category="Characters")
class BPP_GAMEPLAY APawn : public AActor {
public:
    /** Input and the camera need every frame. */
    APawn() { SetAlwaysTick(true); }
    /** @brief Ask for a movement in a direction of the world. The scale is usually an axis value. */
    void AddMovementInput(const FVector& Direction, float Scale = 1) { wanted += Direction * Scale; }
    /** @brief Sum of all requests since the last call, at most 1 long. */
    FVector ConsumeMovementInputVector() { const auto input = wanted.GetClampedToMaxSize(1); wanted = {}; return input; }
    /** @brief Turn the view. The object itself does not turn. */
    void AddControllerYawInput(float Degrees) { control.Yaw = FRotator::NormalizeAxis(control.Yaw + Degrees); }
    void AddControllerPitchInput(float Degrees) { control.Pitch = std::clamp(control.Pitch + Degrees, -89.f, 89.f); }
    FRotator GetControlRotation() const { return control; }
    void SetControlRotation(const FRotator& Rotation) { control = Rotation; }
    /** @brief Who controls it, or null. See Framework.hpp. */
    AController* GetController() const;
protected:
    virtual void PossessedBy(AController* Controller) { (void)Controller; }
    virtual void UnPossessed() {}
private:
    friend class AController;
    void Leave();
    FObjectHandle controller;
    FVector wanted;
    FRotator control;
};

/**
 * @brief Character that walks, runs, jumps and has a camera. It works without any code: add it to a capsule and press Play.
 * Keys: MoveForward, MoveRight, Jump and Sprint. Call BindMouseLook in SetupInput to enable Turn and LookUp.
 */
BppClass(Category="Characters")
class BPP_GAMEPLAY ACharacter : public APawn {
public:
    /** Units per second. */
    BppProperty(Min=0, Max=50, Category="Movement")
    float WalkSpeed = 5;
    BppProperty(Min=0, Max=50, Category="Movement")
    float SprintSpeed = 9;
    /** Upward speed of a jump. */
    BppProperty(Min=0, Max=50, Category="Movement")
    float JumpSpeed = 5.5f;
    /** How well it can be steered in the air. 0 is not at all. */
    BppProperty(Min=0, Max=1, Category="Movement")
    float AirControl = .3f;
    /** Jumps without touching the ground, 2 is a double jump. */
    BppProperty(Min=0, Max=5, Category="Movement")
    int JumpMaxCount = 1;
    /**
     * Calculated movement instead of forces: stairs, slopes with a limit, crouching, swimming and lifts.
     * See UCharacterMovementComponent, which gets the speeds of this character.
     */
    BppProperty(Category="Movement")
    bool bAdvancedMovement = false;
    /** False for characters that are not moved by the player. */
    BppProperty(Category="Control")
    bool bPlayerControlled = true;
    /** Distance of the camera. 0 is the view from the eyes. */
    BppProperty(Min=0, Max=50, Category="Camera")
    float CameraDistance = 5;
    /** Height of the camera target above the middle of the object. */
    BppProperty(Min=-5, Max=10, Category="Camera")
    float CameraHeight = .8f;
    BppProperty(Min=0, Max=2, Category="Camera")
    float MouseSensitivity = .12f;
    BppProperty(Min=20, Max=140, Category="Camera")
    float FieldOfView = 70;

    BppFunction(Category="Character")
    void Jump();
    BppFunction(Category="Character")
    void StopJumping();
    BppFunction(Category="Character")
    void Sprint();
    BppFunction(Category="Character")
    void StopSprinting();
    /** @brief Only with the advanced movement. The key is C. */
    BppFunction(Category="Character")
    void Crouch();
    BppFunction(Category="Character")
    void StopCrouching();
    /** @brief The component of the advanced movement, or null. */
    UCharacterMovementComponent* GetCharacterMovement() const { return movement; }
    bool IsFalling() const;
    bool IsSprinting() const { return sprinting; }

    void MoveForward(float Value);
    void MoveRight(float Value);
    void LookUp(float Value);
    void Turn(float Value);
protected:
    void BindMouseLook(FInputComponent& Input);
    void SetupInput(FInputComponent& Input) override;
    void BeginPlay() override;
    void Tick(float DeltaTime) override;
    void FixedTick(float DeltaTime) override;
    /** @brief The character left or reached the ground. */
    virtual void OnLanded() {}
    virtual void OnJumped() {}
private:
    FVector steer;
    bool sprinting = false, grounded = false;
    UCharacterMovementComponent* movement = nullptr;
    int jumps = 0;
    float airTime = 0;
};
