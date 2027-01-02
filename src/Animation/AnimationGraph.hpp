#pragma once
/*
 * How a character moves: connected nodes that mix poses, state machines, blend spaces and montages. The graph is an asset that many
 * characters share. FAnimationPlayer keeps the state of one of them.
 */
#include "Animation/Clip.hpp"
#include <functional>
#include <map>
#include <set>
#include <utility>

struct FAnimationVariable {
    std::string Name;
    enum class EKind : uint8_t { Number, Toggle, Trigger, Place } Kind = EKind::Number;   ///< A trigger is off again after a transition used it. A place is a point of the world.
    float Default = 0;
};
struct FAnimationNode { uint32_t Id = 0; std::string Type; glm::vec2 Place{0}; FJson Values = FJson::Object(); };
struct FAnimationLink { uint32_t From = 0, To = 0; int Input = 0; };
/** Something of a node that is chosen. */
struct FAnimationSetting {
    enum class EKind { Number, Toggle, Text, Vector, Variable, Clip, Space, Machine, Bone };
    std::string Name, Label, Tooltip;
    EKind Kind = EKind::Number;
    glm::vec3 Default{0};
};
struct FAnimationNodeType { std::string Name, Category, Tooltip; std::vector<std::string> Inputs; std::vector<FAnimationSetting> Settings; };
BPP_ANIMATION const std::vector<FAnimationNodeType>& AnimationNodeTypes();
BPP_ANIMATION const FAnimationNodeType* FindAnimationNode(const std::string& name);

struct FAnimationState {
    uint32_t Id = 0;
    std::string Name;
    glm::vec2 Place{0};
    enum class EContent : uint8_t { Clip, Space, Pose } Content = EContent::Clip;   ///< Pose is a node Named Pose of the same graph.
    std::string Source;                         ///< Name of the clip, blend space or pose.
    float Speed = 1;
    std::string SpeedBy;                        ///< Variable that is multiplied with the speed.
    bool Loop = true;
};
struct FAnimationCondition {
    enum class ETest : uint8_t { Greater, Less, Equal, NotEqual, On, Off } Test = ETest::Greater;
    std::string Variable;
    float Value = 0;
};
struct FAnimationTransition {
    uint32_t From = 0, To = 0;                  ///< From 0 is possible in every state.
    float Blend = .2f;                          ///< Seconds.
    std::vector<FAnimationCondition> Conditions;///< All of them have to be true.
    bool AtEnd = false;                         ///< Also wait until the clip of the state is nearly over.
};
struct FAnimationMachine {
    std::string Name;
    uint32_t Entry = 0;
    std::vector<FAnimationState> States;
    std::vector<FAnimationTransition> Transitions;  ///< The first one that is possible wins.
    const FAnimationState* Find(uint32_t id) const { for (const auto& s : States) if (s.Id == id) return &s; return nullptr; }
    FAnimationState* Find(uint32_t id) { for (auto& s : States) if (s.Id == id) return &s; return nullptr; }
};

struct BPP_ANIMATION FAnimationGraph {
    std::string Name, Skeleton;                 ///< Assets.
    std::vector<FAnimationVariable> Variables;
    std::vector<FAnimationNode> Nodes;
    std::vector<FAnimationLink> Links;
    std::vector<FAnimationMachine> Machines;
    std::vector<FBlendSpace> Spaces;
    std::vector<FMontage> Montages;

