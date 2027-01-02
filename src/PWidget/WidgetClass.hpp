#pragma once
#include "PWidget/Widgets.hpp"
#include <functional>
#include <memory>

/*
 * Description of every widget type: factory, events and editable properties.
 * .hud files and HudEditor use this table, so a new widget needs one entry in WidgetClass.cpp
 * and becomes loadable, savable and editable without changing either of them.
 */
namespace BPP {
enum class EWidgetPropertyKind : uint8_t { Bool, Int, Float, String, Text, Color, Vector2, Margin, Enum, List };

struct FWidgetProperty {
    std::string Name, Category;
    EWidgetPropertyKind Kind = EWidgetPropertyKind::String;
    float Min = 0, Max = 0, Step = 1;           ///< Min == Max means unlimited.
    std::vector<std::string> Options;           ///< Names of enum values starting at zero.
    std::function<BppValue(const Widget&)> Get;
    std::function<void(Widget&, const BppValue&)> Set;
};
struct FWidgetClass {
    uint8_t Marker = 0;                         ///< TypeMarker stored in .hud files. Never reuse a number.
    std::string Name, Category, Description;
    int32_t MaxChildren = 0;                    ///< -1 for unlimited, 0 for widgets without children.
    FVector2D DefaultSize{120.0f, 32.0f};
    std::function<std::unique_ptr<Widget>()> Create;
    std::vector<EHudEventSlot> Events;
    std::vector<FWidgetProperty> Properties;
    /** Values that .hud files keep in fixed fields. Animations and styles use them; the editor has its own rows for them. */
    std::vector<FWidgetProperty> FixedProperties;

    /** The program uses it for its own lists. HudEditor does not offer it, but shows it where it is used already. */
    bool ForTools = false;

    bool IsPanel() const { return MaxChildren != 0; }
    /** @brief Types whose values are stored as named properties instead of fixed fields. */
    bool IsGeneric() const { return Marker >= FirstGenericMarker; }
    /** @brief Children use BoxSlot instead of an anchored canvas slot. */
    bool UsesBoxSlots() const { return IsPanel() && IsGeneric(); }
    PANNELS_API const FWidgetProperty* FindProperty(const std::string& name) const;
    /** @brief Search the fixed properties as well. */
    PANNELS_API const FWidgetProperty* FindAnyProperty(const std::string& name) const;
    static constexpr uint8_t FirstGenericMarker = 18;
};
PANNELS_API const std::vector<FWidgetClass>& WidgetClasses();
PANNELS_API const FWidgetClass* FindWidgetClass(uint8_t marker);
PANNELS_API const FWidgetClass* FindWidgetClass(const std::string& name);
/** @brief Class of an existing widget, or null for types made by the program. */
PANNELS_API const FWidgetClass* ClassOfWidget(const Widget& widget);

/** @brief List properties are stored as one string with an item per line. */
PANNELS_API std::string JoinLines(const std::vector<std::string>& items);
PANNELS_API std::vector<std::string> SplitLines(const std::string& text);
PANNELS_API std::string FormatNumbers(std::initializer_list<float> values);
PANNELS_API std::vector<float> ParseNumbers(const std::string& text);
}
