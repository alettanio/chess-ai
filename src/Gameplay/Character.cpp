#include "Gameplay/Character.hpp"

void ACharacter::SetupInput(FInputComponent& input) {
    if (!bPlayerControlled) return;
    input.BindAxis("MoveForward", this, &ACharacter::MoveForward);
    input.BindAxis("MoveRight", this, &ACharacter::MoveRight);
    input.BindAxis("Turn", this, &ACharacter::Turn);
    input.BindAxis("LookUp", this, &ACharacter::LookUp);
    input.BindAction("Jump", IE_Pressed, this, &ACharacter::Jump);
    input.BindAction("Jump", IE_Released, this, &ACharacter::StopJumping);
    input.BindAction("Sprint", IE_Pressed, this, &ACharacter::Sprint);
    input.BindAction("Sprint", IE_Released, this, &ACharacter::StopSprinting);
}
void ACharacter::BeginPlay() {
    if (GetMotion() == EMotion::Disabled || GetMotion() == EMotion::Static) SetMotion(EMotion::Dynamic);
    // The speed is set directly, so the body must neither fall over nor stick to walls.
    SetLockRotation(true);
    SetFriction(0);
    SetBounce(0);
    SetControlRotation({-12, GetActorRotation().Yaw, 0});
    if (bPlayerControlled) GetWorld()->SetMouseLocked(true);
}
void ACharacter::MoveForward(float value) { AddMovementInput(FRotator(0, GetControlRotation().Yaw, 0).Vector(), value); }
void ACharacter::MoveRight(float value) { AddMovementInput(FRotator(0, GetControlRotation().Yaw, 0).RotateVector(FVector::RightVector), value); }
void ACharacter::Turn(float value) { AddControllerYawInput(-value * MouseSensitivity); }
void ACharacter::LookUp(float value) { AddControllerPitchInput(-value * MouseSensitivity); }
void ACharacter::Sprint() { sprinting = true; }
void ACharacter::StopSprinting() { sprinting = false; }
void ACharacter::Jump() {
    // A moment after leaving an edge still counts as standing.
    const bool standing = IsOnGround() || (!jumps && airTime < .1f);
    if (!standing && jumps >= JumpMaxCount) return;
    if (!standing && !jumps) jumps = 1;
    if (jumps >= JumpMaxCount) return;
    ++jumps;
    auto velocity = GetVelocity();
    velocity.Y = JumpSpeed;
    SetVelocity(velocity);
    airTime = 1;
    grounded = false;
    OnJumped();
}
/** Releasing the key early gives a lower jump. */
void ACharacter::StopJumping() { auto velocity = GetVelocity(); if (velocity.Y > JumpSpeed * .5f) { velocity.Y = JumpSpeed * .5f; SetVelocity(velocity); } }

void ACharacter::FixedTick(float seconds) {
    auto velocity = GetVelocity();
    const bool now = IsOnGround() && velocity.Y < JumpSpeed * .5f;
    airTime = now ? 0 : airTime + seconds;
    if (now) { if (!grounded) OnLanded(); jumps = 0; }
    grounded = now;
    const auto target = steer * (sprinting ? SprintSpeed : WalkSpeed);
    const float control = now ? 14.f : 14.f * AirControl;
    const auto moved = FMath::VInterpTo(velocity.GetHorizontal(), target, seconds, control);
    // Without input a character in the air keeps its speed.
    if (now || !steer.IsNearlyZero()) velocity = {moved.X, velocity.Y, moved.Z};
    SetVelocity(velocity);
}
void ACharacter::Tick(float seconds) {
    steer = ConsumeMovementInputVector();
    auto rotation = GetActorRotation();
    if (CameraDistance <= 0 && bPlayerControlled) rotation = {0, GetControlRotation().Yaw, 0};
    else if (!steer.IsNearlyZero(.1f)) rotation = FMath::RInterpTo({0, rotation.Yaw, 0}, {0, steer.Rotation().Yaw, 0}, seconds, 12);
    if (rotation != GetActorRotation()) SetActorRotation(rotation);
    if (!bPlayerControlled) return;
    const auto eyes = GetActorLocation() + FVector(0, CameraHeight, 0);
    if (CameraDistance <= 0) { GetWorld()->SetCameraLocationAndRotation(eyes, GetControlRotation(), FieldOfView); return; }
    // Walls between the character and the camera push the camera forward.
    float distance = CameraDistance;
    FHitResult hit;
    if (GetWorld()->LineTraceSingle(hit, eyes, eyes - GetControlRotation().Vector() * CameraDistance, this)) distance = std::max(.3f, hit.Distance - .2f);
    GetWorld()->SetCameraOrbit(eyes, GetControlRotation(), distance, FieldOfView);
}
