// Rows for properties that have parts: vectors, colors, assets, objects of the level, lists, maps and structs.
#include "App/UI/CompoundFields.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "Engine/Assets/Assets.hpp"
#include <algorithm>
#include <cctype>
using Field = FPropertyField;
using Kind = FPropertyField::EKind;

std::string ReadableName(const std::string& name) {
    std::string text;
    for (size_t i = name.size() > 1 && name[0] == 'b' && std::isupper(static_cast<unsigned char>(name[1])) ? 1 : 0; i < name.size(); ++i) {
        const auto upper = [&](size_t k) { return k < name.size() && std::isupper(static_cast<unsigned char>(name[k])); };
        if (name[i] == '_') { if (!text.empty()) text += ' '; continue; }
        if (!text.empty() && text.back() != ' ' && upper(i) && (!upper(i - 1) || (i + 1 < name.size() && !upper(i + 1)))) text += ' ';
        text += text.empty() ? char(std::toupper(static_cast<unsigned char>(name[i]))) : name[i];
    }
    return text;
}
FJson CompoundToJson(const BppTypeNode& node, const std::string& text) {
    if (node.Kind == EBppKind::String || node.Kind == EBppKind::Asset || node.Kind == EBppKind::Actor) return FJson(text);
    FJson json;
    FJson::Parse(text, json);
    return json;
}
std::string CompoundToText(const FJson& json) { return json.Kind() == FJson::EKind::String ? json.AsString() : json.ToString(0); }
std::string CompoundShape(const BppTypeNode& node, const FJson& json, int depth) {
    if (depth > 5) return {};
    std::string text;
    switch (node.Kind) {
        case EBppKind::Array: case EBppKind::Set: case EBppKind::Map:
            text = "[" + std::to_string(json.Size());
            for (const auto& [unused, item] : json.Items()) text += CompoundShape(*node.Value, node.Kind == EBppKind::Map ? item[size_t(1)] : item, depth + 1);
            return text + "]";
        case EBppKind::Struct:
            if (const auto* info = BppClassRegistry::Get().FindStruct(node.Name)) for (const auto& property : info->Properties) if (property.Node) text += CompoundShape(*property.Node, json[property.Name.c_str()], depth + 1);
            return text;
        default: return text;
    }
}

