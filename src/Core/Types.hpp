#pragma once
/*
 * Types that properties may have besides numbers, bool and text: vector, set, map, structs marked with BppStruct(), and value
 * types that specialise TBppJson, such as FVector. All of them can be written as JSON and read again.
 *
 *     BppStruct()
 *     struct FItem {
 *         BppProperty() std::string Name;
 *         BppProperty(Min=0) int Count = 1;
 *     };
 *     BppProperty() std::vector<FItem> Inventory;
 *
 * Scenes, saved games, copies and new code while the game runs keep their values, because BppValue carries them as JSON text.
 */
#include "Core/Json.hpp"
#include "Core/Uuid.hpp"
#include "Core/Value.hpp"
#include <map>
#include <set>
#include <typeinfo>
#include <vector>

enum class EBppKind : uint8_t { None, Bool, Int, Float, String, Object, Struct, Array, Set, Map, Vector, Rotator, Color, Transform, Asset, Actor };

/** @brief Description of a type for editors and tools. Lives as long as the program. */
struct BppTypeNode {
    EBppKind Kind = EBppKind::None;
    /** Enum, struct, class of an actor or type of an asset. */
    std::string Name;
    const BppTypeNode *Key = nullptr, *Value = nullptr;     ///< Parts of collections.
};

namespace BppDetail {
/** Written by structs that BppHeaderTool knows. Implemented in Reflection.cpp. */
BPP_CORE FJson StructToJson(const std::type_info& type, const void* object);
BPP_CORE bool StructFromJson(const std::type_info& type, void* object, const FJson& json);
BPP_CORE std::string StructName(const std::type_info& type);
/** Whole numbers above 2^53 do not fit into a JSON number. */
inline FJson Whole(int64_t value) { return value > -(1ll << 53) && value < (1ll << 53) ? FJson(double(value)) : FJson(std::to_string(value)); }
inline int64_t Whole(const FJson& json) { return json.Kind() == FJson::EKind::String ? std::strtoll(json.AsString().c_str(), nullptr, 10) : BppValue(json.AsNumber()).AsInt(); }
}

