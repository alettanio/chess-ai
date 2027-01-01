#pragma once
/*
 * Simple movements that can be added up. Each one returns a wanted velocity that is at most Speed long.
 *
 *     Velocity = Steer::Limit(Steer::Seek(Here, Goal, 5) + Steer::Separate(Here, Others, 1.5f, 5) * 0.7f, 5);
 *
 * They only look at the horizontal plane. Ways around walls come from FNavMesh.
 */
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace Steer {
inline glm::vec3 Flat(glm::vec3 v) { return {v.x, 0, v.z}; }
inline glm::vec3 Limit(glm::vec3 v, float most) { const float size = glm::length(v); return size > most && size > 0 ? v * (most / size) : v; }
inline glm::vec3 Towards(glm::vec3 way, float speed) { way = Flat(way); const float size = glm::length(way); return size > 1e-5f ? way * (speed / size) : glm::vec3(0); }
inline glm::vec3 Seek(glm::vec3 at, glm::vec3 goal, float speed) { return Towards(goal - at, speed); }
inline glm::vec3 Flee(glm::vec3 at, glm::vec3 danger, float speed) { return Towards(at - danger, speed); }
/** @brief Slow down inside of a distance, so the goal is reached without running past it. */
inline glm::vec3 Arrive(glm::vec3 at, glm::vec3 goal, float speed, float slowDistance) { const float away = glm::length(Flat(goal - at)); return Towards(goal - at, slowDistance > 0 ? speed * std::min(1.f, away / slowDistance) : speed); }
/** @brief Where something will be when it is met. */
inline glm::vec3 Predict(glm::vec3 at, glm::vec3 other, glm::vec3 otherVelocity, float speed, float most = 2) { const float time = speed > 0 ? glm::length(Flat(other - at)) / speed : 0; return other + otherVelocity * std::min(time, most); }
inline glm::vec3 Pursue(glm::vec3 at, glm::vec3 other, glm::vec3 otherVelocity, float speed) { return Seek(at, Predict(at, other, otherVelocity, speed), speed); }
inline glm::vec3 Evade(glm::vec3 at, glm::vec3 other, glm::vec3 otherVelocity, float speed) { return Flee(at, Predict(at, other, otherVelocity, speed), speed); }
/** @brief Keep a distance to others. The nearest ones push most. */
inline glm::vec3 Separate(glm::vec3 at, const std::vector<glm::vec3>& others, float distance, float speed) {
    glm::vec3 sum(0);
    for (const auto& other : others) { const auto away = Flat(at - other); const float size = glm::length(away); if (size > 1e-5f && size < distance) sum += away / size * (1 - size / distance); }
    return Limit(sum * speed, speed);
}
/** @brief Move to the middle of a group. */
inline glm::vec3 Gather(glm::vec3 at, const std::vector<glm::vec3>& others, float speed) { if (others.empty()) return glm::vec3(0); glm::vec3 sum(0); for (const auto& other : others) sum += other; return Arrive(at, sum / float(others.size()), speed, 2); }
/** @brief Move like the others. */
inline glm::vec3 Align(const std::vector<glm::vec3>& velocities, float speed) { if (velocities.empty()) return glm::vec3(0); glm::vec3 sum(0); for (const auto& v : velocities) sum += v; return Limit(Flat(sum / float(velocities.size())), speed); }
/** @brief Walk around without a goal. Keep the angle for the next call. */
inline glm::vec3 Wander(float& angle, float speed, float change, float seconds, const std::function<float()>& random) { angle += (random() * 2 - 1) * change * seconds; return {std::sin(angle) * speed, 0, -std::cos(angle) * speed}; }
}
