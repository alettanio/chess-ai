#include "Animation/Skeleton.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace {
constexpr float Tiny = 1e-6f;
/** Shortest turn between two directions. */
glm::quat Between(glm::vec3 a, glm::vec3 b) {
    const float la = glm::length(a), lb = glm::length(b);
    if (la < Tiny || lb < Tiny) return {1, 0, 0, 0};
    a /= la; b /= lb;
    const float d = glm::dot(a, b);
    if (d < -.99999f) { auto axis = glm::cross(a, std::abs(a.x) < .8f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)); return glm::angleAxis(3.14159265f, glm::normalize(axis)); }
    const auto c = glm::cross(a, b);
    return glm::normalize(glm::quat(1 + d, c.x, c.y, c.z));
}
glm::quat Nlerp(glm::quat a, glm::quat b, float t) { if (glm::dot(a, b) < 0) b = -b; return glm::normalize(a * (1 - t) + b * t); }
glm::vec3 SafeInverse(glm::vec3 v) { for (int i = 0; i < 3; ++i) v[i] = std::abs(v[i]) > 1e-8f ? 1 / v[i] : 0; return v; }
}

FBoneTransform FBoneTransform::Inverse() const {
    FBoneTransform r;
    r.Rotation = glm::conjugate(Rotation);
    r.Scale = SafeInverse(Scale);
    r.Position = r.Scale * (r.Rotation * -Position);
    return r;
}
FBoneTransform FBoneTransform::FromMatrix(const glm::mat4& m) {
    FBoneTransform t;
    t.Position = glm::vec3(m[3]);
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) { t.Scale[i] = glm::length(r[i]); if (t.Scale[i] > 1e-12f) r[i] /= t.Scale[i]; else r[i] = glm::vec3(i == 0, i == 1, i == 2); }
    if (glm::determinant(r) < 0) { t.Scale.x = -t.Scale.x; r[0] = -r[0]; }
    t.Rotation = glm::normalize(glm::quat_cast(r));
    return t;
}
FBoneTransform Mix(const FBoneTransform& a, const FBoneTransform& b, float t) { return {glm::mix(a.Position, b.Position, t), Nlerp(a.Rotation, b.Rotation, t), glm::mix(a.Scale, b.Scale, t)}; }

