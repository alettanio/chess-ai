#include "App/UI/SettingsWindow.hpp"
#include "App/UI/Icons.hpp"
#include <algorithm>
using namespace BPP;

namespace {
constexpr const char* KeyBindings = "Key Bindings";
const char* CategoryIcon(const std::string& name) {
    if (name == "General") return Icon::Settings;
    if (name == "Viewport") return Icon::Monitor;
    if (name == "Rendering") return Icon::Shading;
    if (name == "Physics") return Icon::Physics;
    if (name == "Interface") return Icon::Layout;
    if (name == "Performance") return Icon::Speed;
    if (name == "Optimization") return Icon::Chart;
    return name == KeyBindings ? Icon::Keyboard : Icon::Settings;
}
}

// ---- Option ----------------------------------------------------------------
void SettingRow::Setup(const FSetting& source) {
    setting = &source;
    Label->Text = source.Label;
    Description->Text = source.Description;
    SetShown(Toggle, source.Type == FSetting::EType::Toggle);
    SetShown(Number, source.Type == FSetting::EType::Number);
    SetShown(Choice, source.Type == FSetting::EType::Choice);
    Number->MinValue = float(source.Min);
    Number->MaxValue = float(source.Max);
    Number->Delta = float(source.Step);
    Number->MaxFractionalDigits = source.Digits;
    Choice->ClearOptions();
    for (const auto& option : source.Options) Choice->AddOption(option);
    OnRefresh();
}
void SettingRow::OnRefresh() {
    if (!setting) return;
    const double value = setting->Get();
    Toggle->CheckedState = value != 0 ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
    if (!Number->bIsEditing) Number->Value = float(value);
    // The combo box reports a change only for a new index, which would call this function again.
    if (setting->Type == FSetting::EType::Choice && Choice->GetSelectedIndex() != int32_t(value)) Choice->SetSelectedIndex(int32_t(value));
    ResetButton->VisibilityState = setting->IsDefault() ? Visibility::Hidden : Visibility::Visible;
}
void SettingRow::Apply(double value) {
    if (!setting || std::abs(setting->Get() - value) < 1e-9) return;
    setting->Apply(value);
    Studio().SettingsChanged();
}
void SettingRow::ToggleChanged(bool checked) { Apply(checked); }
void SettingRow::NumberChanged(float value) { Apply(value); }
void SettingRow::ChoiceChanged() { Apply(Choice->GetSelectedIndex()); }
void SettingRow::Reset() { if (setting) Apply(setting->Default); }

// ---- Shortcut --------------------------------------------------------------
void KeyBindingRow::Setup(const Slate::FUICommand& source) {
    command = source.Name;
    Action->Text = source.Label;
    Key->ToolTipText = source.ToolTip;
    OnRefresh();
}
void KeyBindingRow::OnRefresh() {
    const auto* entry = Studio().commands.Find(command);
    if (!entry) return;
    if (!Key->bIsSelectingKey) Key->SelectedKey = entry->Chord.ToString();
    ResetButton->VisibilityState = entry->Chord == entry->DefaultChord ? Visibility::Hidden : Visibility::Visible;
}
void KeyBindingRow::KeyChosen(std::string chord) {
    auto& commands = Studio().commands;
    const auto key = Slate::FKeyChord::Parse(chord);
    const auto loser = commands.Rebind(command, key);
    if (const auto* other = commands.Find(loser)) Studio().Notify(key.ToString() + " was used by \"" + other->Label + "\", which has no key now", Slate::ENotification::Warning);
}
void KeyBindingRow::Reset() {
    auto& commands = Studio().commands;
    const auto* entry = commands.Find(command);
    if (entry) KeyChosen(entry->DefaultChord.ToString());
}

// ---- Window ----------------------------------------------------------------
// The painted layer still points to the rows, so the page leaves the viewport first.
SettingsWindow::~SettingsWindow() { RemoveFromParent(); Clear(); }
void SettingsWindow::Clear() {
    if (Rows) Rows->ClearChildren();
    rows.clear();
}
void SettingsWindow::NativeOnInitialized() {
    names = Studio().settings.Categories();
    names.insert(names.begin() + std::min<size_t>(1, names.size()), KeyBindings);
    Categories->Items = names;
    Categories->ItemIcons.clear();
    for (const auto& name : names) Categories->ItemIcons.push_back(CategoryIcon(name));
    ShowCategory(names.front());
}
void SettingsWindow::ShowCategory(const std::string& name) {
    const auto found = std::find(names.begin(), names.end(), name);
    if (found == names.end()) return;
    category = name;
    SearchBox->Text.clear();
    const auto row = int32_t(found - names.begin());
    Categories->Selection = {row};
    Categories->CurrentRow = row;
    Rows->ScrollToStart();
    rebuild = true;
}
void SettingsWindow::CategoryChanged() {
    const auto row = Categories->CurrentRow;
    if (row >= 0 && size_t(row) < names.size()) ShowCategory(names[size_t(row)]);
}
void SettingsWindow::SearchChanged(std::string) { Rows->ScrollToStart(); rebuild = true; }
void SettingsWindow::ResetPage() {
    if (category == KeyBindings) Studio().commands.ResetAllChords();
    else Studio().settings.ResetCategory(category);
    Studio().SettingsChanged();
    Studio().Notify(category + ": defaults restored", Slate::ENotification::Success);
}
void SettingsWindow::BuildRows() {
    Clear();
    const auto add = [&](auto row, float space) {
        if (!row || !row->MissingWidgets.empty()) return false;
        Rows->AddChild(row.get())->SetPadding({0, space, 10, 0});
        rows.push_back(std::move(row));
        return true;
    };
    std::string heading;
    const auto group = [&](const std::string& name) {
        if (name == heading) return;
        heading = name;
        auto title = CreateWidget<SettingHeading>();
        if (!title || !title->MissingWidgets.empty()) return;
        title->Title->Text = name;
        add(std::move(title), rows.empty() ? 0.f : 14.f);
    };
    const auto& search = SearchBox->Text;
    size_t found = 0;
    if (!search.empty() || category != KeyBindings) for (const auto* setting : Studio().settings.Search(category, search)) {
        group(search.empty() ? setting->Section : setting->Category + "  /  " + setting->Section);
        if (auto row = CreateWidget<SettingRow>(); row && row->MissingWidgets.empty()) { row->Setup(*setting); found += add(std::move(row), 4); }
    }
    if (!search.empty() || category == KeyBindings) {
        const auto matches = Studio().commands.Search(search);
        for (const auto* command : Studio().commands.Ordered()) {
            if (std::find(matches.begin(), matches.end(), command) == matches.end()) continue;
            group(search.empty() ? command->Category : std::string(KeyBindings) + "  /  " + command->Category);
            if (auto row = CreateWidget<KeyBindingRow>(); row && row->MissingWidgets.empty()) { row->Setup(*command); found += add(std::move(row), 4); }
        }
    }
    PageTitle->Text = search.empty() ? category : "Search";
    PageInfo->Text = !search.empty() ? std::to_string(found) + " results" : category == KeyBindings ? "Click a key, then press the new one. Delete removes it, Esc cancels" : "Changes apply at once and are saved";
    RebuildTree();
}
void SettingsWindow::NativeTick(float) {
    if (!rebuild) return;
    rebuild = false;
    BuildRows();
}
void SettingsWindow::OnRefresh() { for (auto& row : rows) row->OnRefresh(); }
