#include "Gameplay/Movement.hpp"
#include "Gameplay/Character.hpp"
#include "Gameplay/World.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP::SceneEditor;

// ---- Character -----------------------------------------------------------------
namespace {
constexpr float Skin = .012f;
glm::vec3 V(const FVector& v) { return v; }
FVector F(glm::vec3 v) { return {v.x, v.y, v.z}; }
FVector Flat(const FVector& v) { return {v.X, 0, v.Z}; }
}
void UCharacterMovementComponent::BeginPlay() {
    auto* owner = GetOwner();
    auto& scene = GetWorld()->GetScene();
    const int i = owner->GetIndex();
    if (i < 0) return;
    if (!owner->GetBody() || owner->GetMotion() == EMotion::Disabled) scene.AddBody(i, EBodyKind::Character);
    // The component decides where the capsule goes. The body pushes others and is found by rays.
    owner->SetMotion(EMotion::Kinematic);
    owner->SetLockRotation(true);
    auto& c = scene.components[size_t(i)];
    if (c.shape != EBodyShape::Capsule) c.shape = EBodyShape::Capsule;
    c.shapeScale = glm::vec3(1);
    c.shapeShift = glm::vec3(0);
    const auto solid = scene.BodyShape(i);
    radius = solid.radius;
    half = standing = solid.half.y + solid.radius;
    offset = 0;
    shapeCenter = c.ShapeCenter() * scene.objects[size_t(i)].data.scale;
    position = F(V(owner->GetActorLocation()) + shapeCenter);
    PushOut();
    const auto floor = FindFloor(MaxStepHeight + .05f);
    mode = floor.found && floor.walkable ? EMovementMode::Walking : EMovementMode::Falling;
}
void UCharacterMovementComponent::EndPlay() { if (const int i = GetOwner()->GetIndex(); i >= 0) { auto& c = GetWorld()->GetScene().components[size_t(i)]; c.shapeScale = glm::vec3(1); c.shapeShift = glm::vec3(0); } }
void UCharacterMovementComponent::SetMovementMode(EMovementMode next) {
    if (next == mode) return;
    const auto old = std::exchange(mode, next);
    if (next != EMovementMode::Walking) base = 0;
    if (next == EMovementMode::Walking || next == EMovementMode::Swimming) jumps = 0;
    OnModeChanged.Broadcast(old, next);
}
bool UCharacterMovementComponent::Touches(const FVector& way, float& distance, FVector& normal, uint32_t* uid) const {
    const float length = way.Size();
    if (length < 1e-6f) return false;
    auto& scene = GetWorld()->GetScene();
    FQueryShape shape;
    shape.shape = EBodyShape::Capsule;
    shape.position = V(position);
    shape.half = {radius, half, radius};
    shape.radius = radius;
    RayHit hit;
    const auto direction = V(way) / length;
    const int own = GetOwner()->GetIndex();
    const auto* body = GetOwner()->GetBody();
    if (!scene.Sweep(shape, direction, length + Skin, hit, own, body ? body->mask : uint16_t(0xFFFF))) return false;
    // A little distance to everything keeps the next sweep from beginning inside of a wall.
    distance = std::max(0.f, hit.distance - Skin / std::max(-glm::dot(direction, hit.normal), .2f));
    distance = std::min(distance, length);
    normal = F(hit.normal);
    if (uid) *uid = scene.components[size_t(hit.object)].uid;
    return true;
}
void UCharacterMovementComponent::PushOut() {
    auto& scene = GetWorld()->GetScene();
    for (int pass = 0; pass < 4; ++pass) {
        FQueryShape shape;
        shape.shape = EBodyShape::Capsule;
        shape.position = V(position);
        shape.half = {radius, half, radius};
        shape.radius = radius;
        const auto* body = GetOwner()->GetBody();
        glm::vec3 out(0);
        for (const auto& hit : scene.OverlapShape(shape, GetOwner()->GetIndex(), body ? body->mask : uint16_t(0xFFFF))) {
            // Things that can be pushed give way themselves.
            if (scene.components[size_t(hit.object)].body.motion == EMotion::Dynamic) continue;
            const float missing = hit.distance - glm::dot(out, hit.normal);
            if (missing > 0) out += hit.normal * missing;
        }
        if (glm::length(out) < 1e-4f) return;
        position += F(out * 1.02f);
    }
}
UCharacterMovementComponent::FFloor UCharacterMovementComponent::FindFloor(float reach) const {
    FFloor floor;
    FVector normal;
    if (!Touches({0, -reach, 0}, floor.distance, normal, &floor.uid)) return floor;
    floor.found = true;
    floor.normal = normal;
    // The round end of the capsule touches the edge of a stair with a slanted normal. A ray finds the real surface.
    const auto feet = V(position) - glm::vec3(0, half - radius, 0);
    RayHit ray;
    auto& scene = GetWorld()->GetScene();
    const auto* body = GetOwner()->GetBody();
    const auto inside = feet - V(normal) * radius * .98f;
    floor.point = F(feet - V(normal) * radius - glm::vec3(0, floor.distance, 0));
    for (const auto& from : {glm::vec3(inside.x, feet.y, inside.z), feet}) if (scene.Raycast(from, {0, -1, 0}, radius + reach + .1f, ray, GetOwner()->GetIndex(), body ? body->mask : uint16_t(0xFFFF)) && ray.normal.y > floor.normal.Y) floor.normal = F(ray.normal);
    floor.walkable = floor.normal.Y >= std::cos(glm::radians(MaxSlope)) - 1e-3f;
    return floor;
}
bool UCharacterMovementComponent::StepUp(const FVector& way) {
    if (MaxStepHeight <= 0 || Flat(way).Size() < 1e-5f) return false;
    const auto start = position;
    float distance;
    FVector normal;
    const float up = Touches({0, MaxStepHeight, 0}, distance, normal) ? distance : MaxStepHeight;
    if (up < .02f) return false;
    position.Y += up;
    // At least a little of the capsule has to stand on the stair.
    auto ahead = Flat(way);
    const float length = std::max(ahead.Size(), radius * .35f);
    ahead = ahead.GetSafeNormal() * length;
    if (Touches(ahead, distance, normal)) ahead = ahead.GetSafeNormal() * distance;
    if (ahead.Size() < 1e-3f) { position = start; return false; }
    position += ahead;
    const auto floor = FindFloor(up + .02f);
    // The round end of the capsule must not roll over a stair that is too high.
    if (!floor.found || !floor.walkable || up - floor.distance < .01f || floor.point.Y - (start.Y - half) > MaxStepHeight + Skin) { position = start; return false; }
    position.Y -= floor.distance;
    return true;
}
FVector UCharacterMovementComponent::MoveBy(const FVector& way, bool stairs) {
    const auto start = position;
    auto left = way;
    FVector first;
    for (int i = 0; i < 5 && left.Size() > 1e-6f; ++i) {
        float distance;
        FVector normal;
        if (!Touches(left, distance, normal)) { position += left; break; }
        const auto direction = left.GetSafeNormal();
        position += direction * distance;
        left = direction * std::max(0.f, left.Size() - distance);
        const bool wall = normal.Y < std::cos(glm::radians(MaxSlope)) - 1e-3f;
        if (stairs && wall && normal.Y > -.3f && StepUp(left)) return position - start;
        // On the ground a steep slope is a wall, so nobody is lifted by it.
        if (stairs && wall) normal = Flat(normal).IsNearlyZero() ? normal : Flat(normal).GetSafeNormal();
        left = left - normal * FVector::DotProduct(left, normal);
        // In a corner only the way along both walls remains.
        if (i && FVector::DotProduct(first, normal) < .99f && FVector::DotProduct(left, first) < 0) { const auto along = FVector::CrossProduct(first, normal).GetSafeNormal(); left = along * FVector::DotProduct(left, along); }
        if (!i) first = normal;
        // Speed into a wall is gone.
        if (const float into = FVector::DotProduct(velocity, normal); into < 0) velocity = velocity - normal * into;
    }
    return position - start;
}
void UCharacterMovementComponent::Accelerate(const FVector& wanted, float rate, float seconds, bool vertical) {
    auto now = vertical ? velocity : Flat(velocity);
    const auto change = wanted - now;
    const float most = rate * seconds, size = change.Size();
    now = size <= most ? wanted : now + change * (most / size);
    velocity = vertical ? now : FVector(now.X, velocity.Y, now.Z);
}
void UCharacterMovementComponent::SetHeight(float next) {
    auto& scene = GetWorld()->GetScene();
    const int i = GetOwner()->GetIndex();
    // The feet stay where they are.
    position.Y += next - half;
    offset += next - half;
    half = next;
    auto& c = scene.components[size_t(i)];
    const float scale = std::max(std::abs(scene.objects[size_t(i)].data.scale.y), 1e-4f);
    c.shapeScale.y = std::max(.05f, half / standing);
    c.shapeShift.y = offset / scale;
}
bool UCharacterMovementComponent::InWater() const {
    auto& scene = GetWorld()->GetScene();
    FQueryShape shape;
    shape.shape = EBodyShape::Sphere;
    shape.position = V(position);
    shape.radius = radius * .5f;
    shape.half = glm::vec3(shape.radius);
    for (const auto& hit : scene.OverlapShape(shape, GetOwner()->GetIndex(), 0xFFFF, false)) { const auto& c = scene.components[size_t(hit.object)]; if (c.body.trigger && std::find(c.tags.begin(), c.tags.end(), "Water") != c.tags.end()) return true; }
    return false;
}
AActor* UCharacterMovementComponent::GetFloorActor() const { return base ? GetWorld()->ActorOf(GetWorld()->GetScene().IndexOf(base)) : nullptr; }
void UCharacterMovementComponent::Jump() {
    if (mode == EMovementMode::Swimming) { velocity.Y = JumpSpeed * .8f; return; }
    const bool standingNow = mode == EMovementMode::Walking || (!jumps && airTime < CoyoteTime);
    if (!standingNow && !jumps) jumps = 1;
    if (jumps >= JumpMaxCount || (mode != EMovementMode::Walking && mode != EMovementMode::Falling)) return;
    if (crouched) UnCrouch();
    ++jumps;
    velocity.Y = JumpSpeed;
    // The speed of a lift is kept.
    if (base) if (const int i = GetWorld()->GetScene().IndexOf(base); i >= 0) velocity += F(GetWorld()->GetScene().components[size_t(i)].body.velocity);
    jumping = true;
    airTime = CoyoteTime;
    const int kept = jumps;
    SetMovementMode(EMovementMode::Falling);
    jumps = kept;
}
void UCharacterMovementComponent::StopJumping() { if (jumping && velocity.Y > JumpSpeed * .5f) velocity.Y = JumpSpeed * .5f; jumping = false; }
void UCharacterMovementComponent::Crouch() { wantsCrouch = true; }
void UCharacterMovementComponent::UnCrouch() { wantsCrouch = false; }
void UCharacterMovementComponent::FixedTick(float seconds) {
    auto* owner = GetOwner();
    auto& scene = GetWorld()->GetScene();
    const int index = owner->GetIndex();
    if (index < 0 || !(seconds > 0) || mode == EMovementMode::None) { if (auto* body = owner->GetBody()) body->velocity = glm::vec3(0); input = {}; return; }
    // Somebody may have moved the actor since the last step.
    const auto before = V(owner->GetActorLocation());
    position = F(before + shapeCenter + glm::vec3(0, offset, 0));
    auto wanted = input;
    input = {};
    if (auto* pawn = dynamic_cast<APawn*>(owner)) wanted += pawn->ConsumeMovementInputVector();
    wanted = wanted.GetClampedToMaxSize(1);
    if (launched) { velocity = launch; launched = false; if (velocity.Y > .1f && mode == EMovementMode::Walking) SetMovementMode(EMovementMode::Falling); }
    // ---- Platforms ----
    float turn = 0;
    if (base && bFollowPlatforms) if (const int i = scene.IndexOf(base); i >= 0) {
        const auto& d = scene.objects[size_t(i)].data;
        const auto qOld = glm::quat(baseBefore.Rotation.Quaternion()), qNew = glm::quat(glm::radians(d.rotation));
        const auto local = glm::conjugate(qOld) * (V(position) - V(baseBefore.Location));
        const auto moved = F(d.position + qNew * local) - position;
        if (moved.Size() > 1e-6f && moved.Size() < 5) { const auto keep = velocity; MoveBy(moved); velocity = keep; }
        const auto forward = qNew * glm::conjugate(qOld) * glm::vec3(0, 0, -1);
        turn = glm::degrees(std::atan2(-forward.x, -forward.z));
    }
    PushOut();
    // ---- Crouching ----
    if (wantsCrouch && !crouched && mode != EMovementMode::Swimming) { crouched = true; SetHeight(std::max(radius + .001f, standing * CrouchHeight)); }
    else if (!wantsCrouch && crouched) {
        float distance;
        FVector normal;
        const float missing = (standing - half) * 2;
        if (!Touches({0, missing, 0}, distance, normal)) { crouched = false; SetHeight(standing); }
    }
    // ---- Modes ----
    const bool water = InWater();
    if (water && mode != EMovementMode::Swimming && mode != EMovementMode::Flying && mode != EMovementMode::Custom) SetMovementMode(EMovementMode::Swimming);
    if (!water && mode == EMovementMode::Swimming) SetMovementMode(EMovementMode::Falling);
    const float gravity = scene.gravity.y * GravityScale;
    const float walk = crouched ? MaxCrouchSpeed : sprinting ? MaxSprintSpeed : MaxWalkSpeed;
    if (mode == EMovementMode::Walking) {
        airTime = 0;
        Accelerate(Flat(wanted) * walk, wanted.IsNearlyZero() ? Braking : Acceleration, seconds, false);
        velocity.Y = 0;
        auto way = Flat(velocity) * seconds;
        // Along the slope, so the speed is the same uphill and downhill.
        if (floorNormal.Y > .1f && floorNormal.Y < .9999f && way.Size() > 1e-7f) { const float size = way.Size(); way.Y = -(floorNormal.X * way.X + floorNormal.Z * way.Z) / floorNormal.Y; way = way.GetSafeNormal() * size; }
        MoveBy(way, true);
        const auto floor = FindFloor(MaxStepHeight + .03f);
        if (floor.found && floor.walkable) {
            position.Y -= floor.distance;
            floorNormal = floor.normal;
            base = floor.uid;
        } else { SetMovementMode(EMovementMode::Falling); }
    } else if (mode == EMovementMode::Falling) {
        airTime += seconds;
        base = 0;
        // Without input a character in the air keeps its speed.
        if (!wanted.IsNearlyZero()) Accelerate(Flat(wanted) * std::max(walk, Flat(velocity).Size() * .999f), Acceleration * AirControl, seconds, false);
        velocity.Y = std::max(velocity.Y + gravity * seconds, -60.f);
        const float falling = velocity.Y;
        MoveBy(velocity * seconds);
        if (velocity.Y <= .01f) if (const auto floor = FindFloor(.04f); floor.found) {
            if (floor.walkable) {
                position.Y -= floor.distance;
                floorNormal = floor.normal;
                base = floor.uid;
                velocity.Y = 0;
                jumping = false;
                SetMovementMode(EMovementMode::Walking);
                OnLanded.Broadcast(-falling);
            } else {
                // Too steep: slide down.
                const auto along = F(V(FVector(0, gravity, 0)) - V(floor.normal) * gravity * floor.normal.Y);
                velocity += along * seconds;
            }
        }
    } else if (mode == EMovementMode::Swimming) {
        airTime = 0;
        Accelerate(wanted * MaxSwimSpeed, Acceleration * .35f, seconds, false);
        velocity.Y += (gravity * (1 - Buoyancy) + wanted.Y * Acceleration * .35f) * seconds;
        velocity.Y *= std::max(0.f, 1 - 1.8f * seconds);
        if (wanted.IsNearlyZero()) velocity = velocity * std::max(0.f, 1 - 1.2f * seconds);
        MoveBy(velocity * seconds, true);
    } else if (mode == EMovementMode::Flying) {
        Accelerate(wanted * MaxFlySpeed * (sprinting ? MaxSprintSpeed / std::max(MaxWalkSpeed, .1f) : 1), wanted.IsNearlyZero() ? Braking * .6f : Acceleration * .7f, seconds, true);
        MoveBy(velocity * seconds);
    } else MoveCustom(wanted, seconds);
    // The events above may have removed the actor.
    if (owner->GetIndex() != index) return;
    if (base) if (const int i = scene.IndexOf(base); i >= 0) { const auto& d = scene.objects[size_t(i)].data; baseBefore.Location = F(d.position); baseBefore.Rotation = FRotator(glm::quat(glm::radians(d.rotation))); }
    if (TurnSpeed > 0 && !Flat(wanted).IsNearlyZero(.1f)) { const auto now = owner->GetActorRotation(); const float missing = FRotator::NormalizeAxis(Flat(wanted).Rotation().Yaw - now.Yaw); turn += std::clamp(missing, -TurnSpeed * seconds, TurnSpeed * seconds); }
    if (std::abs(turn) > 1e-4f) { auto r = owner->GetActorRotation(); r.Yaw += turn; owner->SetActorRotation(r); }
    // The step of the physics carries the body to its new place, so it pushes what is in its way.
    const auto next = V(position) - shapeCenter - glm::vec3(0, offset, 0);
    if (auto* body = owner->GetBody()) { body->velocity = (next - before) / seconds; body->grounded = mode == EMovementMode::Walking; }
}