// ---- Skeleton --------------------------------------------------------------
int FSkeleton::Find(const std::string& name) const { for (size_t i = 0; i < Bones.size(); ++i) if (Bones[i].Name == name) return int(i); return -1; }
int FSkeleton::Add(const std::string& name, int parent, const FBoneTransform& rest) {
    if (parent >= int(Bones.size()) || parent < -1 || name.empty() || Find(name) >= 0) return -1;
    Bones.push_back({name, parent, rest});
    return int(Bones.size()) - 1;
}
FPose FSkeleton::RestPose() const { FPose p; p.reserve(Bones.size()); for (const auto& b : Bones) p.push_back(b.Rest); return p; }
bool FSkeleton::IsBelow(int bone, int ancestor) const { for (; bone >= 0; bone = Bones[size_t(bone)].Parent) if (bone == ancestor) return true; return false; }
int FSkeleton::Depth(int bone) const { int d = 0; for (; bone >= 0; bone = Bones[size_t(bone)].Parent) ++d; return d; }
std::vector<float> FSkeleton::Mask(const std::string& name, int falloff) const {
    std::vector<float> mask(Bones.size(), 0);
    const int first = Find(name);
    if (first < 0) return mask;
    const int depth = Depth(first);
    for (size_t i = 0; i < Bones.size(); ++i) if (IsBelow(int(i), first)) mask[i] = std::min(1.f, float(Depth(int(i)) - depth + 1) / float(std::max(falloff, 0) + 1));
    return mask;
}
int FSkeleton::Hips() const {
    std::vector<int> children(Bones.size(), 0);
    for (const auto& b : Bones) if (b.Parent >= 0) ++children[size_t(b.Parent)];
    for (size_t i = 0; i < Bones.size(); ++i) if (FRetarget::RoleOf(Bones[i].Name) == "hips") return int(i);
    for (size_t i = 0; i < Bones.size(); ++i) if (children[i] > 1) return int(i);
    return Root();
}
void FSkeleton::ToObject(const FPose& local, FPose& object) const {
    object.resize(Bones.size());
    for (size_t i = 0; i < Bones.size() && i < local.size(); ++i) object[i] = Bones[i].Parent < 0 ? local[i] : object[size_t(Bones[i].Parent)] * local[i];
}
void FSkeleton::ToLocal(const FPose& object, FPose& local) const {
    local.resize(Bones.size());
    for (size_t i = Bones.size(); i--;) local[i] = Bones[i].Parent < 0 ? object[i] : object[size_t(Bones[i].Parent)].Inverse() * object[i];
}
float FSkeleton::Height() const {
    FPose object;
    ToObject(RestPose(), object);
    float low = 1e30f, high = -1e30f;
    for (const auto& b : object) { low = std::min(low, b.Position.y); high = std::max(high, b.Position.y); }
    return object.empty() ? 0 : high - low;
}
FJson FSkeleton::ToJson() const {
    auto list = FJson::Array();
    for (const auto& b : Bones) {
        auto bone = FJson::Object(), numbers = FJson::Array();
        bone.Set("Name", b.Name);
        bone.Set("Parent", b.Parent);
        for (const float v : {b.Rest.Position.x, b.Rest.Position.y, b.Rest.Position.z, b.Rest.Rotation.w, b.Rest.Rotation.x, b.Rest.Rotation.y, b.Rest.Rotation.z, b.Rest.Scale.x, b.Rest.Scale.y, b.Rest.Scale.z}) numbers.Add(double(v));
        bone.Set("Rest", std::move(numbers));
        list.Add(std::move(bone));
    }
    auto json = FJson::Object();
    json.Set("Bones", std::move(list));
    return json;
}
bool FSkeleton::FromJson(const FJson& json, FSkeleton& s) {
    s.Bones.clear();
    if (!json["Bones"].IsArray() || json["Bones"].Size() > 1024) return false;
    for (const auto& entry : json["Bones"].Items()) {
        const auto& b = entry.second;
        float v[10];
        for (size_t i = 0; i < 10; ++i) { v[i] = float(b["Rest"][i].AsNumber(i == 3 || i > 6 ? 1 : 0)); if (!std::isfinite(v[i])) return false; }
        const glm::quat q(v[3], v[4], v[5], v[6]);
        if (s.Add(b["Name"].AsString(), int(b["Parent"].AsNumber(-1)), {{v[0], v[1], v[2]}, glm::length(q) > Tiny ? glm::normalize(q) : glm::quat(1, 0, 0, 0), {v[7], v[8], v[9]}}) < 0) return false;
    }
    return !s.Bones.empty();
}

// ---- Poses -----------------------------------------------------------------
void BlendPose(FPose& pose, const FPose& other, float amount, const std::vector<float>* mask) {
    for (size_t i = 0; i < pose.size() && i < other.size(); ++i) if (const float t = std::clamp(amount * (mask && i < mask->size() ? (*mask)[i] : 1), 0.f, 1.f); t > 0) pose[i] = t >= 1 ? other[i] : Mix(pose[i], other[i], t);
}
FPose MakeAdditive(const FPose& pose, const FPose& reference) {
    FPose d(std::min(pose.size(), reference.size()));
    for (size_t i = 0; i < d.size(); ++i) d[i] = {pose[i].Position - reference[i].Position, glm::normalize(glm::conjugate(reference[i].Rotation) * pose[i].Rotation), pose[i].Scale * SafeInverse(reference[i].Scale)};
    return d;
}
void AddPose(FPose& pose, const FPose& d, float amount, const std::vector<float>* mask) {
    for (size_t i = 0; i < pose.size() && i < d.size(); ++i) {
        const float t = amount * (mask && i < mask->size() ? (*mask)[i] : 1);
        if (t == 0) continue;
        pose[i].Position += d[i].Position * t;
        pose[i].Rotation = glm::normalize(pose[i].Rotation * Nlerp({1, 0, 0, 0}, d[i].Rotation, t));
        pose[i].Scale *= glm::mix(glm::vec3(1), d[i].Scale, t);
    }
}

