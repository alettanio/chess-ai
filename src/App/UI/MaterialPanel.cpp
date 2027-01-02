#include "App/UI/MaterialPanel.hpp"
#include "App/Areas.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/NodeCanvas.hpp"
#include "App/UI/PickerMenu.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Core/Core.h"
#include "Core/Text.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
namespace fs = std::filesystem;
using namespace BPP;
using namespace BPP::SceneEditor;

/** A material that is edited. It stays in memory when its area is closed, so changes are not lost. */
struct FMaterialDocument {
    std::string name, parent;               ///< An instance has a parent. Its nodes belong to that one.
    FMaterialGraph graph;
    FJson parameters = FJson::Object();     ///< Values that differ from the graph.
    std::string saved, group;
    std::vector<std::string> before, after;
    std::string present;
    FMaterialProgram program;
    uint64_t revision = 1;
    std::string Text() const { auto json = FJson::Object(); json.Set("Graph", graph.ToJson()); json.Set("Parameters", parameters); return json.ToString(0); }
    void Read(const std::string& text) { FJson json; if (FJson::Parse(text, json)) { FMaterialGraph::FromJson(json["Graph"], graph); parameters = json["Parameters"].IsObject() ? json["Parameters"] : FJson::Object(); } }
    bool Changed() const { return present != saved; }
};
namespace {
std::vector<std::shared_ptr<FMaterialDocument>>& Documents() { static std::vector<std::shared_ptr<FMaterialDocument>> list; return list; }
FJson& Clipboard() { static FJson copied; return copied; }
bool Load(const std::string& name, FMaterialGraph& graph) { return FAssets::Get().Graph(name, graph); }
constexpr uint64_t PreviewOwner = 0x4D6174657269616Cull;

FLinearColor CategoryColor(const std::string& category) {
    if (category == "Result") return Colors::Rgb(0x2F7D6B);
    if (category == "Values") return Colors::Rgb(0x3E6FB0);
    if (category == "Parameters") return Colors::Rgb(0x4E8A3A);
    if (category == "Textures") return Colors::Rgb(0x9A5B2E);
    if (category == "Math") return Colors::Rgb(0x55607A);
    if (category == "Vectors") return Colors::Rgb(0x5B4F9E);
    if (category == "Scene") return Colors::Rgb(0x8A3F5C);
    if (category == "Effects") return Colors::Rgb(0x8C7A2B);
    return Colors::Rgb(0x2E7F8C);
}
FLinearColor WidthColor(int width) { return width == 1 ? Colors::Rgb(0x9FB2C8) : width == 2 ? Colors::Rgb(0x7FD06B) : width == 3 ? Colors::Rgb(0xE8C04A) : width == 4 ? Colors::Rgb(0xD98BD0) : Colors::Rgb(0xC7CED8); }
std::string Short(double v) { char text[24]; std::snprintf(text, sizeof text, "%.3g", v); return text; }
std::string ValueText(const FJson& own, glm::vec4 fallback, int width) {
    if (own.Kind() == FJson::EKind::Number) return Short(own.AsNumber());
    const int count = std::max({1, width, int(own.Size())});
    std::string text;
    for (int i = 0; i < std::min(count, 4); ++i) text += (i ? " " : "") + Short(own.Size() ? own[size_t(i)].AsNumber(double(fallback[i])) : double(fallback[i]));
    return text;
}
double PartOf(const FJson& own, glm::vec4 fallback, int part) { return own.Kind() == FJson::EKind::Number ? own.AsNumber() : own[size_t(part)].AsNumber(double(fallback[part])); }
}

