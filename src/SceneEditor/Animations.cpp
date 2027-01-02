// Characters of a scene: their players, the poses of all their parts, and things that hang on bones.
#include "SceneEditor/SceneEditor.hpp"
#include "Core/Core.h"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Engine.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace BPP::SceneEditor {
/** One mesh of a character. */
struct Scene::FAnimatedPart {
    int object = -1;
    std::shared_ptr<const FSkinData> skin;
    std::vector<int> bones;                     ///< Bone for every joint, or -1.
    FSkinPose pose;
    bool changed = true;
};
struct Scene::FAnimated {
    uint32_t uid = 0;
    int object = -1;
    FAnimationSettings settings;
    std::unique_ptr<FAnimationPlayer> player;
    uint64_t revision = 0;
    std::vector<FAnimatedPart> parts;
    std::map<std::string, float> morphs;        ///< Set by a game.
    float waiting = 0;                          ///< Seconds that were not calculated yet.
    int every = 1, depth = -1;
    bool update = false, fresh = true;
};
struct Scene::FAnimationList { std::vector<std::unique_ptr<FAnimated>> list; uint32_t frame = 0; FAnimated* Find(uint32_t uid) { for (auto& a : list) if (a->uid == uid) return a.get(); return nullptr; } };

FJson AnimationToJson(const FAnimationSettings& a) {
    const FAnimationSettings usual;
    auto json = FJson::Object();
    if (!a.skeleton.empty()) json.Set("Skeleton", a.skeleton);
    if (!a.graph.empty()) json.Set("Graph", a.graph);
    if (!a.clip.empty()) json.Set("Clip", a.clip);
    if (a.speed != usual.speed) json.Set("Speed", double(a.speed));
    for (const auto& [name, value, standard] : {std::tuple<const char*, bool, bool>{"Loop", a.loop, usual.loop}, {"Playing", a.playing, usual.playing}, {"RootMotion", a.rootMotion, usual.rootMotion}, {"Everywhere", a.everywhere, usual.everywhere}}) if (value != standard) json.Set(name, value);
    if (!a.morphs.empty()) { auto morphs = FJson::Object(); for (const auto& m : a.morphs) morphs.Set(m.first, double(m.second)); json.Set("Morphs", std::move(morphs)); }
    return json;
}
void AnimationFromJson(const FJson& json, FAnimationSettings& a) {
    a = {};
    a.skeleton = json["Skeleton"].AsString();
    a.graph = json["Graph"].AsString();
    a.clip = json["Clip"].AsString();
    a.speed = float(std::clamp(json["Speed"].AsNumber(1), -100., 100.));
    if (!std::isfinite(a.speed)) a.speed = 1;
    a.loop = json["Loop"].AsBool(true);
    a.playing = json["Playing"].AsBool(true);
    a.rootMotion = json["RootMotion"].AsBool(true);
    a.everywhere = json["Everywhere"].AsBool();
    for (const auto& [name, value] : json["Morphs"].Items()) if (const double v = value.AsNumber(); std::isfinite(v)) a.morphs.emplace_back(name, float(std::clamp(v, -10., 10.)));
}

void Scene::RefreshSkin(int i) {
    const auto& c = components[size_t(i)];
    auto& o = objects[size_t(i)];
    o.skin = nullptr;
    // Changed shapes have other vertices, so the bones do not fit any more.
    if (c.asset.empty() || c.mesh || !c.modifiers.empty()) return;
    if (const auto mesh = FAssets::Get().Mesh(c.asset); mesh && mesh->Skin && mesh->Vertices.size() == o.vertices.size()) o.skin = mesh->Skin;
}
int Scene::AnimatedBy(int i) const {
    for (int guard = 0; i >= 0 && guard < 64; i = ParentOf(i), ++guard) if (!components[size_t(i)].animation.skeleton.empty()) return i;
    return -1;
}
FAnimationPlayer* Scene::PlayerOf(int i) {
    const int owner = AnimatedBy(i);
    auto* a = owner < 0 || !animated ? nullptr : animated->Find(components[size_t(owner)].uid);
    return a ? a->player.get() : nullptr;
}

