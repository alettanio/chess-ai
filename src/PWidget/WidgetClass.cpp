#include "PWidget/WidgetClass.hpp"
#include <typeindex>
#include <unordered_map>
#include <cstdio>

namespace BPP {
std::string JoinLines(const std::vector<std::string>& items) {
    std::string text;
    for (size_t i = 0; i < items.size(); ++i) text += (i ? "\n" : "") + items[i];
    return text;
}
std::vector<std::string> SplitLines(const std::string& text) {
    std::vector<std::string> items;
    size_t start = 0;
    while (start < text.size()) {
        const size_t end = std::min(text.find('\n', start), text.size());
        auto line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        items.push_back(std::move(line));
        start = end + 1;
    }
    return items;
}
std::string FormatNumbers(std::initializer_list<float> values) {
    std::string text;
    for (const float value : values) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%s%.6g", text.empty() ? "" : " ", value);
        text += buffer;
    }
    return text;
}
std::vector<float> ParseNumbers(const std::string& text) {
    std::vector<float> values;
    const char* at = text.c_str();
    for (;;) {
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) break;
        values.push_back(std::isfinite(value) ? value : 0.0f);
        at = end;
        while (*at == ' ' || *at == ',' || *at == ';') ++at;
    }
    return values;
}
const FWidgetProperty* FWidgetClass::FindProperty(const std::string& name) const {
    for (const auto& property : Properties) if (property.Name == name) return &property;
    return nullptr;
}
const FWidgetProperty* FWidgetClass::FindAnyProperty(const std::string& name) const {
    if (const auto* found = FindProperty(name)) return found;
    for (const auto& property : FixedProperties) if (property.Name == name) return &property;
    return nullptr;
}
const FWidgetClass* ClassOfWidget(const Widget& widget) {
    static const auto classes = [] {
        std::unordered_map<std::type_index, const FWidgetClass*> map;
        for (const auto& c : WidgetClasses()) if (const auto example = c.Create()) { const Widget& w = *example; map.emplace(typeid(w), &c); }
        return map;
    }();
    const auto it = classes.find(typeid(widget));
    return it == classes.end() ? nullptr : it->second;
}