MaterialPanel* MaterialPanel::Current() { return dynamic_cast<MaterialPanel*>(Studio().Areas().FindPage("MaterialPanel")); }
MaterialPanel::~MaterialPanel() {
    list.Clear();
    if (CanvasHost) CanvasHost->ClearChildren();
    if (CodeHost) CodeHost->ClearChildren();
    auto& preview = Studio().engine.preview;
    if (preview.owner == this) { preview.active = false; preview.owner = nullptr; Studio().scene.geometryDirty = true; }
    FMaterialLibrary::Get().Release(PreviewOwner);
}
void MaterialPanel::NativeOnInitialized() {
    canvas = std::make_unique<NodeCanvas>();
    canvas->Hint = "Choose a material above, or create a new one";
    canvas->OnSelected = [this] { Studio().dirty = true; };
    canvas->OnMoved = [this](const std::vector<uint32_t>& ids) {
        if (!Editable()) { Describe(); return; }
        for (const auto& view : canvas->Nodes) if (std::find(ids.begin(), ids.end(), view.Id) != ids.end()) if (auto* n = Graph().Find(view.Id)) n->Place = {view.Place.X, view.Place.Y};
        Changed();
    };
    canvas->OnConnect = [this](uint32_t from, int output, uint32_t to, int input) {
        if (!Editable()) return;
        if (const auto problem = Graph().Connect(from, output, to, input); !problem.empty()) { Studio().Notify(problem, Slate::ENotification::Warning); return; }
        Changed();
    };
    canvas->OnDisconnect = [this](const FLinkView& link) { if (Editable() && Graph().Disconnect(link.To, link.Input)) Changed(); };
    canvas->OnDelete = [this](const std::vector<uint32_t>& ids) {
        if (!Editable()) return;
        int count = 0;
        for (const auto id : ids) count += Graph().Remove(id);
        canvas->Selected.clear();
        if (count) Changed(); else Studio().Notify("A material needs its node Surface");
    };
    canvas->OnOpen = [this](uint32_t id) { if (const auto* n = Graph().Find(id); n && n->Type == "Function" && !n->Values["Function"].AsString().empty()) Open(n->Values["Function"].AsString()); };
    canvas->OnMenu = [this](FVector2D place, uint32_t from, int pin, bool output) { OpenNodeMenu(place, from, pin, output); };
    canvas->OnCommand = [this](const std::string& name) { Command(name); };
    CanvasHost->AddChild(canvas.get());
    code = std::make_unique<MultiLineEditableTextBox>();
    code->HintText = "return vec4(a.xyz * b.x, 1.0);";
    CodeHost->AddChild(code.get());
    for (const char* name : {"Sphere", "Cube", "Plane", "Cylinder", "Active object"}) ShapeChoice->AddOption(name);
    ShapeChoice->SetSelectedIndex(0);
    PreviewPicture->Brush.ResourceName = "editor/texture";
    Show(Documents().empty() ? nullptr : Documents().back());
}
FMaterialGraph& MaterialPanel::Graph() { static FMaterialGraph none; return document ? document->graph : none; }
void MaterialPanel::Focus() { Studio().Areas().SetFocus(canvas.get()); }
void MaterialPanel::OnAreaResized(FVector2D size) {
    width = size.X;
    // The nodes need the room of narrow areas.
    SetShown(SideBox, size.X >= 470);
    SetShown(Notice, size.X >= 620);
}
bool MaterialPanel::Editable() {
    if (!document) return false;
    if (document->parent.empty()) return true;
    Studio().Notify("This is an instance. Its nodes belong to " + document->parent);
    return false;
}

