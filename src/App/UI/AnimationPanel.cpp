#include "App/UI/AnimationPanel.hpp"
#include "App/Areas.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "Core/Core.h"
#include "Engine/Assets/Assets.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem;
using namespace BPP;
using namespace BPP::SceneEditor;
using Field = FPropertyField;
using Kind = FPropertyField::EKind;
using EContent = FAnimationState::EContent;
using ETest = FAnimationCondition::ETest;

/** A clip or a graph that is edited. */
struct FAnimationDocument {
    std::string name, group;
    bool isGraph = false;
    FAnimationClip clip;
    FAnimationGraph graph;
    std::shared_ptr<const FSkeleton> skeleton;
    struct FVersion { std::shared_ptr<const FAnimationClip> clip; std::shared_ptr<const FAnimationGraph> graph; };
    std::vector<FVersion> before, after;
    FVersion present;
    uint64_t revision = 1, saved = 1;
    bool file = false;                      ///< Exists as an asset.
    FVersion Take() const { return isGraph ? FVersion{nullptr, std::make_shared<FAnimationGraph>(graph)} : FVersion{std::make_shared<FAnimationClip>(clip), nullptr}; }
    void Set(const FVersion& v) { present = v; if (v.clip) clip = *v.clip; if (v.graph) graph = *v.graph; }
    bool Unsaved() const { return revision != saved; }
};
namespace {
std::vector<std::shared_ptr<FAnimationDocument>>& Documents() { static std::vector<std::shared_ptr<FAnimationDocument>> list; return list; }
struct FCopiedKeys { std::vector<FAnimationTrack> tracks; std::vector<FAnimationCurve> curves; };
FCopiedKeys& Clipboard() { static FCopiedKeys keys; return keys; }
FLinearColor CategoryColor(const std::string& c) { return c == "Result" ? Colors::Rgb(0x2F7D6B) : c == "Poses" ? Colors::Rgb(0x3E6FB0) : c == "Mixing" ? Colors::Rgb(0x8C7A2B) : Colors::Rgb(0x8A3F5C); }
std::string Tail(const std::string& name) { const auto at = name.find_last_of(":/"); return at == std::string::npos ? name : name.substr(at + 1); }
std::shared_ptr<const FAnimationClip> LoadClip(const std::string& name) { return FAnimationAssets::Get().Clip(name); }
std::shared_ptr<const FSkeleton> LoadSkeleton(const std::string& name) { return FAnimationAssets::Get().Skeleton(name); }
const char* TestName(ETest t) { static const char* names[]{"is greater than", "is less than", "is", "is not", "is on", "is off"}; return names[std::clamp(int(t), 0, 5)]; }
glm::vec3 Degrees(glm::quat q) { return glm::degrees(glm::eulerAngles(q)); }

/** The parts of a model as one mesh, so the small picture shows the whole character. */
bool Character(const std::string& name, Object& out) {
    FModelAsset model;
    if (name.empty() || FAssets::Get().Find(name, EAssetType::Model).empty() || !FAssets::Get().Model(name, model)) return false;
    auto skin = std::make_shared<FSkinData>();
    out.vertices.clear();
    out.indices.clear();
    for (const auto& part : model.Parts) {
        const auto mesh = FAssets::Get().Mesh(part.Mesh);
        if (!mesh || !mesh->Skin || mesh->Skin->Vertices.empty()) continue;
        const auto first = uint32_t(out.vertices.size());
        const auto joints = uint16_t(skin->Joints.size());
        out.vertices.insert(out.vertices.end(), mesh->Vertices.begin(), mesh->Vertices.end());
        for (const auto i : mesh->Indices) out.indices.push_back(first + i);
        for (auto v : mesh->Skin->Vertices) { for (auto& j : v.Joints) j = uint16_t(j + joints); skin->Vertices.push_back(v); }
        skin->Joints.insert(skin->Joints.end(), mesh->Skin->Joints.begin(), mesh->Skin->Joints.end());
        for (const auto& m : mesh->Skin->Morphs) {
            int target = skin->FindMorph(m.Name);
            if (target < 0) { skin->Morphs.push_back({m.Name, {}, {}, {}}); target = int(skin->Morphs.size()) - 1; }
            auto& to = skin->Morphs[size_t(target)];
            for (size_t i = 0; i < m.Vertices.size(); ++i) { to.Vertices.push_back(first + m.Vertices[i]); to.Position.push_back(m.Position[i]); to.Normal.push_back(m.Normal[i]); }
        }
        if (out.data.texturePair == UINT32_MAX && !part.Material.empty()) { FMaterialAsset material; if (FAssets::Get().Material(part.Material, material)) { out.material = material.Values; out.material.graph = 0; if (!material.Texture.empty()) out.data.texturePair = FAssets::Get().Texture(material.Texture); } }
    }
    if (out.vertices.empty()) return false;
    skin->Prepare(out.vertices);
    out.skin = std::move(skin);
    return true;
}
/** Eight-sided needles between the bones, each one bound to its bone. */
void Needles(const FSkeleton& skeleton, Object& out) {
    auto skin = std::make_shared<FSkinData>();
    out.vertices.clear();
    out.indices.clear();
    FPose rest;
    skeleton.ToObject(skeleton.RestPose(), rest);
    for (size_t b = 0; b < skeleton.Num(); ++b) skin->Joints.push_back({skeleton.Bones[b].Name, glm::inverse(rest[b].Matrix())});
    const float height = std::max(skeleton.Height(), .1f);
    const auto triangle = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, uint16_t bone) {
        const auto n = glm::cross(b - a, c - a);
        if (glm::dot(n, n) < 1e-16f) return;
        const auto q = glm::uvec3(glm::clamp(glm::normalize(n) * .5f + .5f, 0.f, 1.f) * 1023.f + .5f);
        for (const auto p : {a, b, c}) { out.indices.push_back(uint32_t(out.vertices.size())); out.vertices.push_back({p, q.x | q.y << 10 | q.z << 20, {}}); skin->Vertices.push_back({{bone, 0, 0, 0}, {65535, 0, 0, 0}}); }
    };
    const auto needle = [&](glm::vec3 a, glm::vec3 b, uint16_t bone) {
        const auto d = b - a;
        const float length = glm::length(d);
        if (length < 1e-4f) return;
        const auto side = glm::normalize(glm::cross(d, std::abs(d.y) > .9f * length ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0))), up = glm::normalize(glm::cross(side, d));
        const float width = std::min(length * .12f, height * .025f);
        glm::vec3 ring[4]{a + d * .15f + side * width, a + d * .15f + up * width, a + d * .15f - side * width, a + d * .15f - up * width};
        for (int i = 0; i < 4; ++i) { triangle(a, ring[(i + 1) % 4], ring[i], bone); triangle(b, ring[i], ring[(i + 1) % 4], bone); }
    };
    for (size_t b = 0; b < skeleton.Num(); ++b) {
        bool end = true;
        for (size_t c = b + 1; c < skeleton.Num(); ++c) if (skeleton.Bones[c].Parent == int(b)) { needle(rest[b].Position, rest[c].Position, uint16_t(b)); end = false; }
        if (end) needle(rest[b].Position, rest[b].Position + rest[b].Rotation * glm::vec3(0, height * .03f, 0), uint16_t(b));
    }
    skin->Prepare(out.vertices);
    out.skin = std::move(skin);
    out.data.texturePair = UINT32_MAX;
    out.material = {};
    out.material.roughness = .6f;
    out.material.color = {.9f, 1.3f, 1.2f, 1};
}
}

