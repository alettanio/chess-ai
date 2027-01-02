// Handles at the selection, the axes and the pivot they use, and snapping to surfaces and corners.
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "SceneEditor/SceneEditor.hpp"
#include "SceneEditor/Landscape.hpp"
#include "SceneEditor/Drag.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace BPP::SceneEditor {
namespace {
constexpr float Length = 92, Tip = 16, Plane0 = 22, Plane1 = 40, Reach = 8;     // pixels
constexpr float Pi = 3.14159265f;
constexpr int RingParts = 48;
glm::mat4 Place(const ObjectData& d) { return glm::scale(glm::translate(glm::mat4(1), d.position) * glm::mat4_cast(glm::quat(glm::radians(d.rotation))), d.scale); }
uint32_t Color(int axis, bool hot, float alpha = 1) {
    static constexpr glm::vec3 colors[]{{.93f, .27f, .32f}, {.45f, .8f, .24f}, {.27f, .52f, .96f}, {.9f, .9f, .92f}};
    const auto c = hot ? glm::vec3(1, .85f, .2f) : colors[axis];
    const auto byte = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 255 + .5f); };
    return byte(c.r) | byte(c.g) << 8 | byte(c.b) << 16 | byte(alpha) << 24;
}
/** Distance of a point to a line on the screen. */
float ToLine(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const auto d = b - a;
    const float t = std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.f, 1.f);
    return glm::length(p - a - d * t);
}
bool HitTriangle(glm::vec3 o, glm::vec3 d, glm::vec3 a, glm::vec3 b, glm::vec3 c, float& t) {
    const auto e = b - a, f = c - a, p = glm::cross(d, f);
    const float det = glm::dot(e, p);
    if (std::abs(det) < 1e-12f) return false;
    const auto s = o - a, q = glm::cross(s, e);
    const float u = glm::dot(s, p) / det, v = glm::dot(d, q) / det;
    t = glm::dot(f, q) / det;
    return u >= 0 && v >= 0 && u + v <= 1 && t > 1e-5f;
}
glm::vec3 ToCamera(const Camera& camera, glm::vec3 point) { return camera.ortho ? -camera.Forward() : glm::normalize(camera.Position() - point); }
/** An arrow that points at the camera is only a dot, and a square seen from its side is only a line. Nobody can take them, so they are not shown. */
bool ArrowSeen(glm::vec3 axis, glm::vec3 toCamera) { return std::abs(glm::dot(axis, toCamera)) < .985f; }
bool SquareSeen(glm::vec3 normal, glm::vec3 toCamera) { return std::abs(glm::dot(normal, toCamera)) > .13f; }
float Radius(const ObjectData& d) { const auto s = glm::abs(d.scale); return std::abs(d.radius) * std::max({s.x, s.y, s.z}); }
}

glm::mat3 Scene::TransformAxes() const {
    if (active < 0) return glm::mat3(1);
    if (space == ESpace::Local) return glm::mat3_cast(glm::quat(glm::radians(objects[size_t(active)].data.rotation)));
    if (space == ESpace::Parent) { const int parent = ParentOf(active); return parent < 0 ? glm::mat3(1) : glm::mat3_cast(glm::quat(glm::radians(objects[size_t(parent)].data.rotation))); }
    if (space == ESpace::View) return glm::transpose(glm::mat3(camera.View()));
    return glm::mat3(1);
}
glm::vec3 Scene::TransformPoint() const {
    if (pivotMode == EPivot::Point) return pivotPoint;
    if (active < 0) return glm::vec3(0);
    if (pivotMode != EPivot::Middle) return objects[size_t(active)].data.position;
    glm::vec3 sum(0);
    float n = 0;
    for (const auto& o : objects) if (o.data.selected) { sum += o.data.position; ++n; }
    return n > 0 ? sum / n : objects[size_t(active)].data.position;
}
bool Scene::HasGizmo() const { return gizmo != Transform::None && active >= 0 && preview < 0 && !playing && objects[size_t(active)].data.selected; }

