#include "App/UI/GraphPanel.hpp"
#include "App/Areas.hpp"
#include "App/UI/Icons.hpp"
#include "Core/Core.h"
#include "Engine/Assets/Assets.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem;
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
std::vector<std::shared_ptr<FGraphDocument>>& Documents() { static std::vector<std::shared_ptr<FGraphDocument>> list; return list; }
std::map<EAssetType, FJson>& Clipboard() { static std::map<EAssetType, FJson> copied; return copied; }
}
const std::vector<FGraphKind>& GraphKinds() { static const std::vector<FGraphKind> kinds{BehaviorGraphKind(), ProceduralGraphKind()}; return kinds; }
const FGraphKind* FindGraphKind(EAssetType type) { for (const auto& kind : GraphKinds()) if (kind.Type == type) return &kind; return nullptr; }

GraphPanel* GraphPanel::Current() { return dynamic_cast<GraphPanel*>(Studio().Areas().FindPage("GraphPanel")); }
GraphPanel::~GraphPanel() { list.Clear(); if (CanvasHost) CanvasHost->ClearChildren(); }
void GraphPanel::NativeOnInitialized() {
    canvas = std::make_unique<NodeCanvas>();
    canvas->Hint = "Choose an asset above, or create a new one";
    canvas->OnSelected = [] { Studio().dirty = true; };
    canvas->OnMoved = [this](const std::vector<uint32_t>& ids) {
        if (!document) return;
        for (const auto& view : canvas->Nodes) if (std::find(ids.begin(), ids.end(), view.Id) != ids.end()) document->Move(view.Id, view.Place);
        Changed();
    };
    canvas->OnConnect = [this](uint32_t from, int output, uint32_t to, int input) {
        if (!document) return;
        if (const auto problem = document->Connect(from, output, to, input); !problem.empty()) { Studio().Notify(problem, Slate::ENotification::Warning); return; }
        Changed();
    };
    canvas->OnDisconnect = [this](const FLinkView& link) { if (document && document->Disconnect(link)) Changed(); };
    canvas->OnDelete = [this](const std::vector<uint32_t>& ids) {
        if (!document) return;
        int count = 0;
        for (const auto id : ids) count += document->Remove(id);
        canvas->Selected.clear();
        if (count) Changed(); else Studio().Notify("This node is needed");
    };
    canvas->OnOpen = [this](uint32_t id) { if (document) document->Opened(id); };
    canvas->OnMenu = [this](FVector2D place, uint32_t from, int pin, bool output) { OpenNodeMenu(place, from, pin, output); };
    canvas->OnCommand = [this](const std::string& name) { Command(name); };
    CanvasHost->AddChild(canvas.get());
    Show(Documents().empty() ? nullptr : Documents().back());
}
void GraphPanel::Focus() { Studio().Areas().SetFocus(canvas.get()); }
void GraphPanel::OnAreaResized(FVector2D size) { width = size.X; SetShown(SideBox, size.X >= 470); SetShown(Notice, size.X >= 620); }

// ---- Files -----------------------------------------------------------------
bool GraphPanel::Open(const std::string& name) {
    auto& all = Documents();
    const auto type = FAssets::TypeOf(FAssets::Get().Find(name));
    for (auto it = all.begin(); it != all.end(); ++it) if ((*it)->name == name) { auto found = *it; all.erase(it); all.push_back(found); Show(found); return true; }
    const auto* kind = FindGraphKind(type);
    auto next = kind ? kind->Load(name) : nullptr;
    if (!next) { Studio().Notify("There are no nodes in " + name, Slate::ENotification::Warning); return false; }
    next->name = name;
    next->present = next->saved = next->Text();
    all.erase(std::remove_if(all.begin(), all.end(), [](const auto& d) { return d.use_count() == 1 && !d->Changed(); }), all.end());
    all.push_back(next);
    Show(next);
    return true;
}
std::string GraphPanel::Create(EAssetType type) {
    const auto* kind = FindGraphKind(type);
    if (!kind) return {};
    const auto folder = Studio().ContentFolder();
    const auto name = FAssets::Get().Free((folder.empty() ? "" : folder + "/") + kind->NewName);
    std::string message = name + " could not be written";
    if (!kind->Create(name, message)) { Studio().Notify(message, Slate::ENotification::Warning); return {}; }
    Studio().ReloadAssets();
    return Open(name) ? name : std::string();
}
void GraphPanel::ChooseNew() {
    if (GraphKinds().size() == 1) { Create(GraphKinds()[0].Type); return; }
    std::vector<FPickerItem> items;
    for (const auto& kind : GraphKinds()) items.push_back({kind.Label, std::to_string(int(kind.Type)), kind.Icon, "New", kind.ToolTip});
    Studio().OpenPicker("New", std::move(items), [](const std::string& type) { if (auto* panel = Current()) panel->Create(EAssetType(std::stoi(type))); });
}
void GraphPanel::ChooseAsset() {
    std::vector<FPickerItem> items;
    for (const auto& kind : GraphKinds()) for (const auto& item : FAssets::Get().List(kind.Type, true)) {
        const bool changed = std::any_of(Documents().begin(), Documents().end(), [&](const auto& d) { return d->name == item.Name && d->Changed(); });
        items.push_back({item.Name + (changed ? "  *" : ""), item.Name, kind.Icon, kind.Label, item.File});
    }
    if (items.empty()) { ChooseNew(); return; }
    Studio().OpenPicker("Assets with nodes", std::move(items), [](const std::string& name) { if (auto* panel = Current()) panel->Open(name); });
}
void GraphPanel::Save() {
    if (!document) return;
    std::string message = document->name + " could not be written";
    if (!document->Write(message)) { Studio().Notify(message, Slate::ENotification::Error); return; }
    document->saved = document->present;
    Studio().ReloadAssets();
    document->Applied();
    ++document->revision;
    Studio().Notify("Saved " + document->name, Slate::ENotification::Success);
}
void GraphPanel::Use() {
    if (!document) return;
    if (document->Changed()) Save();
    if (!document->Changed()) document->Use();
}
void GraphPanel::KeepUnsaved() {
    for (const auto& d : Documents()) {
        if (!d->Changed()) continue;
        const fs::path folder = "build/Backup/Graphs";
        std::error_code ignored;
        fs::create_directories(folder, ignored);
        std::ofstream(folder / (fs::u8path(d->name).filename().u8string() + ".json"), std::ios::binary | std::ios::trunc) << d->present;
        LOG_ERR("Changes of " + d->name + " were not saved. A copy is in build/Backup/Graphs");
    }
    Documents().clear();
}

