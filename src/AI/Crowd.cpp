#include "AI/Crowd.hpp"
#include "AI/Steering.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace {
constexpr float Tiny = 1e-5f;
struct FLine { glm::vec2 point, direction; };       ///< Allowed is what lies on the left.
float Cross(glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; }
glm::vec2 Flat(glm::vec3 v) { return {v.x, v.z}; }

// Linear programs in two dimensions, one line after the other (van den Berg et al., Reciprocal n-body collision avoidance).
bool Along(const std::vector<FLine>& lines, size_t number, float radius, glm::vec2 wanted, bool direction, glm::vec2& result) {
    const auto& line = lines[number];
    const float dot = glm::dot(line.point, line.direction), root = dot * dot + radius * radius - glm::dot(line.point, line.point);
    if (root < 0) return false;
    float left = -dot - std::sqrt(root), right = -dot + std::sqrt(root);
    for (size_t i = 0; i < number; ++i) {
        const float bottom = Cross(line.direction, lines[i].direction), top = Cross(lines[i].direction, line.point - lines[i].point);
        if (std::abs(bottom) <= Tiny) { if (top < 0) return false; continue; }
        const float t = top / bottom;
        if (bottom >= 0) right = std::min(right, t); else left = std::max(left, t);
        if (left > right) return false;
    }
    if (direction) result = line.point + line.direction * (glm::dot(wanted, line.direction) > 0 ? right : left);
    else result = line.point + line.direction * std::clamp(glm::dot(line.direction, wanted - line.point), left, right);
    return true;
}
size_t Inside(const std::vector<FLine>& lines, float radius, glm::vec2 wanted, bool direction, glm::vec2& result) {
    result = direction ? wanted * radius : glm::dot(wanted, wanted) > radius * radius ? glm::normalize(wanted) * radius : wanted;
    for (size_t i = 0; i < lines.size(); ++i) if (Cross(lines[i].direction, lines[i].point - result) > 0) { const auto before = result; if (!Along(lines, i, radius, wanted, direction, result)) { result = before; return i; } }
    return lines.size();
}
/** Too crowded for all rules: break every rule by the same small amount. */
void LeastBad(const std::vector<FLine>& lines, size_t fixed, size_t begin, float radius, glm::vec2& result) {
    float distance = 0;
    for (size_t i = begin; i < lines.size(); ++i) {
        if (Cross(lines[i].direction, lines[i].point - result) <= distance) continue;
        // The first lines are walls. They are never broken.
        std::vector<FLine> projected(lines.begin(), lines.begin() + ptrdiff_t(std::min(fixed, i)));
        for (size_t k = fixed; k < i; ++k) {
            FLine line;
            const float determinant = Cross(lines[i].direction, lines[k].direction);
            if (std::abs(determinant) <= Tiny) { if (glm::dot(lines[i].direction, lines[k].direction) > 0) continue; line.point = (lines[i].point + lines[k].point) * .5f; }
            else line.point = lines[i].point + lines[i].direction * (Cross(lines[k].direction, lines[i].point - lines[k].point) / determinant);
            const auto way = lines[k].direction - lines[i].direction;
            if (glm::dot(way, way) < Tiny * Tiny) continue;
            line.direction = glm::normalize(way);
            projected.push_back(line);
        }
        const auto before = result;
        if (Inside(projected, radius, {-lines[i].direction.y, lines[i].direction.x}, true, result) < projected.size()) result = before;
        distance = Cross(lines[i].direction, lines[i].point - result);
    }
}
}
int FCrowd::Add(const FCrowdAgent& agent) {
    size_t i = 0;
    while (i < agents.size() && agents[i].used) ++i;
    if (i == agents.size()) agents.emplace_back();
    agents[i] = agent;
    agents[i].used = true;
    agents[i].looks = agents[i].number = uint32_t(i);
    ++count;
    return int(i);
}
void FCrowd::Remove(int index) { if (auto* agent = Get(index)) { agent->used = false; agent->path = {}; --count; } }
void FCrowd::Steer(FCrowdAgent& a, float seconds, const FNavMesh* mesh) {
    if (a.path.points.size() < 2) return;
    if (a.arrived) { a.wanted = glm::vec3(0); return; }
    const auto& points = a.path.points;
    // Corners count as passed when they are near or already behind the agent.
    while (a.next + 1 < points.size()) {
        const auto& point = points[a.next];
        const auto left = Flat(point.position - a.position), on = Flat(points[a.next + 1].position - point.position);
        const float near = point.kind == ENavPoint::Corner ? std::max(a.radius * .5f, a.maxSpeed * seconds) : std::max(.15f, a.maxSpeed * seconds);
        const bool passed = point.kind == ENavPoint::Corner && glm::length(on) > Tiny && glm::length(left) < a.radius * 2 && glm::dot(left, on) < 0;
        if (glm::length(left) > near && !passed) break;
        a.link = point.kind == ENavPoint::LinkStart ? point.link : 0;
        ++a.next;
    }
    // Looking along the mesh costs more than everything else, so each agent does it in every sixth step only.
    const bool looks = mesh && ++a.looks % 6 == 0;
    // Pushed aside by others, the agent may already see the corner after the next one.
    if (looks && !a.link && a.next + 1 < points.size() && points[a.next].kind == ENavPoint::Corner && points[a.next + 1].kind != ENavPoint::LinkEnd && glm::length(points[a.next].position - a.position) < a.radius * 8) {
        // The corner may be there because the straight line leads through mud.
        const auto direct = mesh->Walk(a.position, points[a.next + 1].position, a.filter);
        if (!direct.blocked) { const auto first = mesh->Walk(a.position, points[a.next].position, a.filter), second = mesh->Walk(points[a.next].position, points[a.next + 1].position, a.filter); if (first.blocked || second.blocked || direct.cost <= first.cost + second.cost + .01f) ++a.next; }
    }
    // Others may push an agent around a corner. Then its path is no longer the right one.
    if (looks && !a.link && points[a.next].kind != ENavPoint::LinkEnd) {
        const auto hit = mesh->Walk(a.position, points[a.next].position, a.filter);
        if (hit.blocked && glm::length(Flat(points[a.next].position - hit.position)) > a.radius) {
            // Not everybody in the same step.
            if ((a.lost += seconds * 6) > .4f + float(a.number & 7) * .03f) {
                auto way = mesh->FindPath(a.position, points.back().position, a.filter);
                const auto repaths = a.repaths + 1;
                if (way.IsValid()) a.Follow(std::move(way));
                a.repaths = repaths;
                a.lost = 0;
                if (a.arrived || a.path.points.size() < 2) return;
            }
        } else a.lost = 0;
    }
    const auto goal = points[a.next].position;
    const float away = glm::length(Flat(goal - a.position));
    if (a.next + 1 == points.size() && away <= a.stopDistance) { a.arrived = true; a.wanted = glm::vec3(0); return; }
    a.wanted = a.next + 1 == points.size() ? Steer::Arrive(a.position, goal, a.maxSpeed, a.slowDistance) : Steer::Seek(a.position, goal, a.maxSpeed);
    // Never more than what is left, so the last step ends at the goal.
    if (a.next + 1 == points.size() && seconds > 0) a.wanted = Steer::Limit(a.wanted, std::max(away / seconds, .05f));
}
/** How much a does of what both have to do. Of two who are equal, the one with less way left goes first, so nobody waits for the other at a door. */
static float Share(const FCrowdAgent& a, const FCrowdAgent& b) {
    const bool queue = a.left > 0 && b.left > 0 && glm::dot(Flat(a.wanted), Flat(b.wanted)) > 0;
    return std::clamp(.5f + (b.priority - a.priority) + (queue ? std::clamp((a.left - b.left) * .5f, -.4f, .4f) : 0.f), 0.f, 1.f);
}
glm::vec2 FCrowd::Avoid(size_t index, const std::vector<int>& near, float seconds, const FNavMesh* mesh) const {
    const auto& a = agents[index];
    const auto velocity = Flat(a.velocity), position = Flat(a.position);
    std::vector<FLine> lines;
    // Walls give no way, so nobody is pushed against them. Alone the path is enough.
    if (mesh && !near.empty()) {
        const float look = a.maxSpeed * .35f + a.radius;
        mesh->BordersNear(a.position, look, [&](glm::vec3 p, glm::vec3 q) {
            const auto from = Flat(p), side = Flat(q - p);
            const auto on = from + side * std::clamp(glm::dot(position - from, side) / std::max(glm::dot(side, side), Tiny), 0.f, 1.f);
            const auto away = position - on;
            const float distance = glm::length(away);
            if (distance > look || distance < .02f || lines.size() > 12) return;
            const auto normal = away / distance;
            lines.push_back({normal * (-distance / .35f), {normal.y, -normal.x}});
        });
    }
    const size_t walls = lines.size();
    for (const int k : near) {
        const auto& b = agents[size_t(k)];
        const auto toOther = Flat(b.position) - position, relative = velocity - Flat(b.velocity);
        const float distance2 = glm::dot(toOther, toOther), radius = a.radius + b.radius;
        // Who has the higher priority does less.
        const float share = Share(a, b);
        if (share <= 0) continue;
        FLine line;
        glm::vec2 u;
        if (distance2 > radius * radius) {
            const auto w = relative - toOther / a.horizon;
            const float length2 = glm::dot(w, w), dot = glm::dot(w, toOther);
            if (dot < 0 && dot * dot > radius * radius * length2) {
                const float length = std::sqrt(length2);
                const auto unit = w / length;
                line.direction = {unit.y, -unit.x};
                u = unit * (radius / a.horizon - length);
            } else {
                const float leg = std::sqrt(distance2 - radius * radius);
                line.direction = Cross(toOther, w) > 0 ? glm::vec2(toOther.x * leg - toOther.y * radius, toOther.x * radius + toOther.y * leg) / distance2 : -glm::vec2(toOther.x * leg + toOther.y * radius, -toOther.x * radius + toOther.y * leg) / distance2;
                u = line.direction * glm::dot(relative, line.direction) - relative;
            }
        } else {
            // They overlap already: apart within this step, but not faster than they can go.
            const float time = std::max(seconds, .1f);
            auto w = relative - toOther / time;
            float length = glm::length(w);
            if (length < Tiny) { w = glm::vec2(index < size_t(k) ? 1.f : -1.f, .5f); length = glm::length(w); }
            const auto unit = w / length;
            line.direction = {unit.y, -unit.x};
            u = unit * (radius / time - length);
        }
        line.point = velocity + u * share;
        lines.push_back(line);
    }
    auto wanted = Flat(a.wanted);
    // Two agents exactly opposite would wait for each other. A tiny turn to the right decides it.
    if (!near.empty()) wanted += glm::vec2(-wanted.y, wanted.x) * (.02f + std::min(a.patience * .8f, 2.f));
    glm::vec2 result;
    const auto failed = Inside(lines, a.maxSpeed, wanted, false, result);
    if (failed < lines.size()) LeastBad(lines, walls, failed, a.maxSpeed, result);
    return result;
}
void FCrowd::Update(float seconds, const FNavMesh* mesh, const std::function<void(int, const std::function<void(int)>&)>& parallel) {
    if (!(seconds > 0) || !count) return;
    // Cells as large as the distance at which two agents can matter to each other.
    float reach = .5f;
    for (const auto& a : agents) if (a.used) reach = std::max(reach, a.radius * 2 + a.maxSpeed * a.horizon);
    reach = std::min(reach, 12.f);
    std::unordered_map<int64_t, std::vector<int>> cells;
    const auto key = [&](glm::vec3 p, int dx, int dz) { return int64_t(int(std::floor(p.x / reach)) + dx) << 32 | uint32_t(int(std::floor(p.z / reach)) + dz); };
    for (size_t i = 0; i < agents.size(); ++i) if (agents[i].used) cells[key(agents[i].position, 0, 0)].push_back(int(i));
    for (auto& a : agents) if (a.used) a.left = a.Remaining();
    std::vector<glm::vec3> result(agents.size());
    std::vector<std::array<int, 6>> beside(agents.size());
    const std::function<void(int)> one = [&](int number) {
        const auto i = size_t(number);
        auto& a = agents[i];
        if (!a.used) return;
        Steer(a, seconds, mesh);
        std::vector<std::pair<float, int>> found;
        for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) if (const auto cell = cells.find(key(a.position, x, z)); cell != cells.end()) for (const int k : cell->second) {
            const auto& b = agents[size_t(k)];
            if (size_t(k) == i || !(a.avoids & b.layers) || std::abs(b.position.y - a.position.y) > 2) continue;
            const auto way = Flat(b.position - a.position);
            const float d = glm::dot(way, way);
            if (d < reach * reach) found.emplace_back(d, k);
        }
        // The ten nearest are enough, the others are behind them.
        if (found.size() > 10) { std::nth_element(found.begin(), found.begin() + 10, found.end()); found.resize(10); }
        std::sort(found.begin(), found.end());
        std::vector<int> near;
        for (const auto& f : found) near.push_back(f.second);
        for (size_t k = 0; k < 6; ++k) beside[i][k] = k < near.size() ? near[k] : -1;
        // Somebody who stands on the direct way is walked around. Without this both would stand there forever.
        // In a queue that would only make a crush, so one of the neighbors has to stand there on purpose.
        const bool blocked = std::any_of(near.begin(), near.end(), [&](int k) { const auto& b = agents[size_t(k)]; const auto way = Flat(b.position - a.position); return b.left <= 0 && glm::length(way) < (a.radius + b.radius) * 1.4f && glm::dot(way, Flat(a.wanted)) > 0; });
        const bool stands = blocked && glm::length(Flat(a.wanted)) > a.maxSpeed * .05f && glm::length(Flat(a.velocity)) < a.maxSpeed * .12f;
        a.patience = stands ? a.patience + seconds : std::max(0.f, a.patience - seconds * 2);
        const auto v = a.link ? Flat(a.wanted) : Avoid(i, near, seconds, mesh);
        // Nobody stops or starts at once.
        const auto change = v - Flat(a.velocity);
        const float most = a.acceleration * seconds, size = glm::length(change);
        const auto now = size > most ? Flat(a.velocity) + change * (most / size) : v;
        result[i] = {now.x, 0, now.y};
    };
    // Steer only writes to its own agent, and the velocities of the others are still those of the last step.
    if (parallel && count > 32) parallel(int(agents.size()), one); else for (int i = 0; i < int(agents.size()); ++i) one(i);
    for (size_t i = 0; i < agents.size(); ++i) {
        auto& a = agents[i];
        if (!a.used) continue;
        a.velocity = result[i];
        if (!a.moves) continue;
        auto to = a.position + a.velocity * seconds;
        if (a.link) { const auto& goal = a.path.points[std::min(a.next, a.path.points.size() - 1)].position; const float left = glm::length(Flat(goal - a.position)), step = glm::length(Flat(a.velocity)) * seconds; to.y = glm::mix(a.position.y, goal.y, left > Tiny ? std::min(1.f, step / left) : 1.f); }
        else if (mesh) to = mesh->Slide(a.position, to);
        a.position = to;
    }
    // In a crush no velocity may be free of collisions. Then those who touch are moved apart, each by its share.
    for (int round = 0; round < 3; ++round) {
        bool touched = false;
        for (size_t i = 0; i < agents.size(); ++i) {
            const auto& a = agents[i];
            result[i] = glm::vec3(0);
            if (!a.used || !a.moves || a.link) continue;
            for (const int k : beside[i]) {
                if (k < 0) break;
                const auto& b = agents[size_t(k)];
                const auto way = Flat(a.position - b.position);
                const float distance = glm::length(way), deep = a.radius + b.radius - distance;
                if (deep <= .001f || std::abs(a.position.y - b.position.y) > 2) continue;
                const auto unit = distance > Tiny ? way / distance : glm::vec2(i < size_t(k) ? 1.f : -1.f, 0);
                const auto push = unit * (deep * (b.moves ? Share(a, b) : 1.f));
                result[i] += glm::vec3(push.x, 0, push.y);
                touched = true;
            }
        }
        if (!touched) break;
        for (size_t i = 0; i < agents.size(); ++i) if (glm::dot(result[i], result[i]) > 0) { auto& a = agents[i]; const auto to = a.position + Steer::Limit(result[i], a.radius * .5f); a.position = mesh ? mesh->Slide(a.position, to, a.filter) : to; }
    }
}
