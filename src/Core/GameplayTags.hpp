#pragma once
/*
 * Names in a tree, for example "Enemy.Boss.Fire". A question for "Enemy" finds all of them.
 *
 *     FGameplayTagContainer Tags{"Enemy.Boss", "State.Burning"};
 *     Tags.HasTag("Enemy");                          // true, because Enemy is above Enemy.Boss
 *     Tags.HasTagExact("Enemy");                     // false
 *     FGameplayTagQuery{{"Enemy"}, {}, {"State.Dead"}}.Matches(Tags);
 */
#include "Core/Types.hpp"
#include <algorithm>
#include <initializer_list>
#include <string>
#include <vector>

struct FGameplayTag {
    std::string Name;
    FGameplayTag() = default;
    FGameplayTag(const char* name) : Name(name) {}
    FGameplayTag(std::string name) : Name(std::move(name)) {}
    bool IsValid() const { return !Name.empty() && Name.front() != '.' && Name.back() != '.' && Name.find("..") == std::string::npos; }
    /** @brief The same tag, or one below it: Enemy.Boss matches Enemy, but Enemy does not match Enemy.Boss. */
    bool Matches(const FGameplayTag& Parent) const { return Name.compare(0, Parent.Name.size(), Parent.Name) == 0 && !Parent.Name.empty() && (Name.size() == Parent.Name.size() || Name[Parent.Name.size()] == '.'); }
    /** @brief Enemy for Enemy.Boss. Empty at the top. */
    FGameplayTag GetParent() const { const auto dot = Name.rfind('.'); return dot == std::string::npos ? FGameplayTag() : FGameplayTag(Name.substr(0, dot)); }
    friend bool operator==(const FGameplayTag& a, const FGameplayTag& b) { return a.Name == b.Name; }
    friend bool operator!=(const FGameplayTag& a, const FGameplayTag& b) { return a.Name != b.Name; }
    friend bool operator<(const FGameplayTag& a, const FGameplayTag& b) { return a.Name < b.Name; }
};
class FGameplayTagContainer {
public:
    FGameplayTagContainer() = default;
    FGameplayTagContainer(std::initializer_list<FGameplayTag> list) { for (const auto& tag : list) Add(tag); }
    explicit FGameplayTagContainer(const std::vector<std::string>& names) { for (const auto& name : names) Add(name); }
    /** @brief False when it is not valid or already there. */
    bool Add(const FGameplayTag& Tag) { if (!Tag.IsValid() || HasTagExact(Tag)) return false; tags.push_back(Tag); return true; }
    bool Remove(const FGameplayTag& Tag) { const auto at = std::find(tags.begin(), tags.end(), Tag); if (at == tags.end()) return false; tags.erase(at); return true; }
    void Reset() { tags.clear(); }
    bool HasTag(const FGameplayTag& Tag) const { return std::any_of(tags.begin(), tags.end(), [&](const auto& own) { return own.Matches(Tag); }); }
    bool HasTagExact(const FGameplayTag& Tag) const { return std::find(tags.begin(), tags.end(), Tag) != tags.end(); }
    bool HasAny(const FGameplayTagContainer& Other) const { return std::any_of(Other.tags.begin(), Other.tags.end(), [&](const auto& tag) { return HasTag(tag); }); }
    /** @brief True for an empty list as well. */
    bool HasAll(const FGameplayTagContainer& Other) const { return std::all_of(Other.tags.begin(), Other.tags.end(), [&](const auto& tag) { return HasTag(tag); }); }
    size_t Num() const { return tags.size(); }
    bool IsEmpty() const { return tags.empty(); }
    const std::vector<FGameplayTag>& GetTags() const { return tags; }
private:
    std::vector<FGameplayTag> tags;
};
struct FGameplayTagQuery {
    FGameplayTagContainer All, Any, None;
    bool Matches(const FGameplayTagContainer& Tags) const { return Tags.HasAll(All) && (Any.IsEmpty() || Tags.HasAny(Any)) && !Tags.HasAny(None); }
};
template<> struct TBppJson<FGameplayTag> {
    static FJson To(const FGameplayTag& value) { return FJson(value.Name); }
    static bool From(const FJson& json, FGameplayTag& value) { value.Name = json.AsString(); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::String, "FGameplayTag"}; return node; }
};
template<> struct TBppJson<FGameplayTagContainer> {
    static FJson To(const FGameplayTagContainer& value) { return TBppJson<std::vector<FGameplayTag>>::To(value.GetTags()); }
    static bool From(const FJson& json, FGameplayTagContainer& value) {
        if (!json.IsArray()) return false;
        value.Reset();
        for (const auto& [unused, item] : json.Items()) value.Add(item.AsString());
        return true;
    }
    static const BppTypeNode& Node() { return TBppJson<std::vector<FGameplayTag>>::Node(); }
};