// ---- Files -----------------------------------------------------------------
bool MaterialPanel::Open(const std::string& name) {
    auto& all = Documents();
    for (auto it = all.begin(); it != all.end(); ++it) if ((*it)->name == name) { auto found = *it; all.erase(it); all.push_back(found); Show(found); return true; }
    FMaterialAsset material;
    if (FAssets::Get().Find(name, EAssetType::Material).empty() || !FAssets::Get().Material(name, material)) { Studio().Notify("There is no material " + name, Slate::ENotification::Warning); return false; }
    auto next = std::make_shared<FMaterialDocument>();
    next->name = name;
    next->parent = material.Parent;
    if (material.Graph.IsNull()) {
        if (!material.Parent.empty()) { Studio().Notify("This instance follows a material without nodes. Change it on the Material tab"); return false; }
        // A simple material becomes the same look made of nodes. It is only written when the person saves it.
        next->graph = FMaterialGraph::Create();
        auto& graph = next->graph;
        const auto surface = graph.Nodes[0].Id;
        const auto& v = material.Values;
        auto list3 = [](glm::vec3 c) { auto a = FJson::Array(); for (int i = 0; i < 3; ++i) a.Add(double(c[i])); return a; };
        const auto input = [&](const char* pin) { const auto& pins = FindMaterialNode("Surface")->Inputs; for (size_t i = 0; i < pins.size(); ++i) if (pins[i].Name == pin) return int(i); return -1; };
        const auto color = graph.Add("Vector Parameter", {0, 60});
        graph.Find(color)->Values.Set("Name", "Base Color");
        graph.Find(color)->Values.Set("Value", list3(glm::vec3(v.color)));
        uint32_t last = color;
        const auto texture = [&](const std::string& asset, glm::vec2 place, const char* type, bool numbers) {
            const auto id = graph.Add(type, place);
            graph.Find(id)->Values.Set("Texture", asset);
            if (numbers && std::string(type) == "Texture Sample") graph.Find(id)->Values.Set("Content", 1);
            return id;
        };
        if (!material.Texture.empty()) { const auto t = texture(material.Texture, {0, 260}, "Texture Sample", false), m = graph.Add("Multiply", {260, 120}); graph.Connect(color, 0, m, 0); graph.Connect(t, 0, m, 1); last = m; }
        graph.Connect(last, 0, surface, input("Base Color"));
        for (const auto& [pin, value] : std::vector<std::pair<const char*, float>>{{"Metallic", v.metallic}, {"Specular", v.specular}, {"Roughness", v.roughness}, {"Opacity", v.color.a}, {"Clear Coat", v.clearCoat}, {"Coat Roughness", v.clearCoatRoughness}}) if (input(pin) >= 0) graph.Find(surface)->Values.Set(pin, double(value));
        if (v.emission > 0 && input("Emission") >= 0) graph.Find(surface)->Values.Set("Emission", list3(v.glow * v.emission));
        if (!material.Maps[size_t(EMaterialMap::Normal)].empty()) graph.Connect(texture(material.Maps[size_t(EMaterialMap::Normal)], {0, 480}, "Normal Map", true), 0, surface, input("Normal"));
        graph.TwoSided = v.flags & MaterialTwoSided;
        graph.Blend = v.flags & MaterialMasked ? EMaterialBlend::Holes : v.color.a < 1 ? EMaterialBlend::Translucent : EMaterialBlend::Opaque;
    } else if (!FMaterialGraph::FromJson(material.Graph, next->graph)) { Studio().Notify("The nodes of " + name + " are damaged", Slate::ENotification::Error); return false; }
    next->parameters = material.Parameters;
    next->present = next->Text();
    next->saved = material.Graph.IsNull() ? std::string() : next->present;
    // Unchanged ones that nobody looks at are read again when they are needed.
    all.erase(std::remove_if(all.begin(), all.end(), [](const auto& d) { return d.use_count() == 1 && !d->Changed(); }), all.end());
    all.push_back(next);
    Show(next);
    return true;
}
void MaterialPanel::ShowGraph(const std::string& name, const FMaterialGraph& graph) {
    auto next = std::make_shared<FMaterialDocument>();
    next->name = name;
    next->graph = graph;
    next->present = next->saved = next->Text();
    Show(next);
}
std::string MaterialPanel::Create(bool function) {
    const auto folder = Studio().ContentFolder();
    const auto name = FAssets::Get().Free((folder.empty() ? "" : folder + "/") + (function ? "Material function" : "New material"));
    std::string message;
    auto graph = FMaterialGraph::Create(function);
    if (!function) { const auto color = graph.Add("Vector Parameter", {200, 100}); graph.Find(color)->Values.Set("Name", "Color"); auto c = FJson::Array(); for (const double v : {.55, .57, .6}) c.Add(v); graph.Find(color)->Values.Set("Value", c); graph.Connect(color, 0, graph.Nodes[0].Id, 0); }
    if (!UAssetTools::SaveMaterialGraph(name, graph, message)) { Studio().Notify(message, Slate::ENotification::Warning); return {}; }
    Studio().ReloadAssets();
    Open(name);
    return name;
}
void MaterialPanel::ChooseNew() {
    std::vector<FPickerItem> items{{"Material", "m", Icon::Material, "New", "Nodes that decide how a surface looks"}, {"Material function", "f", Icon::Code, "New", "Nodes that other materials use as one"}};
    if (document && !document->graph.IsFunction) items.push_back({"Instance of this material", "i", Icon::Copy, "New", "The same nodes with other values for the parameters"});
    Studio().OpenPicker("New", std::move(items), [](const std::string& kind) {
        auto* panel = Current();
        if (!panel) return;
        if (kind != "i") { panel->Create(kind == "f"); return; }
        if (panel->document->Changed()) panel->Save();
        std::string message;
        const auto parent = panel->document->name, name = UAssetTools::CreateMaterialInstance(parent, FAssets::Get().Free(parent + " instance"), message);
        Studio().ReloadAssets();
        if (name.empty()) Studio().Notify(message, Slate::ENotification::Warning); else panel->Open(name);
    });
}
void MaterialPanel::ChooseMaterial() {
    std::vector<FPickerItem> items;
    for (const auto& item : FAssets::Get().List(EAssetType::Material, true)) {
        const bool changed = std::any_of(Documents().begin(), Documents().end(), [&](const auto& d) { return d->name == item.Name && d->Changed(); });
        items.push_back({item.Name + (changed ? "  *" : ""), item.Name, Icon::Material, "Materials", item.File});
    }
    if (items.empty()) { ChooseNew(); return; }
    Studio().OpenPicker("Material", std::move(items), [](const std::string& name) { if (auto* panel = Current()) panel->Open(name); });
}
void MaterialPanel::Save() {
    if (!document) return;
    std::string message;
    if (document->parent.empty()) {
        const auto program = CompileMaterial(document->graph, Load);
        if (!UAssetTools::SaveMaterialGraph(document->name, document->graph, message)) { Studio().Notify(message, Slate::ENotification::Error); return; }
        if (!program.IsValid()) message = "Saved, but objects keep the old look until the problems are solved";
    } else if (!UAssetTools::SaveMaterialParameters(document->name, document->parameters, message)) { Studio().Notify(message, Slate::ENotification::Error); return; }
    document->saved = document->present;
    Studio().ReloadAssets();
    // Materials that use a function or that are the parent of an instance change as well.
    auto& scene = Studio().scene;
    std::set<std::string> names;
    for (const auto& c : scene.components) if (!c.material.empty()) names.insert(c.material);
    int count = 0;
    if (!document->graph.IsFunction) count = scene.UpdateMaterials(document->name);
    else for (const auto& name : names) { FMaterialAsset m; if (FAssets::Get().Material(name, m) && !m.Graph.IsNull()) count += scene.UpdateMaterials(name); }
    // The rebuilt material may be the source of this one.
    ++document->revision;
    Studio().Notify(message.empty() ? "Saved " + document->name + (count ? ". Objects that follow it: " + std::to_string(count) : std::string()) : message, message.empty() ? Slate::ENotification::Success : Slate::ENotification::Warning);
}
void MaterialPanel::Assign() {
    if (!document) return;
    if (document->graph.IsFunction) { Studio().Notify("A function is used inside of materials", Slate::ENotification::Info); return; }
    if (document->Changed()) Save();
    auto& scene = Studio().scene;
    Studio().BeginChange();
    int count = 0;
    for (size_t i = 0; i < scene.objects.size(); ++i) if (scene.objects[i].data.selected && IsMesh(scene.components[i].kind)) count += scene.ApplyMaterial(int(i), document->name);
    Studio().dirty = true;
    Studio().Notify(count ? "Objects with this material: " + std::to_string(count) : "Select meshes in the viewport first", count ? Slate::ENotification::Success : Slate::ENotification::Warning);
}
bool MaterialPanel::HasUnsaved() { return std::any_of(Documents().begin(), Documents().end(), [](const auto& d) { return d->Changed() && !d->before.empty(); }); }
void MaterialPanel::KeepUnsaved() {
    for (const auto& d : Documents()) {
        if (!d->Changed() || d->before.empty()) continue;
        const fs::path folder = "build/Backup/Materials";
        std::error_code ignored;
        fs::create_directories(folder, ignored);
        std::ofstream(folder / (fs::u8path(d->name).filename().u8string() + ".json"), std::ios::binary | std::ios::trunc) << d->present;
        LOG_ERR("Changes of the material " + d->name + " were not saved. A copy is in build/Backup/Materials");
    }
    Documents().clear();
}