    /** @brief A graph with an output and a state machine. */
    static FAnimationGraph Create(const std::string& skeleton = {});
    FAnimationNode* Find(uint32_t id);
    const FAnimationNode* Find(uint32_t id) const { return const_cast<FAnimationGraph*>(this)->Find(id); }
    uint32_t Add(const std::string& type, glm::vec2 place);
    bool Remove(uint32_t id);
    /** @brief Give the pose of a node to another one. Returns the reason when it is not possible, for example a circle. */
    std::string Connect(uint32_t from, uint32_t to, int input);
    bool Disconnect(uint32_t to, int input);
    const FAnimationLink* LinkTo(uint32_t id, int input) const { for (const auto& l : Links) if (l.To == id && l.Input == input) return &l; return nullptr; }
    const FAnimationMachine* Machine(const std::string& name) const { for (const auto& m : Machines) if (m.Name == name) return &m; return nullptr; }
    const FBlendSpace* Space(const std::string& name) const { for (const auto& s : Spaces) if (s.Name == name) return &s; return nullptr; }
    const FMontage* Montage(const std::string& name) const { for (const auto& m : Montages) if (m.Name == name) return &m; return nullptr; }
    /** @brief Names that do not exist and nodes without a pose. The first number is the node, or 0. */
    std::vector<std::pair<uint32_t, std::string>> Problems(const FSkeleton* skeleton = nullptr) const;
    /** @brief Clips that are used anywhere. */
    std::vector<std::string> Clips() const;
    FJson ToJson() const;
    static bool FromJson(const FJson& json, FAnimationGraph& graph);
};

/** What a player has to know about the world. */
struct FAnimationContext {
    FBoneTransform Object;                      ///< Place of the character.
    /** Ground between two points of the world. Without it feet are not placed. */
    std::function<bool(glm::vec3 from, glm::vec3 to, glm::vec3& hit, glm::vec3& normal)> Ground;
    int Depth = -1;                             ///< Bones further from the root are not animated, for distant characters. -1 has no limit.
};

/** @brief State of one animated character. It is used by one thread at a time, and different ones may run at the same time. */
class BPP_ANIMATION FAnimationPlayer {
public:
    using FClipLoader = std::function<std::shared_ptr<const FAnimationClip>(const std::string&)>;
    using FSkeletonLoader = std::function<std::shared_ptr<const FSkeleton>(const std::string&)>;
    /** @param graph May be null. Then the player only shows the clip of Play and montages. */
    void Setup(std::shared_ptr<const FSkeleton> skeleton, std::shared_ptr<const FAnimationGraph> graph, FClipLoader clips, FSkeletonLoader skeletons = {});
    const std::shared_ptr<const FSkeleton>& Skeleton() const { return skeleton; }
    const std::shared_ptr<const FAnimationGraph>& Graph() const { return graph; }

    // ---- Control -------------------------------------------------------------
    void SetNumber(const std::string& name, float value) { variables[name].number = value; }
    void SetToggle(const std::string& name, bool value) { variables[name].number = value ? 1.f : 0.f; }
    void SetTrigger(const std::string& name) { variables[name].number = 1; }
    void SetPlace(const std::string& name, glm::vec3 world) { auto& v = variables[name]; v.place = world; v.number = 1; }
    void ClearPlace(const std::string& name) { variables[name].number = 0; }
    float GetNumber(const std::string& name) const { const auto v = variables.find(name); return v == variables.end() ? 0 : v->second.number; }
    /** @brief One clip instead of the graph. An empty name goes back to the graph. */
    bool Play(const std::string& clip, bool loop = true, float speed = 1, float blend = .2f);
    bool PlayMontage(const std::string& name, float rate = 1, const std::string& section = {});
    /** @brief A montage that is not part of the graph. */
    bool PlayMontage(const FMontage& montage, float rate = 1, const std::string& section = {});
    void StopMontage(const std::string& name = {}, float blend = -1);
    bool JumpToSection(const std::string& montage, const std::string& section);
    bool IsMontagePlaying(const std::string& name = {}) const;
    /** @brief Turn, move or scale a bone in addition to the animation. */
    void SetBone(const std::string& name, const FBoneTransform& change, float amount = 1);
    void ClearBone(const std::string& name) { bones.erase(name); }
    void Seek(float seconds) { single.time = seconds; }
    float Time() const { return single.time; }
    bool HasEnded() const { return single.ended; }