// ---- Vehicle ---------------------------------------------------------------------
void UVehicleComponent::BeginPlay() {
    auto* owner = GetOwner();
    auto& scene = GetWorld()->GetScene();
    const int i = owner->GetIndex();
    if (i < 0) return;
    if (owner->GetMotion() != EMotion::Dynamic) { if (!owner->GetBody() || owner->GetMotion() == EMotion::Disabled) scene.AddBody(i, EBodyKind::Dynamic); owner->SetMotion(EMotion::Dynamic); }
    auto& c = scene.components[size_t(i)];
    if (c.body.mass < 50) c.body.mass = 1200;
    c.body.centerOfMass = {0, -LowWeight * c.ShapeHalf().y * std::abs(scene.objects[size_t(i)].data.scale.y), 0};
    if (Wheels.empty()) {
        const auto half = c.ShapeHalf() * glm::abs(scene.objects[size_t(i)].data.scale);
        const float size = std::clamp(half.z * .18f, .15f, 1.2f);
        for (const float z : {-1.f, 1.f}) for (const float x : {-1.f, 1.f}) { FVehicleWheel w; w.Place = {x * half.x * .9f, -half.y, z * half.z * .68f}; w.Radius = size; w.bSteers = z < 0; w.bDriven = w.bHandbrake = z > 0; Wheels.push_back(w); }
    }
    vehicle.wheels.assign(Wheels.size(), {});
    shown.assign(Wheels.size(), 0);
    turns.assign(Wheels.size(), glm::vec3(0));
    for (size_t w = 0; w < Wheels.size(); ++w) if (const int o = Wheels[w].Object.empty() ? -1 : scene.Find(Wheels[w].Object); o >= 0) {
        shown[w] = scene.components[size_t(o)].uid;
        // The picture of the wheel must neither carry the car nor hang on it twice.
        if (scene.components[size_t(o)].parent) scene.SetParent(o, -1);
        scene.components[size_t(o)].body.motion = EMotion::Disabled;
        turns[w] = glm::degrees(glm::eulerAngles(glm::conjugate(glm::quat(glm::radians(scene.objects[size_t(i)].data.rotation))) * glm::quat(glm::radians(scene.objects[size_t(o)].data.rotation))));
    }
    Setup();
}
void UVehicleComponent::Setup() {
    vehicle.force = EngineForce; vehicle.brakes = BrakeForce; vehicle.topSpeed = TopSpeed; vehicle.maxSteer = glm::radians(MaxSteerAngle); vehicle.fastSteer = SteeringAtTopSpeed; vehicle.drag = Drag; vehicle.downforce = Downforce; vehicle.antiRoll = AntiRoll;
    for (size_t i = 0; i < vehicle.wheels.size() && i < Wheels.size(); ++i) {
        auto& w = vehicle.wheels[i];
        const auto& s = Wheels[i];
        w.place = s.Place; w.radius = s.Radius; w.travel = SpringTravel; w.frequency = SpringFrequency; w.damping = SpringDamping; w.grip = Grip; w.sideGrip = SideGrip;
        w.drive = s.bDriven ? 1.f : 0.f; w.steer = s.bSteers ? 1.f : 0.f; w.handbrake = s.bHandbrake ? 1.f : 0.f;
    }
}
float UVehicleComponent::GetSlip() const { float most = 0; for (const auto& w : vehicle.wheels) most = std::max(most, w.slip); return most; }
void UVehicleComponent::TickComponent(float) {
    if (bPlayerControlled) {
        SetThrottle(GetInputAxisValue("MoveForward"));
        SetSteering(GetInputAxisValue("MoveRight"));
        SetHandbrake(IsInputKeyDown(EKeys::SpaceBar));
    }
    // ---- The visible wheels ----
    auto& scene = GetWorld()->GetScene();
    const int car = GetOwner()->GetIndex();
    if (car < 0) return;
    const auto& d = scene.objects[size_t(car)].data;
    const auto q = glm::quat(glm::radians(d.rotation));
    for (size_t i = 0; i < shown.size() && i < vehicle.wheels.size(); ++i) {
        const int o = shown[i] ? scene.IndexOf(shown[i]) : -1;
        if (o < 0) continue;
        const auto& w = vehicle.wheels[i];
        const auto place = w.place + glm::vec3(0, w.grounded ? w.pressed - w.travel : -w.travel * .5f, 0);
        auto& t = scene.objects[size_t(o)].data;
        t.position = d.position + q * place;
        t.rotation = glm::degrees(glm::eulerAngles(q * glm::angleAxis(-w.turned, glm::vec3(0, 1, 0)) * glm::angleAxis(-w.angle, glm::vec3(1, 0, 0)) * glm::quat(glm::radians(turns[i]))));
        scene.dataDirty = true;
    }
}
void UVehicleComponent::FixedTick(float seconds) {
    const int i = GetOwner()->GetIndex();
    if (i < 0 || vehicle.wheels.empty()) return;
    Setup();
    GetWorld()->GetScene().StepVehicle(i, vehicle, seconds);
}
