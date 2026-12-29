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
    const float depth = camera.ortho ? 1.f : std::max(.03f, -(camera.View() * glm::vec4(point, 1)).z);
    return 2 * depth / std::max(scale, 1e-6f);
}
bool DragMove(const DragInput& in, float step, glm::vec3& offset) {
    offset = glm::vec3(0);
    const bool planeLock = in.axis >= 3;
    const int index = in.axis < 0 ? 0 : in.axis % 3;
    glm::vec3 direction = in.direction;
    if (in.axis >= 0) { direction = glm::vec3(0); direction[planeLock && index == 0 ? 1 : planeLock ? 0 : index] = 1; }
    const bool line = in.axis >= 0 ? !planeLock : direction != glm::vec3(0);
    if (in.typed && in.typed->Has()) {
        // Without a direction the number means X.
        offset = (direction == glm::vec3(0) ? glm::vec3(1, 0, 0) : direction) * in.typed->Value();
        return true;
    }
    const auto& camera = in.camera;
    const auto view = camera.View();
    const auto proj = camera.Projection(in.size.x / in.size.y);
    // Keep the grab offset and view depth fixed, even away from the orbit target.
    const auto anchor = view * glm::vec4(in.pivot, 1);
    if (anchor.z >= -.03f) return false;
    const glm::vec2 delta = in.mouse - in.start, screen = 2.f * delta / glm::vec2(in.size.x * proj[0][0], in.size.y * proj[1][1]);
    const auto basis = glm::transpose(glm::mat3(view));
    if (camera.ortho) {
        offset = basis * glm::vec3(screen, 0);
        if (planeLock) offset[index] = 0;
        else if (line) offset = direction * glm::dot(offset, direction);
    } else if (planeLock) {
        // Intersect the displaced screen ray with the allowed world plane.
        glm::vec3 shift = basis * glm::vec3(-anchor.z * screen, 0);
        const glm::vec3 ray = basis * glm::vec3(anchor) + shift;
        if (std::abs(ray[index]) > .01f * -anchor.z) {
            const float t = -shift[index] / ray[index];
            if (t > -.99f && t < 100.f) shift += ray * t;
        }
        shift[index] = 0;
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
        if (denom > .01f && -anchor.z / denom > .03f) offset = direction * (-anchor.z * t / denom);
    }
    // A direction that points at the camera has no length on the screen. Moving up or right pulls it closer.
    if (in.axis < 0 && line && std::abs(glm::dot(direction, camera.Forward())) > .97f)
        offset = direction * ((delta.x - delta.y) * UnitsPerPixel(camera, in.size, in.pivot));
    if (step > 0) {
        if (in.axis < 0 && line) offset = direction * (std::round(glm::dot(offset, direction) / step) * step);
        else offset = glm::round(offset / step) * step;
    }
    return true;
}
glm::quat DragRotate(const DragInput& in, float step, float* degrees) {
    glm::vec3 direction(0);
    if (in.axis >= 0) direction[in.axis % 3] = 1;
    else direction = glm::normalize(in.camera.Position() - in.camera.target);
    float angle;
    if (in.typed && in.typed->Has()) angle = glm::radians(in.typed->Value());
    else {
        glm::vec2 p(0);
        ProjectPoint(in.camera, in.size, in.pivot, p);
        const glm::vec2 a = in.start - p, b = in.mouse - p, delta = in.mouse - in.start;
        angle = -(glm::length(a) > 8 && glm::length(b) > 8 ? std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b)) : (delta.x - delta.y) * .012f);
        if (step > 0) angle = std::round(angle / glm::radians(step)) * glm::radians(step);
    }
    if (degrees) *degrees = glm::degrees(angle);
    return glm::angleAxis(angle, direction);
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
