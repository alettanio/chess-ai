#include "App/UI/PropertyRows.hpp"
#include "Core/Text.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP;
using EKind = FPropertyField::EKind;

namespace {
void Check(CheckBox* box, bool value) { box->CheckedState = value ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; }
void Limits(SpinBox* box, const FPropertyField& field) {
    box->MinValue = float(field.Min);
    box->MaxValue = float(field.Max);
    box->Delta = float(field.Step);
    box->MaxFractionalDigits = field.Digits;
    // A bar helps only when both ends are close enough to see a difference.
    box->bShowFill = field.Kind == EKind::Number && field.Max - field.Min <= 1000 * field.Step && field.Max - field.Min < 500;
}
bool Same(const BppValue& a, const BppValue& b) {
    if (a.Type() == EBppType::String || b.Type() == EBppType::String) return a.AsString() == b.AsString();
    return std::abs(a.AsFloat() - b.AsFloat()) < 1e-9;
}
}
std::string WrapLines(const std::string& text, const FSlateFontInfo& font, float width) {
    std::string result;
    for (const auto& line : WrapText(text, font, std::max(40.f, width))) {
        auto part = text.substr(line.Begin, line.End - line.Begin);
        while (!part.empty() && (part.back() == ' ' || part.back() == '\n')) part.pop_back();
        result += (result.empty() ? "" : "\n") + part;
    }
    return result;
}
FPropertyField FPropertyField::Info(std::string label, std::function<std::string()> text, std::string tip) {
    auto f = Make(EKind::Info, std::move(label), std::move(tip));
    f.Get = [text = std::move(text)](int) { return BppValue(text()); };
    return f;
}
FPropertyField FPropertyField::Button(std::string label, std::string tip, std::function<std::string()> text, std::function<void()> press) {
    auto f = Make(EKind::Button, std::move(label), std::move(tip));
    f.Get = [text = std::move(text)](int) { return BppValue(text()); };
    f.Set = [press = std::move(press)](int, const BppValue&) { press(); };
    f.Undo = false;
    return f;
}
FPropertyField& FPropertyField::Default(glm::vec3 value) {
    const int parts = Kind == EKind::Vector || Kind == EKind::Axes ? 3 : 1;
    IsDefault = [get = Get, value, parts] {
        for (int i = 0; i < parts; ++i) if (std::abs(get(i).AsFloat() - double(value[i])) > 1e-5) return false;
        return true;
    };
    Reset = [set = Set, value, parts] { for (int i = 0; i < parts; ++i) set(i, BppValue(value[i])); };
    return *this;
}

