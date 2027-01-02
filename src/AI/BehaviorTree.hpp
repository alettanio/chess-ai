#pragma once
/*
 * What a character wants to do, as a tree of small steps.
 *
 *   Selector        the first child that works: "attack, or search, or patrol"
 *   Sequence        all children one after the other: "go there, wait, come back"
 *   Parallel        all children at the same time
 *   Random          one child by chance
 *   Utility         the child with the highest score
 *   State Machine   one child at a time, and its "Go To" rules decide which one is next
 *
 * Every node may have rules (conditions, time limits, repetition) and services that run while it is active. Values that
 * several nodes share lie on the blackboard. Numbers and texts of a node may name such a value with "$": "$Speed".
 * Trees are data: FBehaviorTree is an asset, FBehaviorRunner is one character that follows it.
 */
#include "AI/Api.hpp"
#include "Core/Json.hpp"
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

enum class EBoardKind : uint8_t { Nothing, Toggle, Number, Text, Place, Object };
struct BPP_AI FBoardValue {
    EBoardKind kind = EBoardKind::Nothing;
    double number = 0;                      ///< Also 0 and 1 of a toggle.
    std::string text;
    glm::vec3 place{0};
    uint32_t object = 0;                    ///< Number of an object, 0 for none.
    FBoardValue() = default;
    FBoardValue(bool v) : kind(EBoardKind::Toggle), number(v) {}
    FBoardValue(double v) : kind(EBoardKind::Number), number(v) {}
    FBoardValue(float v) : kind(EBoardKind::Number), number(v) {}
    FBoardValue(int v) : kind(EBoardKind::Number), number(v) {}
    FBoardValue(std::string v) : kind(EBoardKind::Text), text(std::move(v)) {}
    FBoardValue(const char* v) : kind(EBoardKind::Text), text(v) {}
    FBoardValue(glm::vec3 v) : kind(EBoardKind::Place), place(v) {}
    static FBoardValue Object(uint32_t v) { FBoardValue value; value.kind = EBoardKind::Object; value.object = v; return value; }
    /** @brief False for nothing, false, 0, an empty text and no object. */
    bool IsSet() const { return kind == EBoardKind::Toggle || kind == EBoardKind::Number ? number != 0 : kind == EBoardKind::Text ? !text.empty() : kind == EBoardKind::Object ? object != 0 : kind == EBoardKind::Place; }
    bool operator==(const FBoardValue& o) const { return kind == o.kind && number == o.number && text == o.text && place == o.place && object == o.object; }
    std::string ToString() const;
    FJson ToJson() const;
    static FBoardValue FromJson(const FJson& json, EBoardKind kind);
};
/** @brief Shared memory of one character or of a group. */
class BPP_AI FBlackboard {
public:
    void Set(const std::string& key, FBoardValue value);
    void Clear(const std::string& key) { Set(key, {}); }
    const FBoardValue& Get(const std::string& key) const;
    bool Has(const std::string& key) const { return Get(key).IsSet(); }
    const std::map<std::string, FBoardValue>& All() const { return values; }
    /** Values that are missing here are looked up there, for example on the board of the group. */
    std::shared_ptr<FBlackboard> parent;
    std::function<void(const std::string& key, const FBoardValue& value)> onChanged;
private:
    std::map<std::string, FBoardValue> values;
};

enum class EBehaviorKind : uint8_t { Composite, Task, Rule, Service };
/** @brief One field of a node. */
struct FBehaviorField {
    enum class EKind : uint8_t { Number, Text, Toggle, Choice, Key, Asset };
    std::string name;
    EKind kind = EKind::Text;
    FJson usual;
    std::vector<std::string> options;
    std::string help;
};
struct FBehaviorType {
    std::string name;
    EBehaviorKind kind = EBehaviorKind::Task;
    std::string help;
    std::vector<FBehaviorField> fields;
};
/** @brief All types that exist. Games may add their own before trees are loaded. */
class BPP_AI FBehaviorTypes {
public:
    static const std::vector<FBehaviorType>& All();
    static const FBehaviorType* Find(const std::string& name);
    static void Add(FBehaviorType type);
    static void Remove(const std::string& name);
};

