#include "Animation/Clip.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
glm::quat Turn(glm::quat a, glm::quat b, float t) { if (glm::dot(a, b) < 0) b = -b; return glm::normalize(a * (1 - t) + b * t); }
float Turn(float a, float b, float t) { return a + (b - a) * t; }
glm::vec3 Turn(glm::vec3 a, glm::vec3 b, float t) { return a + (b - a) * t; }
/** Catmull-Rom with uneven times. Rotations use it by components after they were brought to one side. */
template<class T> T Curve(const T& a, const T& b, const T& ta, const T& tb, float t, float length) {
    const float t2 = t * t, t3 = t2 * t;
    return a * (2 * t3 - 3 * t2 + 1) + ta * ((t3 - 2 * t2 + t) * length) + b * (3 * t2 - 2 * t3) + tb * ((t3 - t2) * length);
}
glm::quat Side(glm::quat q, const glm::quat& to) { return glm::dot(q, to) < 0 ? -q : q; }
float Side(float v, float) { return v; }
glm::vec3 Side(glm::vec3 v, const glm::vec3&) { return v; }
glm::quat Clean(glm::quat q) { return glm::normalize(q); }
float Clean(float v) { return v; }
glm::vec3 Clean(glm::vec3 v) { return v; }
template<class T> T SampleAt(const TKeys<T>& k, float time, EKeyMode mode, const T& fallback) {
    const size_t n = k.Times.size();
    if (!n || k.Values.size() != n) return fallback;
    if (n == 1 || time <= k.Times[0]) return k.Values[0];
    if (time >= k.Times[n - 1]) return k.Values[n - 1];
    const size_t i = size_t(std::upper_bound(k.Times.begin(), k.Times.end(), time) - k.Times.begin()) - 1;
    const float length = k.Times[i + 1] - k.Times[i], t = length > 1e-8f ? (time - k.Times[i]) / length : 0;
    if (mode == EKeyMode::Step) return k.Values[i];
    if (mode == EKeyMode::Linear || n < 3) return Turn(k.Values[i], k.Values[i + 1], t);
    const T a = k.Values[i], b = Side(k.Values[i + 1], a);
    const auto slope = [&](size_t before, size_t after) { return (Side(k.Values[after], a) - Side(k.Values[before], a)) * (1 / std::max(k.Times[after] - k.Times[before], 1e-6f)); };
    return Clean(Curve(a, b, i ? slope(i - 1, i + 1) : slope(i, i + 1), i + 2 < n ? slope(i, i + 2) : slope(i, i + 1), t, length));
}
float Error(glm::vec3 a, glm::vec3 b) { return glm::length(a - b); }
float Error(glm::quat a, glm::quat b) { return glm::degrees(2 * std::acos(std::clamp(std::abs(glm::dot(a, b)), 0.f, 1.f))); }
float Error(float a, float b) { return std::abs(a - b); }
/** Keeps the key with the largest error of every stretch until the rest lies on lines between the kept ones. */
template<class T> size_t Reduce(TKeys<T>& k, float limit) {
    const size_t n = k.Times.size();
    if (n < 2) return 0;
    std::vector<char> keep(n, 0);
    keep[0] = keep[n - 1] = 1;
    std::vector<std::pair<size_t, size_t>> open{{0, n - 1}};
    while (!open.empty()) {
        const auto [first, last] = open.back();
        open.pop_back();
        float most = limit;
        size_t worst = 0;
        for (size_t i = first + 1; i < last; ++i) {
            const float t = (k.Times[i] - k.Times[first]) / std::max(k.Times[last] - k.Times[first], 1e-8f);
            if (const float e = Error(Turn(k.Values[first], k.Values[last], t), k.Values[i]); e > most) { most = e; worst = i; }
        }
        if (worst) { keep[worst] = 1; open.push_back({first, worst}); open.push_back({worst, last}); }
    }
    size_t to = 0;
    for (size_t i = 0; i < n; ++i) if (keep[i]) { k.Times[to] = k.Times[i]; k.Values[to++] = k.Values[i]; }
    // A value that never changes needs one key.
    if (to == 2 && Error(k.Values[0], k.Values[1]) <= limit) to = 1;
    k.Times.resize(to);
    k.Values.resize(to);
    return n - to;
}
template<class T> void SortKeys(TKeys<T>& k) {
    k.Values.resize(k.Times.size());
    std::vector<size_t> order(k.Times.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return k.Times[a] < k.Times[b]; });
    const auto old = k;
    for (size_t i = 0; i < order.size(); ++i) { k.Times[i] = old.Times[order[i]]; k.Values[i] = old.Values[order[i]]; }
}
}

