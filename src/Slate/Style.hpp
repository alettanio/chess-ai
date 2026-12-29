#pragma once
/*
 * Named looks for widgets (Unreal FSlateStyleSet). A style is a list of properties from WidgetClass.cpp,
 * so everything that HudEditor can change can also be set by a style file.
 *
 *     { "colors": { "accent": "#2FB8A6" },
 *       "styles": { "Button":         { "BackgroundColor": "#2A313B", "CornerRadius": 5 },
 *                   "Button.Primary": { "inherit": "Button", "BackgroundColor": "$accent" } } }
 */
#include "Core/Json.hpp"
#include "PWidget/WidgetClass.hpp"
#include "Slate/Slate.hpp"
#include <map>
#include <string>

namespace BPP::Slate {
/** @brief Color from #RGB, #RRGGBB or #RRGGBBAA as shown on the screen. */
SLATE_API bool ParseHexColor(const std::string& text, FLinearColor& out);
SLATE_API std::string FormatHexColor(const FLinearColor& color);

class SLATE_API FSlateStyleSet {
public:
    using FProperties = std::map<std::string, BppValue>;
    static FSlateStyleSet& Get();
    /** @brief Replace the content. The old styles stay when the file has an error. */
    bool Load(const std::string& path, std::string* error = nullptr);
    bool FromJson(const FJson& json, std::string* error = nullptr);
    void SetColor(const std::string& name, FLinearColor color) { colors[name] = color; ++Revision; }
    FLinearColor Color(const std::string& name, FLinearColor fallback = {}) const;
    void Set(const std::string& style, const std::string& property, BppValue value);
    bool Has(const std::string& style) const { return styles.count(style) != 0; }
    /** @brief All properties of a style including inherited ones. */
    FProperties Resolve(const std::string& style) const;
    /** @brief Set the properties of a widget. Returns the number of properties the widget has. */
    int Apply(Widget& widget, const std::string& style) const;
    /** @brief Give every widget the style named like its class. */
    int ApplyDefaults(UserWidget& widget) const;
    uint64_t Revision = 0;
private:
    struct Style { std::string inherit; FProperties properties; };
    std::map<std::string, FLinearColor> colors;
    std::map<std::string, Style> styles;
};
}
