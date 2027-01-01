// Everything in the physics of a scene that is not simply one body per object: ragdolls, cloth, breaking, and the debugger.
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include "Physichs/Shapes.hpp"
#include "SceneEditor/Bodies.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <deque>

namespace BPP::SceneEditor {
/** Bodies that belong to an object but are not its own, for example the bones of a ragdoll. */
struct Scene::FExtraBody {
    Physics::Body body;
    glm::vec3 position{0}, rotation{0}, half{0};
    float radius = .05f;
    uint32_t id = 0, owner = 0;             ///< owner is the uid of the object.
    int bone = -1;
    FBoneTransform toBone;                  ///< From the body to the bone.
    FBoneTransform Place() const { return {position, glm::quat(glm::radians(rotation)), glm::vec3(1)}; }
};
struct Scene::FSoftRun { uint32_t uid = 0; Physics::SoftBody body; std::vector<uint32_t> number; std::vector<glm::vec3> world; glm::vec3 position{0}, rotation{0}, scale{1}; std::vector<std::pair<uint32_t, glm::vec3>> pins; bool wasEditing = false; };
struct Scene::FBodyData {
    std::deque<FExtraBody> extras;          ///< Pointers to them stay valid.
    std::vector<FSoftRun> soft;
    std::vector<uint32_t> joints;           ///< Of the ragdolls.
    uint32_t next = 0x80000001u;
    struct FPiece { uint32_t uid; float left; };
    std::vector<FPiece> pieces;
    std::vector<uint32_t> broken;           ///< Objects that broke since the last call of TakeBroken.
};

void Scene::ShiftSoftBodies(glm::vec3 shift) {
    auto& all = Bodies();
    for (auto& extra : all.extras) extra.position -= shift;
    for (auto& soft : all.soft) { for (auto& p : soft.body.points) p -= shift; for (auto& p : soft.world) p -= shift; soft.position -= shift; }
}

// ---- Settings --------------------------------------------------------------------
FJson SoftToJson(const FSoftSettings& s) {
    auto json = FJson::Object();
    if (s.kind == ESoftKind::None) return json;
    json.Set("Kind", int(s.kind)); json.Set("Pins", int(s.pins));
    for (const auto& [name, v] : {std::pair<const char*, float>{"Mass", s.mass}, {"Stretch", s.stretch}, {"Bend", s.bend}, {"Damping", s.damping}, {"Thickness", s.thickness}, {"Friction", s.friction}, {"Drag", s.drag}, {"Pressure", s.pressure}, {"Form", s.form}, {"Tear", s.tear}}) json.Set(name, double(v));
    json.Set("Iterations", s.iterations);
    auto wind = FJson::Array();
    for (int i = 0; i < 3; ++i) wind.Add(double(s.wind[i]));
    json.Set("Wind", std::move(wind));
    return json;
}
void SoftFromJson(const FJson& json, FSoftSettings& s) {
    s = {};
    const auto read = [&](const char* name, float& v, float low, float high) { if (const double n = json[name].AsNumber(double(v)); std::isfinite(n)) v = std::clamp(float(n), low, high); };
    s.kind = ESoftKind(std::clamp(int(json["Kind"].AsNumber()), 0, 2));
    s.pins = ESoftPins(std::clamp(int(json["Pins"].AsNumber()), 0, 5));
    read("Mass", s.mass, .001f, 10000); read("Stretch", s.stretch, 0, 1); read("Bend", s.bend, 0, 10); read("Damping", s.damping, 0, 20); read("Thickness", s.thickness, .001f, 1); read("Friction", s.friction, 0, 2); read("Drag", s.drag, 0, 10); read("Pressure", s.pressure, 0, 10); read("Form", s.form, 0, 1); read("Tear", s.tear, 0, 100);
    s.iterations = std::clamp(int(json["Iterations"].AsNumber(6)), 1, 32);
    for (int i = 0; i < 3; ++i) if (const double n = json["Wind"][size_t(i)].AsNumber(); std::isfinite(n)) s.wind[i] = std::clamp(float(n), -200.f, 200.f);
}
FJson BreakToJson(const FBreakSettings& b) { auto json = FJson::Object(); if (!b.enabled) return json; json.Set("Pieces", b.pieces); json.Set("Strength", double(b.strength)); json.Set("Life", double(b.life)); json.Set("Seed", double(b.seed)); return json; }
void BreakFromJson(const FJson& json, FBreakSettings& b) {
    b = {};
    if (!json.IsObject() || !json.Size()) return;
    b.enabled = true;
    b.pieces = std::clamp(int(json["Pieces"].AsNumber(12)), 2, 64);
    b.strength = float(std::clamp(json["Strength"].AsNumber(20), 0., 1e6));
    b.life = float(std::clamp(json["Life"].AsNumber(8), 0., 3600.));
    b.seed = uint32_t(std::clamp(json["Seed"].AsNumber(1), 0., 4e9));
}
Scene::FBodyData& Scene::Bodies() { if (!bodyData) bodyData = std::make_shared<FBodyData>(); return *bodyData; }
void Scene::ClearBodies() { bodyData.reset(); }

// ---- Forms -------------------------------------------------------------------------
const std::shared_ptr<const Physics::ShapeData>& Scene::SolidOf(unsigned i, EBodyShape shape) const {
    auto& c = const_cast<Component&>(components[i]);
    const auto& o = objects[i];
    const auto scale = glm::abs(o.data.scale);
    FSolid key{shape, scale, c.ShapeCenter(), c.ShapeHalf(), o.vertices.size(), o.indices.size(), nullptr, false};
    // Triangles and hulls do not depend on small changes of the place, only on the form.
    if (c.solid && c.solid->SameAs(key)) return c.solid->data;
    key.data = MakeSolid(shape, o.vertices, o.indices, key.center, key.half, scale);
    key.failed = !key.data;
    c.solid = std::make_shared<FSolid>(std::move(key));
    return c.solid->data;
}
bool Scene::ApplyPhysicsMaterial(int i, const std::string& name) {
    if (i < 0 || size_t(i) >= components.size()) return false;
    auto& c = components[size_t(i)];
    if (name.empty()) { c.physicsMaterial.clear(); return true; }
    FPhysicsMaterial m;
    if (!LoadPhysicsMaterial(name, m)) return false;
    c.physicsMaterial = name;
    c.body.friction = m.Friction;
    c.body.staticFriction = m.StaticFriction;
    c.body.bounce = m.Bounce;
    if (m.Density > 0) c.body.mass = std::max(.001f, m.Density * VolumeOf(i));
    Wake(i);
    return true;
}
bool Scene::ApplyCollisionProfile(int i, const std::string& name) {
    if (i < 0 || size_t(i) >= components.size()) return false;
    auto& c = components[size_t(i)];
    if (name.empty()) { c.profile.clear(); return true; }
    const auto* p = FCollisionProfiles::Get().Find(name);
    if (!p) return false;
    c.profile = name;
    c.body.layer = p->Layer;
    c.body.mask = p->Mask;
    if (p->Trigger) c.body.trigger = true;
    Wake(i);
    return true;
}
float Scene::VolumeOf(int i) const {
    const auto c = Collider(unsigned(i));
    if (c.data && c.data->hull) return c.data->hull->volume;
    if (c.shape == Physics::Shape::Sphere) return 4.18879f * c.radius * c.radius * c.radius;
    if (c.shape == Physics::Shape::Capsule) return 3.14159f * c.radius * c.radius * (2 * c.half.y + 1.3333f * c.radius);
    return 8 * c.half.x * c.half.y * c.half.z;
}

// ---- Bodies for a step ---------------------------------------------------------------
void Scene::AddExtras(std::vector<Physics::Collider>& colliders, std::vector<unsigned>& ids) const {
    if (!bodyData) return;
    for (auto& e : bodyData->extras) {
        const int owner = IndexOf(e.owner);
        if (owner < 0) continue;
        Physics::Collider c;
        c.body = &e.body; c.position = &e.position; c.rotation = &e.rotation; c.half = e.half; c.radius = e.radius; c.shape = Physics::Shape::Capsule; c.id = e.id;
        colliders.push_back(c);
        ids.push_back(unsigned(owner));
    }
}

// ---- Ragdoll -------------------------------------------------------------------------
bool Scene::StartRagdoll(int i, float mass) {
    const int owner = AnimatedBy(i);
    auto* player = PlayerOf(i);
    if (owner < 0 || !player || !player->Skeleton() || IsRagdoll(i)) return false;
    EnsureIds();
    auto& all = Bodies();
    const auto& skeleton = *player->Skeleton();
    const auto& data = objects[size_t(owner)].data;
    const FBoneTransform world{data.position, glm::quat(glm::radians(data.rotation)), data.scale};
    const auto& pose = player->Object();
    const float height = std::max(skeleton.Height() * std::abs(data.scale.y), .05f);
    FPose rest;
    skeleton.ToObject(skeleton.RestPose(), rest);
    const uint32_t uid = components[size_t(owner)].uid;
    std::vector<int> bodyOf(skeleton.Num(), -1);
    std::vector<float> volumes;
    const size_t first = all.extras.size();
    float volume = 0;
    for (size_t b = 0; b < skeleton.Num(); ++b) {
        const auto role = FRetarget::RoleOf(skeleton.Bones[b].Name);
        const auto has = [&](const char* text) { return role.size() >= std::string(text).size() && role.compare(role.size() - std::string(text).size(), std::string::npos, text) == 0; };
        // The longest child shows the direction of the bone.
        int child = -1;
        float length = 0;
        for (size_t k = b + 1; k < skeleton.Num(); ++k) if (skeleton.Bones[k].Parent == int(b)) if (const float l = glm::length(world.Apply(pose[k].Position) - world.Apply(pose[b].Position)); l > length) { length = l; child = int(k); }
        const bool known = role == "hips" || role.rfind("spine", 0) == 0 || role == "head" || has("arm") || has("leg") || has("foot") || has("hand");
        const bool finger = !known && length < height * .06f;
        if ((!known && length < height * .05f) || finger || role == "neck" || has("shoulder") || (int(b) == skeleton.Root() && role != "hips" && child >= 0 && skeleton.Hips() != int(b))) continue;
        FExtraBody e;
        const auto from = world.Apply(pose[b].Position);
        auto to = child >= 0 ? world.Apply(pose[size_t(child)].Position) : from + (world.Rotation * pose[b].Rotation) * (glm::conjugate(rest[b].Rotation) * glm::vec3(0, height * .06f, 0));
        float radius = height * .035f;
        if (role == "hips" || role.rfind("spine", 0) == 0) radius = height * .075f;
        else if (role == "head") { radius = height * .06f; to = from + (world.Rotation * pose[b].Rotation) * (glm::conjugate(rest[b].Rotation) * glm::vec3(0, height * .09f, 0)); }
        else if (has("upleg")) radius = height * .05f;
        else if (has("leg")) radius = height * .035f;
        else if (has("arm")) radius = height * .028f;
        else if (has("hand") || has("foot")) radius = height * .025f;
        const auto way = to - from;
        const float l = std::max(glm::length(way), height * .03f);
        e.radius = std::min(radius, l * .6f + .01f);
        e.half = {e.radius, std::max(l * .5f - e.radius, .002f), e.radius};
        const auto up = glm::length(way) > 1e-5f ? glm::normalize(way) : glm::vec3(0, 1, 0);
        const auto axis = glm::cross(glm::vec3(0, 1, 0), up);
        const float turn = std::acos(std::clamp(up.y, -1.f, 1.f));
        const auto rotation = glm::length(axis) > 1e-5f ? glm::angleAxis(turn, glm::normalize(axis)) : up.y < 0 ? glm::angleAxis(3.1415926f, glm::vec3(1, 0, 0)) : glm::quat(1, 0, 0, 0);
        e.position = (from + to) * .5f;
        e.rotation = glm::degrees(glm::eulerAngles(rotation));
        e.owner = uid;
        e.id = all.next++;
        e.bone = int(b);
        auto place = world * pose[b];
        place.Scale = glm::vec3(1);
        e.toBone = e.Place().Inverse() * place;
        e.body.motion = Physics::Motion::Dynamic;
        // Neighbours overlap at the joints, so the parts of one character do not collide with each other.
        e.body.owner = uid;
        e.body.layer = components[size_t(owner)].body.layer;
        e.body.mask = components[size_t(owner)].body.mask;
        e.body.friction = .7f; e.body.bounce = .05f; e.body.angularDamping = .8f; e.body.linearDamping = .05f;
        e.body.velocity = components[size_t(owner)].body.velocity;
        volumes.push_back(e.radius * e.radius * (e.half.y * 2 + e.radius * 1.33f));
        volume += volumes.back();
        bodyOf[b] = int(all.extras.size());
        all.extras.push_back(std::move(e));
    }
    if (all.extras.size() < first + 2) { all.extras.resize(first); return false; }
    for (size_t k = first; k < all.extras.size(); ++k) all.extras[k].body.mass = std::max(mass * volumes[k - first] / std::max(volume, 1e-9f), .05f);
    // ---- Joints ----
    for (size_t b = 0; b < skeleton.Num(); ++b) {
        if (bodyOf[b] < 0) continue;
        int parent = skeleton.Bones[b].Parent;
        while (parent >= 0 && bodyOf[size_t(parent)] < 0) parent = skeleton.Bones[size_t(parent)].Parent;
        if (parent < 0) continue;
        auto &x = all.extras[size_t(bodyOf[b])], &y = all.extras[size_t(bodyOf[size_t(parent)])];
        const auto anchor = world.Apply(pose[b].Position);
        const auto qx = glm::quat(glm::radians(x.rotation)), qy = glm::quat(glm::radians(y.rotation));
        const auto role = FRetarget::RoleOf(skeleton.Bones[b].Name);
        const auto ends = [&](const char* text) { const std::string t = text; return role.size() >= t.size() && role.compare(role.size() - t.size(), t.size(), t) == 0; };
        Physics::Joint j;
        j.a = x.id; j.b = y.id;
        j.anchorA = glm::conjugate(qx) * (anchor - x.position);
        j.anchorB = glm::conjugate(qy) * (anchor - y.position);
        // The limits are measured from the rest pose, not from the moment of the fall.
        const auto restTurn = [&](const FExtraBody& e) { return rest[size_t(e.bone)].Rotation * glm::conjugate(e.toBone.Rotation); };
        const auto rx = restTurn(x), ry = restTurn(y), reference = glm::conjugate(ry) * rx;
        j.reference = {reference.x, reference.y, reference.z, reference.w};
        const bool knee = ends("leg") && !ends("upleg"), elbow = ends("forearm");
        if (knee || elbow) {
            // Hinges bend to one side: knees back, elbows forwards.
            const glm::vec3 axis = knee ? glm::vec3(1, 0, 0) : glm::vec3(0, role.rfind("left", 0) == 0 ? -1.f : 1.f, 0);
            j.type = Physics::JointType::Hinge;
            j.axisA = glm::conjugate(rx) * axis;
            j.axisB = glm::conjugate(ry) * axis;
            j.limited = true;
            j.minAngle = -.05f;
            j.maxAngle = 2.3f;
        } else {
            j.type = Physics::JointType::Cone;
            j.axisA = {0, 1, 0};
            j.axisB = glm::conjugate(ry) * (rx * glm::vec3(0, 1, 0));
            j.maxAngle = role == "head" ? .6f : role.rfind("spine", 0) == 0 ? .35f : ends("upleg") ? .9f : ends("arm") ? 1.3f : .6f;
            j.twist = role.rfind("spine", 0) == 0 ? .3f : .6f;
        }
        all.joints.push_back(this->world.AddJoint(j));
    }
    components[size_t(owner)].ragdoll = true;
    // Its own body would hold the bones up.
    components[size_t(owner)].bodyBefore = components[size_t(owner)].body.motion;
    if (components[size_t(owner)].body.motion == Physics::Motion::Dynamic || components[size_t(owner)].body.motion == Physics::Motion::Kinematic) components[size_t(owner)].body.motion = Physics::Motion::Disabled;
    synced.clear();
    return true;
}
bool Scene::IsRagdoll(int i) const { const int owner = AnimatedBy(i); return owner >= 0 && components[size_t(owner)].ragdoll; }
bool Scene::StopRagdoll(int i) {
    const int owner = AnimatedBy(i);
    if (owner < 0 || !bodyData || !components[size_t(owner)].ragdoll) return false;
    auto& c = components[size_t(owner)];
    // The character stands up where its hips lie now.
    if (auto* player = PlayerOf(i)) if (const int hips = player->Skeleton()->Hips(); hips >= 0 && size_t(hips) < player->Object().size()) {
        auto& data = objects[size_t(owner)].data;
        const auto place = FBoneTransform{data.position, glm::quat(glm::radians(data.rotation)), data.scale}.Apply(player->Object()[size_t(hips)].Position);
        data.position.x = place.x;
        data.position.z = place.z;
        dataDirty = true;
    }
    auto& all = *bodyData;
    std::vector<uint32_t> gone;
    for (const auto& e : all.extras) if (e.owner == c.uid) gone.push_back(e.id);
    const auto ours = [&](uint32_t id) { return std::find(gone.begin(), gone.end(), id) != gone.end(); };
    for (auto it = all.joints.begin(); it != all.joints.end();) { const auto* j = world.FindJoint(*it); if (!j || ours(j->a) || ours(j->b)) { world.RemoveJoint(*it); it = all.joints.erase(it); } else ++it; }
    std::deque<FExtraBody> left;
    for (auto& e : all.extras) if (e.owner != c.uid) left.push_back(std::move(e));
    all.extras.swap(left);
    c.ragdoll = false;
    c.body.motion = c.bodyBefore;
    synced.clear();
    return true;
}
void Scene::PushRagdoll(int i, glm::vec3 point, glm::vec3 impulse) {
    const int owner = AnimatedBy(i);
    if (owner < 0 || !bodyData) return;
    FExtraBody* best = nullptr;
    for (auto& e : bodyData->extras) if (e.owner == components[size_t(owner)].uid && (!best || glm::length(e.position - point) < glm::length(best->position - point))) best = &e;
    if (!best) return;
    best->body.velocity += impulse / std::max(best->body.mass, .01f);
    best->body.sleeping = false;
}
/** The bones follow their bodies. Those without one keep their place at the bone above. */
void Scene::PoseRagdoll(int owner, FPose& object, const FPose& local) const {
    if (!bodyData) return;
    const auto* player = const_cast<Scene*>(this)->PlayerOf(owner);
    const auto& data = objects[size_t(owner)].data;
    const auto back = FBoneTransform{data.position, glm::quat(glm::radians(data.rotation)), data.scale}.Inverse();
    const auto& bones = player->Skeleton()->Bones;
    std::vector<const FExtraBody*> of(bones.size(), nullptr);
    for (const auto& e : bodyData->extras) if (e.owner == components[size_t(owner)].uid && e.bone >= 0 && size_t(e.bone) < of.size()) of[size_t(e.bone)] = &e;
    for (size_t b = 0; b < bones.size() && b < object.size(); ++b) {
        const auto scale = object[b].Scale;
        if (of[b]) { const auto place = of[b]->Place() * of[b]->toBone; object[b] = {back.Apply(place.Position), glm::normalize(back.Rotation * place.Rotation), scale}; }
        else if (bones[b].Parent >= 0) object[b] = object[size_t(bones[b].Parent)] * local[b];
    }
}

// ---- Cloth and soft bodies -------------------------------------------------------------
void Scene::StepSoft(float dt) {
    const bool any = std::any_of(components.begin(), components.end(), [](const auto& c) { return c.soft.kind != ESoftKind::None; });
    if (!any && (!bodyData || bodyData->soft.empty())) return;
    BPP_PROFILE_SCOPE("Cloth");
    auto& all = Bodies();
    all.soft.erase(std::remove_if(all.soft.begin(), all.soft.end(), [&](const auto& s) { const int i = IndexOf(s.uid); return i < 0 || components[size_t(i)].soft.kind == ESoftKind::None; }), all.soft.end());
    for (size_t i = 0; i < components.size(); ++i) {
        auto& c = components[i];
        if (c.soft.kind == ESoftKind::None || c.hidden || objects[i].vertices.empty() || objects[i].vertices.size() > 20000 || std::any_of(all.soft.begin(), all.soft.end(), [&](const auto& s) { return s.uid == c.uid; })) continue;
        auto& o = objects[i];
        FSoftRun run;
        run.uid = c.uid;
        const auto turn = glm::quat(glm::radians(o.data.rotation));
        std::vector<glm::vec3> points;
        for (const auto& v : o.vertices) points.push_back(o.data.position + turn * (v.pos * o.data.scale));
        run.body = Physics::SoftBody::Make(points, o.indices, c.soft.mass, run.number);
        run.position = o.data.position; run.rotation = o.data.rotation; run.scale = o.data.scale;
        // ---- What holds it ----
        glm::vec3 low, high;
        run.body.Bounds(low, high);
        const auto size = glm::max(high - low, glm::vec3(1e-4f));
        for (uint32_t p = 0; p < run.body.points.size(); ++p) {
            const auto t = (run.body.points[p] - low) / size;
            const bool wide = size.x >= size.z;
            const float along = wide ? t.x : t.z;
            const bool top = t.y > .985f || size.y < .02f * std::max(size.x, size.z);
            bool held = false;
            if (c.soft.pins == ESoftPins::Top) held = size.y < .02f * std::max(size.x, size.z) ? (wide ? t.z : t.x) < .015f : top;
            else if (c.soft.pins == ESoftPins::Corners) held = size.y < .02f * std::max(size.x, size.z) ? (t.x < .02f || t.x > .98f) && (t.z < .02f || t.z > .98f) : top && (along < .02f || along > .98f);
            else if (c.soft.pins == ESoftPins::Side) held = along < .015f;
            else if (c.soft.pins == ESoftPins::Border) held = t.x < .015f || t.x > .985f || (size.y > .02f * size.x ? t.y < .015f || t.y > .985f : t.z < .015f || t.z > .985f);
            else if (c.soft.pins == ESoftPins::Bottom) held = t.y < .015f;
            if (held) { run.body.Pin(p); run.pins.emplace_back(p, glm::conjugate(turn) * (run.body.points[p] - o.data.position)); }
        }
        o.editing = true;                   // Changed every frame, so there are no levels of detail.
        o.skin = nullptr;
        geometryDirty = true;
        all.soft.push_back(std::move(run));
    }
    SyncQueries();
    for (auto& run : all.soft) {
        const int i = IndexOf(run.uid);
        auto& c = components[size_t(i)];
        auto& o = objects[size_t(i)];
        const auto& s = c.soft;
        auto& b = run.body;
        b.stretch = s.stretch; b.bend = s.bend; b.damping = s.damping; b.thickness = s.thickness; b.friction = s.friction; b.drag = s.drag; b.iterations = s.iterations; b.tearLength = s.tear;
        b.pressure = s.kind == ESoftKind::Soft ? s.pressure : 0;
        b.shape = s.kind == ESoftKind::Soft ? s.form : 0;
        b.wind = s.wind;
        // The object carries the points that are held, for example a flag on a ship.
        if (o.data.position != run.position || o.data.rotation != run.rotation) {
            const auto turn = glm::quat(glm::radians(o.data.rotation));
            for (const auto& [p, place] : run.pins) b.points[p] = o.data.position + turn * place;
            run.position = o.data.position; run.rotation = o.data.rotation;
            b.sleeping = false;
        }
        if (b.sleeping && b.wind == glm::vec3(0)) {
            // Something that comes close wakes it.
            glm::vec3 low, high;
            b.Bounds(low, high);
            uint32_t close[32];
            const size_t n = world.OverlapBox(low - .1f, high + .1f, close, 32);
            for (size_t k = 0; k < n; ++k) if (close[k] < components.size() && int(close[k]) != i) { const auto& other = components[close[k]].body; if ((other.motion == Physics::Motion::Dynamic && !other.sleeping) || (other.motion == Physics::Motion::Kinematic && other.velocity != glm::vec3(0))) b.sleeping = false; }
            if (b.sleeping) continue;
        }
        b.Step(&world, colliders.data(), colliders.size(), gravity, dt, i, c.body.motion == Physics::Motion::Disabled ? uint16_t(0xFFFF) : c.body.mask);
        // ---- Back into the mesh ----
        const auto inverse = glm::conjugate(glm::quat(glm::radians(o.data.rotation)));
        const auto scale = 1.f / glm::max(glm::abs(o.data.scale), glm::vec3(1e-4f));
        std::vector<glm::vec3> normals(b.points.size(), glm::vec3(0));
        for (size_t t = 0; t + 2 < b.triangles.size(); t += 3) { const auto n = glm::cross(b.points[b.triangles[t + 1]] - b.points[b.triangles[t]], b.points[b.triangles[t + 2]] - b.points[b.triangles[t]]); for (size_t k = 0; k < 3; ++k) normals[b.triangles[t + k]] += n; }
        float radius = .001f;
        for (size_t v = 0; v < o.vertices.size(); ++v) {
            const auto p = run.number[v];
            o.vertices[v].pos = inverse * (b.points[p] - o.data.position) * scale;
            radius = std::max(radius, glm::length(o.vertices[v].pos));
            const float l = glm::length(normals[p]);
            if (l < 1e-12f) continue;
            // Two sides of a thick cloth keep their own direction.
            auto n = inverse * (normals[p] / l) / scale;
            n = glm::normalize(n);
            const auto q = glm::uvec3(glm::clamp(n * .5f + .5f, 0.f, 1.f) * 1023.f + .5f);
            o.vertices[v].Normal = q.x | q.y << 10 | q.z << 20;
        }
        if (b.triangles.size() != o.indices.size() && b.NumTorn()) {
            // Torn faces disappear.
            std::vector<uint32_t> left;
            std::vector<std::array<uint32_t, 3>> kept;
            for (size_t t = 0; t + 2 < b.triangles.size(); t += 3) kept.push_back({b.triangles[t], b.triangles[t + 1], b.triangles[t + 2]});
            std::sort(kept.begin(), kept.end());
            for (size_t t = 0; t + 2 < o.indices.size(); t += 3) if (std::binary_search(kept.begin(), kept.end(), std::array<uint32_t, 3>{run.number[o.indices[t]], run.number[o.indices[t + 1]], run.number[o.indices[t + 2]]})) left.insert(left.end(), {o.indices[t], o.indices[t + 1], o.indices[t + 2]});
            if (left.size() != o.indices.size()) { o.indices.swap(left); geometryDirty = true; }
        }
        o.data.radius = o.data.radius < 0 ? -radius : radius;
        if (std::find(softMeshes.begin(), softMeshes.end(), i) == softMeshes.end()) softMeshes.push_back(i);
        dataDirty = true;
    }
}
Physics::SoftBody* Scene::SoftOf(int i) { if (bodyData && i >= 0 && size_t(i) < components.size()) for (auto& s : bodyData->soft) if (s.uid == components[size_t(i)].uid) return &s.body; return nullptr; }

void Scene::StepVehicle(int i, Physics::Vehicle& vehicle, float seconds) {
    if (i < 0 || size_t(i) >= components.size()) return;
    SyncQueries();
    vehicle.Step(world, colliders.data(), colliders.size(), size_t(i), seconds, components[size_t(i)].body.mask);
    // The colliders point at the bodies, but the place of one with a moved middle is a copy.
    dataDirty = true;
}

// ---- Breaking ----------------------------------------------------------------------------
std::vector<int> Scene::Break(int i, glm::vec3 point, glm::vec3 impulse) {
    std::vector<int> made;
    if (i < 0 || size_t(i) >= objects.size() || !IsMesh(components[size_t(i)].kind) || objects[size_t(i)].indices.empty()) return made;
    EnsureIds();
    const auto settings = components[size_t(i)].breaking;
    const auto data = objects[size_t(i)].data;
    const auto turn = glm::quat(glm::radians(data.rotation));
    const auto local = glm::conjugate(turn) * (point - data.position) / glm::max(glm::abs(data.scale), glm::vec3(1e-4f));
    const auto pieces = FractureMesh(objects[size_t(i)].vertices, objects[size_t(i)].indices, std::min(settings.pieces, int(MaxObjects) - int(objects.size())), settings.seed ^ components[size_t(i)].uid, &local);
    if (pieces.size() < 2) return made;
    const auto body = components[size_t(i)].body;
    const float whole = std::max(VolumeOf(i), 1e-6f), mass = body.motion == Physics::Motion::Dynamic ? body.mass : whole * 600;
    const auto material = objects[size_t(i)].material;
    const auto texture = data.texturePair;
    const auto look = components[size_t(i)].material;
    const auto name = names[size_t(i)];
    const auto uid = components[size_t(i)].uid;
    auto& all = Bodies();
    for (const auto& piece : pieces) {
        const int n = Create(Primitive::Model, name + " piece", texture);
        if (n < 0) break;
        auto& o = objects[size_t(n)];
        auto& c = components[size_t(n)];
        o.vertices = piece.vertices;
        o.indices = piece.indices;
        o.material = material;
        c.material = look;
        glm::vec3 low(1e30f), high(-1e30f);
        float radius = .001f;
        for (const auto& v : o.vertices) { low = glm::min(low, v.pos); high = glm::max(high, v.pos); radius = std::max(radius, glm::length(v.pos)); }
        c.center = (low + high) * .5f;
        c.half = glm::max((high - low) * .5f, glm::vec3(.002f));
        o.data.radius = radius;
        o.data.scale = data.scale;
        o.data.rotation = data.rotation;
        o.data.position = data.position + turn * (piece.center * data.scale);
        c.body = body;
        c.body.motion = Physics::Motion::Dynamic;
        c.body.sleeping = false;
        c.body.mask = uint16_t(body.mask);
        c.shape = EBodyShape::Convex;
        c.body.mass = std::max(mass * VolumeOf(n) / whole, .02f);
        const auto away = o.data.position - point;
        const float distance = std::max(glm::length(away), .15f);
        c.body.velocity = body.velocity + (impulse / std::max(mass, .1f) + away / distance * glm::length(impulse) / std::max(mass, .1f) * .6f) * std::min(1.f, .5f / distance);
        const float fastest = glm::length(c.body.velocity);
        if (fastest > 40) c.body.velocity *= 40 / fastest;
        c.body.angularVelocity = glm::cross(away, impulse) / std::max(mass, .1f) * .5f;
        if (settings.life > 0) all.pieces.push_back({c.uid, settings.life * (.7f + .6f * float(made.size() % 7) / 6)});
        made.push_back(n);
    }
    all.broken.push_back(uid);
    // The object stays for its scripts, but nobody sees or touches it.
    SetHidden(i, true);
    components[size_t(i)].body.motion = Physics::Motion::Disabled;
    components[size_t(i)].breaking.enabled = false;
    geometryDirty = dataDirty = true;
    return made;
}
std::vector<uint32_t> Scene::TakeBroken() { return bodyData ? std::exchange(bodyData->broken, {}) : std::vector<uint32_t>(); }
void Scene::StepBreaking(float dt) {
    if (std::any_of(components.begin(), components.end(), [](const auto& c) { return c.breaking.enabled; })) {
        struct FHit { uint32_t uid; glm::vec3 point, impulse; };
        std::vector<FHit> hits;
        for (const auto& c : contacts) {
            if (c.trigger) continue;
            for (const auto& [i, side] : {std::pair<int, float>{c.a, 1}, {c.b, -1}}) if (const auto& b = components[size_t(i)].breaking; b.enabled && c.impulse > b.strength && std::none_of(hits.begin(), hits.end(), [&](const auto& h) { return h.uid == components[size_t(i)].uid; })) hits.push_back({components[size_t(i)].uid, c.point, c.normal * (c.impulse * side)});
        }
        for (const auto& h : hits) if (const int i = IndexOf(h.uid); i >= 0) Break(i, h.point, h.impulse);
        if (!hits.empty()) contacts.clear();
    }
    if (!bodyData || bodyData->pieces.empty()) return;
    std::vector<uint32_t> gone;
    for (auto& p : bodyData->pieces) if ((p.left -= dt) <= 0) gone.push_back(p.uid); else if (p.left < .6f) if (const int i = IndexOf(p.uid); i >= 0) { objects[size_t(i)].data.scale *= std::max(0.f, 1 - dt * 5); dataDirty = true; if (components[size_t(i)].body.motion == Physics::Motion::Dynamic) components[size_t(i)].body.motion = Physics::Motion::Disabled; }
    auto& pieces = bodyData->pieces;
    pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const auto& p) { return p.left <= 0; }), pieces.end());
    for (const auto uid : gone) if (const int i = IndexOf(uid); i >= 0) Remove(i);
}