// ---- Inverse kinematics ----------------------------------------------------
namespace {
/** Turn a bone in the space of the object. Its children follow. */
void TurnBone(const FSkeleton& s, FPose& local, const FPose& object, int bone, glm::quat turn) {
    const int parent = s.Bones[size_t(bone)].Parent;
    const auto above = parent < 0 ? glm::quat(1, 0, 0, 0) : object[size_t(parent)].Rotation;
    local[size_t(bone)].Rotation = glm::normalize(glm::conjugate(above) * turn * object[size_t(bone)].Rotation);
}
}
bool SolveTwoBones(const FSkeleton& s, FPose& local, int end, glm::vec3 target, glm::vec3 pole, float amount) {
    if (end < 0 || end >= int(s.Num()) || amount <= 0) return false;
    const int middle = s.Bones[size_t(end)].Parent, first = middle < 0 ? -1 : s.Bones[size_t(middle)].Parent;
    if (first < 0) return false;
    FPose object;
    s.ToObject(local, object);
    const auto a = object[size_t(first)].Position, b = object[size_t(middle)].Position, c = object[size_t(end)].Position;
    target = glm::mix(c, target, std::min(amount, 1.f));
    const float upper = glm::length(b - a), lower = glm::length(c - b);
    if (upper < Tiny || lower < Tiny) return false;
    const auto way = target - a;
    // A fully stretched limb would jump when the target comes back, so it always stays a little bent.
    const float wanted = glm::length(way), distance = std::clamp(wanted, std::abs(upper - lower) + 1e-4f, (upper + lower) * .9995f);
    if (wanted < Tiny) return false;
    const auto forward = way / wanted;
    auto bend = glm::length(pole) > Tiny ? pole : b - (a + c) * .5f;
    bend -= forward * glm::dot(bend, forward);
    if (glm::length(bend) < 1e-5f) { bend = object[size_t(first)].Rotation * glm::vec3(0, 0, 1); bend -= forward * glm::dot(bend, forward); }
    if (glm::length(bend) < 1e-5f) bend = glm::cross(forward, std::abs(forward.x) < .8f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0));
    bend = glm::normalize(bend);
    const float along = (upper * upper - lower * lower + distance * distance) / (2 * distance), up = std::sqrt(std::max(upper * upper - along * along, 0.f));
    const auto knee = a + forward * along + bend * up, foot = a + forward * distance;
    const auto keep = object[size_t(end)].Rotation;
    TurnBone(s, local, object, first, Between(b - a, knee - a));
    s.ToObject(local, object);
    TurnBone(s, local, object, middle, Between(object[size_t(end)].Position - object[size_t(middle)].Position, foot - object[size_t(middle)].Position));
    // The foot keeps its direction in the object.
    s.ToObject(local, object);
    local[size_t(end)].Rotation = glm::normalize(glm::conjugate(object[size_t(middle)].Rotation) * keep);
    return wanted <= upper + lower;
}
bool SolveChain(const FSkeleton& s, FPose& local, int end, int bones, glm::vec3 target, float amount, int iterations) {
    std::vector<int> chain;
    for (int b = end; b >= 0 && int(chain.size()) <= bones; b = s.Bones[size_t(b)].Parent) chain.insert(chain.begin(), b);
    if (chain.size() < 2 || amount <= 0) return false;
    FPose object;
    s.ToObject(local, object);
    std::vector<glm::vec3> p;
    for (const int b : chain) p.push_back(object[size_t(b)].Position);
    std::vector<float> lengths;
    float reach = 0;
    for (size_t i = 1; i < p.size(); ++i) { lengths.push_back(glm::length(p[i] - p[i - 1])); reach += lengths.back(); }
    target = glm::mix(p.back(), target, std::min(amount, 1.f));
    const auto root = p[0];
    const auto step = [](glm::vec3 from, glm::vec3 to, float length) { const auto d = to - from; const float l = glm::length(d); return l > Tiny ? from + d * (length / l) : from + glm::vec3(0, length, 0); };
    const bool reachable = glm::length(target - root) <= reach;
    if (!reachable) for (size_t i = 1; i < p.size(); ++i) p[i] = step(p[i - 1], target, lengths[i - 1]);
    else for (int k = 0; k < iterations && glm::length(p.back() - target) > reach * 1e-4f; ++k) {
        p.back() = target;
        for (size_t i = p.size() - 1; i--;) p[i] = step(p[i + 1], p[i], lengths[i]);
        p[0] = root;
        for (size_t i = 1; i < p.size(); ++i) p[i] = step(p[i - 1], p[i], lengths[i - 1]);
    }
    for (size_t i = 0; i + 1 < chain.size(); ++i) {
        const auto a = object[size_t(chain[i])].Position, b = object[size_t(chain[i + 1])].Position;
        TurnBone(s, local, object, chain[i], Between(b - a, p[i + 1] - a));
        s.ToObject(local, object);
    }
    return reachable;
}
bool SolveLookAt(const FSkeleton& s, FPose& local, int bone, glm::vec3 target, glm::vec3 forward, float limit, float amount) {
    if (bone < 0 || bone >= int(s.Num()) || amount <= 0) return false;
    FPose object, rest;
    s.ToObject(local, object);
    s.ToObject(s.RestPose(), rest);
    // The axis is given for the rest pose, because the axes of bones are different in every program.
    const auto now = object[size_t(bone)].Rotation * (glm::conjugate(rest[size_t(bone)].Rotation) * forward);
    const auto wanted = target - object[size_t(bone)].Position;
    if (glm::length(wanted) < 1e-4f) return false;
    auto turn = Between(now, wanted);
    const float angle = glm::degrees(2 * std::acos(std::clamp(std::abs(turn.w), 0.f, 1.f)));
    const float share = std::min(amount, 1.f) * (angle > limit && angle > 0 ? limit / angle : 1);
    turn = glm::slerp(glm::quat(1, 0, 0, 0), turn.w < 0 ? -turn : turn, share);
    TurnBone(s, local, object, bone, turn);
    return angle <= limit;
}

