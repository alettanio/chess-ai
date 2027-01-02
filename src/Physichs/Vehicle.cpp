#define GLM_FORCE_RADIANS
#include "Vehicle.hpp"
#include "Solver.hpp"
#include <algorithm>
#include <cmath>

namespace BPP::Physics {
void Vehicle::Step(World& world, Collider* c, size_t count, size_t index, float h, uint16_t mask) {
    onGround = 0;
    if (index >= count || !(h > 0) || c[index].body->motion != Motion::Dynamic) return;
    auto& body = *c[index].body;
    // A parked car rests until somebody drives.
    if (body.sleeping) { if (std::abs(throttle) + std::abs(steering) < .01f) return; body.sleeping = false; body.sleepTimer = 0; }
    State s;
    refresh(c[index], s);
    const auto up = s.R[1], back = s.R[2];
    speed = -glm::dot(body.velocity, back);
    const float fast = std::clamp(std::abs(speed) / std::max(topSpeed, 1.f), 0.f, 1.f), mass = std::max(body.mass, .001f);
    const float weight = mass / float(std::max<size_t>(wheels.size(), 1));
    // ---- Springs ----
    for (auto& w : wheels) {
        const float wanted = std::clamp(steering, -1.f, 1.f) * w.steer * maxSteer * (1 - fast * (1 - std::clamp(fastSteer, 0.f, 1.f)));
        w.turned += std::clamp(wanted - w.turned, -steerSpeed * h, steerSpeed * h);
        const auto hub = s.p + s.R * w.place + up * w.travel;
        RayHit hit;
        w.grounded = world.Raycast(c, hub, -up, w.travel * 2 + w.radius, hit, true, int(index), body.owner, mask);
        const float old = w.pressed;
        w.pressed = w.grounded ? std::clamp(w.travel * 2 + w.radius - hit.distance, 0.f, w.travel * 2) : 0;
        w.object = w.grounded ? hit.index : -1;
        w.load = 0;
        if (!w.grounded) continue;
        ++onGround;
        w.contact = hit.point;
        w.normal = hit.normal;
        const float stiffness = weight * std::pow(6.2831853f * std::max(w.frequency, .1f), 2.f), friction = 2 * std::max(w.damping, 0.f) * std::sqrt(stiffness * weight);
        // The body rests with the spring half pressed when it stands on level ground.
        const float rest = weight * 9.81f / stiffness;
        const float push = w.pressed - (w.travel - std::min(rest, w.travel));
        const float moving_ = std::clamp((w.pressed - old) / h, -20.f, 20.f);
        w.load = std::max(0.f, stiffness * push + friction * moving_);
        // The end of the way is hard.
        if (w.pressed > w.travel * 1.9f) w.load += stiffness * 6 * (w.pressed - w.travel * 1.9f);
        w.load = std::min(w.load, weight * 9.81f * 12);
    }
    if (antiRoll > 0) for (size_t i = 0; i + 1 < wheels.size(); i += 2) {
        auto &a = wheels[i], &b = wheels[i + 1];
        if (!a.grounded || !b.grounded) continue;
        const float stiffness = weight * std::pow(6.2831853f * std::max(a.frequency, .1f), 2.f), move = (a.pressed - b.pressed) * stiffness * antiRoll;
        a.load = std::max(0.f, a.load + move);
        b.load = std::max(0.f, b.load - move);
    }
    // ---- Tyres ----
    const float drive = std::clamp(throttle, -1.f, 1.f), limit = drive >= 0 ? topSpeed : reverseSpeed;
    // Pressing the other way brakes first, as in most games.
    const bool against = drive * speed < 0 && std::abs(speed) > .8f;
    const float engine = against ? 0 : force * drive * std::clamp(1 - std::pow(std::abs(speed) / std::max(limit, .1f), 3.f), 0.f, 1.f);
    const float braking = std::max(std::clamp(brake, 0.f, 1.f), against ? std::abs(drive) : 0.f);
    float drives = 0, stops = 0;
    for (const auto& w : wheels) { drives += w.drive; stops += w.brake; }
    Body none;
    State still;
    // Every tyre answers to the same moment. One after the other would pull the car to one side.
    glm::vec3 moving_{0}, turning{0};
    for (int pass = 0; pass < 2; ++pass) for (auto& w : wheels) {
        if (pass && &w == &wheels[0]) { moving_ = body.velocity; turning = body.angularVelocity; }
        if (!w.grounded) continue;
        const auto arm = w.contact - s.p - s.com;
        auto forward = -(back * std::cos(w.turned) + s.R[0] * std::sin(w.turned) * -1.f);
        forward -= w.normal * glm::dot(forward, w.normal);
        if (glm::dot(forward, forward) < 1e-6f) continue;
        forward = glm::normalize(forward);
        const auto side = glm::cross(forward, w.normal);
        auto& ground = *c[size_t(w.object)].body;
        State gs;
        refresh(c[size_t(w.object)], gs);
        const bool pushes = ground.motion == Motion::Dynamic && !ground.sleeping;
        const auto groundArm = w.contact - gs.p - gs.com;
        if (pass == 0) {
            const auto impulse = w.normal * (w.load * h);
            apply(body, s, pushes ? ground : none, pushes ? gs : still, arm, groundArm, impulse);
            continue;
        }
        const auto velocity = moving_ + glm::cross(turning, arm) - ground.velocity - glm::cross(ground.angularVelocity, groundArm);
        const float ahead = glm::dot(velocity, forward), across = glm::dot(velocity, side);
        const float share = 1.f / float(std::max(onGround, 1));
        const auto needed = [&](glm::vec3 d, float v) { const auto x = glm::cross(arm, d); return v / std::max(s.invMass + glm::dot(x, s.invI * x), 1e-9f); };
        // What would stop the sliding completely, and what the engine and the brakes want.
        float sideways = -needed(side, across) * std::min(share * 1.6f, 1.f);
        float along = drives > 0 ? engine * w.drive / drives * h : 0;
        const float stopping = (braking * brakes * (stops > 0 ? w.brake / stops : 0) + std::clamp(handbrake, 0.f, 1.f) * w.handbrake * brakes * .5f) * h;
        // Without gas the car rolls out slowly.
        const float roll = (std::abs(drive) < .01f ? .06f : .012f) * w.load * h;
        const float most = std::abs(needed(forward, ahead)) * share;
        along -= std::clamp(ahead >= 0 ? stopping + roll : -stopping - roll, -most, most);
        const float room = w.load * h;
        const float use = std::sqrt(std::pow(along / std::max(room * w.grip, 1e-6f), 2.f) + std::pow(sideways / std::max(room * w.sideGrip, 1e-6f), 2.f));
        w.slip = use;
        // A sliding tyre holds a little less than one that rolls.
        if (use > 1) { const float left = std::max(.82f, 1 - (use - 1) * .1f) / use; along *= left; sideways *= left; }
        apply(body, s, pushes ? ground : none, pushes ? gs : still, arm, groundArm, forward * along + side * sideways);
        // The visible rotation: rolling, locked by the brake, or spinning with too much gas.
        const bool locked = use > 1 && stopping > std::abs(engine * h) && stopping > room * w.grip;
        const float rolling = ahead / std::max(w.radius, .01f);
        w.spin = locked ? 0 : use > 1 && std::abs(engine) > 1 && w.drive > 0 ? rolling + (engine > 0 ? 1.f : -1.f) * std::min((use - 1) * 12, 40.f) : rolling;
    }
    for (auto& w : wheels) {
        if (!w.grounded) { w.slip = 0; if (std::abs(engine) > 1 && w.drive > 0) w.spin += (engine > 0 ? 60.f : -60.f) * h; else w.spin *= std::max(0.f, 1 - h); w.spin = std::clamp(w.spin, -200.f, 200.f); }
        w.angle = std::remainder(w.angle + w.spin * h, 6.2831853f);
    }
    // ---- Air ----
    const float v = glm::length(body.velocity);
    body.velocity -= body.velocity * std::min(1.f, drag * v * h / mass);
    if (onGround && downforce > 0) body.velocity -= up * std::min(downforce * v * v * h / mass, 1.f);
}
}