// ---- Debugger -----------------------------------------------------------------------------
void Scene::PhysicsShapes(uint32_t flags, std::vector<OverlayShape>& out) {
    if (!flags) return;
    EnsureIds();
    if (flags & ShowNavigation) NavigationShapes(out);
    if (flags & ShowCells && !playing) for (const auto& c : partition.Cells) for (int axis = 0; axis < 3; ++axis) for (int k = 0; k < 4; ++k) {
        glm::vec3 a = c.low;
        if (k & 1) a[(axis + 1) % 3] = c.high[(axis + 1) % 3];
        if (k & 2) a[(axis + 2) % 3] = c.high[(axis + 2) % 3];
        auto b = a;
        b[axis] = c.high[axis];
        out.push_back({a, 0xFFB0B0B0, b, 0xFFB0B0B0, a, 1.8f});
    }
    if (!(flags & 127)) return;
    const auto line = [&](glm::vec3 a, glm::vec3 b, uint32_t color, float size = 1.6f) { OverlayShape s{}; s.a = a; s.b = b; s.colorA = s.colorB = color; s.size = size; out.push_back(s); };
    const auto arrow = [&](glm::vec3 a, glm::vec3 d, uint32_t color) {
        const float l = glm::length(d);
        if (l < 1e-3f) return;
        const auto b = a + d;
        line(a, b, color, 2);
        const auto side = glm::normalize(glm::cross(d, std::abs(d.y) > .9f * l ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
        for (const float s : {1.f, -1.f}) line(b, b - d / l * std::min(.12f, l * .3f) + side * (s * std::min(.06f, l * .15f)), color, 2);
    };
    constexpr uint32_t Green = 0xFF7AE07A, Blue = 0xFFF0A050, Gray = 0xFF909090, Yellow = 0xFF40D8F8, Purple = 0xFFE080D0, Red = 0xFF5050F0, White = 0xFFFFFFFF, Orange = 0xFF3090F8;
    const auto wire = [&](const Physics::Collider& c, uint32_t color) {
        const auto p = *c.position;
        const auto R = c.rotation ? glm::mat3_cast(glm::quat(glm::radians(*c.rotation))) : glm::mat3(1);
        const auto at = [&](glm::vec3 v) { return p + R * v; };
        const auto circle = [&](glm::vec3 center, glm::vec3 x, glm::vec3 y, int from = 0, int to = 24) { for (int i = from; i < to; ++i) { const float a = float(i) / 24 * 6.2831853f, b = float(i + 1) / 24 * 6.2831853f; line(at(center + x * std::cos(a) + y * std::sin(a)), at(center + x * std::cos(b) + y * std::sin(b)), color); } };
        std::function<void(const Physics::ShapeData*, glm::vec3, glm::mat3)> data = [&](const Physics::ShapeData* d, glm::vec3 offset, glm::mat3 turn) {
            const auto in = [&](glm::vec3 v) { return at(offset + turn * v); };
            if (d->hull) { for (const auto& f : d->hull->faces) for (size_t k = 0; k < f.corners.size(); ++k) if (const auto a = f.corners[k], b = f.corners[(k + 1) % f.corners.size()]; a < b) line(in(d->hull->points[a]), in(d->hull->points[b]), color); }
            else if (d->mesh) { const size_t step = std::max<size_t>(1, d->mesh->Num() / 6000); for (size_t t = 0; t < d->mesh->Num(); t += step) { glm::vec3 v[3]; d->mesh->Triangle(uint32_t(t), v); for (int k = 0; k < 3; ++k) line(in(v[k]), in(v[(k + 1) % 3]), color, 1); } }
            else if (d->field) { const auto& f = *d->field; const uint32_t step = std::max(1u, std::max(f.columns, f.rows) / 64); for (uint32_t z = 0; z < f.rows; z += step) for (uint32_t x = 0; x < f.columns; x += step) { if (x + step < f.columns) line(in(f.Corner(x, z)), in(f.Corner(x + step, z)), color, 1); if (z + step < f.rows) line(in(f.Corner(x, z)), in(f.Corner(x, z + step)), color, 1); } }
            else if (d->compound) for (const auto& part : d->compound->parts) if (part.data) data(part.data.get(), offset + turn * part.position, turn * glm::mat3_cast(part.rotation));
        };
        if (c.data) data(c.data.get(), glm::vec3(0), glm::mat3(1));
        else if (c.shape == Physics::Shape::Sphere) { const float r = c.radius; circle({}, {r, 0, 0}, {0, r, 0}); circle({}, {r, 0, 0}, {0, 0, r}); circle({}, {0, r, 0}, {0, 0, r}); }
        else if (c.shape == Physics::Shape::Capsule) {
            const float r = c.radius, h = c.half.y;
            for (const float s : {1.f, -1.f}) { circle({0, h * s, 0}, {r, 0, 0}, {0, 0, r}); circle({0, h * s, 0}, {r, 0, 0}, {0, r * s, 0}, 0, 12); circle({0, h * s, 0}, {0, 0, r}, {0, r * s, 0}, 0, 12); }
            for (const auto& v : {glm::vec3(r, 0, 0), glm::vec3(-r, 0, 0), glm::vec3(0, 0, r), glm::vec3(0, 0, -r)}) line(at(v - glm::vec3(0, h, 0)), at(v + glm::vec3(0, h, 0)), color);
        } else for (int i = 0; i < 8; ++i) for (int k = 0; k < 3; ++k) if (!(i >> k & 1)) { const auto corner = [&](int n) { return at(c.half * glm::vec3(n & 1 ? 1 : -1, n & 2 ? 1 : -1, n & 4 ? 1 : -1)); }; line(corner(i), corner(i | 1 << k), color); }
    };
    std::vector<Physics::Collider> bodies;
    centers.resize(components.size());
    for (unsigned i = 0; i < components.size(); ++i) if (components[i].body.motion != Physics::Motion::Disabled && !components[i].hidden) bodies.push_back(Collider(i));
    std::vector<unsigned> unused;
    AddExtras(bodies, unused);
    for (const auto& c : bodies) {
        const auto& b = *c.body;
        const auto p = *c.position;
        const auto q = c.rotation ? glm::quat(glm::radians(*c.rotation)) : glm::quat(1, 0, 0, 0);
        const bool dynamic = b.motion == Physics::Motion::Dynamic;
        if (flags & ShowColliders) wire(c, b.trigger ? Purple : b.motion == Physics::Motion::Static ? Gray : b.motion == Physics::Motion::Kinematic ? Blue : b.sleeping && flags & ShowSleeping ? 0xFF606030 : Green);
        if (flags & ShowMass && dynamic) {
            const auto m = p + q * (b.centerOfMass + (c.data && c.shape > Physics::Shape::Capsule ? c.data->center : glm::vec3(0)));
            const float s = .08f + .1f * glm::length(c.half);
            line(m - q * glm::vec3(s, 0, 0), m + q * glm::vec3(s, 0, 0), Red, 2.4f); line(m - q * glm::vec3(0, s, 0), m + q * glm::vec3(0, s, 0), Green, 2.4f); line(m - q * glm::vec3(0, 0, s), m + q * glm::vec3(0, 0, s), Orange, 2.4f);
        }
        if (flags & ShowVelocity && b.motion != Physics::Motion::Static) { arrow(p, b.velocity * .2f, Yellow); if (glm::length(b.angularVelocity) > .05f) arrow(p, b.angularVelocity * .1f, Purple); }
    }
    if (flags & ShowContacts) for (const auto& c : contacts) { arrow(c.point, c.normal * (.12f + std::min(c.impulse * .02f, .8f)), c.trigger ? Purple : Orange); const float s = .02f; for (int k = 0; k < 3; ++k) { glm::vec3 d(0); d[k] = s; line(c.point - d, c.point + d, White, 2); } }
    if (flags & ShowJoints) for (size_t n = 0; n < world.JointCount(); ++n) {
        const auto& j = *world.JointAt(n);
        const Physics::Collider *a = nullptr, *b = nullptr;
        for (const auto& c : bodies) { if (c.id == j.a) a = &c; if (c.id == j.b) b = &c; }
        if (!a || (j.b != UINT32_MAX && !b)) continue;
        const auto place = [](const Physics::Collider* c, glm::vec3 v) { return c ? *c->position + glm::quat(glm::radians(*c->rotation)) * v : v; };
        const auto x = place(a, j.anchorA), y = place(b, j.anchorB);
        line(*a->position, x, Blue); if (b) line(*b->position, y, Blue);
        line(x, y, Red, 2.5f);
        if (j.type != Physics::JointType::Ball && j.type != Physics::JointType::Distance && j.type != Physics::JointType::Fixed) { const auto axis = (b ? glm::quat(glm::radians(*b->rotation)) : glm::quat(1, 0, 0, 0)) * j.axisB; line(y - axis * .15f, y + axis * .15f, Yellow, 2.5f); }
    }
    if (flags & ShowBones) for (size_t i = 0; i < components.size(); ++i) if (!components[i].animation.skeleton.empty()) for (const auto& [a, b] : BoneLines(int(i))) line(a, b, Yellow, 2.2f);
}
}
