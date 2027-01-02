// Behavior trees in the graph editor: nodes, the blackboard, and what a character of the running game does now.
#include "App/Areas.hpp"
#include "App/StudioUI.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/GraphPanel.hpp"
#include "App/UI/Icons.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Gameplay/AI.hpp"
#include "Gameplay/World.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP;
using namespace BPP::SceneEditor;
using Field = FPropertyField;
using Kind = Field::EKind;

namespace {
StudioUI& Studio() { return *StudioUI::Get(); }
constexpr const char* KindNames[]{"Nothing", "Yes or no", "Number", "Text", "Place", "Object"};
std::string Short(double v) { char text[24]; std::snprintf(text, sizeof text, "%.3g", v); return text; }
FLinearColor KindColor(const FBehaviorType* type) { return !type ? Colors::Rgb(0x8A3030) : type->kind == EBehaviorKind::Composite ? Colors::Rgb(0x3E6FB0) : type->name == "Run Tree" ? Colors::Rgb(0x5B4F9E) : Colors::Rgb(0x4E8A3A); }
/** One or two values that say what the node is for. */
std::string Words(const std::string& typeName, const FJson& values) {
    const auto* type = FBehaviorTypes::Find(typeName);
    std::string text;
    int count = 0;
    if (type) for (const auto& field : type->fields) {
        const auto& v = values[field.name.c_str()];
        const auto own = v.Kind() == FJson::EKind::Number ? Short(v.AsNumber()) : v.AsString();
        if (own.empty() || own == "0" || field.kind == FBehaviorField::EKind::Toggle) continue;
        text += (text.empty() ? "" : " ") + own;
        if (++count == 3) break;
    }
    return text;
}

struct FBehaviorDocument final : FGraphDocument {
    FBehaviorTree tree;
    std::vector<FBehaviorProblem> problems;
    int openKey = -1;
    uint32_t watched = 0;                   ///< Number of the character, 0 takes the active object or the first one.
    TWeakObjectPtr<UBehaviorComponent> mind;
    std::string shownLive;

    EAssetType Type() const override { return EAssetType::BehaviorTree; }
    std::string Text() const override { return tree.ToJson().ToString(0); }
    void Read(const std::string& text) override { FJson json; if (FJson::Parse(text, json)) tree = FBehaviorTree::FromJson(json); }
    bool Write(std::string&) override { return FBehaviorAssets::Save(name, tree); }
    /** A running game follows the nodes that are on the screen. */
    void Applied() override { FBehaviorAssets::Preview(name, Changed() ? std::make_shared<FBehaviorTree>(tree) : nullptr); }

