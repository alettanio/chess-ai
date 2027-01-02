// Procedural graphs in the graph editor.
#include "App/Areas.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/GraphPanel.hpp"
#include "App/UI/Icons.hpp"
#include "Core/Text.hpp"
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/Procedural.hpp"
#include "SceneEditor/Landscape.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP;
using namespace BPP::SceneEditor;
using Field = FPropertyField;
using Kind = Field::EKind;
namespace {
StudioUI& Studio() { return *StudioUI::Get(); }
struct FProceduralDocument final : FGraphDocument {
    FProceduralGraph graph;
    std::vector<FBehaviorProblem> problems;
    std::string last;
    EAssetType Type() const override { return EAssetType::Procedural; }
    std::string Text() const override { return graph.ToJson().ToString(0); }
    void Read(const std::string& text) override { FJson json; if (FJson::Parse(text, json)) graph = FProceduralGraph::FromJson(json); }
    bool Write(std::string&) override { return FProceduralGraph::Save(name, graph); }
    void Describe(NodeCanvas& canvas) override {
        problems = graph.Check();
        for (const auto& n : graph.nodes) {
            const auto* type = FProceduralGraph::FindType(n.type);
            FNodeView view;
            view.Id = n.id;
            view.Title = n.type;
            const auto group = type ? type->category : std::string();
            view.Color = group == "Points" ? Colors::Rgb(0x3E6FB0) : group == "Choose" ? Colors::Rgb(0x8C7A2B) : group == "Change" ? Colors::Rgb(0x5B4F9E) : group.empty() ? Colors::Rgb(0x8A3030) : Colors::Rgb(0x4E8A3A);
            view.Place = {n.place.x, n.place.y};
            if (type) {
                int count = 0;
                for (const auto& f : type->fields) { const auto& v = n.values[f.name.c_str()]; char number[24]; std::snprintf(number, sizeof number, "%.4g", v.AsNumber()); const auto own = v.Kind() == FJson::EKind::Number ? v.AsNumber() == 0 ? std::string() : std::string(number) : v.AsString(); if (own.empty() || ++count > 3) continue; view.Subtitle += (view.Subtitle.empty() ? "" : "  ") + (own[0] == '*' ? own.substr(1) : own); }
                for (size_t i = 0; i < type->inputs.size(); ++i) view.Inputs.push_back({type->inputs[i], Colors::Rgb(0xC7CED8), std::any_of(graph.links.begin(), graph.links.end(), [&](const auto& l) { return l.to == n.id && l.input == int(i); }), {}});
                if (type->output) view.Outputs.push_back({"Points", Colors::Rgb(0xC7CED8), std::any_of(graph.links.begin(), graph.links.end(), [&](const auto& l) { return l.from == n.id; }), {}});
            }
            for (const auto& p : problems) if (p.node == n.id) { view.Error = p.text; break; }
            canvas.Nodes.push_back(std::move(view));
        }
        for (const auto& l : graph.links) canvas.Links.push_back({l.from, 0, l.to, l.input, Colors::Rgb(0x8592A3)});
    }
    void Move(uint32_t node, FVector2D place) override { if (auto* n = graph.Find(node)) n->place = {place.X, place.Y}; }
    std::string Connect(uint32_t from, int, uint32_t to, int input) override { return graph.Connect(from, to, input); }
    bool Disconnect(const FLinkView& link) override { const auto before = graph.links.size(); graph.links.erase(std::remove_if(graph.links.begin(), graph.links.end(), [&](const auto& l) { return l.to == link.To && l.input == link.Input; }), graph.links.end()); return graph.links.size() != before; }
    bool Remove(uint32_t node) override { graph.Remove(node); return true; }
    std::vector<FPickerItem> Types(uint32_t from, int, bool fromOutput) const override {
        std::vector<FPickerItem> items;
        for (const auto& t : FProceduralGraph::Types()) if (!from || (fromOutput ? !t.inputs.empty() : t.output)) items.push_back({t.name, t.name, t.category == "Result" ? Icon::Cube : t.category == "Ground" ? Icon::Plane : Icon::Vertex, t.category, t.help});
        return items;
    }
    uint32_t Add(const std::string& type, FVector2D place) override { return graph.Add(type, {place.X, place.Y}); }
    FJson Copy(const std::set<uint32_t>& nodes) const override { FProceduralGraph part; for (const auto& n : graph.nodes) if (nodes.count(n.id)) part.nodes.push_back(n); for (const auto& l : graph.links) if (nodes.count(l.from) && nodes.count(l.to)) part.links.push_back(l); return part.ToJson(); }
    std::set<uint32_t> Paste(const FJson& json, FVector2D place, bool usePlace) override {
        const auto part = FProceduralGraph::FromJson(json);
        std::map<uint32_t, uint32_t> numbers;
        glm::vec2 low(1e9f);
        for (const auto& n : part.nodes) low = glm::min(low, n.place);
        const auto corner = usePlace ? glm::vec2(place.X, place.Y) : low + 30.f;
        std::set<uint32_t> fresh;
        for (const auto& n : part.nodes) { const auto id = graph.Add(n.type, glm::round((n.place - low + corner) / 10.f) * 10.f); graph.Find(id)->values = n.values; numbers[n.id] = id; fresh.insert(id); }
        for (const auto& l : part.links) graph.Connect(numbers[l.from], numbers[l.to], l.input);
        return fresh;
    }
    std::string RowsKey(uint32_t node) const override { return std::to_string(problems.size()) + (graph.Find(node) ? graph.Find(node)->type : std::string()); }
    std::string Notice() const override { return problems.empty() ? last : problems[0].text + (problems.size() > 1 ? "  (" + std::to_string(problems.size()) + ")" : ""); }
    const char* UseText() const override { return "Run"; }
    /** The active object gets the graph, and its world is made again. */
    void Use() override {
        auto& scene = Studio().scene;
        if (scene.active < 0) { Studio().Notify("Select a landscape or another object first", Slate::ENotification::Warning); return; }
        scene.Checkpoint();
        scene.components[size_t(scene.active)].procedural = name;
        Studio().RunProcedural();
        const int i = scene.active;
        last = i >= 0 && scene.components[size_t(i)].foliage ? std::to_string(scene.components[size_t(i)].foliage->Num()) + " plants" : std::string();
    }
    std::vector<Field> Rows(uint32_t id) override {
        std::vector<Field> rows;
        const auto* node = graph.Find(id);
        const auto* type = node ? FProceduralGraph::FindType(node->type) : nullptr;
        if (!type) {
            rows.push_back(Field::Heading("Graph"));
            rows.push_back(Field::Info("Nodes", [this] { return std::to_string(graph.nodes.size()); }));
            rows.push_back(Field::Info("Run", [] { return std::string("for the active object"); }, "Points come from the left, results are on the right. Run replaces what was made before"));
            if (!problems.empty()) { rows.push_back(Field::Heading("Problems")); for (size_t i = 0; i < std::min<size_t>(12, problems.size()); ++i) { const auto* n = graph.Find(problems[i].node); rows.push_back(Field::Info(n ? n->type : "Graph", [text = problems[i].text] { return text; }, problems[i].text)); } }
            return rows;
        }
        rows.push_back(Field::Heading(node->type));
        for (const auto& source : type->fields) {
            using E = FBehaviorField::EKind;
            const auto field = source.name, group = std::to_string(id) + field;
            const auto get = [this, id, field]() -> const FJson& { static const FJson none; const auto* n = graph.Find(id); return n ? n->values[field.c_str()] : none; };
            const auto set = [this, id, field, group](FJson v) { if (auto* n = graph.Find(id)) { n->values.Set(field, std::move(v)); if (auto* panel = GraphPanel::Current()) panel->Changed(group); } };
            if (source.kind == E::Asset) {
                const bool plant = field == "Mesh";
                rows.push_back(Field::Button(field, source.help, [get] { const auto& own = get().AsString(); return own.empty() ? std::string("Choose") : own[0] == '*' ? own.substr(1) : own; }, [plant, set] {
                    std::vector<FPickerItem> items;
                    if (plant) for (const char* own : {"*Grass", "*Bush", "*Tree", "*Stone"}) items.push_back({own + 1, own, Icon::Cube, "Engine", {}});
                    for (const auto kind : {EAssetType::Prefab, EAssetType::Model, EAssetType::Mesh}) if (!plant || kind != EAssetType::Prefab) for (const auto& item : FAssets::Get().List(kind, true)) items.push_back({item.Name, item.Name, Icon::Mesh, AssetTypeName(kind), item.File});
                    Studio().OpenPicker("Asset", std::move(items), [set](const std::string& chosen) { if (GraphPanel::Current()) set(chosen); });
                }));
                continue;
            }
            const auto kind = source.kind == E::Toggle ? Kind::Toggle : source.kind == E::Number ? Kind::Number : Kind::Text;
            auto f = Field::Make(kind, field, source.help);
            f.Undo = false;
            f.Range(-100000, 5000000, .05, 2);
            f.Get = [=](int) { const auto& v = get(); return kind == Kind::Toggle ? BppValue(v.AsBool()) : kind == Kind::Number ? BppValue(v.AsNumber()) : BppValue(v.AsString()); };
            f.Set = [=](int, const BppValue& v) { if (kind == Kind::Toggle) set(v.AsBool()); else if (kind == Kind::Number) set(v.AsFloat()); else set(v.AsString()); };
            f.IsDefault = [=, usual = source.usual] { return get().ToString(0) == usual.ToString(0); };
            f.Reset = [=, usual = source.usual] { set(usual); };
            rows.push_back(std::move(f));
        }
        rows.push_back(Field::Info("About", [text = type->help] { return text; }, type->help));
        return rows;
    }
};
}
FGraphKind ProceduralGraphKind() {
    return {EAssetType::Procedural, "Procedural graph", Icon::World, "Plants, objects and hills by rules", "Procedural graph", [](const std::string& name) -> std::shared_ptr<FGraphDocument> {
        auto document = std::make_shared<FProceduralDocument>();
        return FProceduralGraph::Load(name, document->graph) ? document : nullptr;
    }, [](const std::string& name, std::string&) { return FProceduralGraph::Save(name, FProceduralGraph::Create()); }};
}
