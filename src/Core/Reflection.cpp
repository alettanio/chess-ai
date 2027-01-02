// Structs, lists and whole objects as JSON.
#include "Core/Core.h"
#include "Core/Reflection.hpp"
#include "Core/Logger/Logger.hpp"
#include <algorithm>
#include <cmath>

namespace BppDetail {
FJson StructToJson(const std::type_info& type, const void* object) {
    auto json = FJson::Object();
    if (const auto* info = BppClassRegistry::Get().FindStruct(type)) for (const auto& property : info->Properties) json.Set(property.Name, property.ToJson(object));
    else LOG_ERR(std::string("Mark this struct with BppStruct(): ") + type.name());
    return json;
}
bool StructFromJson(const std::type_info& type, void* object, const FJson& json) {
    const auto* info = BppClassRegistry::Get().FindStruct(type);
    if (!info || !json.IsObject()) return false;
    // Members that are missing keep the value of a new struct.
    for (const auto& property : info->Properties) if (json.Has(property.Name)) property.FromJson(object, json[property.Name.c_str()]);
    return true;
}
std::string StructName(const std::type_info& type) { const auto* info = BppClassRegistry::Get().FindStruct(type); return info ? info->Name : std::string(); }
}

bool BppProperty::FromJson(void* instance, const FJson& value) const {
    if (!instance || value.IsNull()) return false;
    // Numbers go through Set, which knows Min and Max.
    if (Type == EBppType::Int || Type == EBppType::Float) return Set(instance, value.Kind() == FJson::EKind::String ? BppValue(value.AsString()) : value.Kind() == FJson::EKind::Bool ? BppValue(value.AsBool()) : BppValue(value.AsNumber()));
    return JsonSetter && JsonSetter(instance, value);
}
std::vector<std::string> BppClassRegistry::ChildrenOf(const std::string& base) const {
    std::vector<std::string> names;
    for (const auto& entry : Classes) if (entry.Value->CreateObject && entry.Value->Name != base && IsChildOf(entry.Value, base)) names.push_back(entry.Value->Name);
    std::sort(names.begin(), names.end());
    return names;
}

FJson SaveProperties(const BppClass& type, const void* instance, const void* defaults) {
    auto json = FJson::Object();
    for (const auto& property : type.Properties) {
        if (property.Type == EBppType::Object || property.Meta.Has("Transient")) continue;
        auto value = property.ToJson(instance);
        if (!defaults || !EqualJson(value, property.ToJson(defaults))) json.Set(property.Name, std::move(value));
    }
    return json;
}
void LoadProperties(const BppClass& type, void* instance, const FJson& data) {
    for (const auto& [name, value] : data.Items()) if (const auto* property = type.FindProperty(name)) property->FromJson(instance, value);
}

// ---- Differences -----------------------------------------------------------
bool EqualJson(const FJson& a, const FJson& b) {
    if (a.Kind() != b.Kind() || a.Size() != b.Size()) return false;
    switch (a.Kind()) {
        case FJson::EKind::Null: return true;
        case FJson::EKind::Bool: return a.AsBool() == b.AsBool();
        // Files keep nine digits. That is all of a float, but not the same double.
        case FJson::EKind::Number: { const double x = a.AsNumber(), y = b.AsNumber(); return x == y || (float(x) == float(y) && (x != std::floor(x) || y != std::floor(y))); }
        case FJson::EKind::String: return a.AsString() == b.AsString();
        case FJson::EKind::Array: for (size_t i = 0; i < a.Size(); ++i) if (!EqualJson(a[i], b[i])) return false; return true;
        // The order of members has no meaning.
        case FJson::EKind::Object: for (const auto& [name, value] : a.Items()) if (!b.Has(name) || !EqualJson(value, b[name.c_str()])) return false; return true;
    }
    return false;
}
FJson DiffJson(const FJson& from, const FJson& to) {
    if (!from.IsObject() || !to.IsObject()) return EqualJson(from, to) ? FJson() : to;
    auto changes = FJson::Object();
    for (const auto& [name, value] : to.Items()) {
        if (!from.Has(name)) { changes.Set(name, value); continue; }
        if (auto change = DiffJson(from[name.c_str()], value); !change.IsNull()) changes.Set(name, std::move(change));
    }
    for (const auto& [name, unused] : from.Items()) if (!to.Has(name)) changes.Set(name, FJson());
    return changes.Size() ? changes : FJson();
}
void MergeJson(FJson& base, const FJson& changes) {
    if (!changes.IsObject()) { if (!changes.IsNull()) base = changes; return; }
    if (!base.IsObject()) base = FJson::Object();
    for (const auto& [name, value] : changes.Items()) {
        if (value.IsNull()) base.Remove(name);
        else if (value.IsObject() && base[name.c_str()].IsObject()) MergeJson(base.Edit(name), value);
        else base.Set(name, value);
    }
}
