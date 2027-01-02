#pragma once
/*
 * Many agents that follow paths and go around each other.
 *
 *     FCrowd Crowd;
 *     const int Guard = Crowd.Add({Position, .4f, 4});
 *     Crowd.Get(Guard)->Follow(Mesh.FindPath(Position, Goal));
 *     Crowd.Update(Seconds, &Mesh);                     // then read Get(Guard)->velocity or position
 *
 * Every pair shares the work of avoiding each other (optimal reciprocal collision avoidance), so nobody trembles.
 */
#include "AI/NavMesh.hpp"

struct FCrowdAgent {
    glm::vec3 position{0};
    float radius = .4f, maxSpeed = 4, acceleration = 16;
    /** How far ahead the others are considered, in seconds. */
    float horizon = 1.5f;
    /** 0 goes around everybody, 1 only expects that others go around it. */
    float priority = .5f;
    uint32_t layers = 1, avoids = 0xFFFFFFFF;       ///< Only agents whose layers fit are avoided.
    glm::vec3 velocity{0};
    /** Velocity without the others. Follow sets it, or set it yourself when path is empty. */
    glm::vec3 wanted{0};
    FNavPath path;
    size_t next = 1;                                ///< Point of the path that is approached.
    float stopDistance = .1f, slowDistance = 1;
    bool moves = true;                              ///< False when something else moves it, for example physics. Update only calculates the velocity then.
    bool arrived = true;
    uint32_t link = 0;                              ///< Link that the agent is on, or 0.
    bool used = false;
    FNavFilter filter;                              ///< For new paths when the agent was pushed away from its own.
    float left = 0;                                 ///< Remaining way of the last step.
    float lost = 0;                                 ///< Seconds since the next point of the path was last in a straight line.
    float patience = 0;                             ///< Grows while it wants to walk and cannot. Then it tries to get past the others.
    uint32_t repaths = 0, looks = 0, number = 0;
    void Follow(FNavPath way) { path = std::move(way); next = 1; arrived = path.points.size() < 2; link = 0; }
    void Stop() { path = {}; wanted = glm::vec3(0); arrived = true; link = 0; }
    /** @brief Way that is left. */
    float Remaining() const { if (arrived || next >= path.points.size()) return 0; float sum = glm::length(path.points[next].position - position); for (size_t i = next + 1; i < path.points.size(); ++i) sum += glm::length(path.points[i].position - path.points[i - 1].position); return sum; }
};
class BPP_AI FCrowd {
public:
    int Add(const FCrowdAgent& agent);
    void Remove(int index);
    FCrowdAgent* Get(int index) { return index >= 0 && size_t(index) < agents.size() && agents[size_t(index)].used ? &agents[size_t(index)] : nullptr; }
    const FCrowdAgent* Get(int index) const { return const_cast<FCrowd*>(this)->Get(index); }
    size_t Num() const { return count; }
    void Clear() { agents.clear(); count = 0; }
    /** @brief Calculate all velocities from the same moment and move the agents. With a mesh nobody leaves it. */
    void Update(float seconds, const FNavMesh* mesh = nullptr, const std::function<void(int, const std::function<void(int)>&)>& parallel = {});
private:
    std::vector<FCrowdAgent> agents;
    size_t count = 0;
    void Steer(FCrowdAgent& agent, float seconds, const FNavMesh* mesh);
    glm::vec2 Avoid(size_t index, const std::vector<int>& others, float seconds, const FNavMesh* mesh) const;
};