namespace {
/** A value inside of a larger one. Reading and writing go through the whole value, so nothing points into old data. */
struct FPart {
    std::function<FJson()> Get;
    std::function<void(FJson)> Set;
    FPart Member(const std::string& name) const { return {[get = Get, name] { return get()[name.c_str()]; }, [get = Get, set = Set, name](FJson value) { auto all = get(); all.Set(name, std::move(value)); set(std::move(all)); }}; }
    FPart Item(size_t index) const { return {[get = Get, index] { return get()[index]; }, [get = Get, set = Set, index](FJson value) { auto all = get(); all.SetAt(index, std::move(value)); set(std::move(all)); }}; }
};
/** Value of a new item. */
FJson Fresh(const BppTypeNode& node) {
    switch (node.Kind) {
        case EBppKind::Bool: return FJson(false);
        case EBppKind::Int: case EBppKind::Float: return FJson(0);
        case EBppKind::Vector: case EBppKind::Rotator: { auto v = FJson::Array(); for (int i = 0; i < 3; ++i) v.Add(0); return v; }
        case EBppKind::Color: { auto v = FJson::Array(); for (int i = 0; i < 4; ++i) v.Add(1); return v; }
        case EBppKind::Array: case EBppKind::Set: case EBppKind::Map: return FJson::Array();
        case EBppKind::Struct: {
            // Reading {} leaves every member at the value that the struct gives it.
            auto v = FJson::Object();
            return v;
        }
        case EBppKind::Transform: return FJson::Object();
        default: return FJson("");
    }
}
void Number(std::vector<Field>& out, const std::string& label, const std::string& tip, const FPart& part, double low, double high, double step, int digits) {
    auto field = Field::Make(Kind::Number, label, tip);
    field.Range(low, high, step, digits);
    field.Get = [get = part.Get](int) { return BppValue(get().AsNumber()); };
    field.Set = [set = part.Set](int, const BppValue& value) { set(FJson(value.AsFloat())); };
    out.push_back(std::move(field));
}
void Vector(std::vector<Field>& out, const std::string& label, const std::string& tip, const FPart& part, double low, double high, double step) {
    auto field = Field::Make(Kind::Vector, label, tip);
    field.Range(low, high, step, 3);
    field.Get = [get = part.Get](int i) { return BppValue(get()[size_t(i)].AsNumber()); };
    field.Set = [part](int i, const BppValue& value) { auto all = part.Get(); while (all.Size() < 3) all.Add(0); all.SetAt(size_t(i), FJson(value.AsFloat())); part.Set(std::move(all)); };
    out.push_back(std::move(field));
}
void Pick(std::vector<Field>& out, const std::string& label, const std::string& tip, const FPart& part, const std::string& title, std::function<std::vector<FPickerItem>()> list) {
    out.push_back(Field::Button(label, tip, [get = part.Get] { const auto name = get().AsString(); return name.empty() ? std::string("None") : name; }, [part, title, list] {
        auto items = list();
        items.insert(items.begin(), {"None", "", Icon::Close, "", "No value"});
        StudioWidget::Studio().OpenPicker(title, std::move(items), [part](const std::string& name) { StudioWidget::Studio().BeginChange(); part.Set(FJson(name)); StudioWidget::Studio().dirty = true; });
    }));
}
void Press(std::vector<Field>& out, const std::string& label, const std::string& tip, const std::string& text, std::function<void()> run) {
    out.push_back(Field::Button(label, tip, [text] { return text; }, [run] { StudioWidget::Studio().BeginChange(); run(); }));
}

void Add(std::vector<Field>& out, const BppTypeNode& node, const std::string& typeName, const BppMeta& meta, const std::string& label, const FPart& part, int depth) {
    if (depth > 5) return;
    const auto tip = meta.Get("Tooltip");
    const auto limit = [&](const char* side, double fallback) { const auto* text = meta.Find(side); return text ? std::strtod(text->c_str(), nullptr) : fallback; };
    const std::string inner = "    ";
    switch (node.Kind) {
        case EBppKind::Bool: {
            auto field = Field::Make(Kind::Toggle, label, tip);
            field.Get = [get = part.Get](int) { return BppValue(get().AsBool()); };
            field.Set = [set = part.Set](int, const BppValue& value) { set(FJson(value.AsBool())); };
            out.push_back(std::move(field));
            return;
        }
        case EBppKind::Int: {
            auto name = typeName;
            if (const auto at = name.rfind("::"); at != std::string::npos) name = name.substr(at + 2);
            if (const auto* list = BppClassRegistry::Get().FindEnum(name)) {
                auto field = Field::Make(Kind::Choice, label, tip);
                std::vector<int64_t> numbers;
                for (const auto& v : list->Values) { field.Options.push_back(v.first); numbers.push_back(v.second); }
                field.Get = [get = part.Get, numbers](int) { const auto at = std::find(numbers.begin(), numbers.end(), int64_t(get().AsNumber())); return BppValue(at == numbers.end() ? -1 : int(at - numbers.begin())); };
                field.Set = [set = part.Set, numbers](int, const BppValue& value) { if (value.AsInt() >= 0 && size_t(value.AsInt()) < numbers.size()) set(FJson(double(numbers[size_t(value.AsInt())]))); };
                out.push_back(std::move(field));
            } else Number(out, label, tip, part, limit("Min", -1e6), limit("Max", 1e6), 1, 0);
            return;
        }
        case EBppKind::Float: Number(out, label, tip, part, limit("Min", -1e6), limit("Max", 1e6), limit("Step", limit("Max", 1e6) - limit("Min", -1e6) <= 2 ? .01 : .1), 3); return;
        case EBppKind::String: {
            auto field = Field::Make(Kind::Text, label, tip);
            field.Get = [get = part.Get](int) { return BppValue(get().AsString()); };
            field.Set = [set = part.Set](int, const BppValue& value) { set(FJson(value.AsString())); };
            out.push_back(std::move(field));
            return;
        }
        case EBppKind::Vector: Vector(out, label, tip, part, limit("Min", -1e5), limit("Max", 1e5), limit("Step", .1)); return;
        case EBppKind::Rotator: Vector(out, label, tip.empty() ? "Pitch, yaw and roll in degrees" : tip, part, -360, 360, 1); return;
        case EBppKind::Color: Vector(out, label, tip.empty() ? "Red, green and blue" : tip, part, 0, 100, .01); Number(out, inner + "Opacity", {}, part.Item(3), 0, 1, .01, 2); return;
        case EBppKind::Transform:
            out.push_back(Field::Info(label, [] { return std::string(); }, tip));
            Vector(out, inner + "Location", {}, part.Member("Location"), -1e5, 1e5, .1);
            Vector(out, inner + "Rotation", {}, part.Member("Rotation"), -360, 360, 1);
            Vector(out, inner + "Scale", {}, part.Member("Scale"), -1e3, 1e3, .1);
            return;
        case EBppKind::Asset:
            Pick(out, label, tip, part, node.Name, [type = node.Name] {
                std::vector<FPickerItem> items;
                for (const auto& item : FAssets::Get().List(EAssetType::None, true)) if (type == AssetTypeName(item.Type)) items.push_back({item.Name, item.Name, Icon::File, type, item.File});
                return items;
            });
            return;
        case EBppKind::Actor:
            Pick(out, label, tip.empty() ? "Object of the level" : tip, part, "Object", [] { std::vector<FPickerItem> items; for (const auto& name : StudioWidget::Studio().scene.names) items.push_back({name, name, Icon::Cube, "Objects", {}}); return items; });
            return;
        case EBppKind::Struct: {
            const auto* info = BppClassRegistry::Get().FindStruct(node.Name);
            out.push_back(Field::Info(label, [name = node.Name] { return ReadableName(name.size() > 1 && name[0] == 'F' && std::isupper(static_cast<unsigned char>(name[1])) ? name.substr(1) : name); }, tip));
            if (!info) return;
            const auto space = label.substr(0, label.find_first_not_of(' ') == std::string::npos ? 0 : label.find_first_not_of(' '));
            for (const auto& property : info->Properties) if (property.Node && property.JsonSetter && !property.Meta.Has("Hidden")) Add(out, *property.Node, property.TypeName, property.Meta, space + inner + ReadableName(property.Name), part.Member(property.Name), depth + 1);
            return;
        }
        case EBppKind::Array: case EBppKind::Set: case EBppKind::Map: {
            const bool map = node.Kind == EBppKind::Map;
            const auto space = label.substr(0, label.find_first_not_of(' ') == std::string::npos ? 0 : label.find_first_not_of(' '));
            const auto count = part.Get().Size();
            Press(out, label, tip.empty() ? "Add one more" : tip, "+  Add   (" + std::to_string(count) + ")", [part, &node, map] {
                auto all = part.Get();
                if (!all.IsArray()) all = FJson::Array();
                if (map) { auto pair = FJson::Array(); pair.Add(Fresh(*node.Key)); pair.Add(Fresh(*node.Value)); all.Add(std::move(pair)); } else all.Add(Fresh(*node.Value));
                part.Set(std::move(all));
            });
            // Long lists would make the panel slow. The rest stays as it is.
            constexpr size_t most = 24;
            for (size_t i = 0; i < std::min(count, most); ++i) {
                const auto title = space + inner + std::to_string(i + 1);
                if (map) { Add(out, *node.Key, {}, {}, title + "  key", part.Item(i).Item(0), depth + 1); Add(out, *node.Value, {}, {}, title + "  value", part.Item(i).Item(1), depth + 1); }
                else Add(out, *node.Value, {}, {}, title, part.Item(i), depth + 1);
                Press(out, space + inner, "Remove number " + std::to_string(i + 1), "Remove " + std::to_string(i + 1), [part, i] { auto all = part.Get(); all.RemoveAt(i); part.Set(std::move(all)); });
            }
            if (count > most) out.push_back(Field::Info(space + inner + "...", [count] { return std::to_string(count - most) + " more"; }));
            return;
        }
        default: return;
    }
}
}
void AddCompoundFields(std::vector<FPropertyField>& fields, const BppProperty& property, std::function<FJson()> get, std::function<void(FJson)> set) {
    if (property.Node) Add(fields, *property.Node, property.TypeName, property.Meta, ReadableName(property.Name), {std::move(get), std::move(set)}, 0);
}
