#pragma once
/* Cars and other things on wheels. A wheel is a ray with a spring and a tyre, so it needs no body of its own and never gets stuck. */
#include "Physichs.hpp"
#include <vector>

namespace BPP::Physics {
struct Wheel {
    glm::vec3 place{0};             ///< Middle of the wheel without load, relative to the body and without its scale.
    float radius = .35f;
    float travel = .25f;            ///< How far the spring can be pressed.
    float frequency = 1.8f;         ///< Of the spring in swings per second. A sports car has 2.5, a limousine 1.2. It fits every weight.
    float damping = .45f;           ///< 0 swings for ever, 1 does not swing at all.
    float grip = 1.15f, sideGrip = 1.1f;    ///< Friction of the tyre forwards and sideways. Ice has .1.
    float drive = 0;                ///< Share of the engine.
    float brake = 1, handbrake = 0; ///< Share of the brakes.
    float steer = 0;                ///< Share of the steering, negative for rear wheels that turn the other way.
    // ---- Result ----
    float angle = 0, spin = 0;      ///< Rotation in radians and its speed.
    float turned = 0;               ///< Steering angle in radians.
    float pressed = 0;              ///< Way of the spring, 0 to travel.
    float load = 0;                 ///< Newton.
    float slip = 0;                 ///< Above 1 the tyre slides. Use it for smoke and sound.
    bool grounded = false;
    glm::vec3 contact{0}, normal{0, 1, 0};
    int object = -1;                ///< Collider below the wheel.
};
struct BPP_PHYSICHS Vehicle {
    std::vector<Wheel> wheels;
    float force = 6000;             ///< Of the engine in Newton at low speed.
    float brakes = 14000;           ///< Newton of all brakes together.
    float topSpeed = 45;            ///< Meters per second. The engine becomes weaker towards it.
    float reverseSpeed = 10;
    float maxSteer = .6f;           ///< Largest angle in radians.
    float steerSpeed = 3;           ///< Radians per second.
    float fastSteer = .35f;         ///< Share of the angle that is left at top speed.
    float drag = .45f;              ///< Air resistance.
    float downforce = 0;            ///< Pressed to the ground by the speed.
    float antiRoll = .3f;           ///< Holds the body upright in curves, 0 to 1. Wheels 0 and 1, 2 and 3 are pairs.
    // ---- Input, -1 to 1 ----
    float throttle = 0, steering = 0, brake = 0, handbrake = 0;
    /** @brief Forward is -Z, up is Y and right is X of the body, as in the rest of the engine. */
    void Step(World& world, Collider* colliders, size_t count, size_t body, float dt, uint16_t mask = 0xFFFF);
    float speed = 0;                ///< Forwards in meters per second.
    int onGround = 0;               ///< Wheels that touch the ground.
};
}