// ---- Rows ------------------------------------------------------------------
void PropertyBase::Setup(const FPropertyField& source) {
    field = source;
    Label->Text = field.Label;
    Label->ToolTipText = field.ToolTip.empty() ? field.Label : field.Label + ": " + field.ToolTip;
    // Labels ignore the mouse unless they have something to tell.
    Label->VisibilityState = Visibility::Visible;
}
void PropertyBase::OnRefresh() {
    const bool changed = field.IsDefault && field.Reset && !field.IsDefault();
    ResetButton->VisibilityState = changed ? Visibility::Visible : Visibility::Hidden;
}
void PropertyBase::Apply(int part, const BppValue& value) {
    if (!field.Set || (field.Get && field.Kind != EKind::Button && Same(field.Get(part), value))) return;
    if (field.Undo) Studio().BeginChange();
    // The function may remove this row, so nothing of it is used afterwards.
    const auto set = field.Set;
    auto& studio = Studio();
    set(part, value);
    studio.dirty = true;
}
void PropertyBase::Reset() {
    if (!field.Reset) return;
    if (field.Undo) Studio().BeginChange();
    const auto reset = field.Reset;
    auto& studio = Studio();
    reset();
    studio.dirty = true;
}
void PropertyRow::Setup(const FPropertyField& source) {
    PropertyBase::Setup(source);
    SetShown(Toggle, field.Kind == EKind::Toggle);
    SetShown(Number, field.Kind == EKind::Number);
    SetShown(TextField, field.Kind == EKind::Text);
    SetShown(Choice, field.Kind == EKind::Choice);
    SetShown(PressButton, field.Kind == EKind::Button);
    InfoText->VisibilityState = field.Kind == EKind::Info ? Visibility::HitTestInvisible : Visibility::Collapsed;
    Limits(Number, field);
    Choice->ClearOptions();
    for (const auto& option : field.Options) Choice->AddOption(option);
    if (field.Kind == EKind::Button) PressButton->ToolTipText = field.ToolTip;
    TextField->ToolTipText = field.Kind == EKind::Text ? field.ToolTip : std::string();
}
void PropertyRow::SetWidth(float width) {
    // A check box needs little room, so its name may be longer.
    if (field.Kind != EKind::Toggle) return;
    const float share = std::clamp((MeasureTextWidth(Label->Text, Label->Font) + 14) / std::max(1.f, width - 21), .42f, .85f);
    if (auto* slot = dynamic_cast<HorizontalBoxSlot*>(Label->Slot)) slot->Size.Value = share;
    if (auto* slot = dynamic_cast<HorizontalBoxSlot*>(Toggle->Slot->Parent->Slot)) slot->Size.Value = 1 - share;
}
void PropertyRow::OnRefresh() {
    PropertyBase::OnRefresh();
    if (!field.Get) return;
    const auto value = field.Get(0);
    switch (field.Kind) {
        case EKind::Toggle: Check(Toggle, value.AsBool()); break;
        case EKind::Number: if (!Number->bIsEditing) Number->Value = float(value.AsFloat()); break;
        case EKind::Text: if (!TextField->bHasKeyboardFocus) TextField->Text = value.AsString(); break;
        // The list reports every new index, also this one.
        case EKind::Choice: if (Choice->GetSelectedIndex() != int32_t(value.AsInt())) Choice->SetSelectedIndex(int32_t(value.AsInt())); break;
        case EKind::Button: PressText->Text = value.AsString(); break;
        default: InfoText->Text = value.AsString();
    }
}
void PropertyRow::ToggleChanged(bool checked) { Apply(0, BppValue(checked)); }
void PropertyRow::NumberChanged(float value) { Apply(0, field.Digits ? BppValue(value) : BppValue(int64_t(std::lround(value)))); }
void PropertyRow::TextChanged(std::string text) { Apply(0, BppValue(std::move(text))); }
void PropertyRow::ChoiceChanged() { if (Choice->GetSelectedIndex() >= 0) Apply(0, BppValue(Choice->GetSelectedIndex())); }
void PropertyRow::Press() { Apply(0, BppValue(true)); }

void VectorRow::Setup(const FPropertyField& source) {
    PropertyBase::Setup(source);
    TopLabel->Text = Label->Text;
    TopLabel->ToolTipText = Label->ToolTipText;
    for (auto* box : {X, Y, Z}) { Limits(box, field); SetShown(box, field.Kind == EKind::Vector); }
    for (auto* box : {XToggle, YToggle, ZToggle}) SetShown(box, field.Kind == EKind::Axes);
}
void VectorRow::SetWidth(float width) {
    const bool vector = field.Kind == EKind::Vector, top = vector && width < 250;
    // Check boxes are small, so their name gets the same room as in the other rows.
    if (auto* slot = dynamic_cast<HorizontalBoxSlot*>(Label->Slot)) slot->DesiredSize.X = vector ? 60 : std::max(60.f, (width - 21) * .42f);
    // The smallest areas have no room for a third digit or for an empty column.
    narrow = vector && width < 210;
    for (auto* box : {X, Y, Z}) box->MaxFractionalDigits = narrow ? std::min(field.Digits, 2) : field.Digits;
    SetShown(TopLabel, top);
    SetShown(Label, !top);
}
void VectorRow::OnRefresh() {
    PropertyBase::OnRefresh();
    if (narrow && ResetButton->VisibilityState == Visibility::Hidden) ResetButton->VisibilityState = Visibility::Collapsed;
    if (!field.Get) return;
    SpinBox* numbers[] = {X, Y, Z};
    CheckBox* toggles[] = {XToggle, YToggle, ZToggle};
    for (int i = 0; i < 3; ++i) {
        const auto value = field.Get(i);
        if (field.Kind == EKind::Axes) Check(toggles[i], value.AsBool());
        else if (!numbers[i]->bIsEditing) numbers[i]->Value = float(value.AsFloat());
    }
}
void VectorRow::NumberChanged(float value, int32_t axis) { if (axis >= 0 && axis < 3) Apply(axis, BppValue(value)); }
void VectorRow::ToggleChanged(bool checked, int32_t axis) { if (axis >= 0 && axis < 3) Apply(axis, BppValue(checked)); }