// ---- Life ------------------------------------------------------------------
AnimationPanel* AnimationPanel::Current() { return dynamic_cast<AnimationPanel*>(Studio().Areas().FindPage("AnimationPanel")); }
AnimationPanel::~AnimationPanel() {
    list.Clear();
    for (auto* host : {MainHost, LowerHost}) if (host) host->ClearChildren();
    if (document) { FAnimationAssets::Get().Override(document->name, std::shared_ptr<const FAnimationClip>()); FAnimationAssets::Get().Override(document->name, std::shared_ptr<const FAnimationGraph>()); }
    auto& preview = Studio().engine.preview;
    if (preview.owner == this) { preview.active = false; preview.owner = nullptr; Studio().scene.geometryDirty = true; }
}
FAnimationClip& AnimationPanel::Clip() { static FAnimationClip none; return document && !document->isGraph ? document->clip : none; }
FAnimationGraph& AnimationPanel::Graph() { static FAnimationGraph none; return document && document->isGraph ? document->graph : none; }
float AnimationPanel::Length() const { return document && !document->isGraph ? std::max(document->clip.Length, .01f) : 1; }
void AnimationPanel::NativeOnInitialized() {
    timeline = std::make_unique<TimelineView>();
    curves = std::make_unique<CurveView>();
    canvas = std::make_unique<NodeCanvas>();
    space = std::make_unique<SpaceView>();
    timeline->OnTime = curves->OnTime = [this](float t) { time = t; playing = false; Pose(0); Studio().dirty = true; };
    timeline->OnRow = [this](int) { curves->Fit = true; curves->Picked = {-1, -1}; stale = true; Studio().dirty = true; };
    timeline->OnCommand = [this](const std::string& name) { Command(name); };
    timeline->OnAdd = [this](int row, float t) {
        time = t;
        if (row < 0 || row >= int(timeline->Rows.size())) return;
        const auto& r = timeline->Rows[size_t(row)];
        auto& clip = Clip();
        if (r.Kind == FTimeRow::EKind::Event) clip.Notifies.push_back({"Event " + std::to_string(clip.Notifies.size() + 1), t, 0});
        else if (r.Kind == FTimeRow::EKind::Curve) clip.Curve(r.Name, true)->Keys.Set(t, clip.SampleCurve(r.Name, t));
        else {
            const int bone = document->skeleton ? document->skeleton->Find(r.Name) : -1;
            if (bone < 0) return;
            auto* track = clip.Track(r.Name, true);
            const auto now = clip.SampleBone(*track, t, document->skeleton->Bones[size_t(bone)].Rest);
            track->Position.Set(t, now.Position);
            track->Rotation.Set(t, now.Rotation);
            if (!track->Scale.Empty()) track->Scale.Set(t, now.Scale);
        }
        Changed();
    };
    timeline->OnDelete = [this] {
        auto& clip = Clip();
        std::vector<size_t> events;
        for (const auto& [row, key] : timeline->Keys) {
            if (row >= int(timeline->Rows.size()) || key >= int(timeline->Rows[size_t(row)].Times.size())) continue;
            const auto& r = timeline->Rows[size_t(row)];
            const float t = r.Times[size_t(key)];
            if (r.Kind == FTimeRow::EKind::Event) events.push_back(size_t(key));
            else if (r.Kind == FTimeRow::EKind::Curve) { if (auto* c = clip.Curve(r.Name)) c->Keys.Remove(t); }
            else if (auto* track = clip.Track(r.Name)) { track->Position.Remove(t); track->Rotation.Remove(t); track->Scale.Remove(t); }
        }
        std::sort(events.rbegin(), events.rend());
        for (const auto i : events) if (i < clip.Notifies.size()) clip.Notifies.erase(clip.Notifies.begin() + std::ptrdiff_t(i));
        clip.Tracks.erase(std::remove_if(clip.Tracks.begin(), clip.Tracks.end(), [](const auto& t) { return t.Position.Empty() && t.Rotation.Empty() && t.Scale.Empty(); }), clip.Tracks.end());
        timeline->Keys.clear();
        Changed();
    };
    timeline->OnMove = [this](float by, bool finished) {
        // Every step begins with the old version, so keys that pass others do not swallow them.
        const auto& start = document->before.empty() || document->group != "move keys" ? document->present : document->before.back();
        if (!start.clip) return;
        const auto old = *start.clip;
        auto clip = old;
        const auto shift = [&](float t) { return std::clamp(t + by, 0.f, old.Length); };
        const auto rows = timeline->Rows;
        const auto keys = timeline->Keys;
        std::map<int, std::vector<float>> wanted;
        for (const auto& [row, key] : keys) if (row < int(movedTimes.size()) && key < int(movedTimes[size_t(row)].size())) wanted[row].push_back(movedTimes[size_t(row)][size_t(key)]);
        for (const auto& [row, times] : wanted) {
            const auto& r = rows[size_t(row)];
            const auto carry = [&](auto& target, const auto& source) { for (const float t : times) target.Remove(t); for (const float t : times) for (size_t k = 0; k < source.Times.size(); ++k) if (std::abs(source.Times[k] - t) < 1e-4f) target.Set(shift(t), source.Values[k]); };
            if (r.Kind == FTimeRow::EKind::Event) { for (size_t k = 0; k < clip.Notifies.size(); ++k) if (keys.count({row, int(k)})) clip.Notifies[k].Time = shift(old.Notifies[k].Time); }
            else if (r.Kind == FTimeRow::EKind::Curve) { if (auto *a = clip.Curve(r.Name), *b = const_cast<FAnimationClip&>(old).Curve(r.Name); a && b) carry(a->Keys, b->Keys); }
            else if (auto *a = clip.Track(r.Name), *b = const_cast<FAnimationClip&>(old).Track(r.Name); a && b) { carry(a->Position, b->Position); carry(a->Rotation, b->Rotation); carry(a->Scale, b->Scale); }
        }
        document->clip = clip;
        Changed("move keys");
        DescribeClip();
        // The same keys stay chosen at their new times.
        std::set<std::pair<int, int>> chosen;
        for (const auto& [row, times] : wanted) for (const float t : times) for (size_t k = 0; k < timeline->Rows[size_t(row)].Times.size(); ++k) if (std::abs(timeline->Rows[size_t(row)].Times[k] - shift(t)) < 1e-4f) chosen.insert({row, int(k)});
        const auto kept = movedTimes;
        timeline->Keys = finished ? chosen : keys;
        if (finished) { document->group.clear(); movedTimes.clear(); for (const auto& row : timeline->Rows) movedTimes.push_back(row.Times); } else movedTimes = kept;
    };
    curves->OnKey = [this](int line, int key, float t, float value, bool finished) {
        if (finished) { if (document) document->group.clear(); return; }
        auto& clip = Clip();
        const int row = timeline->Selected;
        if (row < 0 || row >= int(timeline->Rows.size())) return;
        const auto& r = timeline->Rows[size_t(row)];
        if (r.Kind == FTimeRow::EKind::Curve) {
            auto* c = clip.Curve(r.Name);
            if (!c || key >= int(c->Keys.Times.size())) return;
            // A key stays between its neighbours.
            const float low = key ? c->Keys.Times[size_t(key) - 1] + .001f : 0, high = size_t(key) + 1 < c->Keys.Times.size() ? c->Keys.Times[size_t(key) + 1] - .001f : clip.Length;
            c->Keys.Times[size_t(key)] = std::clamp(t, low, std::max(low, high));
            c->Keys.Values[size_t(key)] = value;
        } else if (auto* track = clip.Track(r.Name)) {
            if (curveMode == 0 && key < int(track->Rotation.Times.size())) { auto d = Degrees(track->Rotation.Values[size_t(key)]); d[line] = value; track->Rotation.Values[size_t(key)] = glm::quat(glm::radians(d)); }
            else if (curveMode == 1 && key < int(track->Position.Times.size())) track->Position.Values[size_t(key)][line] = value;
            else if (curveMode == 2 && key < int(track->Scale.Times.size())) track->Scale.Values[size_t(key)][line] = value;
        }
        Changed("curve key");
    };
    curves->OnAdd = [this](int, float t, float value) {
        const int row = timeline->Selected;
        if (row < 0 || row >= int(timeline->Rows.size())) return;
        if (timeline->Rows[size_t(row)].Kind == FTimeRow::EKind::Curve) { Clip().Curve(timeline->Rows[size_t(row)].Name, true)->Keys.Set(t, value); Changed(); }
        else if (timeline->OnAdd) timeline->OnAdd(row, t);
    };
    curves->OnDelete = [this](int, int key) {
        const int row = timeline->Selected;
        if (row < 0 || row >= int(timeline->Rows.size())) return;
        const auto& r = timeline->Rows[size_t(row)];
        if (r.Kind == FTimeRow::EKind::Curve) { if (auto* c = Clip().Curve(r.Name); c && key < int(c->Keys.Times.size())) c->Keys.Remove(c->Keys.Times[size_t(key)]); }
        else if (auto* t = Clip().Track(r.Name)) { if (curveMode == 0 && key < int(t->Rotation.Times.size())) t->Rotation.Remove(t->Rotation.Times[size_t(key)]); else if (curveMode == 1 && key < int(t->Position.Times.size())) t->Position.Remove(t->Position.Times[size_t(key)]); else if (curveMode == 2 && key < int(t->Scale.Times.size())) t->Scale.Remove(t->Scale.Times[size_t(key)]); }
        Changed();
    };
    space->OnPoint = [this](int i, glm::vec2 place, bool finished) { if (spaceIndex < 0 || i >= int(Graph().Spaces[size_t(spaceIndex)].Samples.size())) return; Graph().Spaces[size_t(spaceIndex)].Samples[size_t(i)].Place = glm::round(place * 100.f) / 100.f; Changed("sample"); if (finished) document->group.clear(); };
    space->OnValue = [this](glm::vec2 v) { if (spaceIndex < 0) return; const auto& s = Graph().Spaces[size_t(spaceIndex)]; player.SetNumber(s.X, v.x); if (!s.Y.empty()) player.SetNumber(s.Y, v.y); Studio().dirty = true; };
    space->OnSelect = [this](int i) { sample = i; Studio().dirty = true; };
    // ---- Nodes and states ----
    canvas->Hint = "Right click to add the first state";
    canvas->OnSelected = [this] { transition = -1; if (auto* m = Machine(); m && canvas->SelectedLink >= 0) transition = canvas->SelectedLink; Studio().dirty = true; };
    canvas->OnMoved = [this](const std::vector<uint32_t>& ids) {
        for (const auto& view : canvas->Nodes) if (std::find(ids.begin(), ids.end(), view.Id) != ids.end()) {
            if (auto* m = Machine()) { if (auto* s = m->Find(view.Id)) s->Place = {view.Place.X, view.Place.Y}; }
            else if (auto* n = Graph().Find(view.Id)) n->Place = {view.Place.X, view.Place.Y};
        }
        Changed();
    };
    canvas->OnConnect = [this](uint32_t from, int, uint32_t to, int input) {
        if (auto* m = Machine()) {
            for (size_t i = 0; i < m->Transitions.size(); ++i) if (m->Transitions[i].From == from && m->Transitions[i].To == to) { canvas->SelectedLink = transition = int(i); return; }
            m->Transitions.push_back({from, to, .2f, {}, true});
            transition = int(m->Transitions.size()) - 1;
            canvas->Selected.clear();
        } else if (const auto problem = Graph().Connect(from, to, input); !problem.empty()) { Studio().Notify(problem, Slate::ENotification::Warning); return; }
        Changed();
    };
    canvas->OnDisconnect = [this](const FLinkView& link) {
        if (auto* m = Machine()) m->Transitions.erase(std::remove_if(m->Transitions.begin(), m->Transitions.end(), [&](const auto& t) { return t.From == link.From && t.To == link.To; }), m->Transitions.end());
        else if (!Graph().Disconnect(link.To, link.Input)) return;
        transition = -1;
        Changed();
    };
    canvas->OnDelete = [this](const std::vector<uint32_t>& ids) {
        if (auto* m = Machine()) {
            for (const auto id : ids) {
                m->States.erase(std::remove_if(m->States.begin(), m->States.end(), [&](const auto& s) { return s.Id == id; }), m->States.end());
                m->Transitions.erase(std::remove_if(m->Transitions.begin(), m->Transitions.end(), [&](const auto& t) { return t.From == id || t.To == id; }), m->Transitions.end());
            }
            if (!m->Find(m->Entry)) m->Entry = m->States.empty() ? 0 : m->States[0].Id;
        } else for (const auto id : ids) Graph().Remove(id);
        canvas->Selected.clear();
        Changed();
    };
    canvas->OnOpen = [this](uint32_t id) {
        if (auto* m = Machine()) { const auto* s = m->Find(id); if (!s) return; if (s->Content == EContent::Clip) Open(s->Source); else if (s->Content == EContent::Space) for (size_t i = 0; i < Graph().Spaces.size(); ++i) if (Graph().Spaces[i].Name == s->Source) OpenSpace(int(i)); return; }
        const auto* n = Graph().Find(id);
        if (!n) return;
        if (n->Type == "State Machine") OpenMachine(n->Values["Machine"].AsString());
        else if (n->Type == "Clip" && !n->Values["Clip"].AsString().empty()) Open(n->Values["Clip"].AsString());
        else if (n->Type == "Blend Space") for (size_t i = 0; i < Graph().Spaces.size(); ++i) if (Graph().Spaces[i].Name == n->Values["Space"].AsString()) OpenSpace(int(i));
    };
    canvas->OnMenu = [this](FVector2D place, uint32_t from, int, bool) { OpenNodeMenu(place, from); };
    canvas->OnCommand = [this](const std::string& name) { Command(name); };
    PreviewPicture->Brush.ResourceName = "editor/texture";
    Show(Documents().empty() ? nullptr : Documents().back());
}
void AnimationPanel::Focus() { Studio().Areas().SetFocus(document && document->isGraph ? static_cast<Widget*>(canvas.get()) : timeline.get()); }
void AnimationPanel::OnAreaResized(FVector2D size) { SetShown(SideBox, size.X >= 470); SetShown(Notice, size.X >= 640); }