namespace {
using Kind = EWidgetPropertyKind;
template<class W> const W& As(const Widget& w) { return static_cast<const W&>(w); }
template<class W> W& As(Widget& w) { return static_cast<W&>(w); }

template<class W, class T> void Access(FWidgetProperty& p, T W::*member) {
    p.Get = [member](const Widget& w) { return TBppType<T>::Make(As<W>(w).*member); };
    p.Set = [member](Widget& w, const BppValue& v) { As<W>(w).*member = TBppType<T>::Get(v); };
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, bool W::*member) {
    FWidgetProperty p{name, category, Kind::Bool, 0, 1, 1, {}, {}, {}};
    Access(p, member);
    return p;
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, float W::*member, float low = 0, float high = 0, float step = 1) {
    FWidgetProperty p{name, category, Kind::Float, low, high, step, {}, {}, {}};
    p.Get = [member](const Widget& w) { return BppValue(As<W>(w).*member); };
    p.Set = [member, low, high](Widget& w, const BppValue& v) {
        const float value = float(v.AsFloat());
        if (std::isfinite(value)) As<W>(w).*member = low < high ? std::clamp(value, low, high) : value;
    };
    return p;
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, int32_t W::*member, float low = 0, float high = 0) {
    FWidgetProperty p{name, category, Kind::Int, low, high, 1, {}, {}, {}};
    p.Get = [member](const Widget& w) { return BppValue(As<W>(w).*member); };
    p.Set = [member, low, high](Widget& w, const BppValue& v) {
        const auto value = std::clamp<int64_t>(v.AsInt(), INT32_MIN, INT32_MAX);
        As<W>(w).*member = int32_t(low < high ? std::clamp(value, int64_t(low), int64_t(high)) : value);
    };
    return p;
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, std::string W::*member, bool lines = false) {
    FWidgetProperty p{name, category, lines ? Kind::Text : Kind::String, 0, 0, 1, {}, {}, {}};
    Access(p, member);
    return p;
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, FLinearColor W::*member) {
    FWidgetProperty p{name, category, Kind::Color, 0, 1, 0.01f, {}, {}, {}};
    p.Get = [member](const Widget& w) { return BppValue(FormatColor(As<W>(w).*member)); };
    p.Set = [member](Widget& w, const BppValue& v) { ParseColor(v.AsString(), As<W>(w).*member); };
    return p;
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, FVector2D W::*member) {
    FWidgetProperty p{name, category, Kind::Vector2, 0, 0, 1, {}, {}, {}};
    p.Get = [member](const Widget& w) { const auto& v = As<W>(w).*member; return BppValue(FormatNumbers({v.X, v.Y})); };
    p.Set = [member](Widget& w, const BppValue& v) { const auto n = ParseNumbers(v.AsString()); if (n.size() == 2) As<W>(w).*member = {n[0], n[1]}; };
    return p;
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, FMargin W::*member) {
    FWidgetProperty p{name, category, Kind::Margin, 0, 0, 1, {}, {}, {}};
    p.Get = [member](const Widget& w) { const auto& v = As<W>(w).*member; return BppValue(FormatNumbers({v.Left, v.Top, v.Right, v.Bottom})); };
    p.Set = [member](Widget& w, const BppValue& v) {
        const auto n = ParseNumbers(v.AsString());
        if (n.size() == 1) As<W>(w).*member = FMargin(n[0]);
        if (n.size() == 4) As<W>(w).*member = FMargin(n[0], n[1], n[2], n[3]);
    };
    return p;
}
template<class W> FWidgetProperty Prop(const char* name, const char* category, std::vector<std::string> W::*member) {
    FWidgetProperty p{name, category, Kind::List, 0, 0, 1, {}, {}, {}};
    p.Get = [member](const Widget& w) { return BppValue(JoinLines(As<W>(w).*member)); };
    p.Set = [member](Widget& w, const BppValue& v) { As<W>(w).*member = SplitLines(v.AsString()); };
    return p;
}
template<class W, class E> FWidgetProperty EnumProp(const char* name, const char* category, E W::*member, std::vector<std::string> options) {
    const int64_t last = int64_t(options.size()) - 1;
    FWidgetProperty p{name, category, Kind::Enum, 0, float(last), 1, std::move(options), {}, {}};
    p.Get = [member](const Widget& w) { return BppValue(int64_t(As<W>(w).*member)); };
    p.Set = [member, last](Widget& w, const BppValue& v) { As<W>(w).*member = static_cast<E>(std::clamp<int64_t>(v.AsInt(), 0, last)); };
    return p;
}
/** Font size inside a FSlateFontInfo member. */
template<class W> FWidgetProperty FontProp(FSlateFontInfo W::*member) {
    FWidgetProperty p{"FontSize", "Text", Kind::Float, 6, 200, 1, {}, {}, {}};
    p.Get = [member](const Widget& w) { return BppValue((As<W>(w).*member).Size); };
    p.Set = [member](Widget& w, const BppValue& v) { (As<W>(w).*member).Size = std::clamp(float(v.AsFloat()), 6.0f, 200.0f); };
    return p;
}

/** Weight of the letters inside a FSlateFontInfo member. */
template<class W> FWidgetProperty TypefaceProp(FSlateFontInfo W::*member) {
    FWidgetProperty p{"Bold", "Text", Kind::Bool, 0, 1, 1, {}, {}, {}};
    p.Get = [member](const Widget& w) { return BppValue((As<W>(w).*member).IsBold()); };
    p.Set = [member](Widget& w, const BppValue& v) { (As<W>(w).*member).TypefaceFontName = v.AsBool() ? "Bold" : "Regular"; };
    return p;
}

template<class W> FWidgetClass Make(uint8_t marker, const char* name, const char* category, const char* description, int32_t children, FVector2D size,
                                    std::vector<EHudEventSlot> events = {}, std::vector<FWidgetProperty> properties = {}) {
    FWidgetClass c;
    c.Marker = marker; c.Name = name; c.Category = category; c.Description = description;
    c.MaxChildren = children; c.DefaultSize = size;
    c.Create = [] { return std::unique_ptr<Widget>(new W()); };
    c.Events = std::move(events);
    c.Properties = std::move(properties);
    return c;
}

std::vector<FWidgetClass> Build() {
    using S = EHudEventSlot;
    const std::vector<std::string> orientation{"Horizontal", "Vertical"};
    std::vector<FWidgetClass> all;
    auto add = [&](FWidgetClass c) { all.push_back(std::move(c)); };

    // Types 1..17 keep their fixed .hud fields. Only extra properties are listed here.
    add(Make<CanvasPanel>(1, "CanvasPanel", "Panel", "Places children with anchors and offsets", -1, {320, 200}));
    add(Make<HorizontalBox>(2, "HorizontalBox", "Panel", "Row of widgets", -1, {320, 48}, {}, {Prop("BackgroundColor", "Appearance", &HorizontalBox::BackgroundColor)}));
    add(Make<GridPanel>(3, "GridPanel", "Panel", "Rows and columns with spans", -1, {320, 200}, {}, {Prop("BackgroundColor", "Appearance", &GridPanel::BackgroundColor)}));
    add(Make<ScrollBox>(4, "ScrollBox", "Panel", "Scrolls content that does not fit", -1, {260, 200}, {S::OnScrolled},
        {Prop("WheelScrollMultiplier", "Scrolling", &ScrollBox::WheelScrollMultiplier, 0.1f, 10, 0.1f),
         Prop("BackgroundColor", "Appearance", &ScrollBox::BackgroundColor)}));
    add(Make<Button>(5, "Button", "Common", "Clickable button", 1, {140, 36}, {S::OnClicked, S::OnPressed, S::OnReleased, S::OnHovered, S::OnUnhovered},
        {Prop("CornerRadius", "Appearance", &Button::CornerRadius, 0, 64), Prop("Flat", "Appearance", &Button::bFlat), Prop("IsFocusable", "Behavior", &Button::bIsFocusable),
         Prop("ContentPadding", "Content", &Button::ContentPadding),
         EnumProp("ContentHorizontal", "Content", &Button::ContentHorizontal, {"Fill", "Left", "Center", "Right"}),
         EnumProp("ContentVertical", "Content", &Button::ContentVertical, {"Fill", "Top", "Center", "Bottom"}),
         Prop("Icon", "Content", &Button::Icon), Prop("IconSize", "Content", &Button::IconSize, 4, 256)}));
    add(Make<TextBlock>(6, "TextBlock", "Common", "Static text", 0, {160, 24}, {},
        {TypefaceProp(&TextBlock::Font), Prop("AutoWrapText", "Text", &TextBlock::bAutoWrapText), Prop("Ellipsis", "Text", &TextBlock::bEllipsis), EnumProp("Justification", "Text", &TextBlock::Justification, {"Left", "Center", "Right"}),
         Prop("LineHeight", "Text", &TextBlock::LineHeightPercentage, 0.5f, 3, 0.05f), Prop("ShadowOffset", "Shadow", &TextBlock::ShadowOffset),
         Prop("ShadowColor", "Shadow", &TextBlock::ShadowColorAndOpacity)}));
    add(Make<Image>(7, "Image", "Common", "Color or texture", 0, {128, 128}, {},
        {Prop("Icon", "Appearance", &Image::Icon), Prop("CornerRadius", "Appearance", &Image::CornerRadius, 0, 256)}));
    add(Make<CheckBox>(8, "CheckBox", "Input", "Two or three states", 1, {120, 24}, {S::OnCheckStateChanged}));
    add(Make<ComboBoxString>(9, "ComboBoxString", "Input", "Drop-down list", 0, {180, 28}, {S::OnSelectionChanged, S::OnOpening},
        {Prop("Placeholder", "Text", &ComboBoxString::Placeholder), Prop("FontSize", "Text", &ComboBoxString::FontSize, 6, 100),
         Prop("ForegroundColor", "Appearance", &ComboBoxString::ForegroundColor), Prop("MaxListHeight", "Behavior", &ComboBoxString::MaxListHeight, 20, 2000),
         Prop("OptionIcons", "Items", &ComboBoxString::OptionIcons)}));
    add(Make<EditableTextBox>(10, "EditableTextBox", "Input", "Single line of text", 0, {200, 28}, {S::OnTextChanged, S::OnTextCommitted},
        {Prop("MaxLength", "Text", &EditableTextBox::MaxLength, 0, 65535), Prop("SelectAllOnFocus", "Behavior", &EditableTextBox::bSelectAllOnFocus),
         Prop("ClearOnEscape", "Behavior", &EditableTextBox::bClearOnEscape), Prop("BackgroundColor", "Appearance", &EditableTextBox::BackgroundColor),
         Prop("Icon", "Appearance", &EditableTextBox::Icon)}));
    add(Make<Slider>(11, "Slider", "Input", "Drag to choose a value", 0, {180, 20}, {S::OnValueChanged},
        {Prop("MouseUsesStep", "Behavior", &Slider::bMouseUsesStep), Prop("Locked", "Behavior", &Slider::bLocked),
         Prop("BarColor", "Appearance", &Slider::SliderBarColor), Prop("HandleColor", "Appearance", &Slider::SliderHandleColor)}));
    add(Make<ProgressBar>(12, "ProgressBar", "Common", "Progress from 0 to 1", 0, {200, 20}));
    add(Make<WidgetSwitcher>(13, "WidgetSwitcher", "Panel", "Shows one child at a time", -1, {320, 200}));
    add(Make<InvalidationBox>(14, "InvalidationBox", "Optimization", "Caches layout of its children", -1, {320, 200}));
    add(Make<RetainerBox>(15, "RetainerBox", "Optimization", "Draws children to a texture", -1, {320, 200}));
    add(Make<UserWidget>(16, "UserWidget", "Panel", "Window or reusable group", -1, {400, 300}));
    add(Make<Border>(17, "Border", "Common", "Background around one child", 1, {200, 100}, {},
        {Prop("CornerRadius", "Appearance", &Border::CornerRadius, 0, 256), Prop("OutlineThickness", "Appearance", &Border::OutlineThickness, 0, 32),
         Prop("OutlineColor", "Appearance", &Border::OutlineColor)}));

    add(Make<VerticalBox>(18, "VerticalBox", "Panel", "Column of widgets", -1, {200, 200}));
    add(Make<Overlay>(19, "Overlay", "Panel", "Stacks children on top of each other", -1, {200, 120}));
    add(Make<SizeBox>(20, "SizeBox", "Panel", "Forces or limits the size of its child", 1, {160, 80}, {},
        {Prop("WidthOverride", "Size", &SizeBox::WidthOverride, 0, 8192), Prop("HeightOverride", "Size", &SizeBox::HeightOverride, 0, 8192),
         Prop("MinDesiredWidth", "Size", &SizeBox::MinDesiredWidth, 0, 8192), Prop("MinDesiredHeight", "Size", &SizeBox::MinDesiredHeight, 0, 8192),
         Prop("MaxDesiredWidth", "Size", &SizeBox::MaxDesiredWidth, 0, 8192), Prop("MaxDesiredHeight", "Size", &SizeBox::MaxDesiredHeight, 0, 8192),
         Prop("AspectRatio", "Size", &SizeBox::AspectRatio, 0, 20, 0.1f)}));
    add(Make<ScaleBox>(21, "ScaleBox", "Panel", "Scales its child to the available space", 1, {200, 120}, {},
        {EnumProp("Stretch", "Scale", &ScaleBox::Stretch, {"None", "Fill", "ScaleToFit", "ScaleToFitX", "ScaleToFitY", "ScaleToFill", "UserSpecified"}),
         Prop("UserScale", "Scale", &ScaleBox::UserScale, 0.05f, 20, 0.05f)}));
    add(Make<WrapBox>(22, "WrapBox", "Panel", "Row that continues on the next line", -1, {260, 120}, {},
        {Prop("InnerSlotPadding", "Layout", &WrapBox::InnerSlotPadding), Prop("WrapSize", "Layout", &WrapBox::WrapSize, 1, 8192)}));
    add(Make<UniformGridPanel>(23, "UniformGridPanel", "Panel", "Grid with equal cells", -1, {240, 160}, {},
        {Prop("SlotPadding", "Layout", &UniformGridPanel::SlotPadding), Prop("MinSlotWidth", "Layout", &UniformGridPanel::MinDesiredSlotWidth, 0, 4096),
         Prop("MinSlotHeight", "Layout", &UniformGridPanel::MinDesiredSlotHeight, 0, 4096)}));
    add(Make<Spacer>(24, "Spacer", "Primitive", "Empty space", 0, {16, 16}, {}, {Prop("Size", "Layout", &Spacer::Size)}));
    add(Make<Separator>(25, "Separator", "Primitive", "Thin line between groups", 0, {200, 4}, {},
        {EnumProp("Orientation", "Appearance", &Separator::Orientation, orientation), Prop("Thickness", "Appearance", &Separator::Thickness, 1, 64), Prop("Color", "Appearance", &Separator::Color)}));
    add(Make<ExpandableArea>(26, "ExpandableArea", "Panel", "Section that opens and closes", 1, {260, 140}, {S::OnExpansionChanged},
        {Prop("Title", "Text", &ExpandableArea::Title), Prop("FontSize", "Text", &ExpandableArea::FontSize, 6, 100), Prop("IsExpanded", "Behavior", &ExpandableArea::bIsExpanded),
         Prop("HeaderHeight", "Layout", &ExpandableArea::HeaderHeight, 12, 200), Prop("HeaderColor", "Appearance", &ExpandableArea::HeaderColor),
         Prop("BodyColor", "Appearance", &ExpandableArea::BodyColor), Prop("TitleColor", "Appearance", &ExpandableArea::TitleColor)}));
    add(Make<SpinBox>(27, "SpinBox", "Input", "Number with drag and typing", 0, {120, 28}, {S::OnValueChanged, S::OnTextCommitted},
        {Prop("Value", "Value", &SpinBox::Value), Prop("MinValue", "Value", &SpinBox::MinValue), Prop("MaxValue", "Value", &SpinBox::MaxValue),
         Prop("Delta", "Value", &SpinBox::Delta, 0, 1e6f, 0.1f), Prop("FractionalDigits", "Value", &SpinBox::MaxFractionalDigits, 0, 6), Prop("ShowFill", "Appearance", &SpinBox::bShowFill),
         Prop("FontSize", "Text", &SpinBox::FontSize, 6, 100), Prop("ForegroundColor", "Appearance", &SpinBox::ForegroundColor),
         Prop("BackgroundColor", "Appearance", &SpinBox::BackgroundColor), Prop("FillColor", "Appearance", &SpinBox::FillColor)}));
    add(Make<MultiLineEditableTextBox>(28, "MultiLineEditableTextBox", "Input", "Several lines of text", 0, {260, 120}, {S::OnTextChanged, S::OnTextCommitted},
        {Prop("Text", "Text", &MultiLineEditableTextBox::Text, true), Prop("HintText", "Text", &MultiLineEditableTextBox::HintText), FontProp(&MultiLineEditableTextBox::Font),
         Prop("MaxLength", "Text", &MultiLineEditableTextBox::MaxLength, 0, 1e6f), Prop("AutoWrapText", "Text", &MultiLineEditableTextBox::bAutoWrapText),
         Prop("IsReadOnly", "Behavior", &MultiLineEditableTextBox::bIsReadOnly), Prop("Padding", "Layout", &MultiLineEditableTextBox::Padding),
         Prop("ForegroundColor", "Appearance", &MultiLineEditableTextBox::ForegroundColor), Prop("BackgroundColor", "Appearance", &MultiLineEditableTextBox::BackgroundColor)}));
    add(Make<RichTextBlock>(29, "RichTextBlock", "Common", "Text with <b>, <u>, <color=#RRGGBB> and <size=20>", 0, {240, 60}, {},
        {Prop("Text", "Text", &RichTextBlock::Text, true), FontProp(&RichTextBlock::Font), Prop("AutoWrapText", "Text", &RichTextBlock::bAutoWrapText),
         Prop("LineHeight", "Text", &RichTextBlock::LineHeightPercentage, 0.5f, 3, 0.05f), Prop("Color", "Appearance", &RichTextBlock::DefaultColor)}));
    auto items = [](auto member) {
        std::vector<FWidgetProperty> p{Prop("Items", "Items", member)};
        for (auto& extra : std::vector<FWidgetProperty>{Prop("ItemHeight", "Layout", &ItemsView::ItemHeight, 8, 200), Prop("FontSize", "Text", &ItemsView::FontSize, 6, 100),
                 Prop("MultiSelect", "Behavior", &ItemsView::bMultiSelect), Prop("AllowReorder", "Behavior", &ItemsView::bAllowReorder), Prop("AlternateRows", "Appearance", &ItemsView::bAlternateRows),
                 Prop("ForegroundColor", "Appearance", &ItemsView::ForegroundColor), Prop("BackgroundColor", "Appearance", &ItemsView::BackgroundColor),
                 Prop("SelectedColor", "Appearance", &ItemsView::SelectedColor), Prop("ItemIcons", "Items", &ItemsView::ItemIcons),
                 Prop("IconSize", "Layout", &ItemsView::IconSize, 4, 128), Prop("IconColor", "Appearance", &ItemsView::IconColor)}) p.push_back(std::move(extra));
        return p;
    };
    add(Make<ListView>(30, "ListView", "Items", "Scrolling list with selection", 0, {220, 160}, {S::OnSelectionChanged, S::OnItemActivated}, items(&ListView::Items)));
    add(Make<TreeView>(31, "TreeView", "Items", "Hierarchy written as Parent/Child", 0, {220, 200}, {S::OnSelectionChanged, S::OnItemActivated}, items(&TreeView::Items)));
    add(Make<Throbber>(32, "Throbber", "Primitive", "Animated activity dots", 0, {60, 20}, {},
        {Prop("NumberOfPieces", "Appearance", &Throbber::NumberOfPieces, 1, 25), Prop("Period", "Appearance", &Throbber::Period, 0.1f, 10, 0.1f), Prop("Color", "Appearance", &Throbber::Color)}));
    add(Make<CircularThrobber>(33, "CircularThrobber", "Primitive", "Animated activity circle", 0, {36, 36}, {},
        {Prop("NumberOfPieces", "Appearance", &CircularThrobber::NumberOfPieces, 1, 32), Prop("Period", "Appearance", &CircularThrobber::Period, 0.1f, 10, 0.1f),
         Prop("Radius", "Appearance", &CircularThrobber::Radius, 4, 512), Prop("Color", "Appearance", &CircularThrobber::Color)}));
    add(Make<Hyperlink>(34, "Hyperlink", "Common", "Underlined clickable text", 0, {120, 22}, {S::OnClicked},
        {Prop("Text", "Text", &Hyperlink::Text), Prop("Url", "Behavior", &Hyperlink::Url), FontProp(&Hyperlink::Font), Prop("Color", "Appearance", &Hyperlink::Color)}));
    add(Make<MenuAnchor>(35, "MenuAnchor", "Input", "Button with a command menu", 0, {120, 28}, {S::OnMenuOpenChanged, S::OnSelectionChanged},
        {Prop("Text", "Text", &MenuAnchor::Text), Prop("Items", "Items", &MenuAnchor::Items), Prop("FontSize", "Text", &MenuAnchor::FontSize, 6, 100),
         Prop("ForegroundColor", "Appearance", &MenuAnchor::ForegroundColor), Prop("BackgroundColor", "Appearance", &MenuAnchor::BackgroundColor),
         Prop("ItemIcons", "Items", &MenuAnchor::ItemIcons)}));
    add(Make<Splitter>(36, "Splitter", "Panel", "Panes with movable dividers", -1, {320, 160}, {S::OnValueChanged},
        {EnumProp("Orientation", "Layout", &Splitter::Orientation, orientation), Prop("HandleSize", "Layout", &Splitter::HandleSize, 1, 40),
         Prop("MinimumPaneSize", "Layout", &Splitter::MinimumPaneSize, 0, 1000), Prop("HandleColor", "Appearance", &Splitter::HandleColor)}));
    add(Make<ColorPicker>(37, "ColorPicker", "Input", "Hue, saturation and alpha", 0, {220, 190}, {S::OnValueChanged},
        [] {
            // Hue and saturation follow a color assigned from a file.
            auto color = Prop("Color", "Value", &ColorPicker::Color);
            color.Set = [](Widget& w, const BppValue& v) {
                auto& picker = As<ColorPicker>(w);
                if (ParseColor(v.AsString(), picker.Color)) RgbToHsv(picker.Color, picker.Hue, picker.Saturation, picker.Brightness);
            };
            return std::vector<FWidgetProperty>{color, Prop("ShowAlpha", "Behavior", &ColorPicker::bShowAlpha)};
        }()));
    add(Make<TabControl>(38, "TabControl", "Panel", "Pages selected with tabs", -1, {320, 200}, {S::OnSelectionChanged},
        {Prop("Tabs", "Items", &TabControl::Tabs), Prop("ActiveTab", "Behavior", &TabControl::ActiveTabIndex, 0, 255), Prop("TabHeight", "Layout", &TabControl::TabHeight, 12, 200),
         Prop("FontSize", "Text", &TabControl::FontSize, 6, 100), Prop("AccentColor", "Appearance", &TabControl::AccentColor), Prop("TextColor", "Appearance", &TabControl::TextColor),
         Prop("StripColor", "Appearance", &TabControl::StripColor), Prop("TabIcons", "Items", &TabControl::TabIcons)}));
    add(Make<SegmentedControl>(39, "SegmentedControl", "Input", "One choice in a row", 0, {240, 28}, {S::OnSelectionChanged},
        {Prop("Options", "Items", &SegmentedControl::Options), Prop("SelectedIndex", "Value", &SegmentedControl::SelectedIndex, -1, 255), Prop("FontSize", "Text", &SegmentedControl::FontSize, 6, 100),
         Prop("ForegroundColor", "Appearance", &SegmentedControl::ForegroundColor), Prop("BackgroundColor", "Appearance", &SegmentedControl::BackgroundColor),
         Prop("SelectedColor", "Appearance", &SegmentedControl::SelectedColor), Prop("OptionIcons", "Items", &SegmentedControl::OptionIcons)}));
    add(Make<RadialSlider>(40, "RadialSlider", "Input", "Slider bent into an arc", 0, {96, 96}, {S::OnValueChanged},
        {Prop("Value", "Value", &RadialSlider::Value), Prop("MinValue", "Value", &RadialSlider::MinValue), Prop("MaxValue", "Value", &RadialSlider::MaxValue),
         Prop("StepSize", "Value", &RadialSlider::StepSize, 0, 1e6f, 0.01f), Prop("StartAngle", "Appearance", &RadialSlider::StartAngle, -360, 360), Prop("SweepAngle", "Appearance", &RadialSlider::SweepAngle, 1, 360),
         Prop("Thickness", "Appearance", &RadialSlider::Thickness, 1, 100), Prop("ShowValue", "Appearance", &RadialSlider::bShowValue), Prop("Locked", "Behavior", &RadialSlider::bLocked),
         Prop("BarColor", "Appearance", &RadialSlider::BarColor), Prop("ProgressColor", "Appearance", &RadialSlider::ProgressColor), Prop("TextColor", "Appearance", &RadialSlider::TextColor)}));
    add(Make<InputKeySelector>(41, "InputKeySelector", "Input", "Click and press a key to choose a shortcut", 0, {160, 28}, {S::OnValueChanged},
        {Prop("SelectedKey", "Value", &InputKeySelector::SelectedKey), Prop("KeySelectionText", "Text", &InputKeySelector::KeySelectionText),
         Prop("NoKeyText", "Text", &InputKeySelector::NoKeySpecifiedText), Prop("AllowModifierKeys", "Behavior", &InputKeySelector::bAllowModifierKeys), Prop("GameKeys", "Behavior", &InputKeySelector::bGameKeys),
         Prop("FontSize", "Text", &InputKeySelector::FontSize, 6, 100), Prop("ForegroundColor", "Appearance", &InputKeySelector::ForegroundColor),
         Prop("BackgroundColor", "Appearance", &InputKeySelector::BackgroundColor)}));
    for (auto& c : all) c.ForTools = c.Category == "Items";
    auto fixed = [&](const char* name, std::vector<FWidgetProperty> properties) {
        for (auto& c : all) if (c.Name == name) c.FixedProperties = std::move(properties);
    };
    fixed("Button", {Prop("BackgroundColor", "Appearance", &Button::BackgroundColor), Prop("ColorAndOpacity", "Appearance", &Button::ColorAndOpacity)});
    fixed("TextBlock", {Prop("Text", "Text", &TextBlock::Text), Prop("ColorAndOpacity", "Appearance", &TextBlock::ColorAndOpacity), FontProp(&TextBlock::Font)});
    fixed("Image", {Prop("ColorAndOpacity", "Appearance", &Image::ColorAndOpacity)});
    fixed("EditableTextBox", {Prop("Text", "Text", &EditableTextBox::Text), Prop("HintText", "Text", &EditableTextBox::HintText),
        Prop("ForegroundColor", "Appearance", &EditableTextBox::ForegroundColor), Prop("Padding", "Layout", &EditableTextBox::Padding)});
    fixed("Slider", {Prop("Value", "Value", &Slider::Value)});
    fixed("ProgressBar", {Prop("Percent", "Value", &ProgressBar::Percent, 0, 1, 0.01f), Prop("FillColorAndOpacity", "Appearance", &ProgressBar::FillColorAndOpacity)});
    fixed("Border", {Prop("BrushColor", "Appearance", &Border::BrushColor), Prop("Padding", "Layout", &Border::Padding)});
    return all;
}
}

const std::vector<FWidgetClass>& WidgetClasses() {
    static const auto classes = Build();
    return classes;
}
const FWidgetClass* FindWidgetClass(uint8_t marker) {
    const auto& all = WidgetClasses();
    // Markers are consecutive and start at one.
    return marker >= 1 && marker <= all.size() ? &all[marker - 1u] : nullptr;
}
const FWidgetClass* FindWidgetClass(const std::string& name) {
    for (const auto& item : WidgetClasses()) if (item.Name == name) return &item;
    return nullptr;
}
} // namespace BPP