struct FBehaviorPart {
    std::string type;
    FJson values = FJson::Object();
};
struct FBehaviorNode {
    uint32_t id = 0;
    std::string type, name;                 ///< The name is free, states are found by it.
    FJson values = FJson::Object();
    std::vector<uint32_t> children;         ///< In the order in which they are tried.
    std::vector<FBehaviorPart> rules, services;
    glm::vec2 place{0};                     ///< In the editor.
};
struct FBehaviorKey { std::string name; EBoardKind kind = EBoardKind::Number; FBoardValue usual; };
struct FBehaviorProblem { uint32_t node = 0; std::string text; };
class BPP_AI FBehaviorTree {
public:
    std::vector<FBehaviorKey> keys;
    std::vector<FBehaviorNode> nodes;
    uint32_t root = 0;
    const FBehaviorNode* Find(uint32_t id) const;
    FBehaviorNode* Find(uint32_t id) { return const_cast<FBehaviorNode*>(static_cast<const FBehaviorTree*>(this)->Find(id)); }
    /** @brief New node with the usual values. */
    uint32_t Add(const std::string& type, glm::vec2 place = {});
    void Remove(uint32_t id);
    /** @brief Hang a node below another one. Returns the reason when that is impossible. */
    std::string Connect(uint32_t parent, uint32_t child);
    void Disconnect(uint32_t child);
    uint32_t ParentOf(uint32_t id) const;
    /** @brief Everything that would not work. */
    std::vector<FBehaviorProblem> Check() const;
    FJson ToJson() const;
    /** @brief Damaged parts are left out, so the result can always run. */
    static FBehaviorTree FromJson(const FJson& json);
};

enum class EBehaviorResult : uint8_t { Running, Succeeded, Failed };
/** @brief What a task or service sees. */
struct BPP_AI FBehaviorContext {
    const FBehaviorPart& part;
    FBlackboard& board;
    float seconds;                          ///< Of this step.
    float time;                             ///< Since the task has started.
    uint32_t node;
    std::shared_ptr<void>& memory;          ///< Belongs to the task until it ends.
    /** @brief A field, or the value of the blackboard it names with "$". */
    double Number(const char* field) const;
    std::string Text(const char* field) const;
    bool Toggle(const char* field) const;
    /** @brief Name of the key that is written in a field. */
    std::string Key(const char* field) const;
};
/** @brief The world of a runner. The engine has one for actors, tests may have another. */
class BPP_AI IBehaviorHost {
public:
    virtual ~IBehaviorHost() = default;
    virtual EBehaviorResult StartTask(FBehaviorContext& context) = 0;
    virtual EBehaviorResult TickTask(FBehaviorContext& context) = 0;
    /** @brief Called when a task is interrupted. Tasks that end by themselves are not stopped. */
    virtual void StopTask(FBehaviorContext& context) { (void)context; }
    virtual void RunService(FBehaviorContext& context) { (void)context; }
    /** @brief Rules that the runner does not know itself. */
    virtual bool Check(FBehaviorContext& context) { (void)context; return true; }
    virtual std::shared_ptr<const FBehaviorTree> LoadTree(const std::string& name) { (void)name; return nullptr; }
    /** @brief From 0 to 1. */
    virtual float Random() = 0;
};

class BPP_AI FBehaviorRunner {
public:
    explicit FBehaviorRunner(std::shared_ptr<const FBehaviorTree> tree = nullptr) { SetTree(std::move(tree)); }
    /** @brief Use another tree. Call Stop before, while the host still exists. Values that the board already has stay. */
    void SetTree(std::shared_ptr<const FBehaviorTree> tree);
    const std::shared_ptr<const FBehaviorTree>& Tree() const { return tree; }
    /** @brief One step. The tree begins again when its root has ended. */
    EBehaviorResult Tick(float seconds, FBlackboard& board, IBehaviorHost& host);
    void Stop(FBlackboard& board, IBehaviorHost& host);

    // ---- For the editor and the debugger ----
    struct FState { bool active = false; EBehaviorResult last = EBehaviorResult::Running; float time = 0, ended = 1e9f; uint32_t runs = 0; float score = 0; };
    /** @brief What a node does now. Null for unknown nodes. */
    const FState* StateOf(uint32_t node) const;
    /** @brief Names of the active nodes from the root to the task. */
    std::vector<std::string> ActivePath() const;
    /** @brief Runner of a "Run Tree" node, or null. */
    const FBehaviorRunner* Inner(uint32_t node) const;
private:
    struct FRuleMemory { float time = 0, until = 0; int count = 0; std::shared_ptr<void> memory; };
    struct FMemory {
        FState state;
        size_t child = 0;
        bool restart = false;               ///< A Repeat rule begins again in the next step.
        float waited = 0;
        std::vector<size_t> order;
        std::vector<EBehaviorResult> results;
        std::vector<FRuleMemory> rules, services;
        std::shared_ptr<void> task;
        std::shared_ptr<FBehaviorRunner> inner;
    };
    std::shared_ptr<const FBehaviorTree> tree;
    std::vector<FMemory> memory;
    std::map<uint32_t, size_t> index;
    float clock = 0;
    struct FRun { FBlackboard& board; IBehaviorHost& host; float seconds; };
    EBehaviorResult Run(size_t node, FRun& run);
    EBehaviorResult Body(size_t node, FRun& run, bool first);
    void Abort(size_t node, FRun& run);
    bool Allowed(size_t node, FRun& run, bool running);
    bool Test(size_t node, size_t rule, FRun& run);
    float Score(size_t node, FRun& run);
    bool WantsToInterrupt(size_t node) const;
    size_t Child(size_t node, size_t number) const { return index.at(tree->nodes[node].children[number]); }
};