    // ---- Result --------------------------------------------------------------
    void Update(float seconds, const FAnimationContext& context = {});
    const FPose& Local() const { return local; }
    const FPose& Object() const { return object; }
    /** @brief Another place for every bone until the next update, for example from a ragdoll. */
    void SetObject(const FPose& pose) { if (pose.size() == object.size()) object = pose; }
    const std::vector<std::pair<std::string, float>>& Curves() const { return curves; }
    float Curve(const std::string& name) const { for (const auto& c : curves) if (c.first == name) return c.second; return 0; }
    /** @brief Events since the last update. */
    const std::vector<FFiredNotify>& Notifies() const { return fired; }
    /** @brief The same, but every event is given away once. */
    std::vector<FFiredNotify> TakeNotifies() { return std::exchange(fired, {}); }
    FBoneTransform TakeRootMotion() { return std::exchange(root, {}); }
    std::vector<std::string> MontageNames() const { std::vector<std::string> names; for (const auto& m : montages) if (m.out < 0) names.push_back(m.montage.Name); return names; }
    /** @brief Movement of the root since the last update, relative to the object. */
    const FBoneTransform& RootMotion() const { return root; }
    /** @brief Name of the present state of a machine. */
    std::string StateOf(const std::string& machine) const;
private:
    struct FVariable { float number = 0; glm::vec3 place{0}; };
    struct FRun { float time = 0, amount = 0, phase = 0; glm::vec2 place{0}; glm::vec3 offsets{0}; bool ended = false, begun = false; };
    struct FResult { FPose pose; std::vector<std::pair<std::string, float>> curves; FBoneTransform root; bool difference = false; };
    struct FMachineRun { uint32_t current = 0, from = 0; float blend = 0, length = 0, seconds = 0; bool frozen = false; FResult old; };
    struct FMontageRun { FMontage montage; float time = 0, rate = 1, in = 0, out = -1, outLength = 0, weight = 0; int section = 0; bool shown = false; };
    std::shared_ptr<const FSkeleton> skeleton;
    std::shared_ptr<const FAnimationGraph> graph;
    FClipLoader clips;
    FSkeletonLoader skeletons;
    std::map<std::string, FVariable> variables;
    std::map<uint64_t, FRun> runs;
    std::map<std::string, FMachineRun> machines;
    std::vector<FMontageRun> montages;
    std::map<std::string, std::pair<FBoneTransform, float>> bones;
    std::map<std::string, std::shared_ptr<FRetarget>> retargets;
    std::map<std::string, std::vector<float>> masks;
    std::set<uint32_t> busy;
    std::map<uint32_t, FResult> shared;         ///< Poses of this update that several nodes use.
    std::string singleClip, lastClip;
    float singleSpeed = 1, singleBlend = 0, singleLength = 0;
    bool singleLoop = true;
    FRun single;
    FResult lastResult;
    FPose local, object;
    std::vector<std::pair<std::string, float>> curves;
    std::vector<FFiredNotify> fired;
    FBoneTransform root;
    const FAnimationContext* context = nullptr;
    float step = 0;

    float ValueOf(const FJson& values, const char* number, const char* by) const;
    FResult Rest() const;
    void Mix(FResult& a, const FResult& b, float amount, const std::vector<float>* mask = nullptr) const;
    FResult PlayClip(const std::string& name, FRun& run, float speed, bool loop, float weight);
    FResult SampleClip(const FAnimationClip& clip, float time, float old, bool looped, bool backwards);
    FResult PlaySpace(const std::string& name, FRun& run, float speed, float weight);
    FResult PlayMachine(const std::string& name, float weight);
    FResult PlayState(const FAnimationMachine& machine, uint32_t index, uint32_t id, float weight);
    FResult Evaluate(uint32_t node, float weight);
    FResult Calculate(uint32_t node, float weight);
    FResult Input(uint32_t node, int input, float weight);
    void ApplySlot(FResult& result, const std::string& slot, bool all, float weight);
    const std::vector<float>& MaskOf(const std::string& bone, int falloff);
    void PlaceFeet(FResult& result, const FJson& values, FRun& run, float amount);
};