int Scene::GizmoHandle(glm::vec2 mouse, glm::vec2 size) const {
    if (!HasGizmo() || size.x <= 0 || size.y <= 0) return -1;
    const auto point = TransformPoint();
    glm::vec2 middle;
    if (!ProjectPoint(camera, size, point, middle)) return -1;
    const float unit = UnitsPerPixel(camera, size, point);
    const auto axes = TransformAxes();
    const auto eye = ToCamera(camera, point);
    const auto at = [&](glm::vec3 local, glm::vec2& pixel) { return ProjectPoint(camera, size, point + axes * local * unit, pixel); };
    int best = -1;
    float nearest = Reach;
    if (gizmo == Transform::Rotate) {
        const auto toCamera = camera.ortho ? -camera.Forward() : glm::normalize(camera.Position() - point);
        for (int axis = 0; axis < 3; ++axis) {
            const auto a = axes[(axis + 1) % 3], b = axes[(axis + 2) % 3];
            glm::vec2 before{}, pixel;
            bool known = false;
            for (int i = 0; i <= RingParts; ++i) {
                const float angle = 2 * Pi * float(i) / RingParts;
                const auto way = a * std::cos(angle) + b * std::sin(angle);
                // Only the half in front can be taken.
                if (glm::dot(way, toCamera) < -.08f || !ProjectPoint(camera, size, point + way * unit * (Length - 10), pixel)) { known = false; continue; }
                if (known) if (const float d = ToLine(mouse, before, pixel); d < nearest) { nearest = d; best = axis; }
                before = pixel;
                known = true;
            }
        }
        if (best < 0 && std::abs(glm::length(mouse - middle) - (Length + 8)) < Reach * .75f) return 6;
        return best;
    }
    if (glm::length(mouse - middle) < 10) return 6;
    if (gizmo == Transform::Move) for (int axis = 0; axis < 3; ++axis) {
        // The small squares move in the plane of the two other axes.
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        if (!SquareSeen(axes[axis], eye)) continue;
        glm::vec2 corner[4];
        bool ok = true;
        for (int i = 0; i < 4; ++i) { glm::vec3 local(0); local[u] = i == 1 || i == 2 ? Plane1 : Plane0; local[v] = i >= 2 ? Plane1 : Plane0; ok = ok && at(local, corner[i]); }
        if (!ok) continue;
        int side = 0;
        float area = 0;
        for (int i = 0; i < 4; ++i) { const auto a = corner[i], b = corner[(i + 1) % 4]; const float cross = (b.x - a.x) * (mouse.y - a.y) - (b.y - a.y) * (mouse.x - a.x); side += cross > 0 ? 1 : -1; area += a.x * b.y - a.y * b.x; }
        if (std::abs(side) == 4 && std::abs(area) > 60) return axis + 3;
    }
    for (int axis = 0; axis < 3; ++axis) {
        glm::vec3 local(0);
        glm::vec2 end;
        local[axis] = Length + Tip * .5f;
        if (!ArrowSeen(axes[axis], eye) ||!at(local, end) || glm::length(end - middle) < 12) continue;
        if (const float d = ToLine(mouse, middle + glm::normalize(end - middle) * 10.f, end); d < nearest) { nearest = d; best = axis; }
    }
    return best;
}
void Scene::GizmoShapes(glm::vec2 size, int hot, std::vector<OverlayShape>& shapes) const {
    if (!HasGizmo()) return;
    auto point = mode == Transform::None ? TransformPoint() : gizmoPoint;
    if (mode == Transform::Move && size_t(active) < original.size()) point += objects[size_t(active)].data.position - original[size_t(active)].position;
    const auto axes = mode == Transform::None ? TransformAxes() : gizmoAxes;
    const float unit = UnitsPerPixel(camera, size, point);
    const auto line = [&](glm::vec3 a, glm::vec3 b, uint32_t color, float width) { shapes.push_back({a, color, b, color, a, width}); };
    const auto triangle = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, uint32_t color) { shapes.push_back({a, color, b, color, c, 0}); };
    if (gizmo == Transform::Rotate) {
        const auto toCamera = camera.ortho ? -camera.Forward() : glm::normalize(camera.Position() - point);
        for (int axis = 0; axis < 3; ++axis) for (int i = 0; i < RingParts; ++i) {
            const auto way = [&](int k) { const float angle = 2 * Pi * float(k) / RingParts; return axes[(axis + 1) % 3] * std::cos(angle) + axes[(axis + 2) % 3] * std::sin(angle); };
            const auto a = way(i), b = way(i + 1);
            const bool back = glm::dot(a + b, toCamera) < -.08f;
            line(point + a * unit * (Length - 10), point + b * unit * (Length - 10), Color(axis, hot == axis, back ? .18f : 1), hot == axis ? 4.f : 2.5f);
        }
        const auto right = glm::normalize(glm::cross(toCamera, std::abs(toCamera.y) < .95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0))), up = glm::cross(right, toCamera);
        for (int i = 0; i < RingParts; ++i) {
            const auto way = [&](int k) { const float angle = 2 * Pi * float(k) / RingParts; return point + (right * std::cos(angle) + up * std::sin(angle)) * unit * (Length + 8); };
            line(way(i), way(i + 1), Color(3, hot == 6, hot == 6 ? 1 : .45f), hot == 6 ? 3.f : 1.5f);
        }
        return;
    }
    const auto eye = ToCamera(camera, point);
    for (int axis = 0; axis < 3; ++axis) {
        const bool chosen = hot == axis;
        const auto color = Color(axis, chosen);
        const auto way = axes[axis], a = axes[(axis + 1) % 3], b = axes[(axis + 2) % 3], end = point + way * unit * Length;
        const bool arrow = ArrowSeen(way, eye) || chosen;
        if (arrow) line(point + way * unit * 10.f, end, color, chosen ? 4.f : 2.5f);
        if (gizmo == Transform::Move) {
            constexpr int Sides = 10;
            for (int i = 0; i < Sides && arrow; ++i) {
                const auto rim = [&](int k) { const float angle = 2 * Pi * float(k) / Sides; return end + (a * std::cos(angle) + b * std::sin(angle)) * unit * 5.5f; };
                triangle(rim(i), rim(i + 1), end + way * unit * Tip, color);
                triangle(rim(i + 1), rim(i), end, color);
            }
            if (!SquareSeen(way, eye) && hot != axis + 3) continue;
            const auto corner = [&](float x, float y) { return point + (a * x + b * y) * unit; };
            const auto fill = Color(axis, hot == axis + 3, hot == axis + 3 ? .75f : .35f), border = Color(axis, hot == axis + 3);
            const glm::vec3 c[4]{corner(Plane0, Plane0), corner(Plane1, Plane0), corner(Plane1, Plane1), corner(Plane0, Plane1)};
            triangle(c[0], c[1], c[2], fill);
            triangle(c[0], c[2], c[3], fill);
            for (int i = 0; i < 4; ++i) line(c[i], c[(i + 1) % 4], border, 1.5f);
        } else if (arrow) {
            const auto side = unit * 5;
            for (int face = 0; face < 6; ++face) {
                const glm::vec3 n = axes[face / 2] * (face % 2 ? -side : side), u = axes[(face / 2 + 1) % 3] * side, v = axes[(face / 2 + 2) % 3] * side;
                triangle(end + n - u - v, end + n + u - v, end + n + u + v, color);
                triangle(end + n - u - v, end + n + u + v, end + n - u + v, color);
            }
        }
    }
    const auto middle = Color(3, hot == 6);
    shapes.push_back({point, middle, point, middle, point, hot == 6 ? 15.f : 11.f});
    if (pivotMode == EPivot::Point) for (int axis = 0; axis < 3; ++axis) { glm::vec3 way(0); way[axis] = unit * 14; line(point - way, point + way, Color(3, true), 1.5f); }
}
bool Scene::BeginGizmo(int handle, glm::vec2 mouse) {
    if (handle < 0 || handle > 6 || !HasGizmo() || !Begin(gizmo, mouse)) return false;
    // The chosen point follows the mouse, wherever the active object is.
    grabPoint = gizmoPoint;
    exactDrag = true;
    if (handle < 6) axis = handle;
    return true;
}

