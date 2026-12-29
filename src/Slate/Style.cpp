#include "Slate/Style.hpp"
#include <algorithm>
#include <cmath>

namespace BPP::Slate {
namespace {
float ToLinear(float c) { return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f); }
float ToSrgb(float c) { return c <= .0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - .055f; }
}
bool ParseHexColor(const std::string& text, FLinearColor& out) {
    if (text.empty() || text[0] != '#' || text.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return false;
    std::string digits = text.substr(1);
    if (digits.size() == 3) digits = {digits[0], digits[0], digits[1], digits[1], digits[2], digits[2]};
    if (digits.size() == 6) digits += "FF";
    if (digits.size() != 8) return false;
    const auto channel = [&](size_t i) { return float(std::stoi(digits.substr(i * 2, 2), nullptr, 16)) / 255; };
    out = {ToLinear(channel(0)), ToLinear(channel(1)), ToLinear(channel(2)), channel(3)};
    return true;
}
std::string FormatHexColor(const FLinearColor& c) {
    const auto byte = [](float v) { return int(std::lround(std::clamp(v, 0.f, 1.f) * 255)); };
    char text[16];
    std::snprintf(text, sizeof text, c.A < .998f ? "#%02X%02X%02X%02X" : "#%02X%02X%02X", byte(ToSrgb(std::max(0.f, c.R))), byte(ToSrgb(std::max(0.f, c.G))), byte(ToSrgb(std::max(0.f, c.B))), byte(c.A));
    return text;
}
FSlateStyleSet& FSlateStyleSet::Get() { static FSlateStyleSet styles; return styles; }
bool FSlateStyleSet::Load(const std::string& path, std::string* error) {
    FJson json;
    return FJson::Load(path, json, error) && FromJson(json, error);
}
bool FSlateStyleSet::FromJson(const FJson& json, std::string* error) {
    const auto fail = [&](const std::string& text) { if (error) *error = text; return false; };
    FSlateStyleSet next;
    for (const auto& [name, value] : json["colors"].Items()) {
        FLinearColor color;
        if (!ParseHexColor(value.AsString(), color)) return fail("Color " + name + " is not written as #RRGGBB");
        next.colors[name] = color;
    }
    for (const auto& [name, body] : json["styles"].Items()) {
        auto& style = next.styles[name];
        for (const auto& [property, value] : body.Items()) {
            if (property == "inherit") { style.inherit = value.AsString(); continue; }
            switch (value.Kind()) {
                case FJson::EKind::Bool: style.properties[property] = BppValue(value.AsBool()); break;
                case FJson::EKind::Number: style.properties[property] = BppValue(value.AsNumber()); break;
                case FJson::EKind::String: style.properties[property] = BppValue(value.AsString()); break;
                default: return fail("Property " + property + " of style " + name + " must be a number, a text or true/false");
            }
        }
    }
    for (const auto& [name, style] : next.styles) {
        // A loop in the chain of parents never ends, so it is longer than the number of styles.
        size_t steps = 0;
        for (auto parent = style.inherit; !parent.empty();) {
            const auto it = next.styles.find(parent);
            if (it == next.styles.end()) return fail("Style " + name + " inherits from the unknown style " + parent);
            if (++steps > next.styles.size()) return fail("Style " + name + " inherits from itself");
            parent = it->second.inherit;
        }
        for (const auto& [property, value] : style.properties)
            if (const auto text = value.Type() == EBppType::String ? value.AsString() : ""; !text.empty() && text[0] == '$' && !next.colors.count(text.substr(1)))
                return fail("Style " + name + " uses the unknown color " + text);
    }
    colors = std::move(next.colors);
    styles = std::move(next.styles);
    ++Revision;
    return true;
}
FLinearColor FSlateStyleSet::Color(const std::string& name, FLinearColor fallback) const {
    const auto it = colors.find(name);
    return it == colors.end() ? fallback : it->second;
}
void FSlateStyleSet::Set(const std::string& style, const std::string& property, BppValue value) {
    styles[style].properties[property] = std::move(value);
    ++Revision;
}
FSlateStyleSet::FProperties FSlateStyleSet::Resolve(const std::string& name) const {
    const auto it = styles.find(name);
    if (it == styles.end()) return {};
    auto result = it->second.inherit.empty() ? FProperties{} : Resolve(it->second.inherit);
    for (const auto& [property, value] : it->second.properties) result[property] = value;
    return result;
}
int FSlateStyleSet::Apply(Widget& widget, const std::string& style) const {
    const auto* type = ClassOfWidget(widget);
    int applied = 0;
    for (auto [name, value] : Resolve(style)) {
        if (name == "RenderOpacity") { widget.RenderOpacity = float(value.AsFloat()); ++applied; continue; }
        const auto* property = type ? type->FindAnyProperty(name) : nullptr;
        if (!property || !property->Set) continue;
        if (property->Kind == EWidgetPropertyKind::Color) {
            const auto text = value.AsString();
            FLinearColor color;
            if (!text.empty() && text[0] == '$') color = Color(text.substr(1));
            else if (!ParseHexColor(text, color)) continue;
            value = BppValue(FormatNumbers({color.R, color.G, color.B, color.A}));
        }
        property->Set(widget, value);
        ++applied;
    }
    return applied;
}
int FSlateStyleSet::ApplyDefaults(UserWidget& widget) const {
    int applied = 0;
    for (auto& child : widget.Content.allWidgets) if (const auto* type = ClassOfWidget(*child); type && Has(type->Name)) applied += Apply(*child, type->Name);
    return applied;
}
}