// ---- Retargeting -------------------------------------------------------------
std::string FRetarget::RoleOf(const std::string& name) {
    // Everything before a colon is the name of the character.
    std::string text;
    const auto colon = name.rfind(':');
    const auto part = colon == std::string::npos ? name : name.substr(colon + 1);
    int side = 0;
    std::vector<std::string> words(1);
    for (size_t i = 0; i < part.size(); ++i) {
        const auto c = static_cast<unsigned char>(part[i]);
        if (!std::isalnum(c)) { if (!words.back().empty()) words.emplace_back(); continue; }
        if (i && std::isupper(c) && std::islower(static_cast<unsigned char>(part[i - 1])) && !words.back().empty()) words.emplace_back();
        words.back() += char(std::tolower(c));
    }
    for (auto& w : words) {
        if (w == "l" || w == "left") { side = 1; continue; }
        if (w == "r" || w == "right") { side = 2; continue; }
        if (w == "bip" || w == "bip01" || w == "bip001" || w == "bone" || w == "def" || w == "jnt" || w == "joint" || w == "mixamorig" || w == "ctrl") continue;
        text += w;
    }
    // Words that are written together.
    for (const auto& [word, number] : {std::pair<const char*, int>{"left", 1}, {"right", 2}}) if (!side && text.rfind(word, 0) == 0) { side = number; text = text.substr(std::string(word).size()); }
    static const std::pair<const char*, const char*> roles[]{{"pelvis", "hips"}, {"hip", "hips"}, {"hips", "hips"}, {"upperarm", "arm"}, {"uparm", "arm"}, {"arm", "arm"}, {"lowerarm", "forearm"}, {"lowarm", "forearm"}, {"forearm", "forearm"}, {"elbow", "forearm"},
        {"hand", "hand"}, {"wrist", "hand"}, {"clavicle", "shoulder"}, {"collar", "shoulder"}, {"shoulder", "shoulder"}, {"thigh", "upleg"}, {"upleg", "upleg"}, {"upperleg", "upleg"}, {"calf", "leg"}, {"shin", "leg"}, {"lowerleg", "leg"}, {"leg", "leg"}, {"knee", "leg"},
        {"foot", "foot"}, {"ankle", "foot"}, {"ball", "toebase"}, {"toe", "toebase"}, {"toebase", "toebase"}, {"toes", "toebase"}, {"neck", "neck"}, {"neck01", "neck"}, {"head", "head"},
        {"spine", "spine"}, {"spine01", "spine"}, {"spine02", "spine1"}, {"spine03", "spine2"}, {"chest", "spine1"}, {"upperchest", "spine2"}};
    for (const auto& [word, role] : roles) if (text == word) { text = role; break; }
    // Only a thigh is called leg by some programs, and only when there is a lower one. The names above cover the usual cases.
    return (side == 1 ? "left" : side == 2 ? "right" : "") + text;
}
FRetarget::FRetarget(const FSkeleton& from, const FSkeleton& to) : a(from), b(to), source(to.Num(), -1) {
    a.ToObject(a.RestPose(), restA);
    b.ToObject(b.RestPose(), restB);
    std::set<int> used;
    for (size_t i = 0; i < b.Num(); ++i) if (const int same = a.Find(b.Bones[i].Name); same >= 0) { source[i] = same; used.insert(same); }
    for (size_t i = 0; i < b.Num(); ++i) {
        if (source[i] >= 0) continue;
        const auto role = RoleOf(b.Bones[i].Name);
        for (size_t k = 0; k < a.Num() && source[i] < 0; ++k) if (!used.count(int(k)) && RoleOf(a.Bones[k].Name) == role) { source[i] = int(k); used.insert(int(k)); }
    }
    const int ha = a.Hips(), hb = b.Hips();
    const float x = ha < 0 ? 0 : restA[size_t(ha)].Position.y, y = hb < 0 ? 0 : restB[size_t(hb)].Position.y;
    scale = x > 1e-4f && y > 1e-4f ? y / x : a.Height() > 1e-4f && b.Height() > 1e-4f ? b.Height() / a.Height() : 1;
}
void FRetarget::Map(const std::string& to, const std::string& from) { if (const int i = b.Find(to); i >= 0) source[size_t(i)] = from.empty() ? -1 : a.Find(from); }
size_t FRetarget::NumMatched() const { return size_t(std::count_if(source.begin(), source.end(), [](int s) { return s >= 0; })); }
void FRetarget::Apply(const FPose& from, FPose& to) const {
    FPose object, result(b.Num());
    a.ToObject(from, object);
    to = b.RestPose();
    const int hips = b.Hips();
    for (size_t i = 0; i < b.Num(); ++i) {
        const int parent = b.Bones[i].Parent, s = source[i];
        if (s >= 0) {
            // The turn since the rest pose is the same for both, whatever the axes of the bones are.
            const auto turn = object[size_t(s)].Rotation * glm::conjugate(restA[size_t(s)].Rotation);
            const auto world = turn * restB[i].Rotation;
            to[i].Rotation = glm::normalize(parent < 0 ? world : glm::conjugate(result[size_t(parent)].Rotation) * world);
            // Only the root and the hips move. All others keep the lengths of their own body.
            if (parent < 0 || int(i) == hips) {
                const auto place = restB[i].Position + (object[size_t(s)].Position - restA[size_t(s)].Position) * scale;
                to[i].Position = parent < 0 ? place : (result[size_t(parent)].Inverse()).Apply(place);
            }
        }
        result[i] = parent < 0 ? to[i] : result[size_t(parent)] * to[i];
    }
}