float SampleKeys(const TKeys<float>& keys, float time, EKeyMode mode, float fallback) { return SampleAt(keys, time, mode, fallback); }
FAnimationTrack* FAnimationClip::Track(const std::string& bone, bool add) {
    for (auto& t : Tracks) if (t.Bone == bone) return &t;
    if (!add) return nullptr;
    Tracks.push_back({});
    Tracks.back().Bone = bone;
    return &Tracks.back();
}
FAnimationCurve* FAnimationClip::Curve(const std::string& name, bool add) {
    for (auto& c : Curves) if (c.Name == name) return &c;
    if (!add) return nullptr;
    Curves.push_back({});
    Curves.back().Name = name;
    return &Curves.back();
}
FBoneTransform FAnimationClip::SampleBone(const FAnimationTrack& t, float time, const FBoneTransform& rest) const {
    return {SampleAt(t.Position, time, t.Mode, rest.Position), SampleAt(t.Rotation, time, t.Mode, rest.Rotation), SampleAt(t.Scale, time, t.Mode, rest.Scale)};
}
void FAnimationClip::Sample(const FSkeleton& s, float time, FPose& pose, int depth) const {
    pose = s.RestPose();
    // Most clips have their tracks in the order of the bones, so the search starts where the last one was found.
    size_t next = 0;
    for (const auto& t : Tracks) {
        size_t bone = s.Num();
        for (size_t k = 0; k < s.Num(); ++k) { const size_t i = (next + k) % s.Num(); if (s.Bones[i].Name == t.Bone) { bone = i; break; } }
        if (bone == s.Num()) continue;
        next = bone + 1;
        if (depth >= 0 && s.Depth(int(bone)) > depth) continue;
        pose[bone] = SampleBone(t, time, pose[bone]);
    }
}
float FAnimationClip::SampleCurve(const std::string& name, float time, float fallback) const { for (const auto& c : Curves) if (c.Name == name) return SampleAt(c.Keys, time, c.Mode, fallback); return fallback; }
FBoneTransform FAnimationClip::RootDelta(const FSkeleton& s, float from, float to) const {
    if (s.Bones.empty()) return {};
    const FAnimationTrack* root = nullptr;
    for (const auto& t : Tracks) if (t.Bone == s.Bones[0].Name) root = &t;
    if (!root) return {};
    const auto at = [&](float time) { return SampleBone(*root, time, s.Bones[0].Rest); };
    const auto step = [&](float a, float b) { const auto x = at(a), y = at(b); FBoneTransform d; d.Rotation = glm::normalize(y.Rotation * glm::conjugate(x.Rotation)); d.Position = y.Position - d.Rotation * x.Position; return d; };
    if (to >= from) return step(from, to);
    const auto first = step(from, Length), second = step(0, to);
    FBoneTransform sum;
    sum.Rotation = glm::normalize(second.Rotation * first.Rotation);
    sum.Position = second.Rotation * first.Position + second.Position;
    return sum;
}
void FAnimationClip::Collect(float from, float to, bool looped, std::vector<FFiredNotify>& fired) const {
    const auto inside = [&](float t) { return looped ? t > from || t <= to : t > from && t <= to; };
    std::vector<std::pair<float, FFiredNotify>> found;
    for (const auto& n : Notifies) {
        const auto order = [&](float t) { return looped && t <= to ? t + Length : t; };
        if (n.Length <= 0) { if (inside(n.Time)) found.push_back({order(n.Time), {n.Name, FFiredNotify::EKind::Event}}); continue; }
        if (inside(n.Time)) found.push_back({order(n.Time), {n.Name, FFiredNotify::EKind::Begin}});
        if (const float end = std::min(n.Time + n.Length, Length); inside(end)) found.push_back({order(end), {n.Name, FFiredNotify::EKind::End}});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& f : found) fired.push_back(std::move(f.second));
}
size_t FAnimationClip::NumKeys() const { size_t n = 0; for (const auto& t : Tracks) n += t.Position.Times.size() + t.Rotation.Times.size() + t.Scale.Times.size(); for (const auto& c : Curves) n += c.Keys.Times.size(); return n; }
void FAnimationClip::Sort() {
    for (auto& t : Tracks) { SortKeys(t.Position); SortKeys(t.Rotation); SortKeys(t.Scale); }
    for (auto& c : Curves) SortKeys(c.Keys);
    std::stable_sort(Notifies.begin(), Notifies.end(), [](const auto& a, const auto& b) { return a.Time < b.Time; });
}
size_t FAnimationClip::Reduce(float distance, float degrees) {
    size_t removed = 0;
    // Lines describe the keys between two others, so only tracks that are drawn with lines can lose some.
    for (auto& t : Tracks) if (t.Mode == EKeyMode::Linear) removed += ::Reduce(t.Position, distance) + ::Reduce(t.Rotation, degrees) + ::Reduce(t.Scale, .0005f);
    for (auto& c : Curves) if (c.Mode == EKeyMode::Linear) removed += ::Reduce(c.Keys, .001f);
    return removed;
}

