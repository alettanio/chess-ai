// Handles, spaces, pivots, snapping and the list of undo steps.
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Check.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include "SceneEditor/Drag.hpp"
#include "Engine/Renderer/Overlay.hpp"
using namespace BPP::SceneEditor;
namespace {
const glm::vec2 Size{1000, 700};
bool Near(glm::vec3 a, glm::vec3 b, float limit = .02f) { if (glm::length(a - b) <= limit) return true; std::cout << "  " << a.x << ", " << a.y << ", " << a.z << " instead of " << b.x << ", " << b.y << ", " << b.z << "\n"; return false; }
int Cube(Scene& s, const char* name, glm::vec3 position, glm::vec3 scale = glm::vec3(1), glm::vec3 rotation = glm::vec3(0)) {
    const int i = s.Create(Primitive::Cube, name);
    auto& d = s.objects[size_t(i)].data;
    d.position = position; d.scale = scale; d.rotation = rotation; d.selected = 0;
    return i;
}
void Setup(Scene& s) { s.objects.clear(); s.names.clear(); s.components.clear(); s.active = -1; s.camera = {}; s.camera.distance = 9; s.camera.yaw = .5f; s.camera.pitch = .4f; }
glm::vec2 Pixel(const Scene& s, glm::vec3 p) { glm::vec2 pixel(0); CHECK(ProjectPoint(s.camera, Size, p, pixel)); return pixel; }
/** Half the height of a cube, whatever its mesh is. */
float Half(const Scene& s, int i) { float h = 0; for (const auto& v : s.objects[size_t(i)].vertices) h = std::max(h, v.pos.y); return h * s.objects[size_t(i)].data.scale.y; }

void Handles() {
    Scene s;
    Setup(s);
    const int a = Cube(s, "A", {0, 0, 0}, glm::vec3(1), {0, 30, 0});
    s.Select(a, false);
    for (const auto space : {ESpace::World, ESpace::Local, ESpace::View}) for (const bool ortho : {false, true}) {
        s.space = space;
        s.camera.ortho = ortho;
        s.gizmo = Transform::Move;
        const auto axes = s.TransformAxes();
        const float unit = UnitsPerPixel(s.camera, Size, glm::vec3(0));
        for (int axis = 0; axis < 3; ++axis) {
            const auto grab = axes[axis] * unit * 70.f;
            if (glm::length(Pixel(s, grab) - Pixel(s, glm::vec3(0))) < 20) continue;    // points at the camera
            CHECK(s.GizmoHandle(Pixel(s, grab), Size) == axis);
            // The handle follows the mouse, and only along its axis.
            CHECK(s.BeginGizmo(axis, Pixel(s, grab)));
            CHECK(s.Drag(Pixel(s, grab + axes[axis] * 1.5f), Size.x, Size.y));
            CHECK(Near(s.objects[0].data.position, axes[axis] * 1.5f));
            s.Finish(true);
            CHECK(Near(s.objects[0].data.position, {0, 0, 0}, 1e-6f));
            // Its square moves everywhere except along the axis.
            const auto u = axes[(axis + 1) % 3], v = axes[(axis + 2) % 3], corner = (u + v) * unit * 31.f;
            const int hit = s.GizmoHandle(Pixel(s, corner), Size);
            if (hit != axis + 3) continue;
            s.BeginGizmo(hit, Pixel(s, corner));
            s.Drag(Pixel(s, corner + u * 1.2f - v * .7f), Size.x, Size.y);
            CHECK(Near(s.objects[0].data.position, u * 1.2f - v * .7f));
            s.Finish(true);
        }
        CHECK(s.GizmoHandle(Pixel(s, glm::vec3(0)), Size) == 6);
        CHECK(s.GizmoHandle({5, 5}, Size) == -1);
        // The rings turn as far as the mouse goes around them.
        s.gizmo = Transform::Rotate;
        const auto toCamera = glm::normalize(s.camera.Position());
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(glm::dot(axes[axis], toCamera)) < .35f) continue;
            auto way = std::abs(glm::dot(axes[axis], toCamera)) > .98f ? axes[(axis + 1) % 3] : glm::normalize(glm::cross(axes[axis], glm::cross(toCamera, axes[axis])));
            const auto from = Pixel(s, way * unit * 82.f);     // the part of the ring that is nearest to the camera
            const int hit = s.GizmoHandle(from, Size);
            CHECK(hit >= 0 && hit < 3);     // rings cross each other, so it may be another one
            CHECK(s.BeginGizmo(axis, from));
            const auto q = glm::angleAxis(.6f, axes[axis]);
            s.Drag(Pixel(s, q * way * unit * 82.f), Size.x, Size.y);
            auto turned = glm::quat(glm::radians(s.objects[0].data.rotation)) * glm::conjugate(glm::quat(glm::radians(glm::vec3(0, 30, 0))));
            if (turned.w < 0) turned = -turned;
            CHECK(glm::dot(glm::axis(turned), axes[axis]) > .99f && std::abs(glm::angle(turned) - .6f) < .02f);
            s.Finish(true);
        }
        std::vector<OverlayShape> shapes;
        for (const auto kind : {Transform::Move, Transform::Rotate, Transform::Scale}) { s.gizmo = kind; shapes.clear(); s.GizmoShapes(Size, 0, shapes); CHECK(shapes.size() > 20); }
        s.gizmo = Transform::None;
        shapes.clear();
        s.GizmoShapes(Size, 0, shapes);
        CHECK(shapes.empty() && s.GizmoHandle(Pixel(s, glm::vec3(0)), Size) == -1);
    }
}
/** Handles that cannot be seen from the front are neither drawn nor taken. */
void EdgeOn() {
    Scene s;
    Setup(s);
    s.Select(Cube(s, "A", {0, 0, 0}), false);
    s.gizmo = Transform::Move;
    std::vector<OverlayShape> shapes;
    const auto count = [&](const glm::vec3& color) { int n = 0; for (const auto& o : shapes) { const glm::vec3 c(float(o.colorA & 255) / 255, float(o.colorA >> 8 & 255) / 255, float(o.colorA >> 16 & 255) / 255); n += glm::length(c - color) < .02f; } return n; };
    const glm::vec3 blue{.27f, .52f, .96f}, green{.45f, .8f, .24f};
    s.GizmoShapes(Size, -1, shapes);
    const int whole = count(blue);
    // From the front the blue arrow points at the camera, and of the squares only the blue one is left.
    for (const bool ortho : {false, true}) for (const auto space : {ESpace::World, ESpace::View}) {
        s.camera.ortho = ortho;
        s.space = space;
        s.camera.yaw = s.camera.pitch = space == ESpace::World ? 0.f : .6f;
        shapes.clear();
        s.GizmoShapes(Size, -1, shapes);
        CHECK(count(blue) > 0 && count(blue) < whole / 2 && count(green) > 10);
        const float unit = UnitsPerPixel(s.camera, Size, glm::vec3(0));
        const auto axes = s.TransformAxes();
        CHECK(s.GizmoHandle(Pixel(s, axes[0] * unit * 31.f), Size) == 0 && s.GizmoHandle(Pixel(s, axes[1] * unit * 31.f), Size) == 1);
        CHECK(s.GizmoHandle(Pixel(s, (axes[0] + axes[1]) * unit * 31.f), Size) == 5);
    }
}
void Pivots() {
    Scene s;
    Setup(s);
    const int a = Cube(s, "A", {-1, 0, 0}), b = Cube(s, "B", {1, 0, 0});
    s.Select(a, false);
    s.Select(b, true);
    s.gizmo = Transform::Rotate;
    const auto turn = [&](EPivot pivot) {
        s.pivotMode = pivot;
        s.Begin(Transform::Rotate, {500, 350});
        s.Constrain(1);
        for (const char key : {'9', '0'}) s.typed.Key(key);
        s.Drag({600, 350}, Size.x, Size.y);
        const std::pair<glm::vec3, glm::vec3> places{s.objects[size_t(a)].data.position, s.objects[size_t(b)].data.position};
        CHECK_NEAR(std::abs(s.objects[size_t(a)].data.rotation.y), 90, .1);
        s.Finish(true);
        return places;
    };
    auto p = turn(EPivot::Middle);
    CHECK(Near(p.first, {0, 0, 1}) && Near(p.second, {0, 0, -1}));
    p = turn(EPivot::Active);
    CHECK(Near(p.second, {1, 0, 0}) && Near(p.first, {1, 0, 2}));
    p = turn(EPivot::Each);
    CHECK(Near(p.first, {-1, 0, 0}) && Near(p.second, {1, 0, 0}));
    s.pivotPoint = {-1, 0, 5};
    p = turn(EPivot::Point);
    CHECK(Near(p.first, {-6, 0, 5}));
    // Growing in the directions of an object that is turned.
    s.pivotMode = EPivot::Middle;
    s.space = ESpace::Local;
    s.objects[size_t(b)].data.rotation = s.objects[size_t(a)].data.rotation = {0, 45, 0};
    s.Begin(Transform::Scale, {500, 350});
    s.Constrain(0);
    s.typed.Key('3');
    s.Drag({600, 350}, Size.x, Size.y);
    // The offset (1, 0, 0) has the same share along X and Z of the object. Only the first part grows.
    CHECK(Near(s.objects[size_t(b)].data.position, {2, 0, -1}) && Near(s.objects[size_t(b)].data.scale, {3, 1, 1}));
    s.Finish(true);
    // Space of the parent.
    s.space = ESpace::Parent;
    CHECK(s.SetParent(b, a));
    s.Select(b, false);
    CHECK(Near(s.TransformAxes()[0], {std::sqrt(.5f), 0, -std::sqrt(.5f)}));
}
void Snapping() {
    Scene s;
    Setup(s);
    const int floor = Cube(s, "Floor", {0, -1, 0}, {8, .4f, 8}), wall = Cube(s, "Wall", {-3, 1, 0}, {1, 4, 4}), box = Cube(s, "Box", {1, 2, 2}, glm::vec3(.6f));
    s.Select(box, false);
    s.gizmo = Transform::Move;
    s.snap = true;
    s.snapTo = ESnapTo::Surface;
    const float top = -1 + Half(s, floor), low = Half(s, box);
    // A place on the ground that nothing covers.
    const glm::vec3 aim{2, top, 1};
    glm::vec3 point, normal;
    int object = -1;
    CHECK(s.SurfaceAt(Pixel(s, aim), Size, true, point, normal, &object) && object == floor && Near(point, aim) && Near(normal, {0, 1, 0}));
    CHECK(s.BeginGizmo(6, Pixel(s, {1, 2, 2})));
    s.Drag(Pixel(s, aim), Size.x, Size.y);
    CHECK(Near(s.objects[size_t(box)].data.position, {2, top + low, 1}));
    s.Finish(false);
    // On a wall it turns with its upper side away from it.
    s.snapAlign = true;
    float side = 0;
    for (const auto& v : s.objects[size_t(wall)].vertices) side = std::max(side, v.pos.x);
    const glm::vec3 onWall{-3 + side, 1.2f, .3f};
    CHECK(s.BeginGizmo(6, Pixel(s, s.objects[size_t(box)].data.position)));
    s.Drag(Pixel(s, onWall), Size.x, Size.y);
    CHECK(Near(s.objects[size_t(box)].data.position, onWall + glm::vec3(low, 0, 0)));
    CHECK(Near(glm::quat(glm::radians(s.objects[size_t(box)].data.rotation)) * glm::vec3(0, 1, 0), {1, 0, 0}));
    s.Finish(true);
    // Corners join exactly.
    s.snapTo = ESnapTo::Corner;
    const auto world = [&](int i, glm::vec3 sign) { const auto& o = s.objects[size_t(i)]; float h = 0; for (const auto& v : o.vertices) h = std::max(h, v.pos.y); return o.data.position + sign * h * o.data.scale; };
    const auto mine = world(box, {1, 1, 1}), theirs = world(floor, {1, 1, 1});
    CHECK(s.BeginGizmo(6, Pixel(s, mine)));
    s.Drag(Pixel(s, theirs) + glm::vec2(5, -4), Size.x, Size.y);
    CHECK(Near(world(box, {1, 1, 1}), theirs, 1e-3f));
    s.Finish(true);
    // Only along an axis.
    CHECK(s.BeginGizmo(1, Pixel(s, mine)));
    s.Drag(Pixel(s, theirs), Size.x, Size.y);
    CHECK(Near(world(box, {1, 1, 1}), {mine.x, theirs.y, mine.z}, 1e-3f));
    s.Finish(true);
}
void Steps() {
    Scene s;
    Setup(s);
    s.Checkpoint();
    const int a = Cube(s, "Tower", {0, 0, 0});
    s.Select(a, false);
    s.Checkpoint();
    s.Translate({1, 0, 0});
    s.Checkpoint();
    s.names[size_t(a)] = "Castle";
    s.Checkpoint();
    s.Remove(a);
    int now = 0;
    auto steps = s.History(now);
    for (const auto& line : steps) std::cout << "  " << line << "\n";
    CHECK(steps.size() == 5 && now == 4 && steps[1] == "Added Tower" && steps[2] == "Moved Tower" && steps[3] == "Renamed Castle" && steps[4] == "Deleted Castle");
    s.GoToStep(2);
    CHECK(s.objects.size() == 1 && s.names[0] == "Tower" && Near(s.objects[0].data.position, {1, 0, 0}));
    const auto same = s.History(now);
    CHECK(now == 2 && same == steps);
    s.GoToStep(0);
    CHECK(s.objects.empty());
    s.GoToStep(4);
    CHECK(s.objects.empty());
    s.GoToStep(3);
    CHECK(s.names[0] == "Castle");
}
}
int main() {
    Handles();
    EdgeOn();
    Pivots();
    Snapping();
    Steps();
    return Finish("Tools of the scene");
}