// ---- Changes ---------------------------------------------------------------
void GraphPanel::Changed(const std::string& group) {
    if (!document) return;
    auto text = document->Text();
    if (text == document->present) return;
    if (group.empty() || group != document->group) { document->before.push_back(document->present); if (document->before.size() > 100) document->before.erase(document->before.begin()); }
    document->group = group;
    document->after.clear();
    document->present = std::move(text);
    ++document->revision;
    document->Applied();
    Studio().dirty = true;
}
void GraphPanel::Step(bool back) {
    if (!document) return;
    auto &from = back ? document->before : document->after, &to = back ? document->after : document->before;
    if (from.empty()) return;
    to.push_back(document->present);
    document->present = from.back();
    from.pop_back();
    document->Read(document->present);
    document->group.clear();
    ++document->revision;
    document->Applied();
    shownRows = "?";
    Studio().dirty = true;
}
void GraphPanel::Undo() { Step(true); }
void GraphPanel::Redo() { Step(false); }
void GraphPanel::Command(const std::string& name) {
    if (name == "Undo") Undo();
    else if (name == "Redo") Redo();
    else if (name == "Save") Save();
    else if (!document) return;
    else if (name == "Copy" || name == "Duplicate") {
        if (canvas->Selected.empty()) return;
        Clipboard()[document->Type()] = document->Copy(canvas->Selected);
        if (name == "Duplicate") Command("Paste");
    } else if (name == "Paste") {
        const auto found = Clipboard().find(document->Type());
        if (found == Clipboard().end()) return;
        canvas->Selected = document->Paste(found->second, canvas->ToGraph(canvas->mouse), canvas->area.Contains(canvas->mouse));
        Changed();
    }
}
void GraphPanel::AddNode() { const auto& a = canvas->area; OpenNodeMenu(canvas->ToGraph({a.X + a.Width * .4f, a.Y + a.Height * .4f}), 0, 0, true); }
void GraphPanel::OpenNodeMenu(FVector2D place, uint32_t from, int pin, bool fromOutput) {
    if (!document) return;
    Studio().OpenPicker("Add a node", document->Types(from, pin, fromOutput), [=](const std::string& chosen) {
        auto* panel = Current();
        if (!panel || !panel->document) return;
        const auto id = panel->document->Add(chosen, {std::round(place.X / 10) * 10, std::round(place.Y / 10) * 10});
        if (!id) return;
        if (from) if (const auto problem = panel->document->Attach(from, pin, fromOutput, id); !problem.empty()) Studio().Notify(problem, Slate::ENotification::Warning);
        panel->canvas->Selected = {id};
        panel->Changed();
    });
}

// ---- What is shown ---------------------------------------------------------
void GraphPanel::Show(std::shared_ptr<FGraphDocument> next) {
    document = std::move(next);
    canvas->Selected.clear();
    canvas->SelectedLink = -1;
    canvas->wantsFrame = true;
    revision = 0;
    shownRows = "?";
    Studio().dirty = true;
}
void GraphPanel::BuildRows() {
    const auto node = canvas->Selected.size() == 1 ? *canvas->Selected.begin() : 0;
    const auto key = document ? document->name + "|" + std::to_string(node) + "|" + document->RowsKey(node) : std::string();
    if (key == shownRows) return;
    shownRows = key;
    list.Build(Rows, document ? document->Rows(node) : std::vector<FPropertyField>());
    RebuildPage();
}
void GraphPanel::NativeTick(float) {
    const auto describe = [&] { canvas->Nodes.clear(); canvas->Links.clear(); canvas->SelectedLink = -1; if (document) document->Describe(*canvas); Studio().dirty = true; };
    if (!document) { if (!canvas->Nodes.empty()) describe(); }
    // While a node is pulled, its place belongs to the mouse.
    else if (revision != document->revision) { revision = document->revision; describe(); }
    else if (document->Live() && canvas->drag == NodeCanvas::EDrag::None) { const int link = canvas->SelectedLink; describe(); if (size_t(link) < canvas->Links.size()) canvas->SelectedLink = link; }
    BuildRows();
}
void GraphPanel::OnRefresh() {
    list.Refresh(232.f);
    NameText->Text = document ? document->name + (document->Changed() ? " *" : "") : "Choose an asset";
    SaveButton->SetIsEnabled(document && document->Changed());
    UseText->Text = document ? document->UseText() : "Use";
    Notice->Text = document ? document->Notice() : std::string();
}