// ---- Changes ---------------------------------------------------------------
void MaterialPanel::Changed(const std::string& group) {
    if (!document) return;
    auto text = document->Text();
    if (text == document->present) return;
    if (group.empty() || group != document->group) { document->before.push_back(document->present); if (document->before.size() > 100) document->before.erase(document->before.begin()); }
    document->group = group;
    document->after.clear();
    document->present = std::move(text);
    ++document->revision;
    Studio().dirty = true;
}
void MaterialPanel::Step(bool back) {
    if (!document) return;
    auto &from = back ? document->before : document->after, &to = back ? document->after : document->before;
    if (from.empty()) return;
    to.push_back(document->present);
    document->present = from.back();
    from.pop_back();
    document->Read(document->present);
    document->group.clear();
    ++document->revision;
    Studio().dirty = true;
}
void MaterialPanel::Undo() { Step(true); }
void MaterialPanel::Redo() { Step(false); }
void MaterialPanel::Command(const std::string& name) {
    if (name == "Undo") Undo();
    else if (name == "Redo") Redo();
    else if (name == "Save") Save();
    else if (name == "Copy" || name == "Duplicate") {
        if (!document) return;
        FMaterialGraph part;
        for (const auto& n : document->graph.Nodes) if (canvas->Selected.count(n.Id) && n.Type != "Surface") part.Nodes.push_back(n);
        if (part.Nodes.empty()) return;
        for (const auto& l : document->graph.Links) if (part.Find(l.From) && part.Find(l.To)) part.Links.push_back(l);
        Clipboard() = part.ToJson();
        if (name == "Duplicate") Command("Paste");
    } else if (name == "Paste") {
        FMaterialGraph part;
        if (!FMaterialGraph::FromJson(Clipboard(), part) || !Editable()) return;
        std::map<uint32_t, uint32_t> numbers;
        glm::vec2 low(1e9f);
        for (const auto& n : part.Nodes) low = glm::min(low, n.Place);
        auto place = canvas->ToGraph(canvas->mouse);
        if (!canvas->area.Contains(canvas->mouse)) place = {low.x + 30, low.y + 30};
        canvas->Selected.clear();
        for (const auto& n : part.Nodes) {
            const auto id = Graph().Add(n.Type, glm::round((n.Place - low + glm::vec2(place.X, place.Y)) / 10.f) * 10.f);
            if (!id) continue;
            numbers[n.Id] = id;
            Graph().Find(id)->Values = n.Values;
            canvas->Selected.insert(id);
        }
        for (const auto& l : part.Links) if (numbers.count(l.From) && numbers.count(l.To)) Graph().Connect(numbers[l.From], l.Output, numbers[l.To], l.Input);
        Changed();
    }
}
void MaterialPanel::AddNode() { const auto& a = canvas->area; OpenNodeMenu(canvas->ToGraph({a.X + a.Width * .4f, a.Y + a.Height * .4f}), 0, 0, true); }
void MaterialPanel::OpenNodeMenu(FVector2D place, uint32_t from, int pin, bool fromOutput) {
    if (!Editable()) return;
    std::vector<FPickerItem> items;
    for (const auto& type : MaterialNodeTypes()) {
        if (type.Name == "Surface" || (!Graph().IsFunction && (type.Name == "Function Input" || type.Name == "Function Output"))) continue;
        // After pulling a connection only fitting nodes are listed.
        if (from && type.Name != "Function" && (fromOutput ? type.Inputs : type.Outputs).empty()) continue;
        items.push_back({type.Name, type.Name, "", type.Category, type.Tooltip});
    }
    if (const auto functions = FAssets::Get().List(EAssetType::Material, true); functions.size() < 400) for (const auto& item : functions) if (FMaterialGraph other; item.Name != document->name && Load(item.Name, other) && other.IsFunction) items.push_back({item.Name, "=" + item.Name, Icon::Code, "Functions of the project", "A material function"});
    Studio().OpenPicker("Add a node", std::move(items), [=](const std::string& chosen) {
        auto* panel = Current();
        if (!panel || !panel->document) return;
        auto& graph = panel->Graph();
        const auto id = graph.Add(chosen[0] == '=' ? "Function" : chosen, glm::round(glm::vec2(place.X, place.Y) / 10.f) * 10.f);
        if (!id) return;
        if (chosen[0] == '=') graph.Find(id)->Values.Set("Function", chosen.substr(1));
        if (from) {
            const auto pins = PinsOf(*graph.Find(id), Load);
            if (fromOutput ? !pins.Inputs.empty() : !pins.Outputs.empty()) if (const auto problem = fromOutput ? graph.Connect(from, pin, id, 0) : graph.Connect(id, 0, from, pin); !problem.empty()) Studio().Notify(problem, Slate::ENotification::Warning);
        }
        panel->canvas->Selected = {id};
        panel->Changed();
    });
}

