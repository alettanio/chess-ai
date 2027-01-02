#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "SceneEditor/Drag.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace BPP::SceneEditor {
bool TypedNumber::Key(char key) {
    if (key == '\b') { if (text.empty()) return false; text.pop_back(); return true; }
    if (key == '-') { if (!text.empty() && text[0] == '-') text.erase(0, 1); else text.insert(0, 1, '-'); return true; }
    if (key == '.') { if (text.find('.') == std::string::npos) text += key; return true; }
    if (!std::isdigit(static_cast<unsigned char>(key))) return false;
    if (text.size() < 12) text += key;
    return true;
}
bool TypedNumber::Has() const { return text.find_first_of("0123456789") != std::string::npos; }
float TypedNumber::Value() const { return Has() ? std::strtof(text.c_str(), nullptr) : 0.f; }

bool ProjectPoint(const Camera& camera, glm::vec2 size, glm::vec3 point, glm::vec2& pixel) {
    const auto v = camera.Projection(size.x / size.y) * camera.View() * glm::vec4(point, 1);
    if (v.w < 1e-5f) return false;
    pixel = (glm::vec2(v) / v.w + 1.f) * size * .5f;
    return true;
}
float UnitsPerPixel(const Camera& camera, glm::vec2 size, glm::vec3 point) {
    const float scale = std::abs(camera.Projection(size.x / size.y)[1][1]) * size.y;
    const float depth = camera.ortho ? 1.f : std::max(1e-4f, -(camera.View() * glm::vec4(point, 1)).z);
    return 2 * depth / std::max(scale, 1e-6f);
}
namespace {
struct FMouseRay { glm::vec3 origin, direction; };
FMouseRay RayAt(const DragInput& in, glm::vec2 pixel) {
    const auto inverse = glm::inverse(in.camera.Projection(in.size.x / in.size.y) * in.camera.View());
    const auto ndc = pixel / in.size * 2.f - 1.f;
    const auto a = inverse * glm::vec4(ndc, 0, 1), b = inverse * glm::vec4(ndc, .5f, 1);
    const glm::vec3 from = glm::vec3(a) / a.w;
    return {from, glm::normalize(glm::vec3(b) / b.w - from)};
}
/** Point of a line that is nearest to the mouse. False when the line points at the camera. */
bool OnLine(const DragInput& in, glm::vec2 pixel, glm::vec3 direction, float& t) {
    const auto ray = RayAt(in, pixel);
    const auto n = glm::cross(ray.direction, glm::cross(direction, ray.direction));
    const float slope = glm::dot(direction, n);
    if (slope < .004f) return false;
    t = glm::dot(ray.origin - in.pivot, n) / slope;
    return std::abs(t) < 1e6f;
}
bool OnPlane(const DragInput& in, glm::vec2 pixel, glm::vec3 normal, glm::vec3& point) {
    const auto ray = RayAt(in, pixel);
    const float slope = glm::dot(ray.direction, normal);
    if (std::abs(slope) < .04f) return false;
    const float t = glm::dot(in.pivot - ray.origin, normal) / slope;
    point = ray.origin + ray.direction * t;
    return t > 0 && t < 1e6f;
}
}
bool DragMove(const DragInput& in, float step, glm::vec3& offset) {
    offset = glm::vec3(0);
    const bool planeLock = in.axis >= 3;
    const int index = in.axis < 0 ? 0 : in.axis % 3;
    glm::vec3 direction = in.direction;
    if (in.axis >= 0) direction = in.axes[planeLock && index == 0 ? 1 : planeLock ? 0 : index];
    const auto normal = in.axes[index];     // of the plane that is allowed
    const bool line = in.axis >= 0 ? !planeLock : direction != glm::vec3(0);
    if (in.typed && in.typed->Has()) {
        // Without a direction the number means X.
        offset = (direction == glm::vec3(0) ? glm::vec3(1, 0, 0) : direction) * in.typed->Value();
        return true;
    }
    const auto& camera = in.camera;
    const auto view = camera.View();
    if (in.exact) {
        float from = 0, to = 0;
        glm::vec3 a, b;
        const bool found = line ? OnLine(in, in.start, direction, from) && OnLine(in, in.mouse, direction, to) : OnPlane(in, in.start, planeLock ? normal : camera.Forward(), a) && OnPlane(in, in.mouse, planeLock ? normal : camera.Forward(), b);
        if (found) {
            offset = line ? direction * (to - from) : b - a;
            if (step > 0) offset = in.axes * (glm::round(glm::transpose(in.axes) * offset / step) * step);
            return true;
        }
    }
    const auto proj = camera.Projection(in.size.x / in.size.y);
    // Keep the grab offset and view depth fixed, even away from the orbit target.
    const auto anchor = view * glm::vec4(in.pivot, 1);
    if (anchor.z >= -1e-4f) return false;
    const glm::vec2 delta = in.mouse - in.start, screen = 2.f * delta / glm::vec2(in.size.x * proj[0][0], in.size.y * proj[1][1]);
    const auto basis = glm::transpose(glm::mat3(view));
    if (camera.ortho) {
        offset = basis * glm::vec3(screen, 0);
        if (planeLock) offset -= normal * glm::dot(offset, normal);
        else if (line) offset = direction * glm::dot(offset, direction);
    } else if (planeLock) {
        // Intersect the displaced screen ray with the allowed world plane.
        glm::vec3 shift = basis * glm::vec3(-anchor.z * screen, 0);
        const glm::vec3 ray = basis * glm::vec3(anchor) + shift;
        if (std::abs(glm::dot(ray, normal)) > .01f * -anchor.z) {
            const float t = -glm::dot(shift, normal) / glm::dot(ray, normal);
            if (t > -.99f && t < 100.f) shift += ray * t;
        }
        shift -= normal * glm::dot(shift, normal);
        offset = shift;
    } else if (!line) {
        offset = basis * glm::vec3(-anchor.z * screen, 0);
    } else {
        // Solve perspective division along the chosen axis.
        const glm::vec3 d = glm::mat3(view) * direction;
        const glm::vec2 tangent = glm::vec2(d) - glm::vec2(anchor) * (d.z / anchor.z);
        const float len2 = glm::dot(tangent, tangent);
        const float t = len2 > 1e-5f ? glm::dot(screen, tangent) / len2 : 0.f;
        const float denom = 1.f + d.z * t;
        if (denom > .01f && -anchor.z / denom > 1e-4f) offset = direction * (-anchor.z * t / denom);
    }
    // A direction that points at the camera has no length on the screen. Moving up or right pulls it closer.
    if (in.axis < 0 && line && std::abs(glm::dot(direction, camera.Forward())) > .97f)
        offset = direction * ((delta.x - delta.y) * UnitsPerPixel(camera, in.size, in.pivot));
    if (step > 0) {
        if (in.axis < 0 && line) offset = direction * (std::round(glm::dot(offset, direction) / step) * step);
        else offset = in.axes * (glm::round(glm::transpose(in.axes) * offset / step) * step);
    }
    return true;
}
glm::quat DragRotate(const DragInput& in, float step, float* degrees) {
    glm::vec3 direction(0);
    if (in.axis >= 0) direction = in.axes[in.axis % 3];
    else direction = glm::normalize(in.camera.Position() - in.camera.target);
    float angle;
    glm::vec3 from, to;
    if (in.typed && in.typed->Has()) angle = glm::radians(in.typed->Value());
    else if (in.exact && in.axis >= 0 && std::abs(glm::dot(direction, in.camera.Forward())) > .25f && OnPlane(in, in.start, direction, from) && OnPlane(in, in.mouse, direction, to)) {
        // The ring is seen from the front or the back: the angle in its own plane.
        from -= in.pivot;
        to -= in.pivot;
        angle = std::atan2(glm::dot(glm::cross(from, to), direction), glm::dot(from, to));
        if (step > 0) angle = std::round(angle / glm::radians(step)) * glm::radians(step);
    } else {
        glm::vec2 p(0);
        ProjectPoint(in.camera, in.size, in.pivot, p);
        const glm::vec2 a = in.start - p, b = in.mouse - p, delta = in.mouse - in.start;
        angle = -(glm::length(a) > 8 && glm::length(b) > 8 ? std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b)) : (delta.x - delta.y) * .012f);
        // Seen from behind an axis, the other way around follows the mouse.
        if (in.axis >= 0 && glm::dot(direction, in.camera.ortho ? -in.camera.Forward() : in.camera.Position() - in.pivot) < 0) angle = -angle;
        if (step > 0) angle = std::round(angle / glm::radians(step)) * glm::radians(step);
    }
    if (degrees) *degrees = glm::degrees(angle);
    return glm::angleAxis(angle, direction);
}
bool SnapRotate(const DragInput& in, glm::vec3 from, glm::vec3 to, glm::quat& turn, float* degrees) {
    const auto direction = in.axis >= 0 ? in.axes[in.axis % 3] : glm::normalize(in.camera.Position() - in.camera.target);
    from -= in.pivot;
    to -= in.pivot;
    // Only the part across the axis can be reached with a turn.
    from -= direction * glm::dot(from, direction);
    to -= direction * glm::dot(to, direction);
    if (glm::dot(from, from) < 1e-10f || glm::dot(to, to) < 1e-10f) return false;
    const float angle = std::atan2(glm::dot(glm::cross(from, to), direction), glm::dot(from, to));
    if (degrees) *degrees = glm::degrees(angle);
    turn = glm::angleAxis(angle, direction);
    return true;
}
bool SnapScale(const DragInput& in, glm::vec3 from, glm::vec3 to, glm::vec3& factors) {
    from = glm::transpose(in.axes) * (from - in.pivot);
    to = glm::transpose(in.axes) * (to - in.pivot);
    factors = glm::vec3(1);
    if (in.axis >= 0 && in.axis < 3) {
        if (std::abs(from[in.axis]) < 1e-5f) return false;
        factors[in.axis] = std::clamp(to[in.axis] / from[in.axis], .01f, 100.f);
        return true;
    }
    if (in.axis >= 3) from[in.axis % 3] = to[in.axis % 3] = 0;
    const float length = glm::length(from);
    if (length < 1e-5f) return false;
    factors = glm::vec3(std::clamp(glm::length(to) / length, .01f, 100.f));
    if (in.axis >= 3) factors[in.axis % 3] = 1;
    return true;
}
glm::vec3 DragScale(const DragInput& in, float step) {
    float factor;
    if (in.typed && in.typed->Has()) factor = in.typed->Value();
    else {
        glm::vec2 p(0);
        ProjectPoint(in.camera, in.size, in.pivot, p);
        const glm::vec2 delta = in.mouse - in.start;
        const float base = glm::length(in.start - p);
        factor = base > 8 ? glm::length(in.mouse - p) / base : std::exp((delta.x - delta.y) * .008f);
        if (step > 0) factor = std::round(factor / step) * step;
        factor = std::clamp(factor, .01f, 100.f);
    }
    glm::vec3 factors(factor);
    if (in.axis >= 3) factors[in.axis % 3] = 1;
    else if (in.axis >= 0) { factors = glm::vec3(1); factors[in.axis] = factor; }
    return factors;
}
}
