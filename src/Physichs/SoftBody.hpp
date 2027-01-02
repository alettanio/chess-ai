#pragma once
/* Cloth and soft bodies: points that are held together by links (extended position based dynamics). */
#include "Physichs.hpp"
#include <vector>

namespace BPP::Physics {
struct BPP_PHYSICHS SoftBody {
    struct Link { uint32_t a = 0, b = 0; float length = 0; bool bend = false; };
    std::vector<glm::vec3> points, velocities;
    std::vector<float> lightness;           ///< 1 divided by the mass of a point. 0 is pinned and only moves when you move it.
    std::vector<Link> links;
    std::vector<uint32_t> triangles;
    // ---- Material ----
    float stretch = 0;                      ///< 0 does not stretch. .001 is rubber. Way per Newton.
    float bend = .002f;                     ///< 0 is stiff like cardboard, 1 is silk.
    float damping = .4f;                    ///< Share of the speed that is lost in a second.
    float thickness = .02f;                 ///< Distance to everything it lies on.
    float friction = .4f;
    float drag = .8f;                       ///< How strongly the wind takes it.
    float pressure = 0;                     ///< Keeps the volume of a closed body: 1 is the original one, 1.5 is inflated, 0 is off.
    float shape = 0;                        ///< Pulls it back to its form, 0 is cloth and 1 is hard rubber.
    glm::vec3 wind{0};
    float tearLength = 0;                   ///< Links that become so many times longer tear. 0 never tears.
    int iterations = 6;                     ///< Small steps per step. More make it stiffer.
    bool sleeping = false;

    /** @brief Points at the same place become one. Returns for every given point its number in points. */
    static SoftBody Make(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& triangles, float mass, std::vector<uint32_t>& number);
    void Pin(uint32_t point) { if (point < lightness.size()) { lightness[point] = 0; leashes.clear(); leashed = false; } }
    /** @param colliders May be null. Dynamic bodies are pushed as well. */
    void Step(const World* world, Collider* colliders, size_t count, glm::vec3 gravity, float dt, int ignore = -1, uint16_t mask = 0xFFFF);
    float Volume() const;
    void Bounds(glm::vec3& low, glm::vec3& high) const;
    size_t NumTorn() const { return torn; }
private:
    std::vector<glm::vec3> rest;            ///< Form relative to its middle.
    /** Farthest distance of a point from the pin that holds it, measured along the cloth. A long curtain does not stretch this way. */
    struct Leash { uint32_t point, pin; float length; };
    std::vector<Leash> leashes;
    bool leashed = false;
    void FindLeashes();
    float volume = 0;
    float quiet = 0;
    size_t torn = 0;
};
}
