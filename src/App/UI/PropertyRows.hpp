#pragma once
/*
 * Rows of the Details panel: a name on the left and a control on the right. A page describes its values as a list of
 * FPropertyField, and FPropertyList creates one row for each of them from the pages PropertyRow and VectorRow of hud.hud.
 */
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief One value with the functions that read and change it. */
struct FPropertyField {
    enum class EKind { Heading, Number, Toggle, Text, Choice, Vector, Axes, Button, Info };
    EKind Kind = EKind::Info;
    std::string Label, ToolTip;
    double Min = 0, Max = 1, Step = .01;
    int Digits = 2;
    std::vector<std::string> Options;
    /** Vector and Axes use the parts 0 to 2, everything else only 0. */
    std::function<BppValue(int part)> Get;
    std::function<void(int part, const BppValue& value)> Set;
    /** Without a default there is no arrow that restores it. */
    std::function<bool()> IsDefault;
    std::function<void()> Reset;
    std::function<bool()> Shown;
    /** False for values that the undo history does not contain, such as settings. */
    bool Undo = true;

    static FPropertyField Make(EKind kind, std::string label, std::string tip = {}) { FPropertyField f; f.Kind = kind; f.Label = std::move(label); f.ToolTip = std::move(tip); return f; }
    static FPropertyField Heading(std::string label) { return Make(EKind::Heading, std::move(label)); }
    static FPropertyField Info(std::string label, std::function<std::string()> text, std::string tip = {});
    static FPropertyField Button(std::string label, std::string tip, std::function<std::string()> text, std::function<void()> press);
    /** @brief Row for an option of the settings window. Nothing but a heading when the option does not exist. */
    static FPropertyField Setting(const char* name);
    FPropertyField& Range(double low, double high, double step, int digits) { Min = low; Max = high; Step = step; Digits = digits; return *this; }
    FPropertyField& When(std::function<bool()> shown) { Shown = std::move(shown); return *this; }
    /** @brief Compare with a value of the program and offer to restore it. Set the functions Get and Set first. */
    FPropertyField& Default(glm::vec3 value);
};

/** @brief Name of a group of rows. */
BppClass(Category="Studio")
class PropertyHeading : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Title = nullptr;
};

/** @brief Common part of all rows. */
BppClass(Category="Studio")
class PropertyBase : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Label = nullptr;
    BppProperty(BindWidget)
    BPP::Button* ResetButton = nullptr;
    virtual void Setup(const FPropertyField& source);
    /** @brief Room for the row in pixels. Narrow panels show the name of a vector above its values. */
    virtual void SetWidth(float) {}
    BppFunction()
    void Reset();
    void OnRefresh() override;
    const FPropertyField& Field() const { return field; }
protected:
    FPropertyField field;
    void Apply(int part, const BppValue& value);
};

/** @brief One value. Only the control that fits to it is visible. */
BppClass(Category="Studio")
class PropertyRow : public PropertyBase {
public:
    BppProperty(BindWidget)
    BPP::CheckBox* Toggle = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Number = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* TextField = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* Choice = nullptr;
    BppProperty(BindWidget)
    BPP::Button* PressButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* PressText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* InfoText = nullptr;

    void Setup(const FPropertyField& source) override;
    void SetWidth(float width) override;
    void OnRefresh() override;
    BppFunction()
    void ToggleChanged(bool Checked);
    BppFunction()
    void NumberChanged(float Value);
    BppFunction()
    void TextChanged(std::string Text);
    BppFunction()
    void ChoiceChanged();
    BppFunction()
    void Press();
};

/** @brief Three values for X, Y and Z, as numbers or as check boxes. */
BppClass(Category="Studio")
class VectorRow : public PropertyBase {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* TopLabel = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* X = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Y = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Z = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* XToggle = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* YToggle = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* ZToggle = nullptr;

    void Setup(const FPropertyField& source) override;
    void SetWidth(float width) override;
    void OnRefresh() override;
    BppFunction()
    void NumberChanged(float Value, int32_t Axis);
    BppFunction()
    void ToggleChanged(bool Checked, int32_t Axis);
private:
    bool narrow = false;
};

/** @brief Divide a text into lines, so its height is known before it is painted. */
std::string WrapLines(const std::string& text, const BPP::FSlateFontInfo& font, float width);

/** @brief Rows inside of a container. It owns them and removes them again. */
class FPropertyList {
public:
    ~FPropertyList() { Clear(); }
    void Clear();
    void Build(BPP::VerticalBox* container, const std::vector<FPropertyField>& fields);
    void Refresh(float width);
    size_t Num() const { return rows.size(); }
    /** Only rows with this text in their name are shown. */
    std::string Filter;
    /** @brief True when at least one row has the text in its name. */
    bool Matches(const std::string& text) const;
    /** @brief Row with this name, or null. */
    PropertyBase* Find(const std::string& label) const;
private:
    BPP::VerticalBox* box = nullptr;
    struct FRow { std::unique_ptr<StudioWidget> widget; PropertyBase* row = nullptr; std::function<bool()> shown; };
    std::vector<FRow> rows;
};
