#include "App/UI/InputWindow.hpp"
#include "Gameplay/Input.hpp"
#include <algorithm>
using namespace BPP;

namespace {
InputWindow* Window() { return dynamic_cast<InputWindow*>(StudioWidget::Studio().FindPage("InputWindow")); }
const char* const Sources[] = {"Key", "MouseX", "MouseY", "MouseWheel"};
const char* const SourceNames[] = {"Key", "Mouse left/right", "Mouse up/down", "Mouse wheel"};
}

// ---- Rows ------------------------------------------------------------------
void InputHeading::Add() {
    auto* window = Window();
    if (!window) return;
    InputWindow::FEntry entry;
    entry.Kind = Kind;
    if (Kind != InputWindow::Call) entry.Name = Kind == InputWindow::Action ? "NewAction" : "NewAxis";
    // The new row stands at the end of its group.
    auto at = window->Entries.begin();
    while (at != window->Entries.end() && at->Kind <= Kind) ++at;
    window->Entries.insert(at, std::move(entry));
    window->Store();
    window->Rebuild();
}
void InputRow::Setup(size_t index) {
    Index = index;
    const auto& entry = Window()->Entries[index];
    const bool call = entry.Kind == InputWindow::Call, axis = entry.Kind == InputWindow::Axis;
    SetShown(NameBox, !call);
    SetShown(Function, call);
    SetShown(Arguments, call);
    SetShown(Event, call);
    SetShown(Source, axis);
    SetShown(Scale, axis);
    NameBox->Text = entry.Name;
    Arguments->Text = entry.Arguments;
    Scale->Value = entry.Scale;
    Function->ClearOptions();
    int32_t chosen = -1;
    if (call) {
        // Functions of all scripts, and the saved one also while its class is missing.
        std::vector<std::string> names;
        for (const auto& type : BppClassRegistry::Get().GetAllClasses()) if (type.Value->CreateScript) for (const auto& function : type.Value->Functions) names.push_back(type.Key + "." + function.Key);
        if (!entry.Name.empty() && std::find(names.begin(), names.end(), entry.Name) == names.end()) names.push_back(entry.Name);
        std::sort(names.begin(), names.end());
        for (const auto& name : names) { if (name == entry.Name) chosen = int32_t(Function->GetOptionCount()); Function->AddOption(name); }
    }
    Function->SetSelectedIndex(chosen);
    Event->ClearOptions();
    Event->AddOption("Pressed");
    Event->AddOption("Released");
    Event->SetSelectedIndex(entry.Released);
    Source->ClearOptions();
    int32_t source = 0;
    for (int i = 0; i < 4; ++i) { Source->AddOption(SourceNames[i]); if (i && entry.Key == Sources[i]) source = i; }
    Source->SetSelectedIndex(source);
    Key->SelectedKey = source ? std::string() : entry.Key;
    SetShown(Key, source == 0);
    ready = true;
}
void InputRow::Changed() {
    auto* window = Window();
    if (!ready || !window || Index >= window->Entries.size()) return;
    auto& entry = window->Entries[Index];
    if (entry.Kind == InputWindow::Call) {
        if (Function->GetSelectedIndex() >= 0) entry.Name = Function->GetSelectedOption();
        entry.Released = Event->GetSelectedIndex() == 1;
        entry.Arguments = Arguments->Text;
    } else if (!NameBox->Text.empty()) entry.Name = NameBox->Text;
    entry.Scale = Scale->Value;
    const auto source = entry.Kind == InputWindow::Axis ? std::clamp(Source->GetSelectedIndex(), 0, 3) : 0;
    entry.Key = source ? std::string(Sources[source]) : Key->SelectedKey;
    SetShown(Key, source == 0);
    window->Store();
}
void InputRow::Remove() {
    auto* window = Window();
    if (!window || Index >= window->Entries.size()) return;
    window->Entries.erase(window->Entries.begin() + std::ptrdiff_t(Index));
    window->Store();
    window->Rebuild();
}