    // ---- Nodes
    void Describe(NodeCanvas& canvas) override {
        problems = tree.Check();
        const auto* runner = mind.Get() ? &mind->GetRunner() : nullptr;
        for (const auto& n : tree.nodes) {
            const auto* type = FBehaviorTypes::Find(n.type);
            const auto parent = tree.ParentOf(n.id);
            FNodeView view;
            view.Id = n.id;
            view.Title = n.name.empty() ? n.type : n.name;
            view.Color = KindColor(type);
            view.Place = {n.place.x, n.place.y};
            view.Subtitle = (n.name.empty() ? std::string() : n.type + "  ") + Words(n.type, n.values);
            for (const auto& rule : n.rules) view.Subtitle += (view.Subtitle.empty() ? "if " : "   if ") + (rule.type == "Check" ? Words(rule.type, rule.values) : rule.type);
            for (const auto& service : n.services) view.Subtitle += (view.Subtitle.empty() ? "+ " : "   + ") + service.type;
            if (n.id == tree.root) view.Title = "Root: " + view.Title;
            else {
                std::string order;
                if (const auto* above = tree.Find(parent)) order = std::to_string(std::find(above->children.begin(), above->children.end(), n.id) - above->children.begin() + 1);
                view.Inputs.push_back({order.empty() ? "not used" : order, Colors::Rgb(0xC7CED8), parent != 0, {}});
            }
            if (type && type->kind == EBehaviorKind::Composite) view.Outputs.push_back({"Children", Colors::Rgb(0xC7CED8), !n.children.empty(), {}});
            for (const auto& p : problems) if (p.node == n.id) { view.Error = p.text; break; }
            if (const auto* state = runner ? runner->StateOf(n.id) : nullptr) {
                view.Active = state->active;
                // The color tells for a moment how it ended.
                if (!state->active && state->runs && state->ended < .6f) view.Color = state->last == EBehaviorResult::Succeeded ? Colors::Rgb(0x2FA35A) : Colors::Rgb(0xB23A3A);
            }
            canvas.Nodes.push_back(std::move(view));
        }
        for (const auto& n : tree.nodes) for (const auto child : n.children) {
            const auto* state = runner ? runner->StateOf(child) : nullptr;
            canvas.Links.push_back({n.id, 0, child, 0, state && state->active ? Colors::Accent : Colors::Rgb(0x8592A3)});
        }
    }
    /** Upper children come first. */
    void Order() { for (auto& n : tree.nodes) std::stable_sort(n.children.begin(), n.children.end(), [&](uint32_t a, uint32_t b) { const auto *x = tree.Find(a), *y = tree.Find(b); return x && y && x->place.y < y->place.y; }); }
    void Move(uint32_t node, FVector2D place) override { if (auto* n = tree.Find(node)) n->place = {place.X, place.Y}; Order(); }
    std::string Connect(uint32_t from, int, uint32_t to, int) override { auto problem = tree.Connect(from, to); Order(); return problem; }
    bool Disconnect(const FLinkView& link) override { tree.Disconnect(link.To); return true; }
    bool Remove(uint32_t node) override { if (node == tree.root) return false; tree.Remove(node); return true; }
    std::vector<FPickerItem> Types(uint32_t from, int, bool fromOutput) const override {
        std::vector<FPickerItem> items;
        for (const auto& type : FBehaviorTypes::All()) if (type.kind == EBehaviorKind::Composite || (type.kind == EBehaviorKind::Task && (!from || fromOutput))) items.push_back({type.name, type.name, type.kind == EBehaviorKind::Composite ? Icon::List : Icon::Play, type.kind == EBehaviorKind::Composite ? "Which child runs" : "Tasks", type.help});
        return items;
    }
    uint32_t Add(const std::string& type, FVector2D place) override { return tree.Add(type, {place.X, place.Y}); }
    FJson Copy(const std::set<uint32_t>& nodes) const override {
        FBehaviorTree part;
        for (const auto& n : tree.nodes) if (nodes.count(n.id)) { part.nodes.push_back(n); auto& c = part.nodes.back().children; c.erase(std::remove_if(c.begin(), c.end(), [&](uint32_t id) { return !nodes.count(id); }), c.end()); }
        part.root = part.nodes.empty() ? 0 : part.nodes[0].id;
        return part.ToJson();
    }
    std::set<uint32_t> Paste(const FJson& json, FVector2D place, bool usePlace) override {
        const auto part = FBehaviorTree::FromJson(json);
        std::map<uint32_t, uint32_t> numbers;
        glm::vec2 low(1e9f);
        for (const auto& n : part.nodes) low = glm::min(low, n.place);
        const auto corner = usePlace ? glm::vec2(place.X, place.Y) : low + 30.f;
        std::set<uint32_t> fresh;
        for (const auto& n : part.nodes) { const auto id = tree.Add(n.type, glm::round((n.place - low + corner) / 10.f) * 10.f); numbers[n.id] = id; fresh.insert(id); auto* own = tree.Find(id); own->name = n.name; own->values = n.values; own->rules = n.rules; own->services = n.services; }
        for (const auto& n : part.nodes) for (const auto child : n.children) if (numbers.count(child)) tree.Connect(numbers[n.id], numbers[child]);
        return fresh;
    }
    void Opened(uint32_t node) override { const auto* n = tree.Find(node); if (n && n->type == "Run Tree") if (const auto other = n->values["Tree"].AsString(); !other.empty()) if (auto* panel = GraphPanel::Current()) panel->Open(other); }