// ---- Files -----------------------------------------------------------------
bool AnimationPanel::Open(const std::string& name) {
    auto& all = Documents();
    for (auto it = all.begin(); it != all.end(); ++it) if ((*it)->name == name) { auto found = *it; all.erase(it); all.push_back(found); Show(found); return true; }
    auto next = std::make_shared<FAnimationDocument>();
    next->name = name;
    next->file = true;
    if (!FAssets::Get().Find(name, EAssetType::AnimationGraph).empty()) {
        const auto graph = FAnimationAssets::Get().Graph(name);
        if (!graph) return false;
        next->isGraph = true;
        next->graph = *graph;
        next->skeleton = LoadSkeleton(graph->Skeleton);
    } else {
        const auto clip = LoadClip(name);
        if (!clip) { Studio().Notify("There is no animation " + name, Slate::ENotification::Warning); return false; }
        next->clip = *clip;
        next->skeleton = LoadSkeleton(clip->Skeleton);
    }
    if (!next->skeleton) { Studio().Notify("The skeleton of " + name + " is missing", Slate::ENotification::Warning); return false; }
    next->present = next->Take();
    all.erase(std::remove_if(all.begin(), all.end(), [](const auto& d) { return d.use_count() == 1 && !d->Unsaved(); }), all.end());
    all.push_back(next);
    Show(next);
    return true;
}
void AnimationPanel::ShowClip(const std::string& name, const FAnimationClip& clip, std::shared_ptr<const FSkeleton> skeleton) { auto next = std::make_shared<FAnimationDocument>(); next->name = name; next->clip = clip; next->skeleton = std::move(skeleton); next->present = next->Take(); Show(next); }
void AnimationPanel::ShowGraph(const std::string& name, const FAnimationGraph& graph, std::shared_ptr<const FSkeleton> skeleton) { auto next = std::make_shared<FAnimationDocument>(); next->name = name; next->isGraph = true; next->graph = graph; next->skeleton = std::move(skeleton); next->present = next->Take(); Show(next); }
void AnimationPanel::ChooseAsset() {
    std::vector<FPickerItem> items;
    for (const auto type : {EAssetType::AnimationGraph, EAssetType::Animation}) for (const auto& item : FAssets::Get().List(type, true)) {
        const bool changed = std::any_of(Documents().begin(), Documents().end(), [&](const auto& d) { return d->name == item.Name && d->Unsaved(); });
        items.push_back({item.Name + (changed ? "  *" : ""), item.Name, type == EAssetType::Animation ? Icon::Play : Icon::Layout, type == EAssetType::Animation ? "Animations" : "Animation graphs", item.File});
    }
    if (items.empty()) { Studio().Notify("Import a .fbx or .glb file with a character first", Slate::ENotification::Info); return; }
    Studio().OpenPicker("Animation", std::move(items), [](const std::string& name) { if (auto* p = Current()) p->Open(name); });
}
void AnimationPanel::ChooseNew() {
    std::vector<FPickerItem> items;
    for (const auto& item : FAssets::Get().List(EAssetType::Skeleton, true)) { items.push_back({"Animation for " + Tail(item.Name), "a" + item.Name, Icon::Play, "New animation", item.File}); items.push_back({"Graph for " + Tail(item.Name), "g" + item.Name, Icon::Layout, "New animation graph", item.File}); }
    if (items.empty()) { Studio().Notify("Import a .fbx or .glb file with a character first. It brings the skeleton", Slate::ENotification::Info); return; }
    Studio().OpenPicker("New", std::move(items), [](const std::string& chosen) {
        const auto skeleton = chosen.substr(1), folder = Studio().ContentFolder();
        const auto name = FAssets::Get().Free((folder.empty() ? "" : folder + "/") + (chosen[0] == 'a' ? "New animation" : "New animation graph"));
        bool good;
        if (chosen[0] == 'a') { FAnimationClip clip; clip.Skeleton = skeleton; good = FAnimationAssets::Save(name, clip); } else good = FAnimationAssets::Save(name, FAnimationGraph::Create(skeleton));
        if (!good) { Studio().Notify("The asset could not be written to Content", Slate::ENotification::Error); return; }
        Studio().ReloadAssets();
        if (auto* p = Current()) p->Open(name);
    });
}
void AnimationPanel::Save() {
    if (!document || !document->file) return;
    const bool good = document->isGraph ? FAnimationAssets::Save(document->name, document->graph) : FAnimationAssets::Save(document->name, document->clip);
    if (!good) { Studio().Notify("The asset could not be written to Content", Slate::ENotification::Error); return; }
    document->saved = document->revision;
    Studio().ReloadAssets();
    Studio().Notify("Saved " + document->name, Slate::ENotification::Success);
}
void AnimationPanel::Assign() {
    if (!document || !document->file) return;
    auto& scene = Studio().scene;
    const int owner = scene.AnimatedBy(scene.active);
    if (owner < 0) { Studio().Notify("Select a character with bones in the viewport first", Slate::ENotification::Warning); return; }
    if (document->Unsaved()) Save();
    Studio().BeginChange();
    auto& a = scene.components[size_t(owner)].animation;
    if (document->isGraph) a.graph = document->name; else { a.graph.clear(); a.clip = document->name; }
    a.playing = true;
    Studio().dirty = true;
    Studio().Notify(scene.names[size_t(owner)] + " uses " + document->name, Slate::ENotification::Success);
}
bool AnimationPanel::HasUnsaved() { return std::any_of(Documents().begin(), Documents().end(), [](const auto& d) { return d->Unsaved(); }); }
void AnimationPanel::KeepUnsaved() {
    // A copy with a new name beside the original loses nothing and changes nothing.
    for (const auto& d : Documents()) if (d->Unsaved() && d->file) {
        const auto name = FAssets::Get().Free(d->name.substr(0, d->name.find(':')) + " unsaved " + Tail(d->name));
        const bool good = d->isGraph ? FAnimationAssets::Save(name, d->graph) : FAnimationAssets::Save(name, d->clip);
        LOG_ERR("Changes of the animation " + d->name + " were not saved" + (good ? ". A copy is in " + name : ""));
    }
    Documents().clear();
}

// ---- History -----------------------------------------------------------------
void AnimationPanel::Changed(const std::string& group) {
    if (!document) return;
    if (group.empty() || group != document->group) { document->before.push_back(document->present); if (document->before.size() > 100) document->before.erase(document->before.begin()); }
    document->group = group;
    document->after.clear();
    if (!document->isGraph) document->clip.Sort();
    document->present = document->Take();
    ++document->revision;
    Studio().dirty = true;
}
void AnimationPanel::Step(bool back) {
    if (!document) return;
    auto &from = back ? document->before : document->after, &to = back ? document->after : document->before;
    if (from.empty()) return;
    to.push_back(document->present);
    document->Set(from.back());
    from.pop_back();
    document->group.clear();
    ++document->revision;
    transition = sample = -1;
    if (document->isGraph) { if (spaceIndex >= int(document->graph.Spaces.size())) spaceIndex = -1; if (montageIndex >= int(document->graph.Montages.size())) montageIndex = -1; if (!machine.empty() && !document->graph.Machine(machine)) machine.clear(); }
    Studio().dirty = true;
}
void AnimationPanel::Undo() { Step(true); }
void AnimationPanel::Redo() { Step(false); }
void AnimationPanel::Command(const std::string& name) {
    if (name == "Undo") Undo();
    else if (name == "Redo") Redo();
    else if (name == "Save") Save();
    else if (name == "Play") TogglePlay();
    else if (document && !document->isGraph && name == "Copy") {
        auto& copied = Clipboard() = {};
        float first = 1e9f;
        for (const auto& [row, key] : timeline->Keys) if (row < int(timeline->Rows.size()) && key < int(timeline->Rows[size_t(row)].Times.size())) first = std::min(first, timeline->Rows[size_t(row)].Times[size_t(key)]);
        for (const auto& [row, key] : timeline->Keys) {
            if (row >= int(timeline->Rows.size()) || key >= int(timeline->Rows[size_t(row)].Times.size())) continue;
            const auto& r = timeline->Rows[size_t(row)];
            const float t = r.Times[size_t(key)];
            const auto take = [&](auto& to, const auto& from) { for (size_t k = 0; k < from.Times.size(); ++k) if (std::abs(from.Times[k] - t) < 1e-4f) to.Set(t - first, from.Values[k]); };
            if (r.Kind == FTimeRow::EKind::Curve) { auto c = std::find_if(copied.curves.begin(), copied.curves.end(), [&](const auto& x) { return x.Name == r.Name; }); if (c == copied.curves.end()) { copied.curves.push_back({}); c = copied.curves.end() - 1; c->Name = r.Name; } if (const auto* from = Clip().Curve(r.Name)) take(c->Keys, from->Keys); }
            else if (r.Kind == FTimeRow::EKind::Bone) { auto c = std::find_if(copied.tracks.begin(), copied.tracks.end(), [&](const auto& x) { return x.Bone == r.Name; }); if (c == copied.tracks.end()) { copied.tracks.push_back({}); c = copied.tracks.end() - 1; c->Bone = r.Name; } if (const auto* from = Clip().Track(r.Name)) { take(c->Position, from->Position); take(c->Rotation, from->Rotation); take(c->Scale, from->Scale); } }
        }
    } else if (document && !document->isGraph && name == "Paste") {
        const auto put = [&](auto& to, const auto& from) { for (size_t k = 0; k < from.Times.size(); ++k) to.Set(std::min(time + from.Times[k], Clip().Length), from.Values[k]); };
        for (const auto& t : Clipboard().tracks) if (document->skeleton && document->skeleton->Find(t.Bone) >= 0) { auto* to = Clip().Track(t.Bone, true); put(to->Position, t.Position); put(to->Rotation, t.Rotation); put(to->Scale, t.Scale); }
        for (const auto& c : Clipboard().curves) put(Clip().Curve(c.Name, true)->Keys, c.Keys);
        Changed();
    }
}