// ---- Snapping to the scene ---------------------------------------------------
bool Scene::SurfaceAt(glm::vec2 pixel, glm::vec2 size, bool others, glm::vec3& point, glm::vec3& normal, int* object) const {
    glm::vec3 origin, direction;
    Ray(pixel.x, pixel.y, size.x, size.y, origin, direction);
    float nearest = std::numeric_limits<float>::max();
    int found = -1;
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& o = objects[i];
        const auto kind = components[i].kind;
        if (components[i].hidden || int(i) == preview || (others && o.data.selected) || kind == Primitive::Light || kind == Primitive::Camera) continue;
        if (components[i].landscape) { float t; glm::vec3 n; if (components[i].landscape->Ray(origin - o.data.position, direction, 100000, t, n) && t < nearest) { nearest = t; found = int(i); normal = n; } continue; }
        const auto toMiddle = o.data.position - origin;
        const float along = glm::dot(toMiddle, direction), radius = Radius(o.data);
        if (glm::dot(toMiddle, toMiddle) - along * along > radius * radius || along < -radius) continue;
        const auto place = Place(o.data), inverse = glm::inverse(place);
        const glm::vec3 lo = inverse * glm::vec4(origin, 1), ld = inverse * glm::vec4(direction, 0);
        for (size_t k = 0; k + 2 < o.indices.size(); k += 3) {
            const auto a = o.vertices[o.indices[k]].pos, b = o.vertices[o.indices[k + 1]].pos, c = o.vertices[o.indices[k + 2]].pos;
            float t;
            if (!HitTriangle(lo, ld, a, b, c, t) || t >= nearest) continue;
            nearest = t;
            found = int(i);
            const auto n = glm::transpose(glm::mat3(inverse)) * glm::cross(b - a, c - a);
            normal = glm::normalize(n);
        }
    }
    if (found < 0) return false;
    point = origin + direction * nearest;
    if (glm::dot(normal, direction) > 0) normal = -normal;
    if (object) *object = found;
    return true;
}
bool Scene::CornerAt(glm::vec2 pixel, glm::vec2 size, bool selected, glm::vec3& point, float reach) const {
    const auto whole = camera.Projection(size.x / size.y) * camera.View();
    float nearest = reach * reach, depth = std::numeric_limits<float>::max();
    bool found = false;
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& o = objects[i];
        const auto kind = components[i].kind;
        if (components[i].hidden || bool(o.data.selected) != selected || kind == Primitive::Light || kind == Primitive::Camera) continue;
        // Objects far from the mouse need no look at their corners.
        glm::vec2 middle;
        const float unit = UnitsPerPixel(camera, size, o.data.position);
        if (reach < 1e4f && ProjectPoint(camera, size, o.data.position, middle) && glm::length(middle - pixel) > Radius(o.data) / unit * 1.5f + reach) continue;
        const auto place = Place(o.data);
        const auto matrix = whole * place;
        for (const auto& v : o.vertices) {
            const auto p = matrix * glm::vec4(v.pos, 1);
            if (p.w < 1e-5f) continue;
            const auto away = (glm::vec2(p) / p.w + 1.f) * size * .5f - pixel;
            const float d = glm::dot(away, away);
            // Of corners at the same place on the screen the one in front counts.
            if (d > nearest + .5f || (d > nearest - .5f && p.w >= depth)) continue;
            nearest = std::min(d, nearest);
            depth = p.w;
            point = place * glm::vec4(v.pos, 1);
            found = true;
        }
    }
    return found;
}
bool Scene::SnapTarget(glm::vec2 pixel, glm::vec2 size, glm::vec3& point, const EditMesh* editing) const {
    glm::vec3 eye, ray, normal;
    Ray(pixel.x, pixel.y, size.x, size.y, eye, ray);
    bool found = false;
    float best = 16.f * 16.f, depth = std::numeric_limits<float>::max();
    if (snapTo == ESnapTo::Surface) {
        found = SurfaceAt(pixel, size, true, point, normal);
        if (found) depth = glm::dot(point - eye, ray);
        if (!editing) return found;
    } else if (snapTo == ESnapTo::Corner) {
        found = CornerAt(pixel, size, false, point, 16);
        if (!editing) return found;
        if (found) {
            glm::vec2 p;
            if (ProjectPoint(camera, size, point, p)) best = glm::dot(p-pixel, p-pixel);
            depth = glm::dot(point-eye, ray);
        }
    }
    const auto consider = [&](glm::vec3 p) {
        glm::vec2 screen;
        if (!ProjectPoint(camera, size, p, screen)) return;
        const float d = glm::dot(screen-pixel, screen-pixel), z = glm::dot(p-eye, ray);
        if (d > best + .01f || (d >= best - .01f && z >= depth)) return;
        best = d; depth = z; point = p; found = true;
    };
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& data = objects[i].data;
        const bool own = editing && int(i) == active;
        if (!own && (data.selected || components[i].hidden || !IsMesh(components[i].kind) ||
                     snapTo == ESnapTo::Corner || snapTo == ESnapTo::Surface)) continue;
        glm::vec2 center;
        if (!own && ProjectPoint(camera, size, data.position, center) &&
            glm::length(center-pixel) > Radius(data) * 1.5f / UnitsPerPixel(camera, size, data.position) + 16) continue;
        const auto other = own ? nullptr : Mesh(int(i));
        if (!own && !other) continue;
        const auto& mesh = own ? *editing : *other;
        const auto matrix = Place(data);
        const auto world = [&](uint32_t v) { return glm::vec3(matrix * glm::vec4(mesh.vertices[v].pos, 1)); };
        const auto moving = [&](uint32_t v) { return own && mesh.vertices[v].selected; };
        if (snapTo == ESnapTo::Corner) {
            for (uint32_t v = 0; v < mesh.vertices.size(); ++v) if (!moving(v)) consider(world(v));
        } else if (snapTo == ESnapTo::Surface || snapTo == ESnapTo::FaceCenter) {
            std::vector<bool> skip(mesh.faces.size());
            for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
                const auto& face = mesh.faces[f];
                for (uint32_t k = 0; k < face.count; ++k)
                    if (moving(mesh.corners[face.first+k].vertex)) { skip[f] = true; break; }
                if (!skip[f] && snapTo == ESnapTo::FaceCenter) consider(glm::vec3(matrix * glm::vec4(mesh.Center(f),1)));
            }
            if (snapTo == ESnapTo::Surface) for (const auto& t : mesh.Triangulate()) {
                if (skip[t.face]) continue;
                const auto p = [&](int k) { return world(mesh.corners[t.corner[k]].vertex); };
                float distance;
                if (HitTriangle(eye, ray, p(0), p(1), p(2), distance) && distance < depth) {
                    point = eye + ray * distance; depth = distance; found = true;
                }
            }
        } else for (const auto& e : mesh.edges) {
            if (moving(e.a) || moving(e.b)) continue;
            const auto a = world(e.a), b = world(e.b);
            if (snapTo == ESnapTo::Midpoint) { consider((a+b)*.5f); continue; }
            glm::vec2 u, v;
            if (!ProjectPoint(camera,size,a,u) || !ProjectPoint(camera,size,b,v)) continue;
            const float s = std::clamp(glm::dot(pixel-u,v-u) / std::max(1e-8f,glm::dot(v-u,v-u)),0.f,1.f);
            const float za = camera.ortho ? 1.f : glm::dot(a-eye,camera.Forward());
            const float zb = camera.ortho ? 1.f : glm::dot(b-eye,camera.Forward());
            consider(glm::mix(a,b,s*za / ((1-s)*zb + s*za)));
        }
    }
    return found;
}
float Scene::ReachBelow(glm::vec3 from, glm::vec3 normal) const {
    float lowest = 0;
    bool any = false;
    for (size_t i = 0; i < objects.size(); ++i) if (objects[i].data.selected) {
        const auto place = Place(objects[i].data);
        for (const auto& v : objects[i].vertices) { const float d = glm::dot(glm::vec3(place * glm::vec4(v.pos, 1)) - from, normal); lowest = any ? std::min(lowest, d) : d; any = true; }
    }
    return -lowest;
}
bool Scene::SnapPair(glm::vec2 mouse, glm::vec2 size, glm::vec3& from, glm::vec3& to) {
    // The corner that was nearest to the mouse at the beginning goes to what is under the mouse now.
    if (!grabbedCorner) { if (!CornerAt(start, size, true, corner, 1e9f)) corner = grabPoint; grabbedCorner = true; }
    if (!SnapTarget(mouse, size, to)) return false;
    from = corner;
    snapped = to;
    return true;
}
void Scene::SnapShapes(glm::vec2 size, std::vector<OverlayShape>& shapes) const {
    if (!snapped) return;
    constexpr uint32_t color = 0xFF3CD2FF;
    const auto view = camera.View();
    const glm::vec3 right(view[0].x, view[1].x, view[2].x), up(view[0].y, view[1].y, view[2].y);
    const float radius = UnitsPerPixel(camera, size, *snapped) * 9;
    const auto at = [&](int i) { const float a = 2 * Pi * float(i) / 20; return *snapped + (right * std::cos(a) + up * std::sin(a)) * radius; };
    for (int i = 0; i < 20; ++i) shapes.push_back({at(i), color, at(i + 1), color, at(i), 2});
    shapes.push_back({*snapped, color, *snapped, color, *snapped, 5});
}
bool Scene::SnapOffset(glm::vec2 mouse, glm::vec2 size, glm::vec3& offset) {
    glm::vec3 point, normal(0, 1, 0);
    if (snapTo == ESnapTo::Grid) {
        const DragInput input{camera, start, mouse, size, axis, grabPoint, {}, nullptr, gizmoAxes, exactDrag};
        if (!DragMove(input, 0, offset)) return false;
        offset = glm::round((grabPoint+offset)/snapMove)*snapMove - grabPoint;
    } else if (snapTo != ESnapTo::Surface) {
        glm::vec3 from;
        if (!SnapPair(mouse, size, from, point)) return false;
        offset = point - from;
    } else {
        if (!SurfaceAt(mouse, size, true, point, normal)) return false;
        snapped = point;
        if (snapAlign) for (auto& o : objects) if (o.data.selected) {
            // The upper side of the object looks away from the surface.
            const auto turn = glm::quat(glm::radians(o.data.rotation));
            const auto up = turn * glm::vec3(0, 1, 0);
            const float cosine = glm::dot(up, normal);
            const auto q = cosine < -.9999f ? glm::angleAxis(Pi, turn * glm::vec3(1, 0, 0)) : glm::normalize(glm::quat(1 + cosine, glm::cross(up, normal)));
            o.data.position = grabPoint + q * (o.data.position - grabPoint);
            o.data.rotation = glm::degrees(glm::eulerAngles(q * turn));
        }
        offset = point + normal * ReachBelow(grabPoint, normal) - grabPoint;
    }
    if (axis >= 0 && axis < 3) offset = gizmoAxes[axis] * glm::dot(offset, gizmoAxes[axis]);
    else if (axis >= 3) offset -= gizmoAxes[axis % 3] * glm::dot(offset, gizmoAxes[axis % 3]);
    return true;
}
}

