#include "AI/BehaviorTree.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

// ---- Blackboard ------------------------------------------------------------
std::string FBoardValue::ToString() const {
    char buffer[96];
    switch (kind) {
        case EBoardKind::Toggle: return number != 0 ? "yes" : "no";
        case EBoardKind::Number: std::snprintf(buffer, sizeof buffer, "%g", number); return buffer;
        case EBoardKind::Text: return text;
        case EBoardKind::Place: std::snprintf(buffer, sizeof buffer, "%.2f, %.2f, %.2f", double(place.x), double(place.y), double(place.z)); return buffer;
        case EBoardKind::Object: return object ? "object " + std::to_string(object) : "nobody";
        default: return "-";
    }
}
FJson FBoardValue::ToJson() const {
    switch (kind) {
        case EBoardKind::Toggle: return FJson(number != 0);
        case EBoardKind::Number: return FJson(number);
        case EBoardKind::Text: return FJson(text);
        case EBoardKind::Place: { auto json = FJson::Array(); for (int i = 0; i < 3; ++i) json.Add(double(place[i])); return json; }
        default: return {};
    }
}
FBoardValue FBoardValue::FromJson(const FJson& json, EBoardKind kind) {
    if (json.IsNull()) return {};
    switch (kind) {
        case EBoardKind::Toggle: return FBoardValue(json.Kind() == FJson::EKind::Bool ? json.AsBool() : json.AsNumber() != 0);
        case EBoardKind::Number: return FBoardValue(json.Kind() == FJson::EKind::String ? std::strtod(json.AsString().c_str(), nullptr) : json.AsNumber());
        case EBoardKind::Text: return FBoardValue(json.AsString());
        case EBoardKind::Place: return json.Size() == 3 ? FBoardValue(glm::vec3(float(json[size_t(0)].AsNumber()), float(json[size_t(1)].AsNumber()), float(json[size_t(2)].AsNumber()))) : FBoardValue();
        default: return {};
    }
}
const FBoardValue& FBlackboard::Get(const std::string& key) const {
    static const FBoardValue nothing;
    const auto found = values.find(key);
    if (found != values.end() && found->second.kind != EBoardKind::Nothing) return found->second;
    return parent ? parent->Get(key) : nothing;
}
void FBlackboard::Set(const std::string& key, FBoardValue value) {
    if (key.empty()) return;
    auto& old = values[key];
    if (old == value) return;
    old = std::move(value);
    if (onChanged) onChanged(key, old);
}