// ---- Transport -----------------------------------------------------------------
void AnimationPanel::TogglePlay() { if (!playing && !loop && time >= Length() - 1e-3f) time = 0; playing = !playing; Studio().dirty = true; }
void AnimationPanel::ToStart() { time = 0; if (document && document->isGraph) ++revision, PreparePreview(); Pose(0); Studio().dirty = true; }
void AnimationPanel::ToggleLoop() { loop = !loop; Studio().dirty = true; }
void AnimationPanel::ToggleBones() { bonesOnly = !bonesOnly; PreparePreview(); Studio().dirty = true; }
void AnimationPanel::SpeedChanged(float value) { playSpeed = value; }
void AnimationPanel::Back() { machine.clear(); spaceIndex = montageIndex = sample = transition = -1; canvas->Selected.clear(); canvas->wantsFrame = true; stale = true; Studio().dirty = true; }
void AnimationPanel::OpenMachine(const std::string& name) { if (!Graph().Machine(name)) return; Back(); machine = name; }
void AnimationPanel::OpenSpace(int i) { if (i < 0 || i >= int(Graph().Spaces.size())) return; Back(); spaceIndex = i; }
void AnimationPanel::OpenMontage(int i) { if (i < 0 || i >= int(Graph().Montages.size())) return; Back(); montageIndex = i; }
FAnimationMachine* AnimationPanel::Machine() { if (machine.empty()) return nullptr; for (auto& m : Graph().Machines) if (m.Name == machine) return &m; return nullptr; }
void AnimationPanel::ChooseCharacter() {
    if (!document) return;
    std::vector<FPickerItem> items{{"Only bones", "", Icon::List, "", {}}};
    for (const auto& item : FAssets::Get().List(EAssetType::Model, true)) if (FModelAsset m; FAssets::Get().Model(item.Name, m) && !m.Skeleton.empty()) items.push_back({item.Name, item.Name, Icon::Character, "Characters", item.File});
    Studio().OpenPicker("Character", std::move(items), [](const std::string& name) { if (auto* p = Current()) { p->character = name.empty() ? "-" : name; p->bonesOnly = false; p->PreparePreview(); } });
}
void AnimationPanel::PreparePreview() {
    auto& preview = Studio().engine.preview;
    if (!document) { if (preview.owner == this) preview.active = false; return; }
    preview.active = true;
    preview.owner = this;
    auto& o = preview.object;
    const bool fresh = !o.skin;
    o = Object();
    o.material.roughness = .7f;
    auto name = character;
    // The package of the skeleton usually contains the character.
    if (name.empty()) { const auto& s = document->skeleton->Name; name = s.substr(0, s.find(':')); }
    std::shared_ptr<const FSkeleton> body = document->skeleton;
    if (bonesOnly || name == "-" || !Character(name, o)) Needles(*body, o);
    else if (FModelAsset m; FAssets::Get().Model(name, m) && m.Skeleton != body->Name) if (const auto other = LoadSkeleton(m.Skeleton)) body = other;
    o.lod.forcedLevel = 0;
    const float height = std::max(body->Height(), .1f);
    preview.target = {0, height * .5f, 0};
    if (fresh || preview.distance < height || preview.distance > height * 6) preview.distance = height * 1.9f;
    auto& assets = FAnimationAssets::Get();
    if (document->isGraph) {
        auto graph = std::make_shared<FAnimationGraph>(document->graph);
        graph->Name = document->name;
        assets.Preload(*graph);
        player.Setup(body, graph, LoadClip, LoadSkeleton);
    } else player.Setup(body, nullptr, [this](const std::string& name) { return document && name == document->name ? document->present.clip : LoadClip(name); }, [this](const std::string& name) { return document && document->skeleton && name == document->skeleton->Name ? document->skeleton : LoadSkeleton(name); });
    if (!document->isGraph) player.Play(document->name, true, 1, 0);
    Studio().scene.geometryDirty = true;
}
void AnimationPanel::Pose(float seconds) {
    auto& preview = Studio().engine.preview;
    if (!document || !preview.active || preview.owner != this || !preview.object.skin) return;
    if (document->isGraph) player.Update(seconds);
    else {
        const float old = time;
        time += seconds * document->clip.Speed;
        const float length = Length();
        if (time >= length || time < 0) { if (loop) time -= length * std::floor(time / length); else { time = std::clamp(time, 0.f, length); playing = false; } }
        if (seconds > 0) { std::vector<FFiredNotify> fired; document->clip.Collect(old, time, time < old, fired); for (const auto& f : fired) if (f.Kind != FFiredNotify::EKind::End) { eventText = "Event: " + f.Name; noticeLeft = 1; } }
        player.Seek(time);
        player.Update(0);
    }
    for (const auto& f : player.TakeNotifies()) if (document->isGraph && f.Kind != FFiredNotify::EKind::End) { eventText = "Event: " + f.Name; noticeLeft = 1; }
    const auto& skin = *preview.object.skin;
    FSkinPose pose;
    const auto& bones = player.Object();
    for (const auto& j : skin.Joints) { const int b = player.Skeleton()->Find(j.Bone); pose.Matrices.push_back(b < 0 || size_t(b) >= bones.size() ? FSkinMatrix() : FSkinMatrix(bones[size_t(b)].Matrix() * j.ToBone)); }
    for (const auto& m : skin.Morphs) pose.Morphs.push_back(player.Curve("Morph." + m.Name));
    Studio().engine.setPreviewPose(pose);
}
void AnimationPanel::NativeTick(float seconds) {
    auto& studio = Studio();
    Sync();
    if (!document) return;
    if ((!studio.engine.preview.active || !studio.engine.preview.owner) && !studio.engine.preview.failed) PreparePreview();
    if (noticeLeft > 0) { noticeLeft -= seconds; if (noticeLeft <= 0) studio.dirty = true; }
    if (playing) { Pose(seconds * playSpeed); studio.dirty = true; } else Pose(0);
}