// ---- Window ----------------------------------------------------------------
InputWindow::~InputWindow() { RemoveFromParent(); Clear(); }
void InputWindow::Clear() { if (Rows) Rows->ClearChildren(); rows.clear(); }
void InputWindow::NativeOnInitialized() { Read(); rebuild = true; }
void InputWindow::Read() {
    const auto& input = FProjectInput::Get();
    Entries.clear();
    for (const auto& action : input.Actions) for (const auto& key : action.Keys.empty() ? std::vector<std::string>{""} : action.Keys) { FEntry entry; entry.Kind = Action; entry.Name = action.Name; entry.Key = key; Entries.push_back(std::move(entry)); }
    for (const auto& axis : input.Axes) for (const auto& [key, scale] : axis.Keys.empty() ? std::vector<std::pair<std::string, float>>{{"", 1.f}} : axis.Keys) { FEntry entry; entry.Kind = Axis; entry.Name = axis.Name; entry.Key = key; entry.Scale = scale; Entries.push_back(std::move(entry)); }
    for (const auto& function : input.Functions) {
        FEntry entry;
        entry.Kind = Call;
        entry.Name = function.ClassName + "." + function.Function;
        entry.Key = function.Key;
        entry.Released = function.Released;
        for (const auto& argument : function.Arguments) entry.Arguments += (entry.Arguments.empty() ? "" : ", ") + argument.AsString();
        Entries.push_back(std::move(entry));
    }
}
void InputWindow::Store() {
    auto& input = FProjectInput::Get();
    input.Actions.clear();
    input.Axes.clear();
    input.Functions.clear();
    for (const auto& entry : Entries) {
        if (entry.Kind == Action) {
            auto* action = input.FindAction(entry.Name);
            if (!action) { input.Actions.push_back({entry.Name, {}}); action = &input.Actions.back(); }
            if (!entry.Key.empty()) action->Keys.push_back(entry.Key);
        } else if (entry.Kind == Axis) {
            auto* axis = input.FindAxis(entry.Name);
            if (!axis) { input.Axes.push_back({entry.Name, {}}); axis = &input.Axes.back(); }
            if (!entry.Key.empty()) axis->Keys.emplace_back(entry.Key, entry.Scale);
        } else {
            FProjectInput::FKeyFunction function;
            const auto dot = entry.Name.find('.');
            if (dot != std::string::npos) { function.ClassName = entry.Name.substr(0, dot); function.Function = entry.Name.substr(dot + 1); }
            function.Key = entry.Key;
            function.Released = entry.Released;
            for (size_t begin = 0; begin < entry.Arguments.size();) {
                const auto end = std::min(entry.Arguments.find(',', begin), entry.Arguments.size());
                const auto first = entry.Arguments.find_first_not_of(' ', begin);
                function.Arguments.push_back(BppValue(first < end ? entry.Arguments.substr(first, end - first) : std::string()));
                begin = end + 1;
            }
            input.Functions.push_back(std::move(function));
        }
    }
    ++input.Revision;
    if (!input.Save()) Studio().Notify("Engine/Config/Input.json could not be written", Slate::ENotification::Error);
    Studio().dirty = true;
}
void InputWindow::ResetAll() {
    // Keys that call functions belong to the project and stay.
    const auto functions = FProjectInput::Get().Functions;
    FProjectInput::Get().SetDefaults();
    FProjectInput::Get().Functions = functions;
    Read();
    Store();
    rebuild = true;
}
void InputWindow::NativeTick(float) {
    if (!std::exchange(rebuild, false)) return;
    Clear();
    const auto add = [&](auto row, float space) { if (!row || !row->MissingWidgets.empty()) return; Rows->AddChild(row.get())->SetPadding({0, space, 10, 0}); rows.push_back(std::move(row)); };
    const char* const titles[] = {"Actions", "Axes", "Keys that call a function"};
    const char* const infos[] = {"Input.BindAction(\"Jump\", IE_Pressed, this, &Player::Jump)", "Input.BindAxis(\"MoveForward\", this, &Player::MoveForward)", "No code needed: choose a BppFunction of a script"};
    for (int kind = 0; kind < 3; ++kind) {
        auto heading = CreateWidget<InputHeading>();
        if (heading && heading->MissingWidgets.empty()) { heading->Kind = kind; heading->Title->Text = titles[kind]; heading->Info->Text = infos[kind]; }
        add(std::move(heading), kind ? 18.f : 0.f);
        for (size_t i = 0; i < Entries.size(); ++i) if (Entries[i].Kind == kind) {
            auto row = CreateWidget<InputRow>();
            if (row && row->MissingWidgets.empty()) row->Setup(i);
            add(std::move(row), 4);
        }
    }
    RebuildTree();
}