// ---- Types -----------------------------------------------------------------
namespace {
using EField = FBehaviorField::EKind;
FBehaviorField Number(const char* name, double usual, const char* help = "") { return {name, EField::Number, FJson(usual), {}, help}; }
FBehaviorField Text(const char* name, const char* usual, const char* help = "") { return {name, EField::Text, FJson(usual), {}, help}; }
FBehaviorField Toggle(const char* name, bool usual, const char* help = "") { return {name, EField::Toggle, FJson(usual), {}, help}; }
FBehaviorField Key(const char* name, const char* usual, const char* help = "") { return {name, EField::Key, FJson(usual), {}, help}; }
FBehaviorField Choice(const char* name, std::vector<std::string> options, const char* help = "") { const auto first = options[0]; return {name, EField::Choice, FJson(first), std::move(options), help}; }
FBehaviorField Asset(const char* name, const char* help = "") { return {name, EField::Asset, FJson(""), {}, help}; }
const std::vector<std::string> Tests{"is set", "is not set", "equals", "differs from", "is greater than", "is less than"};
std::vector<FBehaviorType>& Types() {
    using K = EBehaviorKind;
    static std::vector<FBehaviorType> types{
        {"Selector", K::Composite, "Tries its children from top to bottom until one works", {}},
        {"Sequence", K::Composite, "Does its children one after the other. Ends when one fails", {}},
        {"Parallel", K::Composite, "Does all children at the same time", {Choice("Ends", {"when all are done", "when one is done", "with the first child"}), Choice("Works", {"when all work", "when one works"})}},
        {"Random", K::Composite, "Does one of its children by chance", {Toggle("Try the others", true, "When the chosen one fails")}},
        {"Utility", K::Composite, "Does the child with the highest score. Scores come from Score rules of the children", {Number("Interval", .5, "Seconds between two decisions"), Number("Loyalty", .1, "So much better has to be another child to interrupt the present one")}},
        {"State Machine", K::Composite, "Does one child until one of its Go To rules leads to another", {Text("Begin", "", "Name of the first state. Empty begins with the first child")}},

        {"Wait", K::Task, "Does nothing for a while", {Number("Seconds", 1), Number("Variation", 0, "So many seconds more or less by chance")}},
        {"Set Value", K::Task, "Writes a value to the blackboard", {Key("Key", ""), Choice("How", {"set", "add", "clear"}), Text("Value", "1", "Number, text, yes or no, or another key with $")}},
        {"Succeed", K::Task, "Works at once", {}}, {"Fail", K::Task, "Fails at once", {}},
        {"Run Tree", K::Task, "Follows another tree with the same blackboard", {Asset("Tree")}},
        {"Move To", K::Task, "Walks to an object or a place along the navigation mesh", {Key("Target", "Target"), Number("Distance", 1, "Close enough"), Number("Speed", 0, "0 is the usual speed of the character"), Toggle("Follow", true, "The way changes when the target moves"), Toggle("Partly", false, "Going as near as possible counts as well")}},
        {"Stop", K::Task, "Stands still", {}},
        {"Turn To", K::Task, "Looks at an object or a place", {Key("Target", "Target"), Number("Angle", 10, "Close enough, in degrees")}},
        {"Patrol", K::Task, "Walks to the next point of a route: objects with the same tag in the order of their names, or a spline", {Text("Route", "Patrol", "Tag of the points or name of the object with the spline"), Choice("Order", {"forwards", "back and forth", "by chance"}), Number("Distance", .6), Number("Speed", 0)}},
        {"Find Place", K::Task, "Looks for the best place around something", {Key("Result", "Place"), Key("Around", "", "Empty is the character itself"), Choice("Places", {"grid", "ring", "objects with a tag"}), Number("Radius", 10), Number("Spacing", 2), Text("Tag", "Cover", "For objects with a tag"),
            Key("From", "Target", "Object that the following fields mean"), Number("Nearest", 0, "From this distance on the place is good"), Number("Farthest", 0, "0 does not matter"), Choice("Sight", {"does not matter", "must see it", "must be hidden from it"}), Choice("Best", {"nearest to me", "farthest from it", "nearest to it", "by chance"}), Toggle("Reachable", true)}},
        {"Random Place", K::Task, "A random place that can be reached", {Key("Result", "Place"), Key("Around", "", "Empty is the character itself"), Number("Radius", 8)}},
        {"Call Function", K::Task, "Calls a function of the actor that is marked with BppFunction. false means that it did not work", {Text("Function", ""), Text("Value", "", "For a function with one argument")}},
        {"Play Animation", K::Task, "Plays a montage or clip", {Text("Name", ""), Toggle("Wait", true, "Until it has ended")}},
        {"Play Sound", K::Task, "At the place of the character", {Asset("Sound")}},
        {"Make Noise", K::Task, "Others hear it", {Number("Range", 15), Text("Tag", "Noise")}},
        {"Tell Group", K::Task, "Writes a value to the blackboard of the group", {Key("Key", "Target"), Text("Value", "$Target")}},
        {"Say", K::Task, "Shows a text on the screen and in the console", {Text("Text", "Hello"), Number("Seconds", 2)}},

        {"Check", K::Rule, "Only when a value fits", {Key("Key", "Target"), Choice("Test", Tests), Text("Value", ""), Choice("Interrupt", {"nothing", "this", "lower ones", "both"}, "What happens when the answer changes later")}},
        {"Near", K::Rule, "Only within a distance", {Key("Target", "Target"), Number("Distance", 5), Toggle("Farther", false, "Only outside of the distance"), Choice("Interrupt", {"nothing", "this", "lower ones", "both"})}},
        {"Sees", K::Rule, "Only when nothing is in the way", {Key("Target", "Target"), Choice("Interrupt", {"nothing", "this", "lower ones", "both"})}},
        {"Ask Function", K::Rule, "Only when a function of the actor returns true", {Text("Function", ""), Choice("Interrupt", {"nothing", "this", "lower ones", "both"})}},
        {"Can Reach", K::Rule, "Only when there is a way", {Key("Target", "Target")}},
        {"Attack Token", K::Rule, "Only so many of the group at the same time", {Text("Name", "Attack"), Number("Most", 1)}},
        {"Chance", K::Rule, "Only sometimes", {Number("Percent", 50)}},
        {"Cooldown", K::Rule, "Not again before some time has passed", {Number("Seconds", 5)}},
        {"Time Limit", K::Rule, "Fails when it takes longer", {Number("Seconds", 5)}},
        {"Repeat", K::Rule, "Begins again when it has ended", {Number("Times", 0, "0 repeats without an end"), Toggle("Until it fails", false)}},
        {"Invert", K::Rule, "Turns the result around", {}}, {"Always Works", K::Rule, "A failure does not matter", {}},
        {"Score", K::Rule, "How much a Utility node wants this child. Several scores are multiplied", {Key("Key", "", "Empty only counts Base"), Number("From", 0, "Value with the score 0"), Number("To", 1, "Value with the score 1"), Choice("Curve", {"straight", "slow start", "slow end", "both", "in the middle"}), Number("Base", 1)}},
        {"Go To", K::Rule, "Leads from this state to another one", {Text("State", ""), Choice("When", {"the check fits", "it has ended", "it has worked", "it has failed"}), Key("Key", ""), Choice("Test", Tests), Text("Value", ""), Number("After", 0, "Not before so many seconds in this state")}},

        {"Update Function", K::Service, "Calls a function of the actor again and again", {Text("Function", ""), Number("Interval", .5)}},
        {"Look At", K::Service, "Keeps looking at something", {Key("Target", "Target"), Number("Interval", .05)}},
        {"Measure Distance", K::Service, "Writes the distance to something", {Key("Target", "Target"), Key("Result", "Distance"), Number("Interval", .2)}},
        {"Search Place", K::Service, "The same as Find Place, again and again", {Key("Result", "Place"), Key("Around", ""), Choice("Places", {"grid", "ring", "objects with a tag"}), Number("Radius", 10), Number("Spacing", 2), Text("Tag", "Cover"), Key("From", "Target"), Number("Nearest", 0), Number("Farthest", 0), Choice("Sight", {"does not matter", "must see it", "must be hidden from it"}), Choice("Best", {"nearest to me", "farthest from it", "nearest to it", "by chance"}), Toggle("Reachable", true), Number("Interval", 1)}}};
    return types;
}
bool OwnRule(const std::string& type) { static const std::set<std::string> own{"Check", "Chance", "Cooldown", "Time Limit", "Repeat", "Invert", "Always Works", "Score", "Go To"}; return own.count(type) > 0; }
/** A text as it stands in a field: a number, yes, no, a text, or the value of another key. */
FBoardValue Parse(const FJson& json, const FBlackboard& board) {
    if (json.Kind() == FJson::EKind::Number) return FBoardValue(json.AsNumber());
    if (json.Kind() == FJson::EKind::Bool) return FBoardValue(json.AsBool());
    const auto& text = json.AsString();
    if (!text.empty() && text[0] == '$') return board.Get(text.substr(1));
    if (text == "yes" || text == "true") return FBoardValue(true);
    if (text == "no" || text == "false") return FBoardValue(false);
    char* end = nullptr;
    const double number = std::strtod(text.c_str(), &end);
    return !text.empty() && end && !*end ? FBoardValue(number) : FBoardValue(text);
}
bool Compare(const FBoardValue& a, const std::string& test, const FBoardValue& b) {
    if (test == "is set") return a.IsSet();
    if (test == "is not set") return !a.IsSet();
    if (test == "is greater than") return a.number > b.number;
    if (test == "is less than") return a.number < b.number;
    const bool numbers = (a.kind == EBoardKind::Number || a.kind == EBoardKind::Toggle) && (b.kind == EBoardKind::Number || b.kind == EBoardKind::Toggle);
    const bool same = numbers ? std::abs(a.number - b.number) < 1e-6 : a == b;
    return test == "differs from" ? !same : same;
}
}
const std::vector<FBehaviorType>& FBehaviorTypes::All() { return Types(); }
const FBehaviorType* FBehaviorTypes::Find(const std::string& name) { for (const auto& type : Types()) if (type.name == name) return &type; return nullptr; }
void FBehaviorTypes::Add(FBehaviorType type) { Remove(type.name); Types().push_back(std::move(type)); }
void FBehaviorTypes::Remove(const std::string& name) { auto& all = Types(); all.erase(std::remove_if(all.begin(), all.end(), [&](const auto& t) { return t.name == name; }), all.end()); }

