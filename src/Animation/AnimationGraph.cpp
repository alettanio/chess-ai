#include "Animation/AnimationGraph.hpp"
#include <algorithm>
#include <cmath>

using ESet = FAnimationSetting::EKind;
namespace {
FAnimationSetting Setting(const char* name, const char* label, ESet kind, glm::vec3 value = {}, const char* tip = "") { return {name, label, tip, kind, value}; }
const FAnimationSetting Amount = Setting("Amount", "Amount", ESet::Number, glm::vec3(1), "0 has no effect"), By = Setting("By", "Multiplied with", ESet::Variable, {}, "Variable that a game sets");
std::vector<FAnimationNodeType> MakeTypes() {
    std::vector<FAnimationNodeType> t;
    t.push_back({"Output", "Result", "The pose of the character", {"Pose"}, {}});
    t.push_back({"Clip", "Poses", "Plays one animation", {}, {Setting("Clip", "Clip", ESet::Clip), Setting("Speed", "Speed", ESet::Number, glm::vec3(1)), Setting("SpeedBy", "Speed by", ESet::Variable), Setting("Loop", "Repeat", ESet::Toggle, glm::vec3(1))}});
    t.push_back({"Blend Space", "Poses", "Mixes the clips of a blend space by one or two variables", {}, {Setting("Space", "Blend space", ESet::Space), Setting("Speed", "Speed", ESet::Number, glm::vec3(1))}});
    t.push_back({"State Machine", "Poses", "Plays the present state of a machine", {}, {Setting("Machine", "Machine", ESet::Machine)}});
    t.push_back({"Rest Pose", "Poses", "The pose of the skeleton without animation", {}, {}});
    t.push_back({"Named Pose", "Poses", "Gives a pose a name, so states can show it", {"Pose"}, {Setting("Name", "Name", ESet::Text)}});
    t.push_back({"Blend", "Mixing", "0 is the first pose, 1 the second", {"A", "B"}, {Amount, By}});
    t.push_back({"Blend By Toggle", "Mixing", "Fades between two poses when a variable changes", {"Off", "On"}, {Setting("By", "Variable", ESet::Variable), Setting("Time", "Seconds", ESet::Number, glm::vec3(.2f))}});
    t.push_back({"Add", "Mixing", "Adds the difference that a clip makes, for example breathing or recoil", {"Pose", "Difference"}, {Amount, By}});
    t.push_back({"Layer", "Mixing", "The second pose for one part of the body, for example everything above the hips", {"Pose", "Layer"}, {Setting("Bone", "From bone", ESet::Bone), Setting("Falloff", "Soft bones", ESet::Number, {}, "So many bones take part only a little"), Amount, By}});
    t.push_back({"Slot", "Mixing", "Shows montages that a game starts", {"Pose"}, {Setting("Slot", "Name", ESet::Text)}});
    t.push_back({"Look At", "Bones", "Turns a bone to a place of the world", {"Pose"}, {Setting("Bone", "Bone", ESet::Bone), Setting("Target", "Place", ESet::Variable), Setting("Forward", "Forward", ESet::Vector, {0, 0, 1}, "Where the character looks in the rest pose"), Setting("Limit", "Largest angle", ESet::Number, glm::vec3(80)), Amount, By}});
    t.push_back({"Two Bone IK", "Bones", "A hand or foot reaches a place of the world", {"Pose"}, {Setting("Bone", "Hand or foot", ESet::Bone), Setting("Target", "Place", ESet::Variable), Setting("Pole", "Bend towards", ESet::Vector, {}, "0 keeps the direction of the animation"), Amount, By}});
    t.push_back({"Chain IK", "Bones", "A tail or tentacle reaches a place of the world", {"Pose"}, {Setting("Bone", "Last bone", ESet::Bone), Setting("Links", "Bones above", ESet::Number, glm::vec3(4)), Setting("Target", "Place", ESet::Variable), Amount, By}});
    t.push_back({"Foot IK", "Bones", "Feet stand on uneven ground", {"Pose"}, {Setting("Left", "Left foot", ESet::Bone), Setting("Right", "Right foot", ESet::Bone), Setting("Reach", "Largest step", ESet::Number, glm::vec3(.45f), "Height of the ground above or below the character"), Amount, By}});
    t.push_back({"Turn Bone", "Bones", "Turns a bone by hand, by a variable or as a wave", {"Pose"}, {Setting("Bone", "Bone", ESet::Bone), Setting("Turn", "Degrees", ESet::Vector), By, Setting("Wave", "Waves per second", ESet::Number, {}, "0 is a fixed angle")}});
    return t;
}
constexpr float Tiny = 1e-6f;
}
const std::vector<FAnimationNodeType>& AnimationNodeTypes() { static const auto types = MakeTypes(); return types; }
const FAnimationNodeType* FindAnimationNode(const std::string& name) { for (const auto& t : AnimationNodeTypes()) if (t.Name == name) return &t; return nullptr; }