    // ---- The running game
    std::vector<UBehaviorComponent*> Characters() const {
        std::vector<UBehaviorComponent*> all;
        auto* world = ::GetWorld();
        if (!world) return all;
        const auto mine = FBehaviorAssets::Load(name);
        for (size_t i = 0; i < world->GetScene().components.size(); ++i) if (auto* actor = world->ActorOf(int(i))) if (auto* component = actor->GetComponentByClass<UBehaviorComponent>(); component && component->GetRunner().Tree() == mine) all.push_back(component);
        return all;
    }
    static uint32_t Number(const UBehaviorComponent* m) { const int i = m->GetOwner()->GetIndex(); return i < 0 ? 0 : m->GetOwner()->GetWorld()->GetScene().components[size_t(i)].uid; }
    bool Live() override {
        if (!::GetWorld()) { const bool was = !shownLive.empty(); shownLive.clear(); mind = TWeakObjectPtr<UBehaviorComponent>(); return was; }
        if (!mind.Get() || mind->GetRunner().Tree() != FBehaviorAssets::Load(name)) {
            mind = TWeakObjectPtr<UBehaviorComponent>();
            const auto all = Characters();
            const auto& scene = Studio().scene;
            const auto wanted = watched ? watched : scene.active >= 0 ? scene.components[size_t(scene.active)].uid : 0;
            for (auto* m : all) if (!mind.Get() || Number(m) == wanted) mind = TWeakObjectPtr<UBehaviorComponent>(m);
        }
        std::string now = "-";
        if (mind.Get()) for (const auto& n : tree.nodes) if (const auto* s = mind->GetRunner().StateOf(n.id)) now += s->active ? 'a' : !s->runs || s->ended >= .6f ? '.' : s->last == EBehaviorResult::Succeeded ? '+' : 'x';
        if (now == shownLive) return false;
        shownLive = now;
        return true;
    }
    std::string Notice() const override {
        if (!problems.empty()) return problems[0].text + (problems.size() > 1 ? "  (" + std::to_string(problems.size()) + ")" : "");
        if (!mind.Get()) return ::GetWorld() ? "No character follows this tree now" : "";
        std::string text = mind->GetOwner()->GetName() + ":";
        for (const auto& step : mind->GetRunner().ActivePath()) text += "  " + step;
        return text;
    }
    const char* UseText() const override { return "Assign"; }
    /** The active object gets a behavior component with this tree, or its component follows it. */
    void Use() override {
        auto& scene = Studio().scene;
        if (scene.active < 0) { Studio().Notify("Select a character first", Slate::ENotification::Warning); return; }
        auto& scripts = scene.components[size_t(scene.active)].scripts;
        Studio().BeginChange();
        auto found = std::find_if(scripts.begin(), scripts.end(), [](const auto& s) { return s.className == "UBehaviorComponent"; });
        if (found == scripts.end()) { scripts.push_back({"UBehaviorComponent", true, {}}); found = scripts.end() - 1; }
        auto& values = found->values;
        values.erase(std::remove_if(values.begin(), values.end(), [](const auto& v) { return v.first == "Tree"; }), values.end());
        values.emplace_back("Tree", BppValue(name));
        Studio().dirty = true;
        Studio().Notify(scene.names[size_t(scene.active)] + " follows " + name, Slate::ENotification::Success);
    }

