#pragma once
/*
 * Properties that name something instead of holding it, so they can be saved.
 *
 *     BppProperty() TAssetRef<EAssetType::Sound> Shot;       // chosen from a list in Details
 *     BppProperty() TActorRef<ADoor> Door;                   // an object of the level
 *     if (Door) Door->Open();                                // looked up when it is needed, null if it does not exist
 */
#include "Core/Assets/Package.hpp"
#include "Core/Object.hpp"
#include "Core/Types.hpp"
#include "Gameplay/Api.hpp"

class AActor;
class UWorld;
namespace BPP::Gameplay {
/** @brief Object of the running level by its name, or null. */
BPP_GAMEPLAY AActor* FindActorByName(const std::string& name);
/** @brief All scripts of an object. */
BPP_GAMEPLAY std::vector<AActor*> ScriptsOf(AActor* actor);
}

/** @brief Name of an asset with a type. Nothing is loaded before the asset is used. */
template<EAssetType Type> struct TAssetRef {
    std::string Name;
    TAssetRef() = default;
    TAssetRef(const char* name) : Name(name) {}
    TAssetRef(std::string name) : Name(std::move(name)) {}
    bool IsSet() const { return !Name.empty(); }
    explicit operator bool() const { return IsSet(); }
    operator const std::string&() const { return Name; }
    friend bool operator==(const TAssetRef& a, const TAssetRef& b) { return a.Name == b.Name; }
};
/** @brief Object of the level by its name. */
template<class T> struct TActorRef {
    std::string Name;
    TActorRef() = default;
    TActorRef(const char* name) : Name(name) {}
    TActorRef(std::string name) : Name(std::move(name)) {}
    T* Get() const {
        if (auto* known = cached.Get()) return known;
        if (Name.empty()) return nullptr;
        auto* actor = BPP::Gameplay::FindActorByName(Name);
        T* found = dynamic_cast<T*>(actor);
        if (!found && actor) for (auto* script : BPP::Gameplay::ScriptsOf(actor)) if ((found = dynamic_cast<T*>(script))) break;
        cached = TWeakObjectPtr<T>(found);
        return found;
    }
    T* operator->() const { return Get(); }
    explicit operator bool() const { return Get() != nullptr; }
    friend bool operator==(const TActorRef& a, const TActorRef& b) { return a.Name == b.Name; }
private:
    mutable TWeakObjectPtr<T> cached;
};
template<EAssetType Type> struct TBppJson<TAssetRef<Type>> {
    static FJson To(const TAssetRef<Type>& value) { return FJson(value.Name); }
    static bool From(const FJson& json, TAssetRef<Type>& value) { value.Name = json.AsString(); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Asset, AssetTypeName(Type)}; return node; }
};
template<class T> struct TBppJson<TActorRef<T>> {
    static FJson To(const TActorRef<T>& value) { return FJson(value.Name); }
    static bool From(const FJson& json, TActorRef<T>& value) { value = TActorRef<T>(json.AsString()); return !json.IsNull(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Actor}; return node; }
};