// ---- History -------------------------------------------------------------------
namespace BPP::SceneEditor {
std::vector<std::string> Scene::History(int& current) {
    std::vector<const Snapshot*> states;
    for (const auto& s : undo) states.push_back(&s);
    const auto now = Capture();
    current = int(states.size());
    states.push_back(&now);
    for (auto it = redo.rbegin(); it != redo.rend(); ++it) states.push_back(&*it);
    std::vector<std::string> lines{"Beginning"};
    for (size_t k = 1; k < states.size(); ++k) {
        const auto &a = *states[k - 1], &b = *states[k];
        std::string text;
        const auto name = [](const Snapshot& s, const std::vector<size_t>& which) { return which.size() == 1 ? s.names[which[0]] : std::to_string(which.size()) + " objects"; };
        // Objects are recognized by their number, so the order does not matter.
        const auto missing = [](const Snapshot& from, const Snapshot& in) {
            std::vector<uint32_t> known;
            for (const auto& c : in.components) known.push_back(c.uid);
            std::sort(known.begin(), known.end());
            std::vector<size_t> result;
            for (size_t i = 0; i < from.components.size(); ++i) if (!std::binary_search(known.begin(), known.end(), from.components[i].uid)) result.push_back(i);
            return result;
        };
        const auto added = missing(b, a), gone = missing(a, b);
        if (!added.empty()) text = "Added " + name(b, added);
        if (!gone.empty()) text += (text.empty() ? "Deleted " : ", deleted ") + name(a, gone);
        if (text.empty() && a.objects.size() == b.objects.size()) {
            std::vector<size_t> moved, turned, scaled, renamed, shapes, looks;
            for (size_t i = 0; i < b.objects.size(); ++i) {
                const auto &p = a.objects[i].data, &q = b.objects[i].data;
                if (p.position != q.position) moved.push_back(i);
                if (p.rotation != q.rotation) turned.push_back(i);
                if (p.scale != q.scale) scaled.push_back(i);
                if (a.names[i] != b.names[i]) renamed.push_back(i);
                if (i < a.geometry.size() && i < b.geometry.size() && a.geometry[i] != b.geometry[i] && (a.geometry[i]->vertices.size() != b.geometry[i]->vertices.size() || std::memcmp(a.geometry[i]->vertices.data(), b.geometry[i]->vertices.data(), a.geometry[i]->vertices.size() * sizeof(Vertex)))) shapes.push_back(i);
                if (p.texturePair != q.texturePair || std::memcmp(&a.objects[i].material, &b.objects[i].material, sizeof(ObjectMaterial))) looks.push_back(i);
            }
            if (!renamed.empty()) text = "Renamed " + name(b, renamed);
            else if (!shapes.empty()) text = "Changed the shape of " + name(b, shapes);
            else if (!scaled.empty()) text = "Scaled " + name(b, scaled);
            else if (!turned.empty()) text = "Rotated " + name(b, turned);
            else if (!moved.empty()) text = "Moved " + name(b, moved);
            else if (!looks.empty()) text = "Changed the material of " + name(b, looks);
        }
        lines.push_back(text.empty() ? b.active >= 0 && size_t(b.active) < b.names.size() ? "Changed properties of " + b.names[size_t(b.active)] : "Changed the scene" : text);
    }
    return lines;
}
void Scene::GoToStep(int step) {
    Finish(false);
    while (int(undo.size()) > step && Undo()) {}
    while (int(undo.size()) < step && Redo()) {}
}
}