// ---- Graph -----------------------------------------------------------------
FAnimationGraph FAnimationGraph::Create(const std::string& skeleton) {
    FAnimationGraph g;
    g.Skeleton = skeleton;
    const auto out = g.Add("Output", {520, 80}), machine = g.Add("State Machine", {240, 80});
    g.Machines.push_back({"Movement", 0, {}, {}});
    g.Find(machine)->Values.Set("Machine", "Movement");
    g.Connect(machine, out, 0);
    return g;
}
FAnimationNode* FAnimationGraph::Find(uint32_t id) { for (auto& n : Nodes) if (n.Id == id) return &n; return nullptr; }
uint32_t FAnimationGraph::Add(const std::string& type, glm::vec2 place) {
    if (!FindAnimationNode(type) || (type == "Output" && std::any_of(Nodes.begin(), Nodes.end(), [](const auto& n) { return n.Type == "Output"; }))) return 0;
    FAnimationNode n;
    n.Id = 1;
    for (const auto& o : Nodes) n.Id = std::max(n.Id, o.Id + 1);
    n.Type = type;
    n.Place = place;
    if (type == "Slot") n.Values.Set("Slot", "Body");
    if (type == "Named Pose") n.Values.Set("Name", "Pose " + std::to_string(n.Id));
    Nodes.push_back(std::move(n));
    return Nodes.back().Id;
}
bool FAnimationGraph::Remove(uint32_t id) {
    const auto* n = Find(id);
    if (!n || n->Type == "Output") return false;
    Links.erase(std::remove_if(Links.begin(), Links.end(), [&](const auto& l) { return l.From == id || l.To == id; }), Links.end());
    Nodes.erase(std::remove_if(Nodes.begin(), Nodes.end(), [&](const auto& o) { return o.Id == id; }), Nodes.end());
    return true;
}
std::string FAnimationGraph::Connect(uint32_t from, uint32_t to, int input) {
    const auto *a = Find(from), *b = Find(to);
    if (!a || !b) return "One of the nodes does not exist";
    const auto* type = FindAnimationNode(b->Type);
    if (a->Type == "Output" || !type || input < 0 || size_t(input) >= type->Inputs.size()) return "These nodes do not fit together";
    std::vector<uint32_t> open{to};
    std::set<uint32_t> seen{to};
    while (!open.empty()) {
        const auto id = open.back();
        open.pop_back();
        if (id == from) return "This would form a circle";
        for (const auto& l : Links) if (l.From == id && seen.insert(l.To).second) open.push_back(l.To);
    }
    Disconnect(to, input);
    Links.push_back({from, to, input});
    return {};
}
bool FAnimationGraph::Disconnect(uint32_t to, int input) { const auto old = Links.size(); Links.erase(std::remove_if(Links.begin(), Links.end(), [&](const auto& l) { return l.To == to && l.Input == input; }), Links.end()); return Links.size() != old; }
std::vector<std::string> FAnimationGraph::Clips() const {
    std::set<std::string> names;
    for (const auto& n : Nodes) names.insert(n.Values["Clip"].AsString());
    for (const auto& m : Machines) for (const auto& s : m.States) if (s.Content == FAnimationState::EContent::Clip) names.insert(s.Source);
    for (const auto& s : Spaces) for (const auto& p : s.Samples) names.insert(p.Clip);
    for (const auto& m : Montages) names.insert(m.Clip);
    names.erase("");
    return {names.begin(), names.end()};
}
std::vector<std::pair<uint32_t, std::string>> FAnimationGraph::Problems(const FSkeleton* skeleton) const {
    std::vector<std::pair<uint32_t, std::string>> list;
    const auto variable = [&](const std::string& name) { return name.empty() || std::any_of(Variables.begin(), Variables.end(), [&](const auto& v) { return v.Name == name; }); };
    for (const auto& n : Nodes) {
        const auto* type = FindAnimationNode(n.Type);
        if (!type) { list.emplace_back(n.Id, "There is no node " + n.Type); continue; }
        for (size_t i = 0; i < type->Inputs.size(); ++i) if (!LinkTo(n.Id, int(i))) list.emplace_back(n.Id, "Nothing is connected to " + type->Inputs[i]);
        for (const auto& s : type->Settings) {
            const auto& value = n.Values[s.Name.c_str()].AsString();
            const auto needed = [&](const char* what, bool exists) { if (value.empty()) list.emplace_back(n.Id, std::string("Choose a ") + what); else if (!exists) list.emplace_back(n.Id, "There is no " + std::string(what) + " " + value); };
            if (s.Kind == ESet::Clip) needed("clip", true);
            else if (s.Kind == ESet::Space) needed("blend space", Space(value));
            else if (s.Kind == ESet::Machine) needed("machine", Machine(value));
            else if (s.Kind == ESet::Bone) needed("bone", !skeleton || skeleton->Find(value) >= 0);
            else if (s.Kind == ESet::Variable && !variable(value)) list.emplace_back(n.Id, "There is no variable " + value);
        }
    }
    for (const auto& m : Machines) {
        if (m.States.empty()) { list.emplace_back(0, "The machine " + m.Name + " has no states"); continue; }
        if (!m.Find(m.Entry)) list.emplace_back(0, "The machine " + m.Name + " has no first state");
        for (const auto& s : m.States) {
            const bool known = s.Content == FAnimationState::EContent::Clip ? true : s.Content == FAnimationState::EContent::Space ? Space(s.Source) != nullptr : std::any_of(Nodes.begin(), Nodes.end(), [&](const auto& n) { return n.Type == "Named Pose" && n.Values["Name"].AsString() == s.Source; });
            if (s.Source.empty() || !known) list.emplace_back(0, m.Name + ": the state " + s.Name + " shows nothing");
        }
        for (const auto& t : m.Transitions) for (const auto& c : t.Conditions) if (c.Variable.empty() || !variable(c.Variable)) list.emplace_back(0, m.Name + ": a transition needs the variable " + c.Variable);
    }
    return list;
}
FJson FAnimationGraph::ToJson() const {
    const auto place = [](glm::vec2 p) { auto a = FJson::Array(); a.Add(double(p.x)); a.Add(double(p.y)); return a; };
    auto json = FJson::Object(), variables = FJson::Array(), nodes = FJson::Array(), links = FJson::Array(), machines = FJson::Array(), spaces = FJson::Array(), montages = FJson::Array();
    json.Set("Skeleton", Skeleton);
    for (const auto& v : Variables) { auto j = FJson::Object(); j.Set("Name", v.Name); j.Set("Kind", int(v.Kind)); j.Set("Default", double(v.Default)); variables.Add(std::move(j)); }
    for (const auto& n : Nodes) { auto j = FJson::Object(); j.Set("Id", double(n.Id)); j.Set("Type", n.Type); j.Set("Place", place(n.Place)); if (n.Values.Size()) j.Set("Values", n.Values); nodes.Add(std::move(j)); }
    for (const auto& l : Links) { auto j = FJson::Array(); for (const double v : {double(l.From), double(l.To), double(l.Input)}) j.Add(v); links.Add(std::move(j)); }
    for (const auto& m : Machines) {
        auto j = FJson::Object(), states = FJson::Array(), transitions = FJson::Array();
        j.Set("Name", m.Name);
        j.Set("Entry", double(m.Entry));
        for (const auto& s : m.States) { auto k = FJson::Object(); k.Set("Id", double(s.Id)); k.Set("Name", s.Name); k.Set("Place", place(s.Place)); k.Set("Content", int(s.Content)); k.Set("Source", s.Source); k.Set("Speed", double(s.Speed)); if (!s.SpeedBy.empty()) k.Set("SpeedBy", s.SpeedBy); k.Set("Loop", s.Loop); states.Add(std::move(k)); }
        for (const auto& t : m.Transitions) {
            auto k = FJson::Object(), conditions = FJson::Array();
            k.Set("From", double(t.From)); k.Set("To", double(t.To)); k.Set("Blend", double(t.Blend)); if (t.AtEnd) k.Set("AtEnd", true);
            for (const auto& c : t.Conditions) { auto q = FJson::Object(); q.Set("Variable", c.Variable); q.Set("Test", int(c.Test)); q.Set("Value", double(c.Value)); conditions.Add(std::move(q)); }
            k.Set("Conditions", std::move(conditions));
            transitions.Add(std::move(k));
        }
        j.Set("States", std::move(states));
        j.Set("Transitions", std::move(transitions));
        machines.Add(std::move(j));
    }
    for (const auto& s : Spaces) {
        auto j = FJson::Object(), samples = FJson::Array();
        j.Set("Name", s.Name); j.Set("X", s.X); j.Set("Y", s.Y); j.Set("Low", place(s.Low)); j.Set("High", place(s.High)); j.Set("Smooth", double(s.Smooth));
        for (const auto& p : s.Samples) { auto k = FJson::Object(); k.Set("Clip", p.Clip); k.Set("Place", place(p.Place)); samples.Add(std::move(k)); }
        j.Set("Samples", std::move(samples));
        spaces.Add(std::move(j));
    }
    for (const auto& m : Montages) {
        auto j = FJson::Object(), sections = FJson::Array();
        j.Set("Name", m.Name); j.Set("Clip", m.Clip); j.Set("Slot", m.Slot); j.Set("BlendIn", double(m.BlendIn)); j.Set("BlendOut", double(m.BlendOut)); j.Set("Rate", double(m.Rate));
        for (const auto& s : m.Sections) { auto k = FJson::Object(); k.Set("Name", s.Name); k.Set("Start", double(s.Start)); k.Set("Next", s.Next); sections.Add(std::move(k)); }
        j.Set("Sections", std::move(sections));
        montages.Add(std::move(j));
    }
    json.Set("Variables", std::move(variables)); json.Set("Nodes", std::move(nodes)); json.Set("Links", std::move(links)); json.Set("Machines", std::move(machines)); json.Set("Spaces", std::move(spaces)); json.Set("Montages", std::move(montages));
    return json;
}
bool FAnimationGraph::FromJson(const FJson& json, FAnimationGraph& g) {
    g = {};
    if (!json.IsObject() || !json["Nodes"].IsArray()) return false;
    const auto number = [](const FJson& j, double fallback, double low, double high) { const double v = j.AsNumber(fallback); return std::isfinite(v) ? std::clamp(v, low, high) : fallback; };
    const auto place = [&](const FJson& j) { return glm::vec2(number(j[size_t(0)], 0, -1e6, 1e6), number(j[size_t(1)], 0, -1e6, 1e6)); };
    const auto id = [&](const FJson& j) { return uint32_t(number(j, 0, 0, 1e9)); };
    g.Skeleton = json["Skeleton"].AsString();
    for (const auto& e : json["Variables"].Items()) g.Variables.push_back({e.second["Name"].AsString(), FAnimationVariable::EKind(int(number(e.second["Kind"], 0, 0, 3))), float(number(e.second["Default"], 0, -1e6, 1e6))});
    for (const auto& e : json["Nodes"].Items()) {
        FAnimationNode n;
        n.Id = id(e.second["Id"]);
        n.Type = e.second["Type"].AsString();
        n.Place = place(e.second["Place"]);
        if (e.second["Values"].IsObject()) n.Values = e.second["Values"];
        if (!n.Id || g.Find(n.Id) || g.Nodes.size() > 1000) return false;
        g.Nodes.push_back(std::move(n));
    }
    // Connect refuses circles, so a damaged file cannot contain one.
    for (const auto& e : json["Links"].Items()) if (e.second.Size() == 3) g.Connect(id(e.second[size_t(0)]), id(e.second[size_t(1)]), int(number(e.second[size_t(2)], 0, 0, 16)));
    for (const auto& e : json["Machines"].Items()) {
        FAnimationMachine m;
        m.Name = e.second["Name"].AsString();
        m.Entry = id(e.second["Entry"]);
        for (const auto& s : e.second["States"].Items()) {
            const auto& j = s.second;
            if (!id(j["Id"]) || m.Find(id(j["Id"]))) continue;
            m.States.push_back({id(j["Id"]), j["Name"].AsString(), place(j["Place"]), FAnimationState::EContent(int(number(j["Content"], 0, 0, 2))), j["Source"].AsString(), float(number(j["Speed"], 1, -100, 100)), j["SpeedBy"].AsString(), j["Loop"].AsBool(true)});
        }
        for (const auto& t : e.second["Transitions"].Items()) {
            const auto& j = t.second;
            FAnimationTransition out{id(j["From"]), id(j["To"]), float(number(j["Blend"], .2, 0, 60)), {}, j["AtEnd"].AsBool()};
            for (const auto& c : j["Conditions"].Items()) out.Conditions.push_back({FAnimationCondition::ETest(int(number(c.second["Test"], 0, 0, 5))), c.second["Variable"].AsString(), float(number(c.second["Value"], 0, -1e6, 1e6))});
            if (m.Find(out.To) && (!out.From || m.Find(out.From))) m.Transitions.push_back(std::move(out));
        }
        g.Machines.push_back(std::move(m));
    }
    for (const auto& e : json["Spaces"].Items()) {
        const auto& j = e.second;
        FBlendSpace s;
        s.Name = j["Name"].AsString(); s.X = j["X"].AsString(); s.Y = j["Y"].AsString(); s.Low = place(j["Low"]); s.High = place(j["High"]); s.Smooth = float(number(j["Smooth"], .15, 0, 10));
        for (const auto& p : j["Samples"].Items()) s.Samples.push_back({p.second["Clip"].AsString(), place(p.second["Place"])});
        g.Spaces.push_back(std::move(s));
    }
    for (const auto& e : json["Montages"].Items()) {
        const auto& j = e.second;
        FMontage m;
        m.Name = j["Name"].AsString(); m.Clip = j["Clip"].AsString(); m.Slot = j["Slot"].AsString(); m.BlendIn = float(number(j["BlendIn"], .15, 0, 60)); m.BlendOut = float(number(j["BlendOut"], .2, 0, 60)); m.Rate = float(number(j["Rate"], 1, .001, 100));
        for (const auto& s : j["Sections"].Items()) m.Sections.push_back({s.second["Name"].AsString(), float(number(s.second["Start"], 0, 0, 36000)), s.second["Next"].AsString()});
        std::stable_sort(m.Sections.begin(), m.Sections.end(), [](const auto& a, const auto& b) { return a.Start < b.Start; });
        g.Montages.push_back(std::move(m));
    }
    return true;
}