// ---- The tree as data ------------------------------------------------------
const FBehaviorNode* FBehaviorTree::Find(uint32_t id) const { for (const auto& node : nodes) if (node.id == id) return &node; return nullptr; }
uint32_t FBehaviorTree::Add(const std::string& type, glm::vec2 place) {
    FBehaviorNode node;
    for (const auto& other : nodes) node.id = std::max(node.id, other.id);
    ++node.id;
    node.type = type;
    node.place = place;
    if (const auto* known = FBehaviorTypes::Find(type)) for (const auto& field : known->fields) node.values.Set(field.name, field.usual);
    nodes.push_back(std::move(node));
    if (!root) root = nodes.back().id;
    return nodes.back().id;
}
uint32_t FBehaviorTree::ParentOf(uint32_t id) const { for (const auto& node : nodes) if (std::find(node.children.begin(), node.children.end(), id) != node.children.end()) return node.id; return 0; }
void FBehaviorTree::Disconnect(uint32_t child) { for (auto& node : nodes) node.children.erase(std::remove(node.children.begin(), node.children.end(), child), node.children.end()); }
void FBehaviorTree::Remove(uint32_t id) {
    Disconnect(id);
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const auto& node) { return node.id == id; }), nodes.end());
    if (root == id) root = nodes.empty() ? 0 : nodes[0].id;
}
std::string FBehaviorTree::Connect(uint32_t parent, uint32_t child) {
    auto* above = Find(parent);
    if (!above || !Find(child)) return "One of the nodes does not exist";
    const auto* type = FBehaviorTypes::Find(above->type);
    if (!type || type->kind != EBehaviorKind::Composite) return above->type + " cannot have children";
    for (uint32_t at = parent; at; at = ParentOf(at)) if (at == child) return "A node cannot be below itself";
    if (child == root) return "The root has nothing above it";
    Disconnect(child);
    Find(parent)->children.push_back(child);
    return {};
}
std::vector<FBehaviorProblem> FBehaviorTree::Check() const {
    std::vector<FBehaviorProblem> problems;
    if (!Find(root)) { problems.push_back({0, "The tree has no root"}); return problems; }
    const auto key = [&](const std::string& name) { return std::any_of(keys.begin(), keys.end(), [&](const auto& k) { return k.name == name; }); };
    std::set<uint32_t> reached;
    std::vector<uint32_t> waiting{root};
    while (!waiting.empty()) { const auto id = waiting.back(); waiting.pop_back(); if (!reached.insert(id).second) { problems.push_back({id, "The node is below itself or has two parents"}); continue; } if (const auto* node = Find(id)) for (const auto child : node->children) waiting.push_back(child); }
    for (const auto& node : nodes) {
        const auto part = [&](const std::string& name, const FJson& values, EBehaviorKind kind) {
            const auto* type = FBehaviorTypes::Find(name);
            if (!type) { problems.push_back({node.id, "There is no " + name + " in this version"}); return; }
            if (kind != type->kind && !(kind == EBehaviorKind::Task && type->kind == EBehaviorKind::Composite)) problems.push_back({node.id, name + " does not belong here"});
            for (const auto& field : type->fields) {
                const auto& text = values[field.name.c_str()].AsString();
                if (field.kind == EField::Key && !text.empty() && !key(text)) problems.push_back({node.id, name + ": there is no value " + text + " on the blackboard"});
                if (field.kind != EField::Key && text.size() > 1 && text[0] == '$' && !key(text.substr(1))) problems.push_back({node.id, name + ": there is no value " + text.substr(1) + " on the blackboard"});
            }
            if (name == "Set Value" && values["Key"].AsString().empty()) problems.push_back({node.id, "Choose the value that is written"});
            if ((name == "Call Function" || name == "Ask Function" || name == "Update Function") && values["Function"].AsString().empty()) problems.push_back({node.id, name + ": enter the name of a function"});
            if (name == "Run Tree" && values["Tree"].AsString().empty()) problems.push_back({node.id, "Choose the other tree"});
        };
        part(node.type, node.values, EBehaviorKind::Task);
        for (const auto& rule : node.rules) part(rule.type, rule.values, EBehaviorKind::Rule);
        for (const auto& service : node.services) part(service.type, service.values, EBehaviorKind::Service);
        const auto* type = FBehaviorTypes::Find(node.type);
        if (type && type->kind == EBehaviorKind::Composite && node.children.empty()) problems.push_back({node.id, node.type + " has no children"});
        if (node.type == "State Machine") {
            const auto state = [&](const std::string& name) { return std::any_of(node.children.begin(), node.children.end(), [&](uint32_t id) { const auto* child = Find(id); return child && child->name == name; }); };
            if (const auto& begin = node.values["Begin"].AsString(); !begin.empty() && !state(begin)) problems.push_back({node.id, "There is no state " + begin});
            for (const auto id : node.children) if (const auto* child = Find(id)) for (const auto& rule : child->rules) if (rule.type == "Go To" && !state(rule.values["State"].AsString())) problems.push_back({id, "There is no state " + rule.values["State"].AsString()});
        }
        if (!reached.count(node.id)) problems.push_back({node.id, "The node is not connected, so it never runs"});
    }
    return problems;
}
FJson FBehaviorTree::ToJson() const {
    auto json = FJson::Object(), list = FJson::Array(), board = FJson::Array();
    const auto parts = [](const std::vector<FBehaviorPart>& from) { auto array = FJson::Array(); for (const auto& part : from) { auto item = FJson::Object(); item.Set("Type", part.type); item.Set("Values", part.values); array.Add(std::move(item)); } return array; };
    for (const auto& key : keys) { auto item = FJson::Object(); item.Set("Name", key.name); item.Set("Kind", int(key.kind)); if (key.usual.kind != EBoardKind::Nothing) item.Set("Usual", key.usual.ToJson()); board.Add(std::move(item)); }
    for (const auto& node : nodes) {
        auto item = FJson::Object(), children = FJson::Array(), place = FJson::Array();
        item.Set("Id", int(node.id));
        item.Set("Type", node.type);
        if (!node.name.empty()) item.Set("Name", node.name);
        item.Set("Values", node.values);
        for (const auto child : node.children) children.Add(int(child));
        if (children.Size()) item.Set("Children", std::move(children));
        if (!node.rules.empty()) item.Set("Rules", parts(node.rules));
        if (!node.services.empty()) item.Set("Services", parts(node.services));
        place.Add(double(node.place.x));
        place.Add(double(node.place.y));
        item.Set("Place", std::move(place));
        list.Add(std::move(item));
    }
    json.Set("Version", 1);
    json.Set("Root", int(root));
    json.Set("Keys", std::move(board));
    json.Set("Nodes", std::move(list));
    return json;
}
FBehaviorTree FBehaviorTree::FromJson(const FJson& json) {
    FBehaviorTree tree;
    const auto parts = [](const FJson& from) { std::vector<FBehaviorPart> list; for (const auto& [unused, item] : from.Items()) if (!item["Type"].AsString().empty()) list.push_back({item["Type"].AsString(), item["Values"].IsObject() ? item["Values"] : FJson::Object()}); return list; };
    for (const auto& [unused, item] : json["Keys"].Items()) {
        FBehaviorKey key;
        key.name = item["Name"].AsString();
        key.kind = EBoardKind(std::clamp(int(item["Kind"].AsNumber(2)), 1, 5));
        key.usual = FBoardValue::FromJson(item["Usual"], key.kind);
        if (!key.name.empty()) tree.keys.push_back(std::move(key));
    }
    for (const auto& [unused, item] : json["Nodes"].Items()) {
        FBehaviorNode node;
        node.id = uint32_t(std::max(0., item["Id"].AsNumber()));
        node.type = item["Type"].AsString();
        if (!node.id || node.type.empty() || tree.Find(node.id)) continue;
        node.name = item["Name"].AsString();
        if (item["Values"].IsObject()) node.values = item["Values"];
        node.rules = parts(item["Rules"]);
        node.services = parts(item["Services"]);
        node.place = {float(item["Place"][size_t(0)].AsNumber()), float(item["Place"][size_t(1)].AsNumber())};
        tree.nodes.push_back(std::move(node));
    }
    tree.root = uint32_t(std::max(0., json["Root"].AsNumber()));
    if (!tree.Find(tree.root)) tree.root = tree.nodes.empty() ? 0 : tree.nodes[0].id;
    // Connecting one after the other refuses circles and second parents.
    for (const auto& [unused, item] : json["Nodes"].Items()) for (const auto& [unused2, child] : item["Children"].Items()) tree.Connect(uint32_t(std::max(0., item["Id"].AsNumber())), uint32_t(std::max(0., child.AsNumber())));
    return tree;
}