/** @brief How a type is written and read. Specialise it for a value type of your own with To, From and Node. */
template<class T, class = void> struct TBppJson {
    static_assert(std::is_class_v<T>, "This type cannot be a property");
    static FJson To(const T& value) { return BppDetail::StructToJson(typeid(T), &value); }
    static bool From(const FJson& json, T& value) { return BppDetail::StructFromJson(typeid(T), &value, json); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Struct, BppDetail::StructName(typeid(T))}; return node; }
};
template<> struct TBppJson<bool> {
    static FJson To(bool value) { return FJson(value); }
    static bool From(const FJson& json, bool& value) { value = json.Kind() == FJson::EKind::Number ? json.AsNumber() != 0 : json.AsBool(); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Bool}; return node; }
};
template<class T> struct TBppJson<T, std::enable_if_t<(std::is_integral_v<T> && !std::is_same_v<T, bool>) || std::is_enum_v<T>>> {
    static FJson To(T value) { return BppDetail::Whole(int64_t(value)); }
    static bool From(const FJson& json, T& value) { value = static_cast<T>(BppDetail::Whole(json)); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Int}; return node; }
};
template<class T> struct TBppJson<T, std::enable_if_t<std::is_floating_point_v<T>>> {
    static FJson To(T value) { return FJson(double(value)); }
    static bool From(const FJson& json, T& value) { value = T(json.AsNumber()); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Float}; return node; }
};
template<> struct TBppJson<std::string> {
    static FJson To(const std::string& value) { return FJson(value); }
    static bool From(const FJson& json, std::string& value) { value = json.AsString(); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::String}; return node; }
};
/** Objects exist only while the game runs, so they are never written. Use TActorRef or TAssetRef for things that have a name. */
template<class T> struct TBppJson<T*> {
    static FJson To(T*) { return {}; }
    static bool From(const FJson&, T*&) { return false; }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Object}; return node; }
};
template<class T, class A> struct TBppJson<std::vector<T, A>> {
    static FJson To(const std::vector<T, A>& list) { auto json = FJson::Array(); for (const T& item : list) json.Add(TBppJson<T>::To(item)); return json; }
    static bool From(const FJson& json, std::vector<T, A>& list) {
        if (!json.IsArray()) return false;
        list.clear();
        for (const auto& [unused, item] : json.Items()) { T value{}; TBppJson<T>::From(item, value); list.push_back(std::move(value)); }
        return true;
    }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Array, {}, nullptr, &TBppJson<T>::Node()}; return node; }
};
template<class T, class C, class A> struct TBppJson<std::set<T, C, A>> {
    static FJson To(const std::set<T, C, A>& list) { auto json = FJson::Array(); for (const T& item : list) json.Add(TBppJson<T>::To(item)); return json; }
    static bool From(const FJson& json, std::set<T, C, A>& list) {
        if (!json.IsArray()) return false;
        list.clear();
        for (const auto& [unused, item] : json.Items()) { T value{}; TBppJson<T>::From(item, value); list.insert(std::move(value)); }
        return true;
    }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Set, {}, nullptr, &TBppJson<T>::Node()}; return node; }
};
/** A list of pairs, so that every type may be a key. */
template<class K, class T, class C, class A> struct TBppJson<std::map<K, T, C, A>> {
    static FJson To(const std::map<K, T, C, A>& map) {
        auto json = FJson::Array();
        for (const auto& [key, value] : map) { auto pair = FJson::Array(); pair.Add(TBppJson<K>::To(key)); pair.Add(TBppJson<T>::To(value)); json.Add(std::move(pair)); }
        return json;
    }
    static bool From(const FJson& json, std::map<K, T, C, A>& map) {
        if (!json.IsArray()) return false;
        map.clear();
        for (const auto& [unused, pair] : json.Items()) { K key{}; T value{}; if (TBppJson<K>::From(pair[size_t(0)], key)) { TBppJson<T>::From(pair[size_t(1)], value); map[std::move(key)] = std::move(value); } }
        return true;
    }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Map, {}, &TBppJson<K>::Node(), &TBppJson<T>::Node()}; return node; }
};
template<> struct TBppJson<FUuid> {
    static FJson To(const FUuid& value) { return FJson(value.IsValid() ? value.ToString() : std::string()); }
    static bool From(const FJson& json, FUuid& value) { value = FUuid::Parse(json.AsString()); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::String, "FUuid"}; return node; }
};

/** @brief Every class type travels through BppValue as JSON text. Names of assets and actors, tags and numbers stay plain text. */
template<class T> struct TBppType<T, std::enable_if_t<std::is_class_v<T> && !std::is_same_v<T, std::string>>> {
    static constexpr EBppType Type = EBppType::String;
    static bool Plain() { const auto kind = TBppJson<T>::Node().Kind; return kind == EBppKind::String || kind == EBppKind::Asset || kind == EBppKind::Actor; }
    static T Get(const BppValue& v) {
        T value{};
        FJson json(v.AsString());
        if (Plain() || FJson::Parse(v.AsString(), json)) TBppJson<T>::From(json, value);
        return value;
    }
    static BppValue Make(const T& v) { const auto json = TBppJson<T>::To(v); return BppValue(Plain() ? json.AsString() : json.ToString(0)); }
};

/** @brief Take over the members that differ. A null removes a member. Arrays are replaced as a whole. */
BPP_CORE void MergeJson(FJson& base, const FJson& changes);
/** @brief What MergeJson needs to turn one value into the other. Null when they are equal. */
BPP_CORE FJson DiffJson(const FJson& from, const FJson& to);
BPP_CORE bool EqualJson(const FJson& a, const FJson& b);