FPropertyField FPropertyField::Setting(const char* name) {
    const auto* setting = StudioWidget::Studio().settings.Find(name);
    if (!setting) return FPropertyField::Make(FPropertyField::EKind::Heading, name);
    const auto kind = setting->Type == FSetting::EType::Toggle ? FPropertyField::EKind::Toggle : setting->Type == FSetting::EType::Number ? FPropertyField::EKind::Number : FPropertyField::EKind::Choice;
    auto field = FPropertyField::Make(kind, setting->Label, setting->Description);
    field.Range(setting->Min, setting->Max, setting->Step, setting->Digits);
    field.Options = setting->Options;
    field.Undo = false;
    const std::string key = name;
    field.Get = [key](int) { const auto* s = StudioWidget::Studio().settings.Find(key); return s ? BppValue(s->Get()) : BppValue(); };
    field.Set = [key](int, const BppValue& value) { if (const auto* s = StudioWidget::Studio().settings.Find(key)) { s->Apply(value.AsFloat()); StudioWidget::Studio().SettingsChanged(); } };
    field.IsDefault = [key] { const auto* s = StudioWidget::Studio().settings.Find(key); return !s || s->IsDefault(); };
    field.Reset = [key] { if (const auto* s = StudioWidget::Studio().settings.Find(key)) { s->Apply(s->Default); StudioWidget::Studio().SettingsChanged(); } };
    return field;
}

// ---- List ------------------------------------------------------------------
void FPropertyList::Clear() {
    if (box) box->ClearChildren();
    box = nullptr;
    rows.clear();
}
void FPropertyList::Build(VerticalBox* container, const std::vector<FPropertyField>& fields) {
    Clear();
    box = container;
    for (const auto& field : fields) {
        FRow entry;
        if (field.Kind == EKind::Heading) {
            auto title = CreateWidget<PropertyHeading>();
            if (!title || !title->MissingWidgets.empty()) continue;
            title->Title->Text = field.Label;
            entry.shown = field.Shown;
            entry.widget = std::move(title);
        } else {
            std::unique_ptr<PropertyBase> row;
            if (field.Kind == EKind::Vector || field.Kind == EKind::Axes) row = CreateWidget<VectorRow>(); else row = CreateWidget<PropertyRow>();
            if (!row || !row->MissingWidgets.empty()) continue;
            row->Setup(field);
            entry.row = row.get();
            entry.widget = std::move(row);
        }
        box->AddChild(entry.widget.get())->SetPadding({0, field.Kind == EKind::Heading && !rows.empty() ? 9.f : 2.f, 0, 2});
        rows.push_back(std::move(entry));
    }
}
void FPropertyList::Refresh(float width) {
    for (auto& entry : rows) if (!entry.row) StudioWidget::SetShown(entry.widget.get(), Filter.empty() && (!entry.shown || entry.shown()));
    for (auto& entry : rows) if (entry.row) {
        const auto& field = entry.row->Field();
        StudioWidget::SetShown(entry.row, (!field.Shown || field.Shown()) && (Filter.empty() || Lower(field.Label).find(Filter) != std::string::npos));
        entry.row->SetWidth(width);
        entry.row->OnRefresh();
    }
}
bool FPropertyList::Matches(const std::string& text) const {
    return text.empty() || std::any_of(rows.begin(), rows.end(), [&](const FRow& entry) { return entry.row && Lower(entry.row->Field().Label).find(text) != std::string::npos; });
}
PropertyBase* FPropertyList::Find(const std::string& label) const {
    for (const auto& entry : rows) if (entry.row && entry.row->Field().Label == label) return entry.row;
    return nullptr;
}