// ---- Blend space -------------------------------------------------------------
std::vector<float> FBlendSpace::Weights(glm::vec2 place) const {
    // Every sample has its full weight at its own place and none at the place of another one (gradient bands).
    const glm::vec2 size = glm::max(High - Low, glm::vec2(1e-4f));
    const bool line = Y.empty();
    const auto at = [&](glm::vec2 p) { p = (p - Low) / size; if (line) p.y = 0; return p; };
    const auto p = at(glm::clamp(place, Low, High));
    std::vector<float> w(Samples.size(), 0);
    float sum = 0;
    for (size_t i = 0; i < Samples.size(); ++i) {
        const auto a = at(Samples[i].Place);
        float least = 1;
        for (size_t k = 0; k < Samples.size() && least > 0; ++k) {
            const auto way = at(Samples[k].Place) - a;
            const float length = glm::dot(way, way);
            if (k == i || length < 1e-10f) continue;
            least = std::min(least, 1 - glm::dot(p - a, way) / length);
        }
        sum += w[i] = std::max(least, 0.f);
    }
    if (sum > 1e-6f) for (auto& v : w) v /= sum;
    else if (!w.empty()) {
        size_t nearest = 0;
        for (size_t i = 1; i < Samples.size(); ++i) if (glm::length(at(Samples[i].Place) - p) < glm::length(at(Samples[nearest].Place) - p)) nearest = i;
        w[nearest] = 1;
    }
    return w;
}