// ---- Several objects -------------------------------------------------------------
namespace BPP::SceneEditor {
bool Scene::SelectionLocked() const {
    for (size_t i = 0; i < objects.size(); ++i) if (objects[i].data.selected && components[i].locked) return true;
    return false;
}
bool Scene::ApplyDifference(int i, const FJson& before, const FJson& after) {
    if (i < 0 || i >= int(objects.size())) return false;
    const auto changes = DiffJson(before, after);
    if (!changes.IsObject()) return false;
    const auto own = ObjectToJson(i);
    auto part = FJson::Object();
    for (const auto& [name, change] : changes.Items()) {
        if (name == "Name" || name == "Parent" || name == "Prefab" || name == "Kind" || name == "Mesh" || name == "Half" || name == "Asset") continue;
        if (name == "Position" || name == "Rotation" || name == "Scale") {
            auto place = FJson::Array();
            for (size_t k = 0; k < 3; ++k) { const double a = before[name.c_str()][k].AsNumber(), b = after[name.c_str()][k].AsNumber(); place.Add(std::abs(a - b) > 1e-7 ? b : own[name.c_str()][k].AsNumber()); }
            part.Set(name, std::move(place));
            continue;
        }
        auto wrapped = FJson::Object(), value = FJson::Object();
        if (own.Has(name.c_str())) value.Set(name, own[name.c_str()]);
        wrapped.Set(name, change);
        MergeJson(value, wrapped);
        part.Set(name, value[name.c_str()]);
    }
    return part.Size() && ApplyJson(i, part);
}
}