void Scene::UpdateAnimations(float seconds, const FAnimationView& view) {
    posesMoved = false;
    animationStats = {};
    const bool any = std::any_of(components.begin(), components.end(), [](const auto& c) { return !c.animation.skeleton.empty(); }) || std::any_of(objects.begin(), objects.end(), [](const auto& o) { return o.skin != nullptr; });
    if (!any) { animated.reset(); return; }
    BPP_PROFILE_SCOPE("Animation");
    EnsureIds();
    if (!animated) animated = std::make_shared<FAnimationList>();
    auto& all = *animated;
    auto& assets = FAnimationAssets::Get();
    const auto revision = assets.Revision();
    ++all.frame;
    // ---- Which characters exist, and what belongs to them ----
    std::vector<std::unique_ptr<FAnimated>> next;
    std::vector<FAnimated*> of(objects.size(), nullptr);
    const auto take = [&](int i) {
        const auto uid = components[size_t(i)].uid;
        std::unique_ptr<FAnimated> a;
        for (auto& old : all.list) if (old && old->uid == uid) a = std::move(old);
        if (!a) { a = std::make_unique<FAnimated>(); a->uid = uid; a->revision = 0; }
        a->object = i;
        next.push_back(std::move(a));
        return next.back().get();
    };
    for (size_t i = 0; i < objects.size(); ++i) if (!components[i].animation.skeleton.empty()) of[i] = take(int(i));
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& skin = objects[i].skin;
        if (!skin || (!skin->Vertices.empty() && skin->Vertices.size() != objects[i].vertices.size())) continue;
        const int owner = AnimatedBy(int(i));
        // Morph targets work without bones as well.
        auto* a = owner >= 0 ? of[size_t(owner)] : of[i] = take(int(i));
        auto part = std::find_if(a->parts.begin(), a->parts.end(), [&](const auto& p) { return p.object == int(i) && p.skin == skin; });
        if (part == a->parts.end()) { FAnimatedPart p; p.object = int(i); p.skin = skin; a->parts.push_back(std::move(p)); a->fresh = true; }
    }
    all.list = std::move(next);
    std::vector<FAnimated*> work;
    for (auto& a : all.list) {
        const auto& settings = components[size_t(a->object)].animation;
        a->parts.erase(std::remove_if(a->parts.begin(), a->parts.end(), [&](const auto& p) { return size_t(p.object) >= objects.size() || objects[size_t(p.object)].skin != p.skin || (AnimatedBy(p.object) != a->object && p.object != a->object); }), a->parts.end());
        const bool changed = !a->player || a->revision != revision || a->settings.skeleton != settings.skeleton || a->settings.graph != settings.graph;
        if (changed || a->settings != settings) {
            if (changed) {
                if (!a->player) a->player = std::make_unique<FAnimationPlayer>();
                const auto skeleton = settings.skeleton.empty() ? std::make_shared<const FSkeleton>() : assets.Skeleton(settings.skeleton);
                a->player->Setup(skeleton, settings.graph.empty() ? nullptr : assets.Graph(settings.graph), [](const std::string& name) { return FAnimationAssets::Get().Clip(name); }, [](const std::string& name) { return FAnimationAssets::Get().Skeleton(name); });
                for (auto& p : a->parts) p.bones.clear();
            }
            if (settings.graph.empty() && !settings.clip.empty() && (changed || a->settings.clip != settings.clip || a->settings.loop != settings.loop || a->settings.speed != settings.speed)) {
                const float time = a->settings.clip == settings.clip ? a->player->Time() : 0;
                assets.Clip(settings.clip);
                a->player->Play(settings.clip, settings.loop, settings.speed, changed || a->settings.clip == settings.clip ? 0 : .2f);
                a->player->Seek(time);
            } else if (settings.clip.empty() || !settings.graph.empty()) if (!a->settings.clip.empty() && a->settings.graph.empty()) a->player->Play("");
            a->settings = settings;
            a->revision = revision;
            a->fresh = true;
        }
        const auto skeleton = a->player->Skeleton();
        for (auto& p : a->parts) if (p.bones.size() != p.skin->Joints.size()) { p.bones.clear(); for (const auto& j : p.skin->Joints) p.bones.push_back(skeleton ? skeleton->Find(j.Bone) : -1); a->fresh = true; }
        ++animationStats.characters;
        // ---- How often: distant characters move with fewer pictures per second and fewer bones ----
        const auto& data = objects[size_t(a->object)].data;
        a->every = 1;
        a->depth = -1;
        if (view.known && !settings.everywhere) {
            const float size = std::max(std::abs(data.radius) * std::max({std::abs(data.scale.x), std::abs(data.scale.y), std::abs(data.scale.z)}), .01f), distance = glm::length(data.position - view.camera) / size;
            const auto p = view.projection * glm::vec4(data.position, 1);
            const float reach = 1.5f * size * std::max(std::abs(view.projection[0][0]), std::abs(view.projection[1][1])) + size;
            const bool outside = p.w < -2 * size || std::abs(p.x) > p.w + reach * 2 || std::abs(p.y) > p.w + reach * 2;
            a->every = outside ? 4 : distance > 90 ? 4 : distance > 45 ? 2 : 1;
            if (distance > 120) a->depth = 7;
        }
        a->waiting += settings.playing && (playing || previewAnimations) ? seconds : 0;
        if (components[size_t(a->object)].ragdoll) { a->every = 1; a->fresh |= playing; }
        a->update = a->fresh || (a->waiting > 0 && (all.frame + a->uid) % uint32_t(a->every) == 0);
        if (a->update) work.push_back(a.get());
    }
    // ---- The work itself, on all threads ----
    // Rays only read, but the first one after a change prepares the tree.
    if (!work.empty()) SyncQueries();
    auto run = [&](unsigned k) {
        auto& a = *work[k];
        auto& player = *a.player;
        const auto& data = objects[size_t(a.object)].data;
        FAnimationContext context;
        context.Object = {data.position, glm::quat(glm::radians(data.rotation)), data.scale};
        context.Depth = a.depth;
        context.Ground = [&](glm::vec3 from, glm::vec3 to, glm::vec3& hit, glm::vec3& normal) {
            RayHit found;
            const auto way = to - from;
            const float length = glm::length(way);
            if (length < 1e-5f || !Raycast(from, way / length, length, found, a.object)) return false;
            hit = found.point;
            normal = found.normal;
            return true;
        };
        player.Update(std::exchange(a.waiting, 0.f), context);
        if (components[size_t(a.object)].ragdoll) { auto pose = player.Object(); PoseRagdoll(a.object, pose, player.Local()); player.SetObject(pose); }
        const auto& bones = player.Object();
        for (auto& p : a.parts) {
            const auto& skin = *p.skin;
            p.pose.Matrices.resize(skin.Joints.size());
            glm::vec3 low(1e30f), high(-1e30f);
            for (size_t j = 0; j < skin.Joints.size(); ++j) {
                if (p.bones[j] < 0 || size_t(p.bones[j]) >= bones.size()) { p.pose.Matrices[j] = {}; continue; }
                const auto& bone = bones[size_t(p.bones[j])];
                p.pose.Matrices[j] = FSkinMatrix(bone.Matrix() * skin.Joints[j].ToBone);
                if (j < skin.Reach.size() && skin.Reach[j] > 0) { const auto reach = glm::vec3(skin.Reach[j] * std::max({std::abs(bone.Scale.x), std::abs(bone.Scale.y), std::abs(bone.Scale.z)})); low = glm::min(low, bone.Position - reach); high = glm::max(high, bone.Position + reach); }
            }
            if (low.x > high.x) { const auto& c = components[size_t(p.object)]; low = c.ShapeCenter() - c.ShapeHalf(); high = c.ShapeCenter() + c.ShapeHalf(); }
            p.pose.Morphs.assign(skin.Morphs.size(), 0);
            for (size_t m = 0; m < skin.Morphs.size(); ++m) {
                float& v = p.pose.Morphs[m];
                const auto& name = skin.Morphs[m].Name;
                for (const auto& f : a.settings.morphs) if (f.first == name) v += f.second;
                if (p.object != a.object) for (const auto& f : components[size_t(p.object)].animation.morphs) if (f.first == name) v += f.second;
                if (const auto own = a.morphs.find(name); own != a.morphs.end()) v += own->second;
                for (const auto& c : player.Curves()) if (c.first.size() == name.size() + 6 && c.first.compare(0, 6, "Morph.") == 0 && c.first.compare(6, name.size(), name) == 0) v += c.second;
                if (v == 0) continue;
                float reach = 0;
                for (const auto& d : skin.Morphs[m].Position) reach = std::max(reach, glm::dot(d, d));
                low -= std::sqrt(reach) * std::abs(v);
                high += std::sqrt(reach) * std::abs(v);
            }
            p.pose.Low = low;
            p.pose.High = high;
            p.changed = true;
        }
        a.fresh = false;
    };
    // One thread is faster for few characters.
    if (work.size() < 4) for (unsigned k = 0; k < work.size(); ++k) run(k); else NwxFor(unsigned(work.size()), run);
    for (auto* a : work) {
        ++animationStats.updated;
        animationStats.bones += uint32_t(a->player->Object().size());
        posesMoved |= !a->parts.empty();
        // The sphere that is used for culling and for lamps.
        for (const auto& p : a->parts) {
            auto& radius = objects[size_t(p.object)].data.radius;
            const float now = glm::length(glm::max(glm::abs(p.pose.Low), glm::abs(p.pose.High)));
            if (std::isfinite(now) && std::abs(now - std::abs(radius)) > .05f * now) { radius = radius < 0 ? -now : now; dataDirty = true; }
        }
        // Without a movement component the object goes with its root.
        if (playing && a->settings.rootMotion && !components[size_t(a->object)].ragdoll && components[size_t(a->object)].body.motion == Physics::Motion::Disabled) if (const auto& root = a->player->RootMotion(); root.Position != glm::vec3(0) || std::abs(root.Rotation.w) < .999999f) {
            auto& data = objects[size_t(a->object)].data;
            const auto turn = glm::quat(glm::radians(data.rotation));
            data.position += turn * (root.Position * data.scale);
            data.rotation = glm::degrees(glm::eulerAngles(glm::normalize(turn * root.Rotation)));
            dataDirty = true;
        }
    }
    // ---- Things in hands ----
    for (size_t i = 0; i < components.size(); ++i) {
        auto& c = components[i];
        if (c.bone.empty()) continue;
        FBoneTransform place;
        if (c.parent == 0 || !BonePlace(ParentOf(int(i)), c.bone, place)) continue;
        const auto now = place * c.bonePlace;
        auto& data = objects[i].data;
        const auto rotation = glm::degrees(glm::eulerAngles(now.Rotation));
        if (glm::length(now.Position - data.position) < 1e-5f && glm::length(rotation - data.rotation) < 1e-3f && glm::length(now.Scale - data.scale) < 1e-5f) continue;
        data.position = now.Position;
        data.rotation = rotation;
        data.scale = glm::max(now.Scale, glm::vec3(.001f));
        dataDirty = true;
    }
}
void Scene::SendPoses(BppEngine& engine, bool everything) {
    if (!animated) return;
    for (auto& a : animated->list) for (auto& p : a->parts) if (everything || p.changed) { if (!p.pose.Matrices.empty() || !p.pose.Morphs.empty()) engine.setPose(uint32_t(p.object), p.pose); p.changed = false; }
}
bool Scene::BonePlace(int i, const std::string& bone, FBoneTransform& place) {
    const int owner = AnimatedBy(i);
    auto* player = PlayerOf(i);
    const int b = player && player->Skeleton() ? player->Skeleton()->Find(bone) : -1;
    if (b < 0 || size_t(b) >= player->Object().size()) return false;
    const auto& data = objects[size_t(owner)].data;
    place = FBoneTransform{data.position, glm::quat(glm::radians(data.rotation)), data.scale} * player->Object()[size_t(b)];
    return true;
}
bool Scene::AttachToBone(int i, int character, const std::string& bone) {
    if (i < 0 || size_t(i) >= objects.size()) return false;
    auto& c = components[size_t(i)];
    if (bone.empty()) { c.bone.clear(); return true; }
    FBoneTransform place;
    if (i == character || !BonePlace(character, bone, place) || !SetParent(i, character)) return false;
    const auto& data = objects[size_t(i)].data;
    components[size_t(i)].bone = bone;
    components[size_t(i)].bonePlace = place.Inverse() * FBoneTransform{data.position, glm::quat(glm::radians(data.rotation)), data.scale};
    return true;
}
void Scene::SetMorph(int i, const std::string& name, float value) {
    const int owner = AnimatedBy(i);
    auto* a = animated && i >= 0 ? animated->Find(components[size_t(owner < 0 ? i : owner)].uid) : nullptr;
    if (!a) return;
    auto& v = a->morphs[name];
    a->fresh |= v != value;
    v = value;
}
float Scene::GetMorph(int i, const std::string& name) const {
    const int owner = AnimatedBy(i);
    auto* a = animated && i >= 0 ? animated->Find(components[size_t(owner < 0 ? i : owner)].uid) : nullptr;
    if (!a) return 0;
    const auto v = a->morphs.find(name);
    return v == a->morphs.end() ? 0 : v->second;
}
std::vector<std::string> Scene::MorphsOf(int i) const {
    std::vector<std::string> names;
    if (i < 0 || size_t(i) >= objects.size()) return names;
    for (const int k : TreeOf(i)) if (const auto& skin = objects[size_t(k)].skin) for (const auto& m : skin->Morphs) if (std::find(names.begin(), names.end(), m.Name) == names.end()) names.push_back(m.Name);
    return names;
}
std::vector<std::pair<glm::vec3, glm::vec3>> Scene::BoneLines(int i) {
    std::vector<std::pair<glm::vec3, glm::vec3>> lines;
    const int owner = AnimatedBy(i);
    auto* player = PlayerOf(i);
    if (!player || !player->Skeleton()) return lines;
    const auto& data = objects[size_t(owner)].data;
    const FBoneTransform world{data.position, glm::quat(glm::radians(data.rotation)), data.scale};
    const auto& bones = player->Skeleton()->Bones;
    for (size_t b = 0; b < bones.size() && b < player->Object().size(); ++b) if (bones[b].Parent >= 0) lines.emplace_back(world.Apply(player->Object()[size_t(bones[b].Parent)].Position), world.Apply(player->Object()[b].Position));
    return lines;
}
}