    // ---- Rows
    std::string RowsKey(uint32_t node) const override {
        std::string key = std::to_string(openKey) + (mind.Get() ? "live" + std::to_string(mind->GetBlackboard().All().size()) : "");
        for (const auto& k : tree.keys) key += "," + k.name + char('0' + int(k.kind));
        if (const auto* n = tree.Find(node)) { key += "|" + n->type; for (const auto& r : n->rules) key += ";" + r.type; for (const auto& s : n->services) key += "+" + s.type; for (const auto* part : Parts(*n)) if (const auto* type = FBehaviorTypes::Find(part->type)) for (const auto& f : type->fields) if (f.kind == FBehaviorField::EKind::Number) key += part->values[f.name.c_str()].AsString().empty() ? '0' : '$'; }
        else key += "|" + std::to_string(problems.size());
        return key;
    }
    static std::vector<const FBehaviorPart*> Parts(const FBehaviorNode& n) { std::vector<const FBehaviorPart*> all; for (const auto& r : n.rules) all.push_back(&r); for (const auto& s : n.services) all.push_back(&s); return all; }
    static void Done(const std::string& group = {}) { if (auto* panel = GraphPanel::Current()) panel->Changed(group); }
    /** place: -1 is the node itself, then its rules, then its services. */
    FJson* Values(uint32_t id, int place) {
        auto* n = tree.Find(id);
        if (!n || place < 0) return n ? &n->values : nullptr;
        if (size_t(place) < n->rules.size()) return &n->rules[size_t(place)].values;
        place -= int(n->rules.size());
        return size_t(place) < n->services.size() ? &n->services[size_t(place)].values : nullptr;
    }
    std::vector<std::string> Keys(const std::string& own) const { std::vector<std::string> all{"None"}; for (const auto& k : tree.keys) all.push_back(k.name); if (!own.empty() && std::find(all.begin(), all.end(), own) == all.end()) all.push_back(own); return all; }
    void AddFields(std::vector<Field>& rows, const std::string& typeName, uint32_t id, int place) {
        using E = FBehaviorField::EKind;
        const auto* type = FBehaviorTypes::Find(typeName);
        if (!type) return;
        for (const auto& source : type->fields) {
            const auto field = source.name, group = std::to_string(id) + "." + std::to_string(place) + field;
            const auto get = [this, id, place, field]() -> const FJson& { static const FJson none; const auto* v = Values(id, place); return v ? (*v)[field.c_str()] : none; };
            const auto set = [this, id, place, field, group](FJson value) { if (auto* v = Values(id, place)) { v->Set(field, std::move(value)); Done(group); } };
            if (source.kind == E::Asset) {
                const auto kind = field == "Sound" ? EAssetType::Sound : EAssetType::BehaviorTree;
                rows.push_back(Field::Button(field, source.help, [get] { const auto& own = get().AsString(); return own.empty() ? std::string("Choose") : own; }, [kind, set] {
                    std::vector<FPickerItem> items{{"None", "", Icon::Close, "", {}}};
                    for (const auto& item : FAssets::Get().List(kind, true)) items.push_back({item.Name, item.Name, kind == EAssetType::Sound ? Icon::Sound : Icon::Modifier, AssetTypeName(kind), item.File});
                    Studio().OpenPicker("Asset", std::move(items), [set](const std::string& chosen) { if (GraphPanel::Current()) set(chosen); });
                }));
                continue;
            }
            const bool named = !get().AsString().empty();
            const auto kind = source.kind == E::Toggle ? Kind::Toggle : source.kind == E::Number ? (named ? Kind::Info : Kind::Number) : source.kind == E::Choice || source.kind == E::Key ? Kind::Choice : Kind::Text;
            if (kind != Kind::Info) {
                auto f = Field::Make(kind, field, source.help);
                f.Undo = false;
                f.Range(-100000, 100000, .05, 2);
                f.Options = source.kind == E::Key ? Keys(get().AsString()) : source.options;
                const auto options = f.Options;
                f.Get = [=](int) {
                    const auto& v = get();
                    if (kind == Kind::Toggle) return BppValue(v.AsBool());
                    if (kind == Kind::Number) return BppValue(v.AsNumber());
                    if (kind == Kind::Text) return BppValue(v.Kind() == FJson::EKind::Number ? Short(v.AsNumber()) : v.AsString());
                    const auto at = std::find(options.begin(), options.end(), v.AsString());
                    return BppValue(at == options.end() ? 0 : int(at - options.begin()));
                };
                f.Set = [=, key = source.kind == E::Key](int, const BppValue& value) {
                    if (kind == Kind::Toggle) set(value.AsBool());
                    else if (kind == Kind::Number) set(value.AsFloat());
                    else if (kind == Kind::Text) { const auto text = value.AsString(); char* end = nullptr; const double number = std::strtod(text.c_str(), &end); set(field == "Value" && !text.empty() && end && !*end && std::isfinite(number) ? FJson(number) : FJson(text)); }
                    else if (const auto i = size_t(value.AsInt()); i < options.size()) set(key && !i ? std::string() : options[i]);
                };
                const auto usual = source.usual;
                f.IsDefault = [=] { return get().ToString(0) == usual.ToString(0); };
                f.Reset = [=] { set(usual); };
                rows.push_back(std::move(f));
            }
            // A number may come from the blackboard.
            if (source.kind == E::Number && std::any_of(tree.keys.begin(), tree.keys.end(), [](const auto& k) { return k.kind == EBoardKind::Number; })) {
                std::vector<std::string> names{"Fixed"};
                for (const auto& k : tree.keys) if (k.kind == EBoardKind::Number) names.push_back(k.name);
                if (named && std::find(names.begin(), names.end(), get().AsString().substr(1)) == names.end()) names.push_back(get().AsString().substr(1));
                auto f = Field::Make(Kind::Choice, named ? field : "   from", "Take the number from the blackboard");
                f.Undo = false;
                f.Options = names;
                f.Get = [=](int) { const auto& own = get().AsString(); const auto at = own.empty() ? names.end() : std::find(names.begin() + 1, names.end(), own.substr(1)); return BppValue(at == names.end() ? 0 : int(at - names.begin())); };
                f.Set = [=, usual = source.usual](int, const BppValue& value) { const auto i = size_t(value.AsInt()); if (!i) { if (!get().AsString().empty()) set(usual); } else if (i < names.size()) set("$" + names[i]); };
                rows.push_back(std::move(f));
            }
        }
    }
    void Rename(const std::string& from, const std::string& to) {
        const auto change = [&](const std::string& typeName, FJson& values) {
            const auto* type = FBehaviorTypes::Find(typeName);
            if (type) for (const auto& f : type->fields) { const auto own = values[f.name.c_str()].AsString(); if (f.kind == FBehaviorField::EKind::Key ? own == from : own == "$" + from) values.Set(f.name, (f.kind == FBehaviorField::EKind::Key ? "" : "$") + to); }
        };
        for (auto& k : tree.keys) if (k.name == from) k.name = to;
        for (auto& n : tree.nodes) { change(n.type, n.values); for (auto& r : n.rules) change(r.type, r.values); for (auto& s : n.services) change(s.type, s.values); }
    }
    std::vector<Field> Rows(uint32_t id) override { return tree.Find(id) ? NodeRows(id) : TreeRows(); }
    std::vector<Field> NodeRows(uint32_t id) {
        const auto& node = *tree.Find(id);
        std::vector<Field> rows{Field::Heading(node.type)};
        auto title = Field::Make(Kind::Text, "Name", "Free. A state machine finds its states by this name");
        title.Undo = false;
        title.Get = [this, id](int) { const auto* n = tree.Find(id); return BppValue(n ? n->name : std::string()); };
        title.Set = [this, id](int, const BppValue& v) { if (auto* n = tree.Find(id)) { n->name = v.AsString(); Done("name" + std::to_string(id)); } };
        rows.push_back(std::move(title));
        AddFields(rows, node.type, id, -1);
        if (const auto* type = FBehaviorTypes::Find(node.type); type && !type->help.empty()) rows.push_back(Field::Info("About", [text = type->help] { return text; }, type->help));
        if (id != tree.root && FBehaviorTypes::Find(node.type) && FBehaviorTypes::Find(node.type)->kind == EBehaviorKind::Composite && !tree.ParentOf(id)) rows.push_back(Field::Button("Root", "The tree begins here", [] { return std::string("Make it the root"); }, [this, id] { tree.root = id; Done(); }));
        int place = 0;
        for (const bool rules : {true, false}) {
            const auto& parts = rules ? node.rules : node.services;
            for (size_t i = 0; i < parts.size(); ++i, ++place) {
                rows.push_back(Field::Heading((rules ? "Rule: " : "Service: ") + parts[i].type));
                AddFields(rows, parts[i].type, id, place);
                rows.push_back(Field::Button("", "", [] { return std::string("Remove"); }, [this, id, rules, i] { if (auto* n = tree.Find(id)) { auto& all = rules ? n->rules : n->services; if (i < all.size()) { all.erase(all.begin() + int(i)); Done(); } } }));
            }
        }
        rows.push_back(Field::Heading("More"));
        for (const bool rules : {true, false}) rows.push_back(Field::Button(rules ? "Rule" : "Service", rules ? "A condition, a time limit or a repetition for this node" : "Something that happens again and again while this node is active", [] { return std::string("Add"); }, [this, id, rules] {
            std::vector<FPickerItem> items;
            for (const auto& type : FBehaviorTypes::All()) if (type.kind == (rules ? EBehaviorKind::Rule : EBehaviorKind::Service)) items.push_back({type.name, type.name, rules ? Icon::Filter : Icon::Refresh, rules ? "Rules" : "Services", type.help});
            Studio().OpenPicker(rules ? "Add a rule" : "Add a service", std::move(items), [name = this->name, id, rules](const std::string& chosen) {
                auto* panel = GraphPanel::Current();
                auto* self = panel ? dynamic_cast<FBehaviorDocument*>(panel->Document()) : nullptr;
                auto* n = self && self->name == name ? self->tree.Find(id) : nullptr;
                if (!n) return;
                FBehaviorPart part{chosen};
                for (const auto& f : FBehaviorTypes::Find(chosen)->fields) part.values.Set(f.name, f.usual);
                (rules ? n->rules : n->services).push_back(std::move(part));
                Done();
            });
        }));
        return rows;
    }
    std::vector<Field> TreeRows() {
        std::vector<Field> rows;
        if (const auto* live = mind.Get()) {
            rows.push_back(Field::Heading("Running game"));
            rows.push_back(Field::Button("Character", "Whose thoughts are shown", [this] { return mind.Get() ? mind->GetOwner()->GetName() : std::string("None"); }, [this] {
                std::vector<FPickerItem> items;
                for (const auto* m : Characters()) items.push_back({m->GetOwner()->GetName(), std::to_string(Number(m)), Icon::Character, "Characters", {}});
                Studio().OpenPicker("Character", std::move(items), [](const std::string& chosen) { if (auto* panel = GraphPanel::Current()) if (auto* self = dynamic_cast<FBehaviorDocument*>(panel->Document())) { self->watched = uint32_t(std::stoul(chosen)); self->mind = TWeakObjectPtr<UBehaviorComponent>(); } });
            }));
            for (const auto& [key, value] : live->GetBlackboard().All()) rows.push_back(Field::Info(key, [this, key = key] {
                if (!mind.Get()) return std::string();
                const auto& v = mind->GetBlackboard().Get(key);
                if (v.kind == EBoardKind::Object) { const auto* actor = mind->GetActor(key); return actor ? actor->GetName() : std::string("None"); }
                return v.kind == EBoardKind::Nothing ? std::string("-") : v.ToString();
            }));
        }
        rows.push_back(Field::Heading("Blackboard"));
        for (size_t i = 0; i < tree.keys.size(); ++i) {
            const auto key = [this, i]() -> FBehaviorKey* { return i < tree.keys.size() ? &tree.keys[i] : nullptr; };
            rows.push_back(Field::Button(tree.keys[i].name, "Click to change it", [key] { const auto* k = key(); return std::string(k ? KindNames[int(k->kind)] : ""); }, [this, i] { openKey = openKey == int(i) ? -1 : int(i); Studio().dirty = true; }));
            if (openKey != int(i)) continue;
            auto title = Field::Make(Kind::Text, "   Name", "Nodes that use it follow");
            title.Undo = false;
            title.Get = [key](int) { const auto* k = key(); return BppValue(k ? k->name : std::string()); };
            title.Set = [this, key](int, const BppValue& v) { const auto to = v.AsString(); if (auto* k = key(); k && !to.empty() && k->name != to && std::none_of(tree.keys.begin(), tree.keys.end(), [&](const auto& other) { return other.name == to; })) { Rename(std::string(k->name), to); Done(); } };
            rows.push_back(std::move(title));
            auto kind = Field::Make(Kind::Choice, "   Kind");
            kind.Undo = false;
            kind.Options.assign(KindNames + 1, KindNames + 6);
            kind.Get = [key](int) { const auto* k = key(); return BppValue(k ? std::max(0, int(k->kind) - 1) : 0); };
            kind.Set = [key](int, const BppValue& v) { if (auto* k = key()) { k->kind = EBoardKind(std::clamp(int(v.AsInt()), 0, 4) + 1); k->usual = {}; Done(); } };
            rows.push_back(std::move(kind));
            const auto now = tree.keys[i].kind;
            if (now == EBoardKind::Toggle || now == EBoardKind::Number || now == EBoardKind::Text) {
                auto value = Field::Make(now == EBoardKind::Toggle ? Kind::Toggle : now == EBoardKind::Number ? Kind::Number : Kind::Text, "   At start", "Value when a character begins");
                value.Undo = false;
                value.Range(-100000, 100000, .1, 2);
                value.Get = [key, now](int) { const auto* k = key(); return !k ? BppValue() : now == EBoardKind::Text ? BppValue(k->usual.text) : now == EBoardKind::Toggle ? BppValue(k->usual.number != 0) : BppValue(k->usual.number); };
                value.Set = [key, now, i](int, const BppValue& v) { if (auto* k = key()) { k->usual = now == EBoardKind::Text ? FBoardValue(v.AsString()) : now == EBoardKind::Toggle ? FBoardValue(v.AsBool()) : FBoardValue(double(v.AsFloat())); Done("key" + std::to_string(i)); } };
                rows.push_back(std::move(value));
            }
            rows.push_back(Field::Button("", "", [] { return std::string("Remove"); }, [this, i] { if (i < tree.keys.size()) { tree.keys.erase(tree.keys.begin() + int(i)); openKey = -1; Done(); } }));
        }
        rows.push_back(Field::Button("New value", "Nodes share these values. Perception writes Target, Sees Target, Last Seen, Target Distance and Noise", [] { return std::string("Add"); }, [] {
            std::vector<FPickerItem> items;
            for (const auto& [label, kind] : {std::pair<const char*, EBoardKind>{"Target", EBoardKind::Object}, {"Sees Target", EBoardKind::Toggle}, {"Last Seen", EBoardKind::Place}, {"Target Distance", EBoardKind::Number}, {"Noise", EBoardKind::Place}}) items.push_back({label, std::string(1, char('0' + int(kind))) + label, Icon::Eye, "Written by perception", KindNames[int(kind)]});
            for (int k = 1; k <= 5; ++k) items.push_back({KindNames[k], std::string(1, char('0' + k)), Icon::Add, "Own value", {}});
            Studio().OpenPicker("New value", std::move(items), [](const std::string& chosen) {
                auto* panel = GraphPanel::Current();
                auto* self = panel ? dynamic_cast<FBehaviorDocument*>(panel->Document()) : nullptr;
                if (!self) return;
                auto name = chosen.substr(1);
                const auto taken = [&](const std::string& n) { return std::any_of(self->tree.keys.begin(), self->tree.keys.end(), [&](const auto& k) { return k.name == n; }); };
                if (name.empty()) { name = "Value"; for (int i = 2; taken(name); ++i) name = "Value " + std::to_string(i); }
                if (taken(name)) { Studio().Notify(name + " exists already"); return; }
                self->tree.keys.push_back({name, EBoardKind(chosen[0] - '0'), {}});
                self->openKey = int(self->tree.keys.size()) - 1;
                Done();
            });
        }));
        if (!problems.empty()) { rows.push_back(Field::Heading("Problems")); for (size_t i = 0; i < std::min<size_t>(problems.size(), 12); ++i) { const auto* n = tree.Find(problems[i].node); rows.push_back(Field::Info(n ? n->name.empty() ? n->type : n->name : "Tree", [text = problems[i].text] { return text; }, problems[i].text)); } }
        return rows;
    }
};
/** Walks around, and follows a player that it sees. It works as soon as the character has the three components. */
FBehaviorTree Beginning() {
    FBehaviorTree t;
    t.keys = {{"Target", EBoardKind::Object, {}}, {"Sees Target", EBoardKind::Toggle, {}}, {"Last Seen", EBoardKind::Place, {}}, {"Place", EBoardKind::Place, {}}};
    const auto add = [&](const char* type, uint32_t parent, glm::vec2 place, std::initializer_list<std::pair<const char*, FJson>> values = {}) { const auto id = t.Add(type, place); for (const auto& [name, value] : values) t.Find(id)->values.Set(name, value); if (parent) t.Connect(parent, id); return id; };
    const auto root = add("Selector", 0, {0, 120}), hunt = add("Move To", root, {260, 0}, {{"Target", "Target"}, {"Distance", 2.}}), walk = add("Sequence", root, {260, 180});
    t.Find(hunt)->name = "Follow";
    FBehaviorPart sees{"Check"};
    for (const auto& field : FBehaviorTypes::Find("Check")->fields) sees.values.Set(field.name, field.usual);
    sees.values.Set("Key", "Sees Target");
    sees.values.Set("Test", "is set");
    sees.values.Set("Interrupt", "both");
    t.Find(hunt)->rules.push_back(sees);
    add("Random Place", walk, {520, 120}, {{"Radius", 10.}, {"Result", "Place"}});
    add("Move To", walk, {520, 230}, {{"Target", "Place"}});
    add("Wait", walk, {520, 340}, {{"Seconds", 2.}});
    return t;
}
}
FGraphKind BehaviorGraphKind() {
    return {EAssetType::BehaviorTree, "Behavior tree", Icon::Modifier, "What a character wants to do", "Behavior tree", [](const std::string& name) -> std::shared_ptr<FGraphDocument> {
        const auto tree = FBehaviorAssets::Load(name);
        if (!tree) return nullptr;
        auto document = std::make_shared<FBehaviorDocument>();
        document->tree = *tree;
        return document;
    }, [](const std::string& name, std::string&) { return FBehaviorAssets::Save(name, Beginning()); }};
}