// ---- What is shown ---------------------------------------------------------
void MaterialPanel::Show(std::shared_ptr<FMaterialDocument> next) {
    document = std::move(next);
    canvas->Selected.clear();
    canvas->SelectedLink = -1;
    canvas->wantsFrame = true;
    revision = 0;
    shownRows = "?";
    PreparePreview();
    Studio().dirty = true;
}
uint32_t MaterialPanel::SelectedNode() const { return canvas->Selected.size() == 1 ? *canvas->Selected.begin() : 0; }
void MaterialPanel::Describe() {
    canvas->Nodes.clear();
    canvas->Links.clear();
    canvas->SelectedLink = -1;
    if (!document) return;
    std::set<std::pair<uint32_t, int>> used;
    for (const auto& l : document->graph.Links) used.insert({l.From, l.Output});
    std::map<uint32_t, FMaterialNodeType> types;
    for (const auto& n : document->graph.Nodes) {
        const auto type = types[n.Id] = PinsOf(n, Load);
        FNodeView view;
        view.Id = n.Id;
        view.Title = n.Type;
        view.Color = CategoryColor(type.Category);
        view.Place = {n.Place.x, n.Place.y};
        const auto& own = n.Values;
        if (const auto& name = own["Name"].AsString(); !name.empty()) view.Subtitle = name;
        else if (const auto& function = own["Function"].AsString(); !function.empty()) { view.Title = fs::u8path(function).filename().u8string(); view.Subtitle = "Function"; }
        else for (const auto& s : type.Settings) if (s.Name == "Value" || s.Name == "Tiling") { view.Subtitle = ValueText(own[s.Name.c_str()], s.Default, s.Parts); break; }
        if (const auto& texture = own["Texture"].AsString(); !texture.empty()) if (const auto id = FAssets::Get().Texture(texture, n.Type == "Normal Map" || own["Content"].AsNumber() > .5); id != UINT32_MAX) view.Texture = id;
        for (size_t i = 0; i < type.Inputs.size(); ++i) {
            const auto& pin = type.Inputs[i];
            view.Inputs.push_back({pin.Name, WidthColor(pin.Width), document->graph.LinkTo(n.Id, int(i)) != nullptr, own.Has(pin.Name) ? ValueText(own[pin.Name.c_str()], pin.Default, pin.Width) : pin.Default != glm::vec4(0) || n.Type == "Surface" ? ValueText({}, pin.Default, pin.Width) : std::string()});
        }
        for (size_t i = 0; i < type.Outputs.size(); ++i) view.Outputs.push_back({type.Outputs[i].Name, WidthColor(type.Outputs[i].Width), used.count({n.Id, int(i)}) != 0, {}});
        for (const auto& p : document->program.Problems) if (p.Node == n.Id && !p.Warning) view.Error = p.Text;
        canvas->Nodes.push_back(std::move(view));
    }
    for (const auto& l : document->graph.Links) { const auto& outputs = types[l.From].Outputs; canvas->Links.push_back({l.From, l.Output, l.To, l.Input, WidthColor(size_t(l.Output) < outputs.size() ? outputs[size_t(l.Output)].Width : 0)}); }
}
void MaterialPanel::Compile() {
    if (!document) return;
    auto& library = FMaterialLibrary::Get();
    auto& preview = Studio().engine.preview;
    document->program = CompileMaterial(document->graph, Load, true);
    const auto graph = library.Preview(document->program);
    if (preview.owner != this) return;
    auto& material = preview.object.material;
    material.graph = graph;
    if (document->program.IsValid()) material.parameters = library.Parameters(graph, document->parameters, PreviewOwner);
    material.flags = (document->graph.Blend == EMaterialBlend::Holes ? MaterialMasked : document->graph.Blend == EMaterialBlend::Translucent ? MaterialTranslucent : 0) | (document->graph.TwoSided ? MaterialTwoSided : 0);
}
void MaterialPanel::PreparePreview() {
    auto& preview = Studio().engine.preview;
    Scene source;
    const Object* mesh = nullptr;
    glm::vec3 half(.5f), center(0);
    if (shape == 4 && Studio().scene.active >= 0 && IsMesh(Studio().scene.components[size_t(Studio().scene.active)].kind)) {
        const auto& c = Studio().scene.components[size_t(Studio().scene.active)];
        mesh = &Studio().scene.objects[size_t(Studio().scene.active)];
        half = c.ShapeHalf();
        center = c.ShapeCenter();
    } else {
        static const Primitive kinds[]{Primitive::Sphere, Primitive::Cube, Primitive::Plane, Primitive::Cylinder, Primitive::Sphere};
        if (const int i = source.Create(kinds[shape], "Preview"); i >= 0) { mesh = &source.objects[size_t(i)]; half = source.components[size_t(i)].ShapeHalf(); center = source.components[size_t(i)].ShapeCenter(); }
    }
    if (!document || !mesh) { if (preview.owner == this) preview.active = false; return; }
    const auto material = preview.owner == this ? preview.object.material : ObjectMaterial();
    if (preview.owner != this) revision = 0;
    preview.active = true;
    preview.owner = this;
    preview.pose = {};
    preview.object = *mesh;
    preview.object.skin = nullptr;
    preview.object.material = material;
    preview.object.lod = {};
    preview.object.lod.forcedLevel = 0;
    preview.object.data.position = preview.object.data.rotation = glm::vec3(0);
    preview.object.data.scale = glm::vec3(1);
    preview.object.data.selected = 0;
    preview.object.data.texturePair = UINT32_MAX;
    preview.target = center;
    preview.distance = std::max(glm::length(half) * 3.1f, .05f);
    Studio().scene.geometryDirty = true;
}
void MaterialPanel::ShapeChosen() { shape = std::max(0, ShapeChoice->GetSelectedIndex()); PreparePreview(); }
void MaterialPanel::BuildRows() {
    using Field = FPropertyField;
    using Kind = Field::EKind;
    const auto id = SelectedNode();
    const auto* node = Graph().Find(id);
    std::string key = std::to_string(id) + "|" + (document ? document->name : "") + "|" + std::to_string(document ? document->graph.LinkTo(0, 0) != nullptr : 0);
    if (node) for (int i = 0; i < 16; ++i) key += document->graph.LinkTo(id, i) ? '1' : '0';
    if (node && node->Type == "Function") key += node->Values["Function"].AsString();
    if (!node && document) for (const auto& p : document->program.Parameters) if (p.Shown) key += p.Name + char('0' + int(p.Kind));
    if (key == shownRows) return;
    shownRows = key;
    std::vector<Field> fields;
    // Rows find their node by its number, because the graph may change while they exist.
    const auto values = [this, id]() -> FJson* { auto* n = Graph().Find(id); return n ? &n->Values : nullptr; };
    const auto numbers = [&](const std::string& name, const std::string& label, const std::string& tip, glm::vec4 fallback, int parts, std::function<FJson*()> target, bool parameter) {
        std::vector<Field> made;
        for (int first = 0; first < parts; first += 3) {
            const int count = std::min(parts - first, 3);
            auto f = Field::Make(count > 1 ? Kind::Vector : Kind::Number, first ? label + " (4th)" : label, tip);
            f.Range(-10000, 10000, .01, 3);
            f.Undo = false;
            const int shown = parts;
            f.Get = [=](int part) { auto* v = target(); return BppValue(v ? PartOf((*v)[name.c_str()], fallback, std::min(first + part, shown - 1)) : 0.); };
            f.Set = [=](int part, const BppValue& value) {
                auto* v = target();
                if (!v || (!parameter && !Editable())) return;
                if (first + part >= shown) return;
                if (shown == 1) v->Set(name, value.AsFloat());
                else { auto all = FJson::Array(); for (int i = 0; i < shown; ++i) all.Add(i == first + part ? value.AsFloat() : PartOf((*v)[name.c_str()], fallback, i)); v->Set(name, all); }
                Changed("number " + std::to_string(id) + name);
            };
            f.IsDefault = [=] { auto* v = target(); return !v || !v->Has(name); };
            f.Reset = [=] { auto* v = target(); if (v && (parameter || Editable()) && v->Remove(name)) Changed(); };
            made.push_back(std::move(f));
        }
        return made;
    };
    const auto add = [&](std::vector<Field> more) { for (auto& f : more) fields.push_back(std::move(f)); };
    const auto asset = [&](const std::string& name, const std::string& label, EAssetType type, std::function<FJson*()> target, std::string fallback, bool parameter) {
        fields.push_back(Field::Button(label, type == EAssetType::Texture ? "Click to choose a picture" : "Click to choose a material function", [=] { auto* v = target(); const auto own = v ? (*v)[name.c_str()].AsString() : std::string(); return own.empty() ? fallback.empty() ? std::string("Choose") : fallback : own; }, [=] {
            if (!parameter && !Editable()) return;
            std::vector<FPickerItem> items{{"None", "", Icon::Close, "", {}}};
            for (const auto& item : FAssets::Get().List(type, true)) {
                if (type == EAssetType::Material) { FMaterialGraph other; if (item.Name == document->name || !Load(item.Name, other) || !other.IsFunction) continue; }
                items.push_back({item.Name, item.Name, type == EAssetType::Texture ? Icon::Picture : Icon::Code, type == EAssetType::Texture ? "Pictures" : "Functions", item.File});
            }
            Studio().OpenPicker(label, std::move(items), [=](const std::string& chosen) {
                // The panel may have been closed while the list was open.
                auto* panel = Current();
                auto* v = panel == this ? target() : nullptr;
                if (!v) return;
                if (chosen.empty()) v->Remove(name); else v->Set(name, chosen);
                Changed();
            });
        }));
    };
    if (node) {
        const auto type = PinsOf(*node, Load);
        fields.push_back(Field::Heading(node->Type));
        if (node->Type == "Surface") {
            auto blend = Field::Make(Kind::Choice, "Drawing", "Holes hides pixels whose opacity is below one half. Translucent shows what is behind");
            blend.Options = {"Opaque", "Holes", "Translucent"};
            blend.Undo = false;
            blend.Get = [this](int) { return BppValue(int(Graph().Blend)); };
            blend.Set = [this](int, const BppValue& v) { if (Editable()) { Graph().Blend = EMaterialBlend(std::clamp(int(v.AsInt()), 0, 2)); Changed(); } };
            fields.push_back(std::move(blend));
            auto sides = Field::Make(Kind::Toggle, "Two sides", "The back is visible as well");
            sides.Undo = false;
            sides.Get = [this](int) { return BppValue(Graph().TwoSided); };
            sides.Set = [this](int, const BppValue& v) { if (Editable()) { Graph().TwoSided = v.AsBool(); Changed(); } };
            fields.push_back(std::move(sides));
        }
        for (const auto& s : type.Settings) {
            using ESet = FMaterialSetting::EKind;
            const auto name = s.Name;
            if (s.Kind == ESet::Number || s.Kind == ESet::Vector) add(numbers(name, s.Label, s.Tooltip, s.Default, s.Kind == ESet::Number ? 1 : s.Parts, values, false));
            else if (s.Kind == ESet::Texture || s.Kind == ESet::Function) asset(name, s.Label, s.Kind == ESet::Texture ? EAssetType::Texture : EAssetType::Material, values, {}, false);
            else if (s.Kind != ESet::Code) {
                auto f = Field::Make(s.Kind == ESet::Text ? Kind::Text : s.Kind == ESet::Choice ? Kind::Choice : Kind::Toggle, s.Label, s.Tooltip);
                f.Options = s.Choices;
                f.Undo = false;
                f.Get = [=, kind = s.Kind](int) { auto* v = values(); const auto& own = v ? (*v)[name.c_str()] : FJson(); return kind == ESet::Text ? BppValue(own.AsString()) : kind == ESet::Choice ? BppValue(int(own.AsNumber())) : BppValue(own.AsBool()); };
                f.Set = [=, kind = s.Kind](int, const BppValue& value) {
                    auto* v = values();
                    if (!v || !Editable()) return;
                    v->Set(name, kind == ESet::Text ? FJson(value.AsString()) : kind == ESet::Choice ? FJson(int(value.AsInt())) : FJson(value.AsBool()));
                    Changed("text " + std::to_string(id) + name);
                };
                fields.push_back(std::move(f));
            }
        }
        bool caption = false;
        for (size_t i = 0; i < type.Inputs.size(); ++i) {
            const auto& pin = type.Inputs[i];
            if (document->graph.LinkTo(id, int(i))) continue;
            if (!caption) { fields.push_back(Field::Heading("Inputs without a connection")); caption = true; }
            add(numbers(pin.Name, pin.Name, "Used until something is connected", pin.Default, std::max(1, pin.Width), values, false));
        }
        if (!type.Tooltip.empty()) fields.push_back(Field::Info("About", [text = type.Tooltip] { return text; }, type.Tooltip));
    } else if (document) {
        const auto parameters = [this]() -> FJson* { return document ? &document->parameters : nullptr; };
        fields.push_back(Field::Heading(document->parent.empty() ? "Parameters" : "Parameters of this instance"));
        bool any = false;
        for (const auto& p : document->program.Parameters) {
            if (!p.Shown) continue;
            any = true;
            if (p.Kind == FMaterialParameter::EKind::Texture) asset(p.Name, p.Name, EAssetType::Texture, parameters, p.Texture, true);
            else add(numbers(p.Name, p.Name, "Objects and instances can have another value", p.Default, p.Kind == FMaterialParameter::EKind::Scalar ? 1 : 4, parameters, true));
        }
        if (!any) fields.push_back(Field::Info("None", [] { return std::string("Add a parameter node"); }));
        if (!document->parent.empty()) fields.push_back(Field::Button("Parent", "Edit its nodes", [this] { return document ? document->parent : std::string(); }, [] { if (auto* panel = Current()) panel->Open(std::string(panel->document->parent)); }));
    }
    filling = true;
    list.Build(Rows, fields);
    const bool color = node && (node->Type == "Vector" || node->Type == "Vector Parameter");
    SetShown(NodeColor, color);
    if (color) { glm::vec4 c(1); for (int i = 0; i < 3; ++i) c[i] = float(PartOf(node->Values["Value"], glm::vec4(1), i)); NodeColor->SetColor({c.r, c.g, c.b, 1}); }
    SetShown(CodeHost, node && node->Type == "Custom Code");
    if (node && node->Type == "Custom Code") code->Text = node->Values["Code"].AsString();
    filling = false;
    RebuildPage();
}
void MaterialPanel::ColorChanged(FLinearColor color) {
    auto* node = Graph().Find(SelectedNode());
    if (filling || !node || (node->Type != "Vector" && node->Type != "Vector Parameter") || !Editable()) return;
    auto all = FJson::Array();
    for (const float v : {color.R, color.G, color.B}) all.Add(double(v));
    node->Values.Set("Value", all);
    Changed("color " + std::to_string(node->Id));
}
void MaterialPanel::NativeTick(float) {
    auto& studio = Studio();
    if (document && revision != document->revision) { revision = document->revision; Compile(); Describe(); studio.dirty = true; }
    BuildRows();
    if (auto* node = Graph().Find(SelectedNode()); node && node->Type == "Custom Code" && CodeHost->IsVisible() && shownRows.rfind(std::to_string(node->Id) + "|", 0) == 0 && code->Text != node->Values["Code"].AsString()) {
        if (document->parent.empty()) { node->Values.Set("Code", code->Text); Changed("code " + std::to_string(node->Id)); } else code->Text = node->Values["Code"].AsString();
    }
    // Another area with this editor was closed and took the picture with it.
    if (document && (!studio.engine.preview.active || !studio.engine.preview.owner) && !studio.engine.preview.failed) PreparePreview();
    if (document && (revision != document->revision || errors != FMaterialLibrary::Get().ErrorRevision())) studio.dirty = true;
}
void MaterialPanel::OnRefresh() {
    auto& library = FMaterialLibrary::Get();
    list.Refresh(232.f);
    errors = library.ErrorRevision();
    NameText->Text = document ? document->name + (document->Changed() ? " *" : "") : "Choose a material";
    SaveButton->SetIsEnabled(document && document->Changed());
    const auto& preview = Studio().engine.preview;
    SetShown(PreviewPicture, preview.active && preview.owner == this && preview.texture != UINT32_MAX);
    PreviewPicture->ColorAndOpacity.R = float(preview.texture);
    std::string text;
    if (document) {
        int problems = 0;
        for (const auto& p : document->program.Problems) { problems += !p.Warning; if (text.empty()) text = p.Text; }
        if (problems > 1) text += "  (" + std::to_string(problems) + ")";
        if (text.empty()) if (const auto error = library.Error(preview.object.material.graph); !error.empty()) {
            // The first line of the shader compiler names the mistake.
            text = "Code: " + error.substr(error.find("error:") == std::string::npos ? 0 : error.find("error:") + 7);
            text = text.substr(0, text.find('\n'));
        }
        if (text.empty()) text = Studio().engine.isCompilingMaterials() ? "Compiling" : !document->parent.empty() ? "Instance of " + document->parent : document->graph.IsFunction ? "Material function" : "";
    }
    Notice->Text = text;
}
BPP::FReply MaterialPanel::OnMouseButtonDown(const FPointerEvent& event) {
    // The other editor that uses the small picture gives it away with a click.
    if (document && Studio().engine.preview.owner != this) PreparePreview();
    if (event.Button != 0 || !PreviewPicture->IsVisible() || !Studio().Areas().GeometryOf(PreviewPicture).Contains(event.Position)) return AreaPanel::OnMouseButtonDown(event);
    turning = true;
    turnFrom = event.Position;
    return FReply::Handled().CaptureMouse();
}
BPP::FReply MaterialPanel::OnMouseMove(const FPointerEvent& event) {
    if (!turning) return AreaPanel::OnMouseMove(event);
    auto& preview = Studio().engine.preview;
    preview.yaw -= (event.Position.X - turnFrom.X) * .012f;
    preview.pitch = std::clamp(preview.pitch + (event.Position.Y - turnFrom.Y) * .012f, -1.5f, 1.5f);
    turnFrom = event.Position;
    Studio().dirty = true;
    return FReply::Handled();
}
BPP::FReply MaterialPanel::OnMouseButtonUp(const FPointerEvent& event) {
    if (!std::exchange(turning, false)) return AreaPanel::OnMouseButtonUp(event);
    return FReply::Handled();
}
BPP::FReply MaterialPanel::OnMouseWheel(const FPointerEvent& event) {
    if (!PreviewPicture->IsVisible() || !Studio().Areas().GeometryOf(PreviewPicture).Contains(event.Position)) return AreaPanel::OnMouseWheel(event);
    auto& distance = Studio().engine.preview.distance;
    distance = std::clamp(distance * std::pow(.88f, event.WheelDelta), .02f, 100.f);
    Studio().dirty = true;
    return FReply::Handled();
}