// ---- Values of a node ------------------------------------------------------
double FBehaviorContext::Number(const char* field) const {
    const auto& json = part.values[field];
    if (json.IsNull()) { if (const auto* type = FBehaviorTypes::Find(part.type)) for (const auto& f : type->fields) if (f.name == field) return f.usual.AsNumber(); return 0; }
    return json.Kind() == FJson::EKind::Number ? json.AsNumber() : Parse(json, board).number;
}
std::string FBehaviorContext::Text(const char* field) const {
    const auto& json = part.values[field];
    if (json.IsNull()) { if (const auto* type = FBehaviorTypes::Find(part.type)) for (const auto& f : type->fields) if (f.name == field) return f.usual.AsString(); return {}; }
    if (json.Kind() != FJson::EKind::String) return Parse(json, board).ToString();
    const auto& text = json.AsString();
    return !text.empty() && text[0] == '$' ? board.Get(text.substr(1)).ToString() : text;
}
bool FBehaviorContext::Toggle(const char* field) const { const auto& json = part.values[field]; if (json.IsNull()) { if (const auto* type = FBehaviorTypes::Find(part.type)) for (const auto& f : type->fields) if (f.name == field) return f.usual.AsBool(); return false; } return json.Kind() == FJson::EKind::Bool ? json.AsBool() : Parse(json, board).IsSet(); }
std::string FBehaviorContext::Key(const char* field) const { const auto& text = part.values[field].AsString(); return !text.empty() && text[0] == '$' ? text.substr(1) : text; }