// ---- Files -----------------------------------------------------------------
namespace {
/** Numbers between two limits with 16 bits. */
void PutNumbers(BPP::FByteWriter& w, const float* data, size_t count, size_t parts) {
    for (size_t c = 0; c < parts; ++c) {
        float low = 1e30f, high = -1e30f;
        for (size_t i = 0; i < count; ++i) { low = std::min(low, data[i * parts + c]); high = std::max(high, data[i * parts + c]); }
        w.Put(low);
        w.Put(high);
        for (size_t i = 0; i < count; ++i) w.Put(uint16_t(high > low ? std::lround((data[i * parts + c] - low) / (high - low) * 65535) : 0));
    }
}
bool GetNumbers(BPP::FByteReader& r, float* data, size_t count, size_t parts) {
    for (size_t c = 0; c < parts; ++c) {
        const float low = r.Get<float>(), high = r.Get<float>();
        for (size_t i = 0; i < count; ++i) data[i * parts + c] = low + (high - low) * float(r.Get<uint16_t>()) / 65535;
        if (!std::isfinite(low) || !std::isfinite(high)) return false;
    }
    return r.Ok;
}
template<class T> void PutKeys(BPP::FByteWriter& w, const TKeys<T>& k) {
    w.Put(uint32_t(k.Times.size()));
    if (k.Times.empty()) return;
    PutNumbers(w, k.Times.data(), k.Times.size(), 1);
    if constexpr (std::is_same_v<T, glm::quat>) for (auto q : k.Values) {
        // The largest number follows from the other three.
        q = glm::normalize(q);
        const float v[]{q.x, q.y, q.z, q.w};
        int most = 0;
        for (int i = 1; i < 4; ++i) if (std::abs(v[i]) > std::abs(v[most])) most = i;
        const float sign = v[most] < 0 ? -1.f : 1.f;
        uint64_t bits = uint64_t(most);
        for (int i = 0, n = 0; i < 4; ++i) if (i != most) bits |= uint64_t(std::clamp<long>(std::lround((v[i] * sign / 1.41421356f + .5f) * 32767), 0, 32767)) << (2 + 15 * n++);
        for (int i = 0; i < 3; ++i) w.Put(uint16_t(bits >> 16 * i));
    } else PutNumbers(w, reinterpret_cast<const float*>(k.Values.data()), k.Values.size(), sizeof(T) / 4);
}
template<class T> bool GetKeys(BPP::FByteReader& r, TKeys<T>& k) {
    const auto count = r.Get<uint32_t>();
    if (!r.Ok || count > r.Left() / 2) return false;
    k.Times.resize(count);
    k.Values.resize(count);
    if (!count) return true;
    if (!GetNumbers(r, k.Times.data(), count, 1)) return false;
    if constexpr (std::is_same_v<T, glm::quat>) for (auto& q : k.Values) {
        uint64_t bits = 0;
        for (int i = 0; i < 3; ++i) bits |= uint64_t(r.Get<uint16_t>()) << 16 * i;
        const int most = int(bits & 3);
        float v[4]{}, sum = 0;
        for (int i = 0, n = 0; i < 4; ++i) if (i != most) { v[i] = (float(bits >> (2 + 15 * n++) & 32767) / 32767 - .5f) * 1.41421356f; sum += v[i] * v[i]; }
        v[most] = std::sqrt(std::max(0.f, 1 - sum));
        q = glm::normalize(glm::quat(v[3], v[0], v[1], v[2]));
    } else if (!GetNumbers(r, reinterpret_cast<float*>(k.Values.data()), count, sizeof(T) / 4)) return false;
    return r.Ok;
}
constexpr uint32_t ClipVersion = 1;
}
void BPP::AddAnimation(FPackageWriter& package, const std::string& name, const FAnimationClip& source) {
    auto clip = source;
    clip.Sort();
    FAssetRecord record;
    record.Name = name;
    record.Type = EAssetType::Animation;
    if (!clip.Skeleton.empty()) record.Uses.push_back(clip.Skeleton);
    // The small values can be read without the keys.
    FByteWriter meta;
    meta.Put(ClipVersion);
    meta.Text(clip.Skeleton);
    for (const float v : {clip.Length, clip.Speed, clip.Rate}) meta.Put(v);
    meta.Put(uint32_t(clip.Loop) | uint32_t(clip.RootMotion) << 1 | uint32_t(clip.Additive) << 2);
    record.Meta = std::move(meta.Bytes);
    FByteWriter w;
    w.Put(uint32_t(clip.Tracks.size()));
    for (const auto& t : clip.Tracks) { w.Text(t.Bone); w.Put(uint8_t(t.Mode)); PutKeys(w, t.Position); PutKeys(w, t.Rotation); PutKeys(w, t.Scale); }
    w.Put(uint32_t(clip.Curves.size()));
    for (const auto& c : clip.Curves) { w.Text(c.Name); w.Put(uint8_t(c.Mode)); PutKeys(w, c.Keys); }
    w.Put(uint32_t(clip.Notifies.size()));
    for (const auto& n : clip.Notifies) { w.Text(n.Name); w.Put(n.Time); w.Put(n.Length); }
    package.Add(std::move(record), {w.Bytes});
}
bool BPP::ReadAnimation(const FPackageReader& package, const FAssetRecord& record, FAnimationClip& clip) {
    clip = {};
    FByteReader meta(record.Meta);
    if (record.Type != EAssetType::Animation || record.Chunks.size() != 1 || meta.Get<uint32_t>() != ClipVersion) return false;
    clip.Name = record.Name;
    clip.Skeleton = meta.Text();
    clip.Length = meta.Get<float>();
    clip.Speed = meta.Get<float>();
    clip.Rate = meta.Get<float>();
    const auto flags = meta.Get<uint32_t>();
    clip.Loop = flags & 1;
    clip.RootMotion = flags & 2;
    clip.Additive = flags & 4;
    std::vector<uint8_t> bytes;
    if (!meta.Ok || !(clip.Length > 0) || clip.Length > 36000 || !(clip.Rate > 0) || !std::isfinite(clip.Speed) || !package.Read(record, 0, 1, bytes)) return false;
    FByteReader r(bytes);
    const auto many = [&](uint32_t count) { return r.Ok && count <= r.Left() / 4; };
    auto count = r.Get<uint32_t>();
    if (!many(count)) return false;
    clip.Tracks.resize(count);
    for (auto& t : clip.Tracks) { t.Bone = r.Text(); t.Mode = EKeyMode(std::min<uint8_t>(r.Get<uint8_t>(), 2)); if (!GetKeys(r, t.Position) || !GetKeys(r, t.Rotation) || !GetKeys(r, t.Scale)) return false; }
    if (!many(count = r.Get<uint32_t>())) return false;
    clip.Curves.resize(count);
    for (auto& c : clip.Curves) { c.Name = r.Text(); c.Mode = EKeyMode(std::min<uint8_t>(r.Get<uint8_t>(), 2)); if (!GetKeys(r, c.Keys)) return false; }
    if (!many(count = r.Get<uint32_t>())) return false;
    clip.Notifies.resize(count);
    for (auto& n : clip.Notifies) { n.Name = r.Text(); n.Time = r.Get<float>(); n.Length = r.Get<float>(); if (!std::isfinite(n.Time) || !std::isfinite(n.Length)) return false; }
    return r.Ok;
}