// ---- What is shown -------------------------------------------------------------
void AnimationPanel::Show(std::shared_ptr<FAnimationDocument> next) {
    player = {};
    document = std::move(next);
    machine.clear();
    spaceIndex = montageIndex = sample = transition = -1;
    canvas->Selected.clear();
    canvas->wantsFrame = true;
    timeline->Selected = -1;
    timeline->Keys.clear();
    timeline->Zoom = timeline->Start = timeline->Scroll = 0;
    time = 0;
    revision = 0;
    shownRows = "?";
    if (document) PreparePreview();
    Studio().dirty = true;
}
void AnimationPanel::Hosts() {
    const std::string state = !document ? "" : !document->isGraph ? "clip" : spaceIndex >= 0 ? "space" : "nodes";
    if (state == hostState) return;
    hostState = state;
    MainHost->ClearChildren();
    LowerHost->ClearChildren();
    if (state == "clip") { MainHost->AddChild(timeline.get()); LowerHost->AddChild(curves.get()); }
    else if (state == "space") MainHost->AddChild(space.get());
    else if (state == "nodes") MainHost->AddChild(canvas.get());
    SetShown(LowerHost, state == "clip");
    RebuildPage();
}
std::string AnimationPanel::SelectedBone() const { return timeline->Selected >= 0 && timeline->Selected < int(timeline->Rows.size()) && timeline->Rows[size_t(timeline->Selected)].Kind == FTimeRow::EKind::Bone ? timeline->Rows[size_t(timeline->Selected)].Name : std::string(); }
void AnimationPanel::DescribeClip() {
    const auto& clip = document->clip;
    auto& rows = timeline->Rows;
    const auto selected = timeline->Selected >= 0 && timeline->Selected < int(rows.size()) ? rows[size_t(timeline->Selected)].Name : std::string();
    rows.clear();
    FTimeRow events{FTimeRow::EKind::Event, "Events", 0, {}, {}, {}};
    for (const auto& n : clip.Notifies) { events.Times.push_back(n.Time); events.Lengths.push_back(n.Length); events.Labels.push_back(n.Name); }
    rows.push_back(std::move(events));
    for (const auto& c : clip.Curves) rows.push_back({FTimeRow::EKind::Curve, c.Name, 0, c.Keys.Times, {}, {}});
    for (size_t b = 0; b < document->skeleton->Num(); ++b) {
        FTimeRow row{FTimeRow::EKind::Bone, document->skeleton->Bones[b].Name, document->skeleton->Depth(int(b)) - 1, {}, {}, {}};
        for (const auto& t : clip.Tracks) if (t.Bone == row.Name) {
            for (const auto* times : {&t.Position.Times, &t.Rotation.Times, &t.Scale.Times}) row.Times.insert(row.Times.end(), times->begin(), times->end());
            std::sort(row.Times.begin(), row.Times.end());
            row.Times.erase(std::unique(row.Times.begin(), row.Times.end(), [](float a, float b) { return std::abs(a - b) < 1e-4f; }), row.Times.end());
        }
        rows.push_back(std::move(row));
    }
    timeline->Selected = -1;
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].Name == selected && !selected.empty()) timeline->Selected = int(i);
    for (auto it = timeline->Keys.begin(); it != timeline->Keys.end();) it = it->first >= int(rows.size()) || it->second >= int(rows[size_t(it->first)].Times.size()) ? timeline->Keys.erase(it) : std::next(it);
    if (timeline->drag != TimelineView::EDrag::Keys) { movedTimes.clear(); for (const auto& row : rows) movedTimes.push_back(row.Times); }
    // ---- Curves of the chosen row ----
    curves->Lines.clear();
    if (timeline->Selected < 0) return;
    const auto& row = rows[size_t(timeline->Selected)];
    if (row.Kind == FTimeRow::EKind::Curve) { if (const auto* c = document->clip.Curve(row.Name)) curves->Lines.push_back({row.Name, Colors::AxisY, c->Keys.Times, c->Keys.Values, [this, name = row.Name](float t) { return Clip().SampleCurve(name, t); }}); }
    else if (row.Kind == FTimeRow::EKind::Bone) if (const auto* t = document->clip.Track(row.Name)) {
        const auto rest = document->skeleton->Bones[size_t(document->skeleton->Find(row.Name))].Rest;
        static const FLinearColor colors[]{Colors::AxisX, Colors::AxisY, Colors::AxisZ};
        for (int axis = 0; axis < 3; ++axis) {
            FCurveLine line;
            line.Name = std::string(1, "XYZ"[axis]);
            line.Color = colors[axis];
            if (curveMode == 0) { line.Times = t->Rotation.Times; for (const auto& q : t->Rotation.Values) line.Values.push_back(Degrees(q)[axis]); }
            else { const auto& keys = curveMode == 1 ? t->Position : t->Scale; line.Times = keys.Times; for (const auto& v : keys.Values) line.Values.push_back(v[axis]); }
            line.Sample = [this, name = row.Name, rest, axis](float at) { const auto* track = Clip().Track(name); if (!track) return 0.f; const auto v = Clip().SampleBone(*track, at, rest); return curveMode == 0 ? Degrees(v.Rotation)[axis] : curveMode == 1 ? v.Position[axis] : v.Scale[axis]; };
            curves->Lines.push_back(std::move(line));
        }
    }
}
void AnimationPanel::Describe() {
    if (!document) return;
    if (!document->isGraph) { DescribeClip(); return; }
    canvas->Nodes.clear();
    canvas->Links.clear();
    const auto problems = document->graph.Problems(document->skeleton.get());
    if (auto* m = Machine()) {
        for (const auto& s : m->States) {
            FNodeView view;
            view.Id = s.Id;
            view.Title = s.Name;
            view.Subtitle = s.Source.empty() ? "Nothing" : Tail(s.Source);
            view.Color = s.Id == m->Entry ? Colors::Rgb(0x4E8A3A) : Colors::Rgb(0x3E6FB0);
            view.Place = {s.Place.x, s.Place.y};
            view.Free = true;
            canvas->Nodes.push_back(std::move(view));
        }
        for (size_t i = 0; i < m->Transitions.size(); ++i) { const auto& t = m->Transitions[i]; canvas->Links.push_back({t.From, 0, t.To, 0, t.Conditions.empty() && !t.AtEnd ? Colors::Danger : Colors::Soft, true, {}}); }
        canvas->SelectedLink = transition;
        return;
    }
    std::set<uint32_t> used;
    for (const auto& l : document->graph.Links) used.insert(l.From);
    for (const auto& n : document->graph.Nodes) {
        const auto* type = FindAnimationNode(n.Type);
        FNodeView view;
        view.Id = n.Id;
        view.Title = n.Type;
        view.Color = CategoryColor(type ? type->Category : "");
        view.Place = {n.Place.x, n.Place.y};
        for (const char* key : {"Clip", "Space", "Machine", "Name", "Bone", "Slot", "By"}) if (const auto& text = n.Values[key].AsString(); !text.empty()) { view.Subtitle = Tail(text); break; }
        if (type) for (size_t i = 0; i < type->Inputs.size(); ++i) view.Inputs.push_back({type->Inputs[i], Colors::Ink, document->graph.LinkTo(n.Id, int(i)) != nullptr, {}});
        if (n.Type != "Output" && n.Type != "Named Pose") view.Outputs.push_back({"Pose", Colors::Ink, used.count(n.Id) != 0, {}});
        for (const auto& [id, text] : problems) if (id == n.Id) { view.Error = text; break; }
        canvas->Nodes.push_back(std::move(view));
    }
    for (const auto& l : document->graph.Links) canvas->Links.push_back({l.From, 0, l.To, l.Input, Colors::Soft});
}
void AnimationPanel::SetKey(int part, int axis, float value) {
    const auto bone = SelectedBone();
    const int index = document && document->skeleton ? document->skeleton->Find(bone) : -1;
    if (index < 0 || document->isGraph) return;
    playing = false;
    auto* t = Clip().Track(bone, true);
    auto now = Clip().SampleBone(*t, time, document->skeleton->Bones[size_t(index)].Rest);
    // A value of the rest pose at the start keeps the rest of the clip as it was.
    if (part == 0) { now.Position[axis] = value; t->Position.Set(time, now.Position); }
    else if (part == 1) { auto d = Degrees(now.Rotation); d[axis] = value; t->Rotation.Set(time, glm::quat(glm::radians(d))); }
    else { now.Scale[axis] = value; t->Scale.Set(time, now.Scale); }
    Changed("pose " + bone + std::to_string(part) + std::to_string(time));
}
void AnimationPanel::ClipRows(std::vector<Field>& fields) {
    const auto number = [&](const char* label, const char* tip, float low, float high, float step, int digits, std::function<float&()> value) {
        auto f = Field::Make(Kind::Number, label, tip);
        f.Range(low, high, step, digits);
        f.Undo = false;
        f.Get = [=](int) { return BppValue(value()); };
        f.Set = [=, name = std::string(label)](int, const BppValue& v) { value() = std::clamp(float(v.AsFloat()), low, high); Changed("number " + name); };
        fields.push_back(std::move(f));
    };
    const auto toggle = [&](const char* label, const char* tip, std::function<bool&()> value) {
        auto f = Field::Make(Kind::Toggle, label, tip);
        f.Undo = false;
        f.Get = [=](int) { return BppValue(value()); };
        f.Set = [=](int, const BppValue& v) { value() = v.AsBool(); Changed(); };
        fields.push_back(std::move(f));
    };
    // ---- The chosen row ----
    const int row = timeline->Selected;
    const auto bone = SelectedBone();
    if (!bone.empty()) {
        fields.push_back(Field::Heading(bone));
        for (int part = 0; part < 3; ++part) {
            static const char* labels[]{"Position", "Rotation", "Scale"};
            auto f = Field::Make(Kind::Vector, labels[part], "At the time of the red line. A change makes a key there");
            f.Range(part == 1 ? -360 : -1000, part == 1 ? 360 : 1000, part == 1 ? 1 : .01, part == 1 ? 1 : 3);
            f.Undo = false;
            f.Get = [=](int axis) { const int b = document->skeleton->Find(bone); if (b < 0) return BppValue(); const auto* t = Clip().Track(bone); const auto now = t ? Clip().SampleBone(*t, time, document->skeleton->Bones[size_t(b)].Rest) : document->skeleton->Bones[size_t(b)].Rest; return BppValue(part == 0 ? now.Position[axis] : part == 1 ? Degrees(now.Rotation)[axis] : now.Scale[axis]); };
            f.Set = [=](int axis, const BppValue& v) { SetKey(part, axis, float(v.AsFloat())); };
            fields.push_back(std::move(f));
        }
        auto mode = Field::Make(Kind::Choice, "Curves of", "What the curves below show");
        mode.Options = {"Rotation", "Position", "Scale"};
        mode.Undo = false;
        mode.Get = [this](int) { return BppValue(curveMode); };
        mode.Set = [this](int, const BppValue& v) { curveMode = std::clamp(int(v.AsInt()), 0, 2); curves->Fit = true; stale = true; Studio().dirty = true; };
        fields.push_back(std::move(mode));
        auto between = Field::Make(Kind::Choice, "Between keys", "How the bone moves from key to key");
        between.Options = {"Straight", "Steps", "Smooth"};
        between.Undo = false;
        between.Get = [=](int) { const auto* t = Clip().Track(bone); return BppValue(t ? int(t->Mode) : 0); };
        between.Set = [=](int, const BppValue& v) { Clip().Track(bone, true)->Mode = EKeyMode(std::clamp(int(v.AsInt()), 0, 2)); Changed(); };
        fields.push_back(std::move(between));
        fields.push_back(Field::Button("Key", "Keep the present pose of this bone at the red line", [] { return std::string("Add key"); }, [=] { if (timeline->OnAdd) timeline->OnAdd(timeline->Selected, time); }));
        fields.push_back(Field::Button("Remove", "The bone rests again", [] { return std::string("Delete all its keys"); }, [=] { auto& t = Clip().Tracks; t.erase(std::remove_if(t.begin(), t.end(), [&](const auto& x) { return x.Bone == bone; }), t.end()); Changed(); }));
    } else if (row >= 0 && row < int(timeline->Rows.size()) && timeline->Rows[size_t(row)].Kind == FTimeRow::EKind::Curve) {
        const auto name = timeline->Rows[size_t(row)].Name;
        fields.push_back(Field::Heading("Curve"));
        auto f = Field::Make(Kind::Text, "Name", "\"Morph.\" and the name of a morph target moves it. Games can read all others");
        f.Undo = false;
        f.Get = [=](int) { return BppValue(name); };
        f.Set = [=](int, const BppValue& v) { if (auto* c = Clip().Curve(name); c && !v.AsString().empty() && !Clip().Curve(v.AsString())) { c->Name = v.AsString(); timeline->Rows[size_t(row)].Name = c->Name; Changed(); } };
        fields.push_back(std::move(f));
        auto value = Field::Make(Kind::Number, "Value", "At the red line. A change makes a key there");
        value.Range(-1000, 1000, .01, 3);
        value.Undo = false;
        value.Get = [=](int) { return BppValue(Clip().SampleCurve(name, time)); };
        value.Set = [=](int, const BppValue& v) { playing = false; if (auto* c = Clip().Curve(name)) { c->Keys.Set(time, float(v.AsFloat())); Changed("value " + std::to_string(time)); } };
        fields.push_back(std::move(value));
        fields.push_back(Field::Button("Remove", "", [] { return std::string("Delete the curve"); }, [=] { auto& c = Clip().Curves; c.erase(std::remove_if(c.begin(), c.end(), [&](const auto& x) { return x.Name == name; }), c.end()); timeline->Selected = -1; Changed(); }));
    }
    // ---- The chosen event ----
    if (timeline->Keys.size() == 1 && timeline->Keys.begin()->first == 0 && timeline->Keys.begin()->second < int(Clip().Notifies.size())) {
        const auto i = size_t(timeline->Keys.begin()->second);
        const auto valid = [this, i] { return i < Clip().Notifies.size(); };
        fields.push_back(Field::Heading("Event"));
        auto f = Field::Make(Kind::Text, "Name", "A game receives this name in OnNotify");
        f.Undo = false;
        f.Get = [=](int) { return BppValue(valid() ? Clip().Notifies[i].Name : std::string()); };
        f.Set = [=](int, const BppValue& v) { if (valid()) { Clip().Notifies[i].Name = v.AsString(); Changed("event name"); } };
        fields.push_back(std::move(f));
        static float none = 0;
        number("Seconds", "Length. 0 is a single moment", 0, 3600, .01f, 2, [=]() -> float& { return valid() ? Clip().Notifies[i].Length : none; });
    }
    fields.push_back(Field::Heading("Animation"));
    number("Length", "In seconds", .02f, 3600, .01f, 2, [this]() -> float& { return Clip().Length; });
    number("Speed", "Of the clip everywhere it is used", -10, 10, .05f, 2, [this]() -> float& { return Clip().Speed; });
    number("Frames", "Per second, for the marks of the time line", 1, 240, 1, 0, [this]() -> float& { return Clip().Rate; });
    toggle("Repeat", "Used when a character plays the clip without a graph", [this]() -> bool& { return Clip().Loop; });
    toggle("Moves the object", "The movement of the first bone moves the character in the world", [this]() -> bool& { return Clip().RootMotion; });
    toggle("Difference", "The clip is added to others by the node Add. Its first frame is the reference", [this]() -> bool& { return Clip().Additive; });
    fields.push_back(Field::Info("Keys", [this] { return std::to_string(Clip().NumKeys()); }));
    fields.push_back(Field::Button("Compress", "Removes keys that others describe well enough", [] { return std::string("Remove spare keys"); }, [this] { const auto removed = Clip().Reduce(); if (removed) Changed(); Studio().Notify("Removed keys: " + std::to_string(removed)); }));
}
void AnimationPanel::GraphRows(std::vector<Field>& fields) {
    auto& graph = Graph();
    const auto text = [&](const std::string& label, const std::string& tip, std::function<std::string()> get, std::function<void(const std::string&)> set) {
        auto f = Field::Make(Kind::Text, label, tip);
        f.Undo = false;
        f.Get = [=](int) { return BppValue(get()); };
        f.Set = [=](int, const BppValue& v) { set(v.AsString()); };
        fields.push_back(std::move(f));
    };
    const auto number = [&](const std::string& label, const std::string& tip, double low, double high, double step, std::function<double()> get, std::function<void(float)> set) {
        auto f = Field::Make(Kind::Number, label, tip);
        f.Range(low, high, step, 2);
        f.Undo = false;
        f.Get = [=](int) { return BppValue(get()); };
        f.Set = [=](int, const BppValue& v) { set(float(v.AsFloat())); };
        fields.push_back(std::move(f));
    };
    const auto toggle = [&](const std::string& label, const std::string& tip, std::function<bool()> get, std::function<void(bool)> set) {
        auto f = Field::Make(Kind::Toggle, label, tip);
        f.Undo = false;
        f.Get = [=](int) { return BppValue(get()); };
        f.Set = [=](int, const BppValue& v) { set(v.AsBool()); };
        fields.push_back(std::move(f));
    };
    using EPick = FAnimationSetting::EKind;
    const auto pick = [&](const std::string& label, const std::string& tip, EPick kind, std::function<std::string()> get, std::function<void(const std::string&)> set) {
        fields.push_back(Field::Button(label, tip, [=] { const auto t = get(); return t.empty() ? std::string("Choose") : Tail(t); }, [=] {
            std::vector<FPickerItem> items{{"None", "", Icon::Close, "", {}}};
            auto& g = Graph();
            if (kind == EPick::Variable) for (const auto& v : g.Variables) items.push_back({v.Name, v.Name, Icon::List, "Variables", {}});
            if (kind == EPick::Clip) for (const auto& i : FAssets::Get().List(EAssetType::Animation, true)) items.push_back({i.Name, i.Name, Icon::Play, "Animations", i.File});
            if (kind == EPick::Space) for (const auto& s : g.Spaces) items.push_back({s.Name, s.Name, Icon::Grid, "Blend spaces", {}});
            if (kind == EPick::Machine) for (const auto& m : g.Machines) items.push_back({m.Name, m.Name, Icon::Layout, "State machines", {}});
            if (kind == EPick::Bone) for (const auto& b : document->skeleton->Bones) items.push_back({b.Name, b.Name, Icon::List, "Bones", {}});
            if (kind == EPick::Text) for (const auto& n : g.Nodes) if (n.Type == "Named Pose") items.push_back({n.Values["Name"].AsString(), n.Values["Name"].AsString(), Icon::List, "Poses", {}});
            Studio().OpenPicker(label, std::move(items), [=](const std::string& chosen) { if (Current() == this) set(chosen); });
        }));
    };
    // ---- Blend space ----
    if (spaceIndex >= 0 && spaceIndex < int(graph.Spaces.size())) {
        const auto s = [this]() -> FBlendSpace& { static FBlendSpace none; auto& all = Graph().Spaces; return spaceIndex >= 0 && spaceIndex < int(all.size()) ? all[size_t(spaceIndex)] : none; };
        fields.push_back(Field::Heading("Blend space"));
        text("Name", "", [=] { return s().Name; }, [=](const std::string& v) { if (v.empty() || Graph().Space(v)) return; const auto old = s().Name; s().Name = v; for (auto& n : Graph().Nodes) if (n.Values["Space"].AsString() == old) n.Values.Set("Space", v); for (auto& m : Graph().Machines) for (auto& st : m.States) if (st.Content == EContent::Space && st.Source == old) st.Source = v; Changed(); });
        pick("Across", "Variable from left to right", EPick::Variable, [=] { return s().X; }, [=](const std::string& v) { s().X = v; Changed(); });
        number("From", "", -10000, 10000, .1, [=] { return double(s().Low.x); }, [=](float v) { s().Low.x = v; Changed("low x"); });
        number("To", "", -10000, 10000, .1, [=] { return double(s().High.x); }, [=](float v) { s().High.x = v; Changed("high x"); });
        pick("Upwards", "Second variable. None makes the space a line", EPick::Variable, [=] { return s().Y; }, [=](const std::string& v) { s().Y = v; Changed(); });
        if (!s().Y.empty()) { number("Bottom", "", -10000, 10000, .1, [=] { return double(s().Low.y); }, [=](float v) { s().Low.y = v; Changed("low y"); }); number("Top", "", -10000, 10000, .1, [=] { return double(s().High.y); }, [=](float v) { s().High.y = v; Changed("high y"); }); }
        number("Follow", "Seconds until a change has arrived", 0, 10, .01, [=] { return double(s().Smooth); }, [=](float v) { s().Smooth = std::max(v, 0.f); Changed("smooth"); });
        if (sample >= 0 && sample < int(s().Samples.size())) {
            const auto i = size_t(sample);
            const auto good = [=] { return i < s().Samples.size(); };
            fields.push_back(Field::Heading("Chosen place"));
            pick("Clip", "", EPick::Clip, [=] { return good() ? s().Samples[i].Clip : std::string(); }, [=](const std::string& v) { if (good()) { s().Samples[i].Clip = v; Changed(); } });
            number("Across", "", -10000, 10000, .1, [=] { return good() ? double(s().Samples[i].Place.x) : 0; }, [=](float v) { if (good()) { s().Samples[i].Place.x = v; Changed("place x"); } });
            if (!s().Y.empty()) number("Upwards", "", -10000, 10000, .1, [=] { return good() ? double(s().Samples[i].Place.y) : 0; }, [=](float v) { if (good()) { s().Samples[i].Place.y = v; Changed("place y"); } });
            fields.push_back(Field::Button("Remove", "", [] { return std::string("Delete this place"); }, [=] { if (good()) { s().Samples.erase(s().Samples.begin() + std::ptrdiff_t(i)); sample = -1; Changed(); } }));
        }
        fields.push_back(Field::Button("Delete", "", [] { return std::string("Delete the blend space"); }, [this] { Graph().Spaces.erase(Graph().Spaces.begin() + spaceIndex); Back(); Changed(); }));
        return;
    }
    // ---- Montage ----
    if (montageIndex >= 0 && montageIndex < int(graph.Montages.size())) {
        const auto m = [this]() -> FMontage& { static FMontage none; auto& all = Graph().Montages; return montageIndex >= 0 && montageIndex < int(all.size()) ? all[size_t(montageIndex)] : none; };
        fields.push_back(Field::Heading("Montage"));
        text("Name", "PlayMontage uses this name", [=] { return m().Name; }, [=](const std::string& v) { if (!v.empty() && !Graph().Montage(v)) { m().Name = v; Changed(); } });
        pick("Clip", "", EPick::Clip, [=] { return m().Clip; }, [=](const std::string& v) { m().Clip = v; Changed(); });
        text("Slot", "The node Slot with this name shows it. Without one it covers the whole body", [=] { return m().Slot; }, [=](const std::string& v) { m().Slot = v; Changed("slot"); });
        number("Fade in", "", 0, 60, .01, [=] { return double(m().BlendIn); }, [=](float v) { m().BlendIn = std::max(v, 0.f); Changed("in"); });
        number("Fade out", "", 0, 60, .01, [=] { return double(m().BlendOut); }, [=](float v) { m().BlendOut = std::max(v, 0.f); Changed("out"); });
        number("Speed", "", .01, 100, .05, [=] { return double(m().Rate); }, [=](float v) { m().Rate = std::max(v, .01f); Changed("rate"); });
        for (size_t i = 0; i < m().Sections.size(); ++i) {
            const auto good = [=] { return i < m().Sections.size(); };
            fields.push_back(Field::Heading("Section " + std::to_string(i + 1)));
            text("Name", "", [=] { return good() ? m().Sections[i].Name : std::string(); }, [=](const std::string& v) { if (good()) { m().Sections[i].Name = v; Changed("section"); } });
            number("Begins at", "Seconds", 0, 3600, .01, [=] { return good() ? double(m().Sections[i].Start) : 0; }, [=](float v) { if (good()) { m().Sections[i].Start = std::max(v, 0.f); Changed("start"); } });
            text("Next", "Section that follows. Its own name repeats it, empty ends the montage", [=] { return good() ? m().Sections[i].Next : std::string(); }, [=](const std::string& v) { if (good()) { m().Sections[i].Next = v; Changed("next"); } });
        }
        fields.push_back(Field::Button("Sections", "", [] { return std::string("Add a section"); }, [=] { m().Sections.push_back({"Section " + std::to_string(m().Sections.size() + 1), m().Sections.empty() ? 0 : m().Sections.back().Start + .5f, ""}); Changed(); }));
        fields.push_back(Field::Button("Preview", "", [] { return std::string("Play"); }, [=] { playing = true; if (!player.PlayMontage(m())) Studio().Notify("Choose a clip first"); }));
        fields.push_back(Field::Button("Delete", "", [] { return std::string("Delete the montage"); }, [this] { Graph().Montages.erase(Graph().Montages.begin() + montageIndex); Back(); Changed(); }));
        return;
    }
    // ---- State or transition ----
    if (auto* m = Machine()) {
        const auto id = canvas->Selected.size() == 1 ? *canvas->Selected.begin() : 0;
        if (transition >= 0 && transition < int(m->Transitions.size())) {
            const auto i = size_t(transition);
            const auto t = [this, i]() -> FAnimationTransition& { static FAnimationTransition none; auto* m = Machine(); return m && i < m->Transitions.size() ? m->Transitions[i] : none; };
            const auto *from = m->Find(t().From), *to = m->Find(t().To);
            fields.push_back(Field::Heading((from ? from->Name : "Any") + "  >  " + (to ? to->Name : "?")));
            number("Seconds", "Length of the change", 0, 60, .01, [=] { return double(t().Blend); }, [=](float v) { t().Blend = std::max(v, 0.f); Changed("blend"); });
            toggle("At the end", "Wait until the clip of the state is over", [=] { return t().AtEnd; }, [=](bool v) { t().AtEnd = v; Changed(); });
            toggle("From everywhere", "Possible in every state", [=] { return !t().From; }, [=](bool v) { t().From = v ? 0 : Machine()->Entry; Changed(); });
            for (size_t c = 0; c < t().Conditions.size(); ++c) {
                const auto q = [=]() -> FAnimationCondition& { static FAnimationCondition none; return c < t().Conditions.size() ? t().Conditions[c] : none; };
                fields.push_back(Field::Heading("Condition " + std::to_string(c + 1)));
                pick("Variable", "", EPick::Variable, [=] { return q().Variable; }, [=](const std::string& v) { if (v.empty()) t().Conditions.erase(t().Conditions.begin() + std::ptrdiff_t(c)); else { q().Variable = v; for (const auto& known : Graph().Variables) if (known.Name == v && known.Kind != FAnimationVariable::EKind::Number && q().Test < ETest::On) q().Test = ETest::On; } Changed(); });
                auto f = Field::Make(Kind::Choice, "Test", "");
                for (int k = 0; k < 6; ++k) f.Options.push_back(TestName(ETest(k)));
                f.Undo = false;
                f.Get = [=](int) { return BppValue(int(q().Test)); };
                f.Set = [=](int, const BppValue& v) { q().Test = ETest(std::clamp(int(v.AsInt()), 0, 5)); Changed(); };
                fields.push_back(std::move(f));
                number("Value", "", -1e6, 1e6, .1, [=] { return double(q().Value); }, [=](float v) { q().Value = v; Changed("condition"); });
                fields.back().When([=] { return q().Test < ETest::On; });
            }
            fields.push_back(Field::Button("Conditions", "All of them have to be true", [] { return std::string("Add a condition"); }, [=] { if (Graph().Variables.empty()) { Studio().Notify("Add a variable on the page of the nodes first"); return; } const auto& v = Graph().Variables[0]; t().Conditions.push_back({v.Kind == FAnimationVariable::EKind::Number ? ETest::Greater : ETest::On, v.Name, 0}); t().AtEnd = false; Changed(); }));
            fields.push_back(Field::Button("Delete", "", [] { return std::string("Delete the transition"); }, [=] { if (auto* m = Machine(); m && i < m->Transitions.size()) m->Transitions.erase(m->Transitions.begin() + std::ptrdiff_t(i)); transition = -1; Changed(); }));
        } else if (m->Find(id)) {
            const auto s = [this, id]() -> FAnimationState& { static FAnimationState none; auto* m = Machine(); auto* f = m ? m->Find(id) : nullptr; return f ? *f : none; };
            fields.push_back(Field::Heading("State"));
            text("Name", "", [=] { return s().Name; }, [=](const std::string& v) { s().Name = v; Changed("state name"); });
            auto f = Field::Make(Kind::Choice, "Shows", "A pose is a node Named Pose with other nodes behind it");
            f.Options = {"Clip", "Blend space", "Pose"};
            f.Undo = false;
            f.Get = [=](int) { return BppValue(int(s().Content)); };
            f.Set = [=](int, const BppValue& v) { s().Content = EContent(std::clamp(int(v.AsInt()), 0, 2)); s().Source.clear(); Changed(); };
            fields.push_back(std::move(f));
            pick("Source", "", s().Content == EContent::Clip ? EPick::Clip : s().Content == EContent::Space ? EPick::Space : EPick::Text, [=] { return s().Source; }, [=](const std::string& v) { s().Source = v; Changed(); });
            number("Speed", "", -100, 100, .05, [=] { return double(s().Speed); }, [=](float v) { s().Speed = v; Changed("state speed"); });
            pick("Speed by", "Variable that is multiplied with the speed", EPick::Variable, [=] { return s().SpeedBy; }, [=](const std::string& v) { s().SpeedBy = v; Changed(); });
            toggle("Repeat", "", [=] { return s().Loop; }, [=](bool v) { s().Loop = v; Changed(); });
            fields.push_back(Field::Button("Start", "The machine begins with this state", [=] { return Machine() && Machine()->Entry == id ? std::string("First state") : std::string("Make it the first state"); }, [=] { if (auto* m = Machine()) { m->Entry = id; Changed(); } }));
        } else {
            fields.push_back(Field::Heading("State machine"));
            text("Name", "", [this] { return machine; }, [this](const std::string& v) { auto* m = Machine(); if (!m || v.empty() || Graph().Machine(v)) return; const auto old = m->Name; m->Name = v; for (auto& n : Graph().Nodes) if (n.Values["Machine"].AsString() == old) n.Values.Set("Machine", v); machine = v; Changed(); });
            fields.push_back(Field::Info("Now", [this] { return player.StateOf(machine); }, "Present state in the preview"));
            fields.push_back(Field::Info("Hint", [] { return std::string("Pull from the lower edge of a state to another one"); }, "This makes a transition. Click its line to change it"));
        }
    } else if (const auto id = canvas->Selected.size() == 1 ? *canvas->Selected.begin() : 0; const auto* node = graph.Find(id)) {
        const auto* type = FindAnimationNode(node->Type);
        fields.push_back(Field::Heading(node->Type));
        const auto v = [this, id]() -> FJson& { static FJson none; auto* n = Graph().Find(id); return n ? n->Values : none; };
        if (type) for (const auto& s : type->Settings) {
            const auto name = s.Name;
            if (s.Kind == EPick::Number) number(s.Label, s.Tooltip, -10000, 10000, .05, [=] { return v()[name.c_str()].AsNumber(double(s.Default.x)); }, [=](float x) { v().Set(name, double(x)); Changed("node " + name); });
            else if (s.Kind == EPick::Toggle) toggle(s.Label, s.Tooltip, [=] { return v()[name.c_str()].AsBool(s.Default.x > .5f); }, [=](bool x) { v().Set(name, x); Changed(); });
            else if (s.Kind == EPick::Text) text(s.Label, s.Tooltip, [=] { return v()[name.c_str()].AsString(); }, [=](const std::string& x) { v().Set(name, x); Changed("node " + name); });
            else if (s.Kind == EPick::Vector) {
                auto f = Field::Make(Kind::Vector, s.Label, s.Tooltip);
                f.Range(-360, 360, .05, 2);
                f.Undo = false;
                f.Get = [=](int i) { return BppValue(v()[name.c_str()][size_t(i)].AsNumber(double(s.Default[i]))); };
                f.Set = [=](int i, const BppValue& x) { auto a = FJson::Array(); for (int k = 0; k < 3; ++k) a.Add(k == i ? double(x.AsFloat()) : v()[name.c_str()][size_t(k)].AsNumber(double(s.Default[k]))); v().Set(name, a); Changed("node " + name); };
                fields.push_back(std::move(f));
            } else pick(s.Label, s.Tooltip, s.Kind, [=] { return v()[name.c_str()].AsString(); }, [=](const std::string& x) { if (x.empty()) v().Remove(name); else v().Set(name, x); Changed(); });
        }
        if (type && !type->Tooltip.empty()) fields.push_back(Field::Info("About", [t = type->Tooltip] { return t; }, type->Tooltip));
        if (node->Type == "State Machine" && graph.Machine(node->Values["Machine"].AsString())) fields.push_back(Field::Button("States", "", [] { return std::string("Open"); }, [=] { OpenMachine(v()["Machine"].AsString()); }));
    }
    // ---- Variables, always visible, because they drive the preview ----
    fields.push_back(Field::Heading("Variables"));
    for (const auto& variable : graph.Variables) {
        const auto name = variable.Name;
        if (variable.Kind == FAnimationVariable::EKind::Number) number(name, "Only for the preview. A game sets it with SetNumber", -10000, 10000, .05, [=] { return double(player.GetNumber(name)); }, [=](float v) { player.SetNumber(name, v); playing = true; });
        else if (variable.Kind == FAnimationVariable::EKind::Toggle) toggle(name, "Only for the preview. A game sets it with SetToggle", [=] { return player.GetNumber(name) > .5f; }, [=](bool v) { player.SetToggle(name, v); playing = true; });
        else if (variable.Kind == FAnimationVariable::EKind::Trigger) fields.push_back(Field::Button(name, "A game uses SetTrigger", [] { return std::string("Fire"); }, [=] { player.SetTrigger(name); playing = true; }));
        else {
            auto f = Field::Make(Kind::Vector, name, "A place of the world for the preview. A game sets it with SetPlace");
            f.Range(-100, 100, .05, 2);
            f.Undo = false;
            const auto place = std::make_shared<glm::vec3>(0, 1, 2);
            f.Get = [=](int i) { return BppValue((*place)[i]); };
            f.Set = [=](int i, const BppValue& v) { (*place)[i] = float(v.AsFloat()); player.SetPlace(name, *place); playing = true; };
            fields.push_back(std::move(f));
        }
    }
    fields.push_back(Field::Button("Variable", "", [] { return std::string("Add or remove"); }, [this] {
        std::vector<FPickerItem> items{{"Number", "0", Icon::Add, "New", "For example the speed"}, {"Toggle", "1", Icon::Add, "New", "On or off"}, {"Trigger", "2", Icon::Add, "New", "On until a transition used it, for example a jump"}, {"Place", "3", Icon::Add, "New", "A point of the world for hands, feet and eyes"}};
        for (const auto& v : Graph().Variables) items.push_back({v.Name, "-" + v.Name, Icon::Delete, "Remove", {}});
        Studio().OpenPicker("Variables", std::move(items), [this](const std::string& chosen) {
            if (Current() != this) return;
            auto& all = Graph().Variables;
            if (chosen[0] == '-') all.erase(std::remove_if(all.begin(), all.end(), [&](const auto& v) { return v.Name == chosen.substr(1); }), all.end());
            else {
                static const char* names[]{"Speed", "Moving", "Jump", "Target"};
                const int kind = chosen[0] - '0';
                std::string name = names[kind];
                for (int k = 2; std::any_of(all.begin(), all.end(), [&](const auto& v) { return v.Name == name; }); ++k) name = std::string(names[kind]) + " " + std::to_string(k);
                all.push_back({name, FAnimationVariable::EKind(kind), 0});
            }
            Changed();
        });
    }));
    for (size_t i = 0; i < graph.Variables.size(); ++i) { const auto old = graph.Variables[i].Name; text("Name of " + std::to_string(i + 1), "Uses of the variable follow", [=] { return i < Graph().Variables.size() ? Graph().Variables[i].Name : std::string(); }, [=](const std::string& v) {
        auto& g = Graph();
        if (v.empty() || i >= g.Variables.size() || std::any_of(g.Variables.begin(), g.Variables.end(), [&](const auto& o) { return o.Name == v; })) return;
        const auto before = g.Variables[i].Name;
        g.Variables[i].Name = v;
        for (auto& n : g.Nodes) for (const char* key : {"By", "SpeedBy", "Target"}) if (n.Values[key].AsString() == before) n.Values.Set(key, v);
        for (auto& m : g.Machines) { for (auto& s : m.States) if (s.SpeedBy == before) s.SpeedBy = v; for (auto& t : m.Transitions) for (auto& c : t.Conditions) if (c.Variable == before) c.Variable = v; }
        for (auto& s : g.Spaces) { if (s.X == before) s.X = v; if (s.Y == before) s.Y = v; }
        Changed("variable name");
    }); }
    if (machine.empty() && canvas->Selected.empty()) {
        fields.push_back(Field::Heading("Parts"));
        for (size_t i = 0; i < graph.Machines.size(); ++i) fields.push_back(Field::Button("Machine", "Open its states", [=] { return i < Graph().Machines.size() ? Graph().Machines[i].Name : std::string(); }, [=] { if (i < Graph().Machines.size()) OpenMachine(Graph().Machines[i].Name); }));
        for (size_t i = 0; i < graph.Spaces.size(); ++i) fields.push_back(Field::Button("Blend space", "Open", [=] { return i < Graph().Spaces.size() ? Graph().Spaces[i].Name : std::string(); }, [=] { OpenSpace(int(i)); }));
        for (size_t i = 0; i < graph.Montages.size(); ++i) fields.push_back(Field::Button("Montage", "Open", [=] { return i < Graph().Montages.size() ? Graph().Montages[i].Name : std::string(); }, [=] { OpenMontage(int(i)); }));
        fields.push_back(Field::Button("New part", "", [] { return std::string("Machine, blend space or montage"); }, [this] {
            Studio().OpenPicker("New part", {{"State machine", "m", Icon::Layout, "New", "States and the ways between them"}, {"Blend space", "s", Icon::Grid, "New", "Clips by one or two variables, for example walking and running"}, {"Montage", "o", Icon::Play, "New", "A clip that the game starts, for example an attack"}}, [this](const std::string& kind) {
                if (Current() != this) return;
                auto& g = Graph();
                const auto free = [&](const std::string& base, auto exists) { auto name = base; for (int k = 2; exists(name); ++k) name = base + " " + std::to_string(k); return name; };
                if (kind == "m") { const auto name = free("Machine", [&](const auto& n) { return g.Machine(n) != nullptr; }); g.Machines.push_back({name, 0, {}, {}}); Changed(); OpenMachine(name); }
                else if (kind == "s") { FBlendSpace s; s.Name = free("Blend space", [&](const auto& n) { return g.Space(n) != nullptr; }); s.X = g.Variables.empty() ? "" : g.Variables[0].Name; g.Spaces.push_back(s); Changed(); OpenSpace(int(g.Spaces.size()) - 1); }
                else { FMontage m; m.Name = free("Montage", [&](const auto& n) { return g.Montage(n) != nullptr; }); g.Montages.push_back(m); Changed(); OpenMontage(int(g.Montages.size()) - 1); }
            });
        }));
    }
}
void AnimationPanel::BuildRows() {
    std::string key = !document ? "" : document->name + "|" + machine + "|" + std::to_string(spaceIndex) + "|" + std::to_string(montageIndex) + "|" + std::to_string(sample) + "|" + std::to_string(transition);
    if (document && document->isGraph) {
        for (const auto id : canvas->Selected) key += "," + std::to_string(id);
        const auto& g = document->graph;
        key += "v";
        for (const auto& v : g.Variables) key += char('0' + int(v.Kind)) + (canvas->Selected.empty() || true ? std::string("|") : v.Name);
        key += std::to_string(g.Machines.size()) + "," + std::to_string(g.Spaces.size()) + "," + std::to_string(g.Montages.size());
        if (spaceIndex >= 0 && spaceIndex < int(g.Spaces.size())) key += g.Spaces[size_t(spaceIndex)].Y.empty() ? "1" : "2";
        if (montageIndex >= 0 && montageIndex < int(g.Montages.size())) key += std::to_string(g.Montages[size_t(montageIndex)].Sections.size());
        if (auto* m = Machine()) { if (transition >= 0 && transition < int(m->Transitions.size())) { key += "c" + std::to_string(m->Transitions[size_t(transition)].Conditions.size()) + ">" + std::to_string(m->Transitions[size_t(transition)].From); } else if (canvas->Selected.size() == 1) if (const auto* s = m->Find(*canvas->Selected.begin())) key += "k" + std::to_string(int(s->Content)); }
    } else if (document) { key += "r" + std::to_string(timeline->Selected) + (timeline->Selected >= 0 && timeline->Selected < int(timeline->Rows.size()) ? timeline->Rows[size_t(timeline->Selected)].Name : ""); if (timeline->Keys.size() == 1) key += "e" + std::to_string(timeline->Keys.begin()->first) + "," + std::to_string(timeline->Keys.begin()->second); }
    if (key == shownRows) return;
    shownRows = key;
    std::vector<Field> fields;
    if (document) { if (document->isGraph) GraphRows(fields); else ClipRows(fields); }
    list.Build(Rows, fields);
    RebuildPage();
}
void AnimationPanel::Sync() {
    Hosts();
    if (document && (stale || revision != document->revision)) {
        stale = false;
        const bool changed = revision != 0 && revision != document->revision;
        revision = document->revision;
        Describe();
        // The preview goes on with the new version. A graph starts again, because its nodes may be other ones.
        if (document->isGraph && changed) {
            std::vector<std::pair<std::string, float>> kept;
            for (const auto& v : document->graph.Variables) if (v.Kind == FAnimationVariable::EKind::Number || v.Kind == FAnimationVariable::EKind::Toggle) kept.emplace_back(v.Name, player.GetNumber(v.Name));
            auto graph = std::make_shared<FAnimationGraph>(document->graph);
            FAnimationAssets::Get().Preload(*graph);
            player.Setup(player.Skeleton(), graph, LoadClip, LoadSkeleton);
            for (const auto& [name, value] : kept) player.SetNumber(name, value);
        }
    }
    if (document && !document->isGraph) {
        timeline->Length = curves->Length = Length();
        timeline->Time = curves->Time = time;
        timeline->Rate = curves->Rate = document->clip.Rate;
    } else if (document) {
        if (auto* m = Machine()) { const auto now = player.StateOf(machine); for (auto& n : canvas->Nodes) { const auto* s = m->Find(n.Id); n.Active = s && s->Name == now && !now.empty(); } canvas->SelectedLink = transition; }
        if (spaceIndex >= 0 && spaceIndex < int(document->graph.Spaces.size())) {
            const auto& s = document->graph.Spaces[size_t(spaceIndex)];
            space->Low = s.Low; space->High = s.High; space->Line = s.Y.empty(); space->X = s.X; space->Y = s.Y; space->Selected = sample;
            space->Value = {player.GetNumber(s.X), s.Y.empty() ? 0 : player.GetNumber(s.Y)};
            const auto weights = s.Weights(space->Value);
            space->Points.clear();
            for (size_t i = 0; i < s.Samples.size(); ++i) space->Points.push_back({Tail(s.Samples[i].Clip), s.Samples[i].Place, weights[i]});
        }
    }
    BuildRows();
}
void AnimationPanel::OnRefresh() {
    if (document && !document->isGraph) timeline->Time = curves->Time = time;
    list.Refresh(232);
    NameText->Text = document ? document->name + (document->Unsaved() ? " *" : "") : "Choose an animation";
    SaveButton->SetIsEnabled(document && document->Unsaved() && document->file);
    PlayIcon->SetIcon(playing ? Icon::Pause : Icon::Play);
    SetActive(LoopButton, loop);
    SetActive(BonesButton, bonesOnly);
    if (!SpeedBox->bHasKeyboardFocus) SpeedBox->SetValue(playSpeed);
    const bool inside = document && document->isGraph && (!machine.empty() || spaceIndex >= 0 || montageIndex >= 0);
    SetShown(BackButton, inside);
    if (inside) BackText->Text = !machine.empty() ? machine : spaceIndex >= 0 && spaceIndex < int(document->graph.Spaces.size()) ? document->graph.Spaces[size_t(spaceIndex)].Name : montageIndex >= 0 && montageIndex < int(document->graph.Montages.size()) ? document->graph.Montages[size_t(montageIndex)].Name : "Back";
    const auto& preview = Studio().engine.preview;
    SetShown(PreviewPicture, document && preview.active && preview.owner == this && preview.texture != UINT32_MAX);
    PreviewPicture->ColorAndOpacity.R = float(preview.texture);
    std::string text = noticeLeft > 0 ? eventText : std::string();
    if (text.empty() && document && document->isGraph) if (const auto problems = document->graph.Problems(document->skeleton.get()); !problems.empty()) text = problems[0].second + (problems.size() > 1 ? "  (" + std::to_string(problems.size()) + ")" : "");
    Notice->Text = text;
}
void AnimationPanel::AddThing() {
    if (!document) { ChooseNew(); return; }
    if (document->isGraph) {
        if (spaceIndex >= 0) { auto& s = Graph().Spaces[size_t(spaceIndex)]; s.Samples.push_back({"", (s.Low + s.High) * .5f}); sample = int(s.Samples.size()) - 1; Changed(); return; }
        if (montageIndex >= 0) return;
        const auto& a = canvas->area;
        OpenNodeMenu(canvas->ToGraph({a.X + a.Width * .4f, a.Y + a.Height * .4f}), 0);
        return;
    }
    std::vector<FPickerItem> items{{"Event", "e", Icon::Info, "New", "Tells the game that something happens now, for example a step"}, {"Curve", "c", Icon::Chart, "New", "A number over time that the game can read"}};
    if (const auto& skin = Studio().engine.preview.object.skin) for (const auto& m : skin->Morphs) if (!Clip().Curve("Morph." + m.Name)) items.push_back({m.Name, "m" + m.Name, Icon::Chart, "Morph targets", {}});
    Studio().OpenPicker("Add", std::move(items), [this](const std::string& chosen) {
        if (Current() != this || !document || document->isGraph) return;
        if (chosen == "e") { Clip().Notifies.push_back({"Event " + std::to_string(Clip().Notifies.size() + 1), time, 0}); Changed(); return; }
        auto name = chosen[0] == 'm' ? "Morph." + chosen.substr(1) : std::string("Curve");
        for (int k = 2; Clip().Curve(name); ++k) name = "Curve " + std::to_string(k);
        Clip().Curve(name, true)->Keys.Set(0, 0);
        Changed();
    });
}
void AnimationPanel::OpenNodeMenu(FVector2D place, uint32_t from) {
    if (!document || !document->isGraph) return;
    const auto at = glm::round(glm::vec2(place.X, place.Y) / 10.f) * 10.f;
    if (Machine()) {
        std::vector<FPickerItem> items{{"Empty state", "", Icon::Add, "New", {}}};
        for (const auto& s : Graph().Spaces) items.push_back({s.Name, "s" + s.Name, Icon::Grid, "Blend spaces", {}});
        for (const auto& i : FAssets::Get().List(EAssetType::Animation, true)) items.push_back({i.Name, "c" + i.Name, Icon::Play, "Animations", i.File});
        for (const auto& n : Graph().Nodes) if (n.Type == "Named Pose") items.push_back({n.Values["Name"].AsString(), "p" + n.Values["Name"].AsString(), Icon::List, "Poses", {}});
        Studio().OpenPicker("Add a state", std::move(items), [=](const std::string& chosen) {
            auto* m = Current() == this ? Machine() : nullptr;
            if (!m) return;
            FAnimationState s;
            s.Id = 1;
            for (const auto& o : m->States) s.Id = std::max(s.Id, o.Id + 1);
            s.Source = chosen.empty() ? "" : chosen.substr(1);
            s.Content = chosen.empty() || chosen[0] == 'c' ? EContent::Clip : chosen[0] == 's' ? EContent::Space : EContent::Pose;
            s.Name = s.Source.empty() ? "State " + std::to_string(s.Id) : Tail(s.Source);
            s.Place = at;
            m->States.push_back(s);
            if (!m->Find(m->Entry)) m->Entry = s.Id;
            if (from) { m->Transitions.push_back({from, s.Id, .2f, {}, true}); }
            canvas->Selected = {s.Id};
            Changed();
        });
        return;
    }
    std::vector<FPickerItem> items;
    for (const auto& type : AnimationNodeTypes()) if (type.Name != "Output" && (!from || !type.Inputs.empty())) items.push_back({type.Name, type.Name, "", type.Category, type.Tooltip});
    Studio().OpenPicker("Add a node", std::move(items), [=](const std::string& chosen) {
        if (Current() != this || !document || !document->isGraph) return;
        const auto id = Graph().Add(chosen, at);
        if (!id) return;
        if (from) if (const auto problem = Graph().Connect(from, id, 0); !problem.empty()) Studio().Notify(problem, Slate::ENotification::Warning);
        canvas->Selected = {id};
        Changed();
    });
}