// ---- Runner ----------------------------------------------------------------
void FBehaviorRunner::SetTree(std::shared_ptr<const FBehaviorTree> next) {
    tree = std::move(next);
    memory.clear();
    index.clear();
    clock = 0;
    if (!tree) return;
    memory.resize(tree->nodes.size());
    for (size_t i = 0; i < tree->nodes.size(); ++i) { index[tree->nodes[i].id] = i; memory[i].rules.resize(tree->nodes[i].rules.size()); memory[i].services.resize(tree->nodes[i].services.size()); for (auto& rule : memory[i].rules) rule.until = -1; }
}
const FBehaviorRunner::FState* FBehaviorRunner::StateOf(uint32_t node) const { const auto found = index.find(node); return found == index.end() ? nullptr : &memory[found->second].state; }
const FBehaviorRunner* FBehaviorRunner::Inner(uint32_t node) const { const auto found = index.find(node); return found == index.end() ? nullptr : memory[found->second].inner.get(); }
std::vector<std::string> FBehaviorRunner::ActivePath() const {
    std::vector<std::string> path;
    if (!tree || !index.count(tree->root)) return path;
    for (size_t at = index.at(tree->root); memory[at].state.active;) {
        const auto& node = tree->nodes[at];
        path.push_back(node.name.empty() ? node.type : node.name);
        size_t next = at;
        for (size_t i = 0; i < node.children.size(); ++i) if (memory[Child(at, i)].state.active) { next = Child(at, i); break; }
        if (next == at) { if (memory[at].inner) for (auto& name : memory[at].inner->ActivePath()) path.push_back(std::move(name)); break; }
        at = next;
    }
    return path;
}
bool FBehaviorRunner::Test(size_t node, size_t number, FRun& run) {
    const auto& rule = tree->nodes[node].rules[number];
    auto& own = memory[node].rules[number];
    FBehaviorContext context{rule, run.board, run.seconds, memory[node].state.time, tree->nodes[node].id, own.memory};
    if (rule.type == "Check") return Compare(run.board.Get(context.Key("Key")), rule.values["Test"].AsString(), Parse(rule.values["Value"], run.board));
    if (OwnRule(rule.type)) return true;
    return run.host.Check(context);
}
/** Conditions before a node begins, or while it is running. */
bool FBehaviorRunner::Allowed(size_t node, FRun& run, bool running) {
    const auto& rules = tree->nodes[node].rules;
    for (size_t i = 0; i < rules.size(); ++i) {
        const auto& type = rules[i].type;
        FBehaviorContext context{rules[i], run.board, run.seconds, memory[node].state.time, tree->nodes[node].id, memory[node].rules[i].memory};
        if (running) { const auto& wish = rules[i].values["Interrupt"].AsString(); if ((wish == "this" || wish == "both") && !Test(node, i, run)) return false; continue; }
        if (type == "Cooldown") { if (clock < memory[node].rules[i].until) return false; continue; }
        if (type == "Chance") { if (run.host.Random() * 100 >= context.Number("Percent")) return false; continue; }
        if (!Test(node, i, run)) return false;
    }
    return true;
}
bool FBehaviorRunner::WantsToInterrupt(size_t node) const { for (const auto& rule : tree->nodes[node].rules) { const auto& wish = rule.values["Interrupt"].AsString(); if (wish == "lower ones" || wish == "both") return true; } return false; }
float FBehaviorRunner::Score(size_t node, FRun& run) {
    float score = 1;
    for (size_t i = 0; i < tree->nodes[node].rules.size(); ++i) {
        const auto& rule = tree->nodes[node].rules[i];
        if (rule.type != "Score") continue;
        FBehaviorContext context{rule, run.board, run.seconds, 0, tree->nodes[node].id, memory[node].rules[i].memory};
        float value = float(context.Number("Base"));
        if (const auto key = context.Key("Key"); !key.empty()) {
            const double from = context.Number("From"), to = context.Number("To");
            const auto& held = run.board.Get(key);
            const double now = held.kind == EBoardKind::Number || held.kind == EBoardKind::Toggle ? held.number : held.IsSet();
            const float t = float(std::clamp(std::abs(to - from) > 1e-9 ? (now - from) / (to - from) : 0., 0., 1.));
            const auto& curve = rule.values["Curve"].AsString();
            value *= curve == "slow start" ? t * t : curve == "slow end" ? 1 - (1 - t) * (1 - t) : curve == "both" ? t * t * (3 - 2 * t) : curve == "in the middle" ? 4 * t * (1 - t) : t;
        }
        score *= value;
    }
    return score;
}
void FBehaviorRunner::Abort(size_t node, FRun& run) {
    auto& own = memory[node];
    if (!own.state.active) return;
    for (size_t i = 0; i < tree->nodes[node].children.size(); ++i) Abort(Child(node, i), run);
    if (own.inner) { own.inner->Stop(run.board, run.host); own.inner.reset(); }
    const auto& data = tree->nodes[node];
    const auto* type = FBehaviorTypes::Find(data.type);
    if (type && type->kind == EBehaviorKind::Task && own.child == 1) {
        const FBehaviorPart part{data.type, data.values};
        FBehaviorContext context{part, run.board, 0, own.state.time, data.id, own.task};
        run.host.StopTask(context);
    }
    own.task.reset();
    for (auto& rule : own.rules) rule.memory.reset();
    for (size_t i = 0; i < data.rules.size(); ++i) if (data.rules[i].type == "Cooldown") { FBehaviorContext context{data.rules[i], run.board, 0, 0, data.id, own.rules[i].memory}; own.rules[i].until = clock + float(context.Number("Seconds")); }
    own.state.active = false;
    own.state.last = EBehaviorResult::Failed;
    own.state.ended = clock;
}
EBehaviorResult FBehaviorRunner::Body(size_t node, FRun& run, bool first) {
    using R = EBehaviorResult;
    const auto& data = tree->nodes[node];
    auto& own = memory[node];
    const size_t count = data.children.size();
    if (data.type == "Selector" || data.type == "Sequence") {
        const bool selector = data.type == "Selector";
        if (first) own.child = 0;
        // Something more important may have become possible.
        if (selector && !first) for (size_t i = 0; i < own.child; ++i) if (const auto child = Child(node, i); WantsToInterrupt(child) && Allowed(child, run, false)) { Abort(Child(node, own.child), run); own.child = i; break; }
        while (own.child < count) {
            const auto result = Run(Child(node, own.child), run);
            if (result == R::Running) return result;
            if ((result == R::Succeeded) == selector) return result;
            ++own.child;
        }
        return selector ? R::Failed : R::Succeeded;
    }
    if (data.type == "Parallel") {
        if (first) own.results.assign(count, R::Running);
        size_t done = 0, good = 0;
        for (size_t i = 0; i < count; ++i) { if (own.results[i] == R::Running) own.results[i] = Run(Child(node, i), run); done += own.results[i] != R::Running; good += own.results[i] == R::Succeeded; }
        const auto& ends = data.values["Ends"].AsString();
        const bool end = ends == "when one is done" ? done > 0 : ends == "with the first child" ? count && own.results[0] != R::Running : done == count;
        if (!end) return R::Running;
        for (size_t i = 0; i < count; ++i) if (own.results[i] == R::Running) Abort(Child(node, i), run);
        if (ends == "with the first child") return count ? own.results[0] : R::Failed;
        return data.values["Works"].AsString() == "when one works" ? good ? R::Succeeded : R::Failed : good == done ? R::Succeeded : R::Failed;
    }
    if (data.type == "Random") {
        if (first) { own.order.clear(); for (size_t i = 0; i < count; ++i) own.order.push_back(i); for (size_t i = count; i > 1; --i) std::swap(own.order[i - 1], own.order[std::min(i - 1, size_t(run.host.Random() * float(i)))]); own.child = 0; }
        while (own.child < count) {
            const auto result = Run(Child(node, own.order[own.child]), run);
            if (result != R::Failed || data.values["Try the others"].AsBool(true) == false) return result;
            ++own.child;
        }
        return R::Failed;
    }
    if (data.type == "Utility") {
        const FBehaviorPart part{data.type, data.values};
        FBehaviorContext context{part, run.board, run.seconds, own.state.time, data.id, own.task};
        own.waited += run.seconds;
        if (first) { own.child = count; own.waited = 1e9f; }
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (own.waited >= float(context.Number("Interval")) || own.child >= count) {
                own.waited = 0;
                size_t best = count;
                float most = 0;
                for (size_t i = 0; i < count; ++i) {
                    const auto child = Child(node, i);
                    const bool now = i == own.child;
                    float score = now || Allowed(child, run, false) ? Score(child, run) : 0;
                    memory[child].state.score = score;
                    if (now) score += std::abs(score) * float(context.Number("Loyalty"));
                    if (score > most) { most = score; best = i; }
                }
                if (best != own.child) { if (own.child < count) Abort(Child(node, own.child), run); own.child = best; }
                if (own.child >= count) return R::Failed;
            }
            const auto result = Run(Child(node, own.child), run);
            if (result != R::Failed || attempt) return result;
            own.child = count;
        }
        return R::Failed;
    }
    if (data.type == "State Machine") {
        const auto find = [&](const std::string& name) { for (size_t i = 0; i < count; ++i) if (tree->nodes[Child(node, i)].name == name) return i; return count; };
        if (!count) return R::Failed;
        if (first) { own.child = find(data.values["Begin"].AsString()); if (own.child >= count) own.child = 0; own.waited = 0; }
        own.waited += run.seconds;
        // At most one change per step, so two states that send each other away do not hang the program.
        const auto state = Child(node, own.child);
        auto result = R::Running;
        const auto leave = [&](bool ended) {
            for (size_t i = 0; i < tree->nodes[state].rules.size(); ++i) {
                const auto& rule = tree->nodes[state].rules[i];
                if (rule.type != "Go To") continue;
                FBehaviorContext context{rule, run.board, run.seconds, own.waited, data.id, memory[state].rules[i].memory};
                const auto& when = rule.values["When"].AsString();
                const bool check = when == "the check fits" || when.empty();
                if (own.waited < float(context.Number("After")) || check == ended) continue;
                if (check ? !Compare(run.board.Get(context.Key("Key")), rule.values["Test"].AsString(), Parse(rule.values["Value"], run.board)) : (when == "it has worked" && result != R::Succeeded) || (when == "it has failed" && result != R::Failed)) continue;
                const auto next = find(rule.values["State"].AsString());
                if (next >= count) continue;
                Abort(state, run);
                own.child = next;
                own.waited = 0;
                return true;
            }
            return false;
        };
        if (!leave(false)) { result = Run(state, run); if (result != R::Running) leave(true); }
        return R::Running;
    }
    // ---- Tasks
    const FBehaviorPart part{data.type, data.values};
    FBehaviorContext context{part, run.board, run.seconds, own.state.time, data.id, own.task};
    if (data.type == "Wait") { if (first) own.waited = std::max(0.f, float(context.Number("Seconds") + (run.host.Random() * 2 - 1) * context.Number("Variation"))); return own.state.time >= own.waited ? R::Succeeded : R::Running; }
    if (data.type == "Succeed") return R::Succeeded;
    if (data.type == "Fail") return R::Failed;
    if (data.type == "Set Value") {
        const auto key = context.Key("Key");
        const auto& how = data.values["How"].AsString();
        if (how == "clear") run.board.Clear(key);
        else { auto value = Parse(data.values["Value"], run.board); if (how == "add") value = FBoardValue(run.board.Get(key).number + value.number); run.board.Set(key, std::move(value)); }
        return R::Succeeded;
    }
    if (data.type == "Run Tree") {
        if (first) { const auto other = run.host.LoadTree(context.Text("Tree")); own.inner = other ? std::make_shared<FBehaviorRunner>(other) : nullptr; }
        if (!own.inner) return R::Failed;
        const auto inner = own.inner;
        const auto result = inner->Tick(run.seconds, run.board, run.host);
        if (result != R::Running) own.inner.reset();
        return result;
    }
    own.child = 1;      // the host knows about this task
    return first ? run.host.StartTask(context) : run.host.TickTask(context);
}
EBehaviorResult FBehaviorRunner::Run(size_t node, FRun& run) {
    using R = EBehaviorResult;
    const auto& data = tree->nodes[node];
    auto& own = memory[node];
    bool first = !own.state.active;
    if (first) {
        if (!Allowed(node, run, false)) { own.state.last = R::Failed; return R::Failed; }
        own.state.active = true;
        own.state.time = own.waited = 0;
        own.child = 0;
        ++own.state.runs;
        own.restart = false;
        for (auto& rule : own.rules) rule.count = 0;
        for (auto& service : own.services) service.time = 1e9f;
    } else {
        own.state.time += run.seconds;
        if (!Allowed(node, run, true)) { Abort(node, run); return R::Failed; }
    }
    for (size_t i = 0; i < data.services.size(); ++i) {
        auto& service = own.services[i];
        FBehaviorContext context{data.services[i], run.board, std::min(service.time + run.seconds, 10.f), own.state.time, data.id, service.memory};
        if ((service.time += run.seconds) < float(context.Number("Interval"))) continue;
        service.time = 0;
        run.host.RunService(context);
    }
    if (std::exchange(own.restart, false)) first = true;
    auto result = Body(node, run, first);
    for (size_t i = 0; i < data.rules.size(); ++i) {
        const auto& rule = data.rules[i];
        FBehaviorContext context{rule, run.board, run.seconds, own.state.time, data.id, own.rules[i].memory};
        if (rule.type == "Time Limit" && result == R::Running && own.state.time >= float(context.Number("Seconds"))) { Abort(node, run); return R::Failed; }
        if (result == R::Running) continue;
        if (rule.type == "Repeat") {
            const int times = int(context.Number("Times"));
            ++own.rules[i].count;
            if ((times <= 0 || own.rules[i].count < times) && !(context.Toggle("Until it fails") && result == R::Failed)) {
                // Again in the next step. A body that ends at once would otherwise never let go.
                own.task.reset();
                own.inner.reset();
                own.restart = true;
                own.state.time = 0;
                return R::Running;
            }
            if (context.Toggle("Until it fails")) result = R::Succeeded;
        } else if (rule.type == "Invert") result = result == R::Succeeded ? R::Failed : R::Succeeded;
        else if (rule.type == "Always Works") result = R::Succeeded;
        else if (rule.type == "Cooldown") own.rules[i].until = clock + float(context.Number("Seconds"));
    }
    if (result != R::Running) { own.state.active = false; own.state.last = result; own.state.ended = clock; own.task.reset(); own.inner.reset(); for (auto& rule : own.rules) rule.memory.reset(); }
    return result;
}
EBehaviorResult FBehaviorRunner::Tick(float seconds, FBlackboard& board, IBehaviorHost& host) {
    if (!tree || !index.count(tree->root)) return EBehaviorResult::Failed;
    clock += seconds;
    for (const auto& key : tree->keys) if (key.usual.kind != EBoardKind::Nothing && board.Get(key.name).kind == EBoardKind::Nothing && !board.All().count(key.name)) board.Set(key.name, key.usual);
    FRun run{board, host, seconds};
    return Run(index.at(tree->root), run);
}
void FBehaviorRunner::Stop(FBlackboard& board, IBehaviorHost& host) { if (!tree || !index.count(tree->root)) return; FRun run{board, host, 0}; Abort(index.at(tree->root), run); }