// ---- Player ----------------------------------------------------------------
void FAnimationPlayer::Setup(std::shared_ptr<const FSkeleton> s, std::shared_ptr<const FAnimationGraph> g, FClipLoader c, FSkeletonLoader k) {
    skeleton = std::move(s);
    graph = std::move(g);
    clips = std::move(c);
    skeletons = std::move(k);
    runs.clear(); machines.clear(); montages.clear(); retargets.clear(); masks.clear(); curves.clear(); fired.clear();
    root = {};
    if (graph) for (const auto& v : graph->Variables) variables.try_emplace(v.Name, FVariable{v.Default, {}});
    local = skeleton ? skeleton->RestPose() : FPose();
    if (skeleton) skeleton->ToObject(local, object); else object.clear();
}
float FAnimationPlayer::ValueOf(const FJson& values, const char* number, const char* by) const {
    const float base = number ? float(values[number].AsNumber(1)) : 1;
    const auto& name = values[by].AsString();
    return name.empty() ? base : base * GetNumber(name);
}
FAnimationPlayer::FResult FAnimationPlayer::Rest() const { FResult r; r.pose = skeleton->RestPose(); return r; }
void FAnimationPlayer::Mix(FResult& a, const FResult& b, float amount, const std::vector<float>* mask) const {
    amount = std::clamp(amount, 0.f, 1.f);
    if (amount <= 0) return;
    BlendPose(a.pose, b.pose, amount, mask);
    // Curves that only one side has fade to nothing.
    for (auto& c : a.curves) if (std::none_of(b.curves.begin(), b.curves.end(), [&](const auto& o) { return o.first == c.first; })) c.second *= mask ? 1 : 1 - amount;
    for (const auto& c : b.curves) {
        const auto found = std::find_if(a.curves.begin(), a.curves.end(), [&](const auto& o) { return o.first == c.first; });
        if (found == a.curves.end()) a.curves.emplace_back(c.first, c.second * amount); else found->second += (c.second - found->second) * amount;
    }
    // The legs decide where the character goes, so a layer for a part of the body does not move it.
    if (!mask) a.root = ::Mix(a.root, b.root, amount);
}
FAnimationPlayer::FResult FAnimationPlayer::SampleClip(const FAnimationClip& clip, float time, float old, bool looped, bool backwards) {
    FResult r;
    const FSkeleton* own = skeleton.get();
    std::shared_ptr<const FSkeleton> other;
    if (!clip.Skeleton.empty() && clip.Skeleton != skeleton->Name && skeletons && (other = skeletons(clip.Skeleton)) && other != skeleton) own = other.get();
    clip.Sample(*own, time, r.pose, context ? context->Depth : -1);
    if (clip.RootMotion && !r.pose.empty()) {
        // The object moves instead of the root.
        if (!backwards) r.root = clip.RootDelta(*own, old, looped ? time : std::max(time, old));
        else { r.root = clip.RootDelta(*own, time, old).Inverse(); }
        FPose first;
        clip.Sample(*own, 0, first, 0);
        r.pose[0] = first[0];
    }
    if (clip.Additive) {
        FPose first;
        clip.Sample(*own, 0, first);
        r.pose = MakeAdditive(r.pose, first);
        r.difference = true;
    }
    if (own != skeleton.get()) {
        auto& map = retargets[clip.Skeleton];
        if (!map) map = std::make_shared<FRetarget>(*own, *skeleton);
        if (r.difference) {
            // Differences have no body of their own, so they are shown on the rest pose of the other one.
            auto pose = own->RestPose();
            AddPose(pose, r.pose, 1);
            FPose result;
            map->Apply(pose, result);
            r.pose = MakeAdditive(result, skeleton->RestPose());
        } else { FPose result; map->Apply(r.pose, result); r.pose = std::move(result); }
        const float a = own->Height(), b = skeleton->Height();
        if (a > 1e-4f) r.root.Position *= b / a;
    }
    for (const auto& c : clip.Curves) r.curves.emplace_back(c.Name, SampleKeys(c.Keys, time, c.Mode, 0));
    return r;
}
FAnimationPlayer::FResult FAnimationPlayer::PlayClip(const std::string& name, FRun& run, float speed, bool loop, float weight) {
    const auto clip = clips && !name.empty() ? clips(name) : nullptr;
    if (!clip) return Rest();
    const float length = std::max(clip->Length, 1e-4f), move = step * speed * clip->Speed, old = run.time;
    // The first moment of a clip has its events as well.
    const float from = run.begun ? old : old - Tiny;
    run.begun = true;
    run.time += move;
    bool looped = false;
    if (loop) { if (run.time >= length || run.time < 0) { run.time -= length * std::floor(run.time / length); looped = true; } run.ended = false; }
    else { run.time = std::clamp(run.time, 0.f, length); run.ended = move >= 0 ? run.time >= length : run.time <= 0; }
    if (move >= 0 && weight > .3f) clip->Collect(from, run.time, looped, fired);
    return SampleClip(*clip, run.time, old, looped, move < 0);
}
FAnimationPlayer::FResult FAnimationPlayer::PlaySpace(const std::string& name, FRun& run, float speed, float weight) {
    const auto* space = graph ? graph->Space(name) : nullptr;
    if (!space || space->Samples.empty()) return Rest();
    const glm::vec2 wanted(GetNumber(space->X), space->Y.empty() ? 0 : GetNumber(space->Y));
    run.place = run.begun && space->Smooth > 0 ? glm::mix(run.place, wanted, 1 - std::exp(-3 * step / space->Smooth)) : wanted;
    const auto weights = space->Weights(run.place);
    // All clips have the same phase, so the feet touch the ground together.
    std::vector<std::shared_ptr<const FAnimationClip>> used(weights.size());
    float length = 0;
    size_t strongest = 0;
    for (size_t i = 0; i < weights.size(); ++i) if (weights[i] > .001f && clips) { used[i] = clips(space->Samples[i].Clip); if (used[i]) length += weights[i] * used[i]->Length / std::max(std::abs(used[i]->Speed), .01f); if (weights[i] > weights[strongest]) strongest = i; }
    const float old = run.phase;
    run.phase += length > 1e-4f ? step * speed / length : 0;
    const bool looped = run.phase >= 1 || run.phase < 0;
    run.phase -= std::floor(run.phase);
    FResult result;
    float sum = 0;
    for (size_t i = 0; i < weights.size(); ++i) {
        if (!used[i]) continue;
        const float l = used[i]->Length;
        auto next = SampleClip(*used[i], run.phase * l, old * l, looped, speed < 0);
        if (i == strongest && weight > .3f && speed >= 0) used[i]->Collect(run.begun ? old * l : old * l - Tiny, run.phase * l, looped, fired);
        sum += weights[i];
        if (sum <= weights[i] + 1e-6f) result = std::move(next); else Mix(result, next, weights[i] / sum);
    }
    run.begun = true;
    return sum > 0 ? result : Rest();
}
FAnimationPlayer::FResult FAnimationPlayer::PlayState(const FAnimationMachine& machine, uint32_t index, uint32_t id, float weight) {
    const auto* s = machine.Find(id);
    if (!s) return Rest();
    auto& run = runs[uint64_t(index + 1) << 32 | id];
    const float speed = s->Speed * (s->SpeedBy.empty() ? 1 : GetNumber(s->SpeedBy));
    if (s->Content == FAnimationState::EContent::Clip) return PlayClip(s->Source, run, speed, s->Loop, weight);
    if (s->Content == FAnimationState::EContent::Space) return PlaySpace(s->Source, run, speed, weight);
    for (const auto& n : graph->Nodes) if (n.Type == "Named Pose" && n.Values["Name"].AsString() == s->Source) return Input(n.Id, 0, weight);
    return Rest();
}
FAnimationPlayer::FResult FAnimationPlayer::PlayMachine(const std::string& name, float weight) {
    const auto* machine = graph ? graph->Machine(name) : nullptr;
    if (!machine || machine->States.empty()) return Rest();
    const auto index = uint32_t(machine - graph->Machines.data());
    auto& run = machines[name];
    if (!machine->Find(run.current)) { run = {}; run.current = machine->Find(machine->Entry) ? machine->Entry : machine->States[0].Id; }
    run.seconds += step;
    const auto possible = [&](const FAnimationTransition& t) {
        if ((t.From && t.From != run.current) || t.To == run.current) return false;
        if (t.Conditions.empty() && !t.AtEnd) return false;
        for (const auto& c : t.Conditions) {
            const float v = GetNumber(c.Variable);
            using ETest = FAnimationCondition::ETest;
            const bool good = c.Test == ETest::Greater ? v > c.Value : c.Test == ETest::Less ? v < c.Value : c.Test == ETest::Equal ? std::abs(v - c.Value) < 1e-4f : c.Test == ETest::NotEqual ? std::abs(v - c.Value) >= 1e-4f : c.Test == ETest::On ? v > .5f : v <= .5f;
            if (!good) return false;
        }
        if (!t.AtEnd) return true;
        const auto* s = machine->Find(run.current);
        const auto& own = runs[uint64_t(index + 1) << 32 | run.current];
        if (s->Content != FAnimationState::EContent::Clip) return run.seconds > 0 && own.phase + step > 1;
        const auto clip = clips ? clips(s->Source) : nullptr;
        const float speed = s->Speed * (s->SpeedBy.empty() ? 1 : GetNumber(s->SpeedBy)) * (clip ? clip->Speed : 1);
        return !clip || own.ended || (own.begun && speed > 0 && (clip->Length - own.time) / speed <= t.Blend);
    };
    for (int guard = 0; guard < 4; ++guard) {
        const auto next = std::find_if(machine->Transitions.begin(), machine->Transitions.end(), possible);
        if (next == machine->Transitions.end()) break;
        for (const auto& c : next->Conditions) if (std::any_of(graph->Variables.begin(), graph->Variables.end(), [&](const auto& v) { return v.Name == c.Variable && v.Kind == FAnimationVariable::EKind::Trigger; })) variables[c.Variable].number = 0;
        // A change in the middle of another one continues from the pose that is visible now.
        if (run.from || run.frozen) { run.frozen = !run.old.pose.empty(); run.from = 0; } else { run.from = run.current; run.frozen = false; }
        run.current = next->To;
        run.blend = 0;
        run.length = next->Blend;
        run.seconds = 0;
        runs.erase(uint64_t(index + 1) << 32 | run.current);
    }
    auto result = PlayState(*machine, index, run.current, weight * (run.from || run.frozen ? .5f + .5f * run.blend / std::max(run.length, 1e-4f) : 1));
    if (run.from || run.frozen) {
        run.blend += step;
        const float t = run.length > 0 ? std::clamp(run.blend / run.length, 0.f, 1.f) : 1;
        if (t >= 1) { run.from = 0; run.frozen = false; }
        else {
            auto before = run.frozen ? run.old : PlayState(*machine, index, run.from, weight * (1 - t));
            if (run.frozen) before.root = {};
            Mix(before, result, t * t * (3 - 2 * t));
            result = before;
        }
    }
    run.old = result;
    return result;
}
FAnimationPlayer::FResult FAnimationPlayer::Input(uint32_t node, int input, float weight) { const auto* l = graph->LinkTo(node, input); return l ? Evaluate(l->From, weight) : Rest(); }
const std::vector<float>& FAnimationPlayer::MaskOf(const std::string& bone, int falloff) { auto [entry, fresh] = masks.try_emplace(bone + "|" + std::to_string(falloff)); if (fresh) entry->second = skeleton->Mask(bone, falloff); return entry->second; }
void FAnimationPlayer::ApplySlot(FResult& result, const std::string& slot, bool all, float weight) {
    for (auto& m : montages) {
        if (m.shown || (!all && m.montage.Slot != slot)) continue;
        m.shown = true;
        const auto clip = clips ? clips(m.montage.Clip) : nullptr;
        if (!clip) { m.out = m.outLength = 0; continue; }
        const float old = m.time, move = step * m.rate * m.montage.Rate * clip->Speed;
        m.in += step;
        m.time += move;
        // The end of a section leads to the next one.
        const auto& sections = m.montage.Sections;
        const auto end = [&] { return size_t(m.section) + 1 < sections.size() ? sections[size_t(m.section) + 1].Start : clip->Length; };
        bool jumped = false;
        if (!sections.empty() && m.time >= end()) {
            const auto next = std::find_if(sections.begin(), sections.end(), [&](const auto& s) { return s.Name == sections[size_t(m.section)].Next && !s.Name.empty(); });
            if (next != sections.end()) { clip->Collect(old, end(), false, fired); m.section = int(next - sections.begin()); m.time = next->Start + std::max(0.f, m.time - std::min(m.time, end())); jumped = true; }
            else m.time = std::min(m.time, end());
        }
        const float left = (sections.empty() || sections[size_t(m.section)].Next.empty() ? (sections.empty() ? clip->Length : end()) - m.time : 1e9f) / std::max(m.rate * m.montage.Rate * clip->Speed, 1e-4f);
        if (m.out < 0 && left <= m.montage.BlendOut) { m.out = 0; m.outLength = std::max(m.montage.BlendOut, 1e-4f); }
        else if (m.out >= 0) m.out += step;
        m.time = std::min(m.time, clip->Length);
        if (!jumped && weight > .3f) clip->Collect(old - (m.in <= step ? Tiny : 0), m.time, false, fired);
        m.weight = std::min(m.montage.BlendIn > 0 ? m.in / m.montage.BlendIn : 1.f, 1.f) * (m.out >= 0 ? std::max(0.f, 1 - m.out / std::max(m.outLength, 1e-4f)) : 1);
        auto pose = SampleClip(*clip, m.time, jumped ? m.time : old, false, false);
        const float t = m.weight * m.weight * (3 - 2 * m.weight);
        if (pose.difference) AddPose(result.pose, pose.pose, t); else Mix(result, pose, t);
    }
}
void FAnimationPlayer::PlaceFeet(FResult& result, const FJson& values, FRun& run, float amount) {
    if (!context || !context->Ground || amount <= 0) return;
    const float reach = float(values["Reach"].AsNumber(.45));
    const int feet[]{skeleton->Find(values["Left"].AsString()), skeleton->Find(values["Right"].AsString())};
    if (feet[0] < 0 || feet[1] < 0) return;
    FPose now;
    skeleton->ToObject(result.pose, now);
    const auto back = context->Object.Inverse();
    glm::vec3 normals[2]{{0, 1, 0}, {0, 1, 0}};
    float wanted[2]{};
    for (int i = 0; i < 2; ++i) {
        const auto world = context->Object.Apply(now[size_t(feet[i])].Position);
        const float base = context->Object.Position.y;
        glm::vec3 hit;
        if (context->Ground({world.x, base + reach, world.z}, {world.x, base - reach, world.z}, hit, normals[i])) wanted[i] = std::clamp(hit.y - base, -reach, reach); else normals[i] = {0, 1, 0};
    }
    // Steps are followed softly, so a stair is no jump.
    const float follow = run.begun ? 1 - std::exp(-12 * step) : 1;
    run.begun = true;
    run.offsets.x += (wanted[0] - run.offsets.x) * follow;
    run.offsets.y += (wanted[1] - run.offsets.y) * follow;
    run.offsets.z += (std::min({wanted[0], wanted[1], 0.f}) - run.offsets.z) * follow;
    const float size = std::max(context->Object.Scale.y, 1e-4f);
    // The hips go down, so the lower foot can reach the ground.
    const int hips = skeleton->Hips(), above = hips < 0 ? -1 : skeleton->Bones[size_t(hips)].Parent;
    if (hips < 0) return;
    const glm::vec3 down(0, run.offsets.z * amount / size, 0);
    result.pose[size_t(hips)].Position += above < 0 ? down : now[size_t(above)].Inverse().Rotation * down / glm::max(now[size_t(above)].Scale, glm::vec3(1e-4f));
    for (int i = 0; i < 2; ++i) {
        const auto target = now[size_t(feet[i])].Position + glm::vec3(0, run.offsets[i] * amount / size, 0);
        SolveTwoBones(*skeleton, result.pose, feet[i], target, {}, 1);
        // The sole follows the slope.
        const auto up = back.Rotation * normals[i];
        const auto axis = glm::cross(glm::vec3(0, 1, 0), up);
        if (glm::length(axis) < 1e-4f) continue;
        FPose bent;
        skeleton->ToObject(result.pose, bent);
        const auto turn = glm::angleAxis(std::asin(std::clamp(glm::length(axis), 0.f, 1.f)) * amount, glm::normalize(axis));
        const int leg = skeleton->Bones[size_t(feet[i])].Parent;
        result.pose[size_t(feet[i])].Rotation = glm::normalize(glm::conjugate(bent[size_t(leg)].Rotation) * turn * bent[size_t(feet[i])].Rotation);
    }
}
FAnimationPlayer::FResult FAnimationPlayer::Evaluate(uint32_t id, float weight) {
    // The time of a node goes on once per update, also when several others need its pose.
    int uses = 0;
    for (const auto& l : graph->Links) if (l.From == id) { const auto* to = graph->Find(l.To); uses += to && to->Type == "Named Pose" ? 2 : 1; }
    if (uses < 2 || busy.count(id)) return Calculate(id, weight);
    if (const auto known = shared.find(id); known != shared.end()) return known->second;
    return shared[id] = Calculate(id, weight);
}
FAnimationPlayer::FResult FAnimationPlayer::Calculate(uint32_t id, float weight) {
    const auto* node = graph->Find(id);
    // States can show a pose that contains their own machine. This is a circle that the connections do not show.
    if (!node || !busy.insert(id).second) return Rest();
    struct FLeave { std::set<uint32_t>& set; uint32_t id; ~FLeave() { set.erase(id); } } leave{busy, id};
    const auto& v = node->Values;
    const auto& type = node->Type;
    auto& run = runs[id];
    if (type == "Clip") return PlayClip(v["Clip"].AsString(), run, ValueOf(v, "Speed", "SpeedBy"), v["Loop"].AsBool(true), weight);
    if (type == "Blend Space") return PlaySpace(v["Space"].AsString(), run, float(v["Speed"].AsNumber(1)), weight);
    if (type == "State Machine") return PlayMachine(v["Machine"].AsString(), weight);
    if (type == "Rest Pose") return Rest();
    if (type == "Output" || type == "Named Pose") return Input(id, 0, weight);
    const float amount = std::clamp(ValueOf(v, "Amount", "By"), 0.f, 1.f);
    if (type == "Blend" || type == "Blend By Toggle") {
        float t = amount;
        if (type != "Blend") {
            const float goal = GetNumber(v["By"].AsString()) > .5f ? 1.f : 0.f, time = float(v["Time"].AsNumber(.2));
            if (!run.begun || time <= 0) run.amount = goal; else run.amount += std::clamp(goal - run.amount, -step / time, step / time);
            run.begun = true;
            t = run.amount * run.amount * (3 - 2 * run.amount);
        }
        // Hidden clips are not calculated.
        if (t <= 0) return Input(id, 0, weight);
        if (t >= 1) return Input(id, 1, weight);
        auto a = Input(id, 0, weight * (1 - t));
        Mix(a, Input(id, 1, weight * t), t);
        return a;
    }
    auto pose = Input(id, 0, weight);
    if (type == "Slot") { ApplySlot(pose, v["Slot"].AsString(), false, weight); return pose; }
    if (type == "Add") {
        if (amount <= 0) return pose;
        auto more = Input(id, 1, weight * amount);
        AddPose(pose.pose, more.difference ? more.pose : MakeAdditive(more.pose, skeleton->RestPose()), amount);
        for (const auto& c : more.curves) { const auto found = std::find_if(pose.curves.begin(), pose.curves.end(), [&](const auto& o) { return o.first == c.first; }); if (found == pose.curves.end()) pose.curves.emplace_back(c.first, c.second * amount); else found->second += c.second * amount; }
        return pose;
    }
    if (type == "Layer") {
        if (amount <= 0) return pose;
        Mix(pose, Input(id, 1, weight * amount), amount, &MaskOf(v["Bone"].AsString(), int(v["Falloff"].AsNumber())));
        return pose;
    }
    // Everything else changes bones of the pose.
    if (type == "Foot IK") { PlaceFeet(pose, v, run, amount); return pose; }
    const int bone = skeleton->Find(v["Bone"].AsString());
    const auto vector = [&](const char* name, glm::vec3 fallback) { for (int i = 0; i < 3; ++i) fallback[i] = float(v[name][size_t(i)].AsNumber(double(fallback[i]))); return fallback; };
    if (type == "Turn Bone") {
        const auto& by = v["By"].AsString();
        const float wave = float(v["Wave"].AsNumber());
        run.phase += step * wave;
        run.phase -= std::floor(run.phase);
        const float t = (by.empty() ? 1 : GetNumber(by)) * (wave ? std::sin(run.phase * 6.2831853f) : 1);
        if (bone >= 0) pose.pose[size_t(bone)].Rotation = glm::normalize(pose.pose[size_t(bone)].Rotation * glm::quat(glm::radians(vector("Turn", {}) * t)));
        return pose;
    }
    const auto place = variables.find(v["Target"].AsString());
    // The effect comes and goes softly with its target.
    const float goal = place != variables.end() && place->second.number > .5f ? 1.f : 0.f;
    run.amount = run.begun ? run.amount + std::clamp(goal - run.amount, -step * 5, step * 5) : goal;
    run.begun = true;
    if (bone < 0 || run.amount * amount <= 0 || place == variables.end()) return pose;
    const auto target = (context ? context->Object : FBoneTransform{}).Inverse().Apply(place->second.place);
    if (type == "Look At") SolveLookAt(*skeleton, pose.pose, bone, target, vector("Forward", {0, 0, 1}), float(v["Limit"].AsNumber(80)), amount * run.amount);
    else if (type == "Two Bone IK") SolveTwoBones(*skeleton, pose.pose, bone, target, vector("Pole", {}), amount * run.amount);
    else if (type == "Chain IK") SolveChain(*skeleton, pose.pose, bone, std::clamp(int(v["Links"].AsNumber(4)), 1, 64), target, amount * run.amount);
    return pose;
}
bool FAnimationPlayer::Play(const std::string& clip, bool loop, float speed, float blend) {
    if (!clip.empty() && (!clips || !clips(clip))) return false;
    // The last pose fades out.
    if (!local.empty() && blend > 0) { lastResult.pose = local; lastResult.curves = curves; lastResult.root = {}; singleBlend = 0; singleLength = blend; } else singleLength = 0;
    singleClip = clip;
    singleLoop = loop;
    singleSpeed = speed;
    single = {};
    return true;
}
bool FAnimationPlayer::PlayMontage(const std::string& name, float rate, const std::string& section) { const auto* m = graph ? graph->Montage(name) : nullptr; return m && PlayMontage(*m, rate, section); }
bool FAnimationPlayer::PlayMontage(const FMontage& montage, float rate, const std::string& section) {
    if (!clips || !clips(montage.Clip)) return false;
    // A slot shows one montage. The old one makes room.
    for (auto& m : montages) if (m.montage.Slot == montage.Slot && m.out < 0) { m.out = 0; m.outLength = std::max(montage.BlendIn, 1e-4f); }
    FMontageRun run;
    run.montage = montage;
    run.rate = rate;
    montages.push_back(std::move(run));
    if (!section.empty()) JumpToSection(montage.Name, section);
    return true;
}
void FAnimationPlayer::StopMontage(const std::string& name, float blend) { for (auto& m : montages) if ((name.empty() || m.montage.Name == name) && m.out < 0) { m.out = 0; m.outLength = std::max(blend < 0 ? m.montage.BlendOut : blend, 1e-4f); } }
bool FAnimationPlayer::JumpToSection(const std::string& name, const std::string& section) {
    for (size_t k = montages.size(); k--;) if (auto& m = montages[k]; m.montage.Name == name) for (size_t i = 0; i < m.montage.Sections.size(); ++i) if (m.montage.Sections[i].Name == section) { m.section = int(i); m.time = m.montage.Sections[i].Start; return true; }
    return false;
}
bool FAnimationPlayer::IsMontagePlaying(const std::string& name) const { return std::any_of(montages.begin(), montages.end(), [&](const auto& m) { return (name.empty() || m.montage.Name == name) && m.out < 0; }); }
void FAnimationPlayer::SetBone(const std::string& name, const FBoneTransform& change, float amount) { bones[name] = {change, amount}; }
std::string FAnimationPlayer::StateOf(const std::string& name) const {
    const auto run = machines.find(name);
    const auto* machine = graph ? graph->Machine(name) : nullptr;
    const auto* state = machine && run != machines.end() ? machine->Find(run->second.current) : nullptr;
    return state ? state->Name : std::string();
}
void FAnimationPlayer::Update(float seconds, const FAnimationContext& c) {
    fired.clear();
    root = {};
    if (!skeleton || skeleton->Bones.empty()) return;
    step = std::isfinite(seconds) ? std::max(seconds, 0.f) : 0;
    context = &c;
    busy.clear();
    shared.clear();
    for (auto& m : montages) m.shown = false;
    FResult result;
    if (!singleClip.empty()) result = PlayClip(singleClip, single, singleSpeed, singleLoop, 1);
    else {
        const FAnimationNode* output = nullptr;
        if (graph) for (const auto& n : graph->Nodes) if (n.Type == "Output") output = &n;
        result = output ? Evaluate(output->Id, 1) : Rest();
    }
    if (result.difference) { auto pose = skeleton->RestPose(); AddPose(pose, result.pose, 1); result.pose = std::move(pose); }
    if (singleLength > 0) {
        singleBlend += step;
        const float t = std::clamp(singleBlend / singleLength, 0.f, 1.f);
        if (t < 1) { auto before = lastResult; Mix(before, result, t * t * (3 - 2 * t)); result = std::move(before); } else singleLength = 0;
    }
    // Montages whose slot is nowhere in the graph cover the whole body.
    ApplySlot(result, {}, true, 1);
    montages.erase(std::remove_if(montages.begin(), montages.end(), [](const auto& m) { return m.out >= 0 && m.out >= m.outLength; }), montages.end());
    for (const auto& [name, change] : bones) if (const int i = skeleton->Find(name); i >= 0) {
        auto& b = result.pose[size_t(i)];
        const auto turned = ::Mix(FBoneTransform{}, change.first, change.second);
        b.Position += turned.Position;
        b.Rotation = glm::normalize(b.Rotation * turned.Rotation);
        b.Scale *= turned.Scale;
    }
    local = std::move(result.pose);
    curves = std::move(result.curves);
    root = result.root;
    skeleton->ToObject(local, object);
    context = nullptr;
}