// ---- Mouse on the preview ----------------------------------------------------
int AnimationPanel::BoneAt(FVector2D place) const {
    const auto r = Studio().Areas().GeometryOf(PreviewPicture);
    const auto& preview = Studio().engine.preview;
    const auto matrix = preview.Matrix();
    float best = 14;
    int found = -1;
    const auto& bones = player.Object();
    for (size_t b = 0; b < bones.size(); ++b) {
        const auto p = matrix * glm::vec4(bones[b].Position, 1);
        if (p.w <= 0) continue;
        const glm::vec2 at(r.X + (p.x / p.w * .5f + .5f) * r.Width, r.Y + (p.y / p.w * .5f + .5f) * r.Height);
        if (const float d = glm::length(at - glm::vec2(place.X, place.Y)); d < best) { best = d; found = int(b); }
    }
    return found;
}
BPP::FReply AnimationPanel::OnMouseButtonDown(const FPointerEvent& e) {
    // The other editor that uses the small picture gives it away with a click.
    if (document && Studio().engine.preview.owner != this) PreparePreview();
    if (e.Button != 0 || !PreviewPicture->IsVisible() || !Studio().Areas().GeometryOf(PreviewPicture).Contains(e.Position)) return AreaPanel::OnMouseButtonDown(e);
    turning = true;
    moved = false;
    turnFrom = e.Position;
    return FReply::Handled().CaptureMouse();
}
BPP::FReply AnimationPanel::OnMouseMove(const FPointerEvent& e) {
    if (!turning) return AreaPanel::OnMouseMove(e);
    if (std::abs(e.Position.X - turnFrom.X) + std::abs(e.Position.Y - turnFrom.Y) > 2) moved = true;
    auto& preview = Studio().engine.preview;
    preview.yaw -= (e.Position.X - turnFrom.X) * .012f;
    preview.pitch = std::clamp(preview.pitch + (e.Position.Y - turnFrom.Y) * .012f, -1.5f, 1.5f);
    turnFrom = e.Position;
    Studio().dirty = true;
    return FReply::Handled();
}
BPP::FReply AnimationPanel::OnMouseButtonUp(const FPointerEvent& e) {
    if (!std::exchange(turning, false)) return AreaPanel::OnMouseButtonUp(e);
    // A click chooses the bone below the mouse.
    if (!moved && document && !document->isGraph) if (const int b = BoneAt(e.Position); b >= 0) {
        const auto& name = player.Skeleton()->Bones[size_t(b)].Name;
        for (size_t i = 0; i < timeline->Rows.size(); ++i) if (timeline->Rows[i].Kind == FTimeRow::EKind::Bone && timeline->Rows[i].Name == name) { timeline->Selected = int(i); timeline->Reveal(int(i)); curves->Fit = true; stale = true; Studio().dirty = true; }
    }
    return FReply::Handled();
}
BPP::FReply AnimationPanel::OnMouseWheel(const FPointerEvent& e) {
    if (!PreviewPicture->IsVisible() || !Studio().Areas().GeometryOf(PreviewPicture).Contains(e.Position)) return AreaPanel::OnMouseWheel(e);
    auto& distance = Studio().engine.preview.distance;
    distance = std::clamp(distance * std::pow(.88f, e.WheelDelta), .02f, 100.f);
    Studio().dirty = true;
    return FReply::Handled();
}
