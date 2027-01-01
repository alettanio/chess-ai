// The Landscape tab of the details: brushes, hills, layers and plants.
#include "App/UI/DetailsPanel.hpp"
#include "App/Areas.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "Engine/Assets/Assets.hpp"
#include <algorithm>
using namespace BPP;
using namespace BPP::SceneEditor;
using Field = FPropertyField;
using Kind = Field::EKind;
namespace {
StudioUI& Ui() { return *StudioUI::Get(); }
Component* Active() { auto& s = Ui().scene; return s.active < 0 ? nullptr : &s.components[size_t(s.active)]; }
const FLandscape* Land() { const auto* c = Active(); return c ? c->landscape.get() : nullptr; }
const FFoliage* Plants() { const auto* c = Active(); return c ? c->foliage.get() : nullptr; }
Field Number(const char* label, const char* tip, double low, double high, double step, int digits, std::function<double()> get, std::function<void(double)> set) {
    auto f = Field::Make(Kind::Number, label, tip);
    f.Range(low, high, step, digits);
    f.Undo = false;
    f.Get = [get](int) { return BppValue(get()); };
    f.Set = [set](int, const BppValue& v) { set(double(v.AsFloat())); };
    return f;
}
Field Toggle(const char* label, const char* tip, std::function<bool()> get, std::function<void(bool)> set) { auto f = Field::Make(Kind::Toggle, label, tip); f.Undo = false; f.Get = [get](int) { return BppValue(get()); }; f.Set = [set](int, const BppValue& v) { set(v.AsBool()); }; return f; }
template<class T> void ChangePlants(T&& change) { auto& ui = Ui(); if (!Plants()) return; ui.BeginChange(); auto& all = ui.scene.EditFoliage(ui.scene.active); change(all); all.Changed(); ui.dirty = true; }
template<class T> void ChangeLayer(int i, T&& change) { auto& ui = Ui(); if (!Land()) return; ui.BeginChange(); auto& land = ui.scene.EditLandscape(ui.scene.active); change(land.Materials[size_t(i)]); land.LayersChanged(); ui.dirty = true; }
Field Asset(const char* label, const char* tip, std::vector<EAssetType> types, std::vector<FPickerItem> first, std::function<std::string()> get, std::function<void(const std::string&)> set) {
    return Field::Button(label, tip, [get] { const auto own = get(); return own.empty() ? std::string("None") : own[0] == '*' ? own.substr(1) : own; }, [=] {
        auto items = first;
        for (const auto type : types) for (const auto& item : FAssets::Get().List(type, true)) items.push_back({item.Name, item.Name, type == EAssetType::Texture ? Icon::Picture : type == EAssetType::Material ? Icon::Material : Icon::Mesh, AssetTypeName(type), item.File});
        Ui().OpenPicker(label, std::move(items), set);
    });
}
}
std::string DetailsPanel::LandStructure() const {
    std::string text = std::to_string(int(Ui().land.Tool)) + " " + std::to_string(Ui().land.Plant) + (Land() ? " land" : "");
    if (const auto* c = Active()) text += (c->path ? " path" + std::to_string(int(c->path->Kind)) + std::to_string(c->path->Points.size()) : "") + c->procedural;
    if (const auto* plants = Plants()) for (const auto& t : plants->Types) text += "," + t.Mesh;
    return text;
}
DetailsPanel::FFields DetailsPanel::LandFields() {
    auto& tools = Ui().land;
    FFields fields;
    const bool ground = Land();
    // ---- Path
    if (const auto* own = Active(); own && own->path) {
        const auto path = []() -> const FPath* { const auto* c = Active(); return c ? c->path.get() : nullptr; };
        const auto change = [](const std::function<void(FPath&)>& work) { auto& ui = Ui(); if (!Active() || !Active()->path) return; ui.BeginChange(); auto p = *Active()->path; work(p); ui.scene.SetPath(ui.scene.active, p); ui.dirty = true; };
        fields.push_back(Field::Heading("Path"));
        fields.push_back(Field::Button("Points", "Click on the ground to add points, pull them, or click with Ctrl to remove them. Escape ends", [path] { const auto* p = path(); return std::to_string(p ? p->Points.size() : 0) + (Ui().land.Tool == ELandTool::Path ? "  drawing" : "  draw"); }, [] { Ui().SetLandTool(Ui().land.Tool == ELandTool::Path ? ELandTool::None : ELandTool::Path); }));
        auto kind = Field::Make(Kind::Choice, "Along it", "Mesh that is made along the curve");
        kind.Undo = false;
        kind.Options = {"Nothing", "Road", "River", "Rails", "Wall", "Fence", "Tube", "Model"};
        kind.Get = [path](int) { const auto* p = path(); return BppValue(p ? int(p->Kind) : 0); };
        kind.Set = [change](int, const BppValue& v) { change([&](FPath& p) { p.Kind = FPath::EKind(std::clamp(int(v.AsInt()), 0, 7)); }); };
        fields.push_back(std::move(kind));
        if (own->path->Kind == FPath::EKind::Model) fields.push_back(Asset("Model", "Its Z axis follows the path", {EAssetType::Mesh}, {}, [path] { const auto* p = path(); return p ? p->Model : std::string(); }, [change](const std::string& v) { change([&](FPath& p) { p.Model = v; }); }));
        for (const auto& [label, tip, member, low, high, step] : {std::tuple<const char*, const char*, float FPath::*, double, double, double>{"Width", "Of a fence the distance between its posts", &FPath::Width, .01, 1000, .1}, {"Height", "Thickness of a road", &FPath::Height, .001, 1000, .05}, {"Detail", "Distance between two cross sections", &FPath::Step, .05, 100, .1}, {"Lift", "Above the ground", &FPath::Lift, -100, 100, .01}})
            fields.push_back(Number(label, tip, low, high, step, 2, [path, m = member] { const auto* p = path(); return p ? double(p->*m) : 0; }, [change, m = member](double v) { change([&](FPath& p) { p.*m = float(v); }); }));
        fields.push_back(Toggle("Closed", "The end meets the beginning", [path] { const auto* p = path(); return p && p->bClosed; }, [change](bool v) { change([&](FPath& p) { p.bClosed = v; }); }));
        fields.push_back(Toggle("On the ground", "Follows the landscape below it", [path] { const auto* p = path(); return p && p->bOnGround; }, [change](bool v) { change([&](FPath& p) { p.bOnGround = v; }); }));
        fields.push_back(Field::Info("Length", [path] { const auto* p = path(); char text[32]; std::snprintf(text, sizeof text, "%.1f units", p ? double(p->Length()) : 0); return std::string(text); }));
        fields.push_back(Number("Slope beside", "Width of the soft border of the flat strip", 0, 100, .25, 2, [] { return Ui().land.PathSoft; }, [](double v) { Ui().land.PathSoft = float(v); }));
        auto layer = Field::Make(Kind::Choice, "Paint below", "Layer of the landscape");
        layer.Undo = false;
        layer.Options = {"Nothing", "Layer 1", "Layer 2", "Layer 3", "Layer 4"};
        layer.Get = [](int) { return BppValue(Ui().land.PathLayer + 1); };
        layer.Set = [](int, const BppValue& v) { Ui().land.PathLayer = std::clamp(int(v.AsInt()) - 1, -1, 3); };
        fields.push_back(std::move(layer));
        fields.push_back(Field::Button("Landscape", "The ground below the path becomes flat across it", [] { return std::string("Level the ground"); }, [] { auto& ui = Ui(); ui.BeginChange(); ui.scene.LevelGround(ui.scene.active, ui.land.PathSoft, ui.land.PathLayer); ui.dirty = true; }));
    }
    // ---- Rules
    fields.push_back(Field::Heading("Procedural"));
    fields.push_back(Asset("Graph", "Plants, objects and hills by rules", {EAssetType::Procedural}, {{"None", "", Icon::Close, "", {}}}, [] { const auto* c = Active(); return c ? c->procedural : std::string(); }, [](const std::string& v) { if (auto* c = Active()) { Ui().BeginChange(); c->procedural = v; Ui().dirty = true; } }));
    if (const auto* own = Active(); own && !own->procedural.empty()) {
        fields.push_back(Number("Seed", "Another number makes another world with the same rules", 0, 1000000, 1, 0, [] { const auto* c = Active(); return c ? double(c->proceduralSeed) : 0; }, [](double v) { if (auto* c = Active()) { c->proceduralSeed = uint32_t(std::max(0., v)); Ui().dirty = true; } }));
        fields.push_back(Field::Button("World", "Replaces what the graph has made before", [] { return std::string("Run"); }, [] { Ui().scene.Checkpoint(); Ui().RunProcedural(); }));
        fields.push_back(Field::Button("", "Removes what the graph has made", [] { return std::string("Clear"); }, [] { Ui().scene.Checkpoint(); const auto uid = Active()->uid; Ui().scene.ClearProcedural(Ui().scene.active); Ui().scene.Select(Ui().scene.IndexOf(uid), false); Ui().dirty = true; }));
        fields.push_back(Field::Button("Rules", "Open the graph editor", [] { return std::string("Edit graph"); }, [] { if (const auto* c = Active()) Ui().Areas().OpenGraph(c->procedural); }));
    }
    if (!ground && !Plants()) return fields;
    // ---- Brush
    fields.push_back(Field::Heading("Brush"));
    auto tool = Field::Make(Kind::Choice, "Tool", "Draw in the viewport with the left mouse button. Ctrl does the opposite, Shift smooths, Alt with the wheel changes the size, Escape ends");
    tool.Undo = false;
    std::vector<ELandTool> kinds{ELandTool::None};
    tool.Options = {"Off"};
    if (ground) for (const auto& [name, kind] : {std::pair<const char*, ELandTool>{"Raise", ELandTool::Raise}, {"Lower", ELandTool::Lower}, {"Smooth", ELandTool::Smooth}, {"Flatten", ELandTool::Flatten}, {"Noise", ELandTool::Noise}, {"Erode", ELandTool::Erode}, {"Paint a layer", ELandTool::Paint}}) { tool.Options.push_back(name); kinds.push_back(kind); }
    if (Plants()) { tool.Options.insert(tool.Options.end(), {"Plant", "Remove plants"}); kinds.insert(kinds.end(), {ELandTool::Plant, ELandTool::Clear}); }
    tool.Get = [kinds](int) { const auto at = std::find(kinds.begin(), kinds.end(), Ui().land.Tool); return BppValue(at == kinds.end() ? 0 : int(at - kinds.begin())); };
    tool.Set = [kinds](int, const BppValue& v) { if (size_t(v.AsInt()) < kinds.size()) Ui().SetLandTool(kinds[size_t(v.AsInt())]); };
    fields.push_back(std::move(tool));
    fields.push_back(Number("Size", "Radius of the circle", .25, 200, .25, 2, [] { return Ui().land.Brush.Radius; }, [](double v) { Ui().land.Brush.Radius = float(v); }));
    fields.push_back(Number("Strength", "", .01, 10, .05, 2, [] { return Ui().land.Brush.Strength; }, [](double v) { Ui().land.Brush.Strength = float(v); }));
    fields.push_back(Number("Soft edge", "Part of the circle in which the strength fades out", 0, 1, .05, 2, [] { return Ui().land.Brush.Falloff; }, [](double v) { Ui().land.Brush.Falloff = float(v); }));
    if (tools.Tool == ELandTool::Paint) {
        auto layer = Field::Make(Kind::Choice, "Layer", "Painted by the brush");
        layer.Undo = false;
        for (const auto& m : Land()->Materials) layer.Options.push_back(m.Name);
        layer.Get = [](int) { return BppValue(Ui().land.Brush.Layer); };
        layer.Set = [](int, const BppValue& v) { Ui().land.Brush.Layer = std::clamp(int(v.AsInt()), 0, FLandscape::Layers - 1); };
        fields.push_back(std::move(layer));
    }
    if (tools.Tool == ELandTool::Clear) fields.push_back(Toggle("All kinds", "Off only removes the chosen kind", [] { return Ui().land.EveryPlant; }, [](bool v) { Ui().land.EveryPlant = v; }));
    if (ground) {
        // ---- Hills
        fields.push_back(Field::Heading("Hills"));
        fields.push_back(Number("Seed", "Every number gives another landscape", 0, 1000000, 1, 0, [] { return Ui().land.Noise.Seed; }, [](double v) { Ui().land.Noise.Seed = uint32_t(std::max(0., v)); }));
        for (const auto& [label, tip, member, low, high, step] : {std::tuple<const char*, const char*, float FLandscapeNoise::*, double, double, double>{"Height", "Of the highest hills", &FLandscapeNoise::Height, 0, 2000, 1}, {"Width", "Of the largest hills", &FLandscapeNoise::Size, 1, 10000, 5}, {"Roughness", "Strength of small bumps", &FLandscapeNoise::Roughness, 0, 1, .02}, {"Ridges", "0 is round, 1 has sharp mountains", &FLandscapeNoise::Ridges, 0, 1, .05}, {"Terraces", "Height of flat steps, 0 for none", &FLandscapeNoise::Terraces, 0, 200, .5}, {"Island", "1 lowers the border", &FLandscapeNoise::Island, 0, 1, .05}})
            fields.push_back(Number(label, tip, low, high, step, 2, [m = member] { return double(Ui().land.Noise.*m); }, [m = member](double v) { Ui().land.Noise.*m = float(v); }));
        fields.push_back(Toggle("Keep the ground", "Adds the hills to what is there", [] { return Ui().land.Noise.bAdd; }, [](bool v) { Ui().land.Noise.bAdd = v; }));
        fields.push_back(Field::Button("Hills", "Replaces the heights. Undo brings them back", [] { return std::string("Make hills"); }, [] { Ui().StartLandWork("Hills", [n = Ui().land.Noise](FLandscape& l) { l.Generate(n); }); }));
        fields.push_back(Number("Drops", "More drops dig deeper valleys", 1000, 5000000, 5000, 0, [] { return Ui().land.Erosion.Drops; }, [](double v) { Ui().land.Erosion.Drops = int(v); }));
        fields.push_back(Field::Button("Rain", "Water carries ground into the valleys", [] { return std::string("Erode"); }, [] { Ui().StartLandWork("Erosion", [e = Ui().land.Erosion](FLandscape& l) { l.Erode(e); }); }));
        fields.push_back(Field::Button("Layers", "Rock on steep places and the last layer on high ones, see below", [] { return std::string("Paint by slope and height"); }, [] { Ui().StartLandWork("Painting", [r = Ui().land.Paint](FLandscape& l) { l.AutoPaint(r); }); }));
        fields.push_back(Number("Rock from", "Slope in degrees", 0, 90, 1, 0, [] { return Ui().land.Paint.SteepFrom; }, [](double v) { Ui().land.Paint.SteepFrom = float(v); Ui().land.Paint.SteepTo = float(std::min(90., v + 10)); }));
        fields.push_back(Number("Snow from", "Height. Large numbers leave it out", -10000, 10000, 1, 1, [] { return std::min(10000.f, Ui().land.Paint.HighFrom); }, [](double v) { Ui().land.Paint.HighFrom = v >= 10000 ? 1e9f : float(v); Ui().land.Paint.HighTo = Ui().land.Paint.HighFrom + 4; }));
        // ---- Size and files
        fields.push_back(Field::Heading("Size"));
        fields.push_back(Field::Info("Ground", [] { const auto* l = Land(); char text[64] = ""; if (l) std::snprintf(text, sizeof text, "%d x %d corners, %.0f units", l->Corners(), l->Corners(), double(l->Size())); return std::string(text); }));
        auto parts = Field::Make(Kind::Choice, "Parts", "64 corners each, on both sides. The middle stays when the number changes");
        static const int sizes[]{1, 2, 4, 8, 16, 32, 64};
        for (const int n : sizes) parts.Options.push_back(std::to_string(n) + " x " + std::to_string(n));
        parts.Undo = false;
        parts.Get = [](int) { const auto* l = Land(); return BppValue(l ? int(std::lower_bound(std::begin(sizes), std::end(sizes), l->Parts()) - std::begin(sizes)) : 0); };
        parts.Set = [](int, const BppValue& v) { const auto i = size_t(v.AsInt()); if (i < std::size(sizes) && Land() && Land()->Parts() != sizes[i]) Ui().StartLandWork("Size", [n = sizes[i]](FLandscape& l) { l.Resize(n); }); };
        fields.push_back(std::move(parts));
        fields.push_back(Number("Distance", "Units between two corners", .05, 20, .05, 2, [] { const auto* l = Land(); return l ? double(l->Spacing()) : 1; }, [](double v) { auto& ui = Ui(); if (!Land()) return; ui.BeginChange(); auto& l = ui.scene.EditLandscape(ui.scene.active); l.SetSpacing(float(v)); ui.scene.LandscapeChanged(ui.scene.active, {0, 0, l.Corners() - 1, l.Corners() - 1}); ui.dirty = true; }));
        fields.push_back(Number("Black is", "Height of black in an imported picture", -10000, 10000, 1, 1, [] { return Ui().land.Low; }, [](double v) { Ui().land.Low = float(v); }));
        fields.push_back(Number("White is", "Height of white in an imported picture", -10000, 10000, 1, 1, [] { return Ui().land.High; }, [](double v) { Ui().land.High = float(v); }));
        fields.push_back(Field::Button("Heights", "Gray picture with 8 or 16 bits, or .r16", [] { return std::string("Import"); }, [] { Ui().ImportHeights(); }));
        fields.push_back(Field::Button("", "Gray picture with 16 bits, or .r16", [] { return std::string("Export"); }, [] { Ui().ExportHeights(); }));
        // ---- Layers
        for (int i = 0; i < FLandscape::Layers; ++i) {
            const auto layer = [i]() -> const FLandscapeLayer* { const auto* l = Land(); return l ? &l->Materials[size_t(i)] : nullptr; };
            fields.push_back(Field::Heading("Layer " + std::to_string(i + 1)));
            auto name = Field::Make(Kind::Text, "Name", "");
            name.Undo = false;
            name.Get = [layer](int) { const auto* m = layer(); return BppValue(m ? m->Name : std::string()); };
            name.Set = [i](int, const BppValue& v) { ChangeLayer(i, [&](FLandscapeLayer& m) { m.Name = v.AsString(); }); };
            fields.push_back(std::move(name));
            auto color = Field::Make(Kind::Vector, "Color", "Red, green and blue. Multiplied with the picture");
            color.Range(0, 4, .01, 2);
            color.Undo = false;
            color.Get = [layer](int k) { const auto* m = layer(); return BppValue(m ? m->Color[k] : 1.f); };
            color.Set = [i](int k, const BppValue& v) { ChangeLayer(i, [&](FLandscapeLayer& m) { m.Color[k] = float(v.AsFloat()); }); };
            fields.push_back(std::move(color));
            fields.push_back(Asset("Picture", "Repeated over the ground", {EAssetType::Texture}, {{"None", "", Icon::Close, "", {}}}, [layer] { const auto* m = layer(); return m ? m->Texture : std::string(); }, [i](const std::string& v) { ChangeLayer(i, [&](FLandscapeLayer& m) { m.Texture = v; if (!v.empty()) m.Color = glm::vec3(1); }); }));
            fields.push_back(Asset("Bumps", "Normal map", {EAssetType::Texture}, {{"None", "", Icon::Close, "", {}}}, [layer] { const auto* m = layer(); return m ? m->Normal : std::string(); }, [i](const std::string& v) { ChangeLayer(i, [&](FLandscapeLayer& m) { m.Normal = v; }); }));
            fields.push_back(Number("Repeats", "Of the picture per unit", .001, 100, .01, 3, [layer] { const auto* m = layer(); return m ? double(m->Tiling) : 1; }, [i](double v) { ChangeLayer(i, [&](FLandscapeLayer& m) { m.Tiling = float(v); }); }));
            fields.push_back(Number("Roughness", "0 is a mirror", 0, 1, .01, 2, [layer] { const auto* m = layer(); return m ? double(m->Roughness) : 1; }, [i](double v) { ChangeLayer(i, [&](FLandscapeLayer& m) { m.Roughness = float(v); }); }));
        }
        fields.push_back(Asset("Own material", "Instead of the layers. Its coordinates go once over the ground", {EAssetType::Material}, {{"Layers", "", Icon::Close, "", {}}}, [] { const auto* l = Land(); return l ? l->Material : std::string(); }, [](const std::string& v) { auto& ui = Ui(); if (!Land()) return; ui.BeginChange(); auto& l = ui.scene.EditLandscape(ui.scene.active); l.Material = v; l.LayersChanged(); ui.dirty = true; }));
    }
    // ---- Plants
    fields.push_back(Field::Heading("Plants"));
    const auto* plants = Plants();
    if (plants) {
        for (int i = 0; i < int(plants->Types.size()); ++i) {
            const auto& t = plants->Types[size_t(i)];
            fields.push_back(Field::Button(t.Mesh.empty() ? "Nothing" : t.Mesh[0] == '*' ? t.Mesh.substr(1) : t.Mesh, "Click to choose this kind for the brush", [i] { const auto* p = Plants(); return p ? std::to_string(p->Num(i)) + (Ui().land.Plant == i ? "  (chosen)" : "") : std::string(); }, [i] { Ui().land.Plant = i; Ui().dirty = true; }));
        }
        const int i = tools.Plant;
        if (i >= 0 && size_t(i) < plants->Types.size()) {
            const auto type = [i]() -> const FFoliageType* { const auto* p = Plants(); return p && size_t(i) < p->Types.size() ? &p->Types[size_t(i)] : nullptr; };
            fields.push_back(Field::Heading("Chosen plant"));
            fields.push_back(Asset("Model", "Mesh or model of the project, or one of the engine", {EAssetType::Mesh, EAssetType::Model}, {{"Grass", "*Grass", Icon::Cube, "Engine", {}}, {"Bush", "*Bush", Icon::Cube, "Engine", {}}, {"Tree", "*Tree", Icon::Cube, "Engine", {}}, {"Stone", "*Stone", Icon::Cube, "Engine", {}}}, [type] { const auto* t = type(); return t ? t->Mesh : std::string(); }, [i](const std::string& v) { ChangePlants([&](FFoliage& f) { f.Types[size_t(i)].Mesh = v; }); }));
            fields.push_back(Asset("Material", "None keeps the one of the model", {EAssetType::Material}, {{"None", "", Icon::Close, "", {}}}, [type] { const auto* t = type(); return t ? t->Material : std::string(); }, [i](const std::string& v) { ChangePlants([&](FFoliage& f) { f.Types[size_t(i)].Material = v; }); }));
            for (const auto& [label, tip, member, low, high, step] : {std::tuple<const char*, const char*, float FFoliageType::*, double, double, double>{"Density", "Per 100 square units", &FFoliageType::Density, .01, 5000, 1}, {"Smallest", "Scale", &FFoliageType::ScaleMin, .01, 100, .05}, {"Largest", "Scale", &FFoliageType::ScaleMax, .01, 100, .05}, {"Lean", "Largest random angle in degrees", &FFoliageType::Tilt, 0, 90, 1}, {"Follow slope", "1 stands at right angles to the ground", &FFoliageType::Align, 0, 1, .05}, {"Flattest", "Slope in degrees from which it grows", &FFoliageType::SlopeMin, 0, 90, 1}, {"Steepest", "Slope in degrees up to which it grows", &FFoliageType::SlopeMax, 0, 90, 1}, {"Lowest", "Height above the middle of the object", &FFoliageType::HeightMin, -10000, 10000, 1}, {"Highest", "Height above the middle of the object", &FFoliageType::HeightMax, -10000, 10000, 1}, {"Deep", "Units below the ground", &FFoliageType::Sink, -10, 10, .01}, {"Wind", "How far it moves one unit above the ground", &FFoliageType::Wind, 0, 2, .01}, {"Visible up to", "Distance from the camera. 0 is always", &FFoliageType::Distance, 0, 10000, 5}})
                fields.push_back(Number(label, tip, low, high, step, 2, [type, m = member] { const auto* t = type(); return t ? double(t->*m) : 0; }, [i, m = member](double v) { ChangePlants([&](FFoliage& f) { f.Types[size_t(i)].*m = float(v); }); }));
            fields.push_back(Toggle("Random turn", "Around the vertical axis", [type] { const auto* t = type(); return t && t->bRandomTurn; }, [i](bool v) { ChangePlants([&](FFoliage& f) { f.Types[size_t(i)].bRandomTurn = v; }); }));
            fields.push_back(Toggle("Shadow", "Grass is faster without one", [type] { const auto* t = type(); return t && t->bShadow; }, [i](bool v) { ChangePlants([&](FFoliage& f) { f.Types[size_t(i)].bShadow = v; }); }));
            if (ground) {
                auto layer = Field::Make(Kind::Choice, "Grows on", "Layer of the landscape");
                layer.Undo = false;
                layer.Options = {"Everything"};
                for (const auto& m : Land()->Materials) layer.Options.push_back(m.Name);
                layer.Get = [type](int) { const auto* t = type(); return BppValue(t ? t->Layer + 1 : 0); };
                layer.Set = [i](int, const BppValue& v) { ChangePlants([&](FFoliage& f) { f.Types[size_t(i)].Layer = std::clamp(int(v.AsInt()) - 1, -1, FLandscape::Layers - 1); }); };
                fields.push_back(std::move(layer));
                fields.push_back(Field::Button("Everywhere", "Plants the whole landscape again by these rules. The seed of the hills decides the places", [] { return std::string("Fill the landscape"); }, [i] { ChangePlants([&](FFoliage& f) { const float half = Land()->Size() * .5f; const int n = f.Scatter(i, {-half, -half}, {half, half}, Ui().scene.GroundOf(Ui().scene.active), Ui().land.Noise.Seed); Ui().Notify(std::to_string(n) + " plants"); }); }));
            }
            fields.push_back(Field::Button("This kind", "Removes it with all its plants", [] { return std::string("Delete"); }, [i] { ChangePlants([&](FFoliage& f) { f.RemoveType(i); }); Ui().land.Plant = 0; }));
        }
    }
    fields.push_back(Field::Button("New kind", "Grass, trees, stones or models of the project", [] { return std::string("Add"); }, [] {
        std::vector<FPickerItem> items{{"Grass", "*Grass", Icon::Cube, "Engine", {}}, {"Bush", "*Bush", Icon::Cube, "Engine", {}}, {"Tree", "*Tree", Icon::Cube, "Engine", {}}, {"Stone", "*Stone", Icon::Cube, "Engine", {}}};
        for (const auto type : {EAssetType::Model, EAssetType::Mesh}) for (const auto& item : FAssets::Get().List(type, true)) items.push_back({item.Name, item.Name, Icon::Mesh, AssetTypeName(type), item.File});
        Ui().OpenPicker("New kind of plant", std::move(items), [](const std::string& mesh) {
            auto& ui = Ui();
            if (!Active()) return;
            ui.BeginChange();
            auto& all = ui.scene.EditFoliage(ui.scene.active);
            FFoliageType type;
            type.Mesh = mesh;
            if (mesh == "*Grass") { type.Density = 250; type.Distance = 60; type.bShadow = false; }
            else if (mesh == "*Bush") { type.Density = 4; type.Wind = .03f; type.Distance = 150; }
            else if (mesh == "*Stone") { type.Density = 2; type.Wind = 0; type.Tilt = 30; type.Distance = 150; type.ScaleMin = .4f; type.ScaleMax = 1.8f; }
            else { type.Density = 1; type.Wind = mesh == "*Tree" ? .012f : 0; type.SlopeMax = 30; }
            all.Types.push_back(std::move(type));
            all.Changed();
            ui.land.Plant = int(all.Types.size()) - 1;
            ui.dirty = true;
        });
    }));
    return fields;
}
