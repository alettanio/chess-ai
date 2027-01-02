#pragma once
/*
 * Base class of everything that has a class: scripts, actors, components, controllers and subsystems (Unreal UObject).
 *
 *     TWeakObjectPtr<AEnemy> Target = Enemy;      // does not keep the object alive
 *     if (auto* Enemy = Target.Get()) ...         // null after the object was destroyed
 */
#include "Core/Api.hpp"
#include "Core/Uuid.hpp"
#include <cstdint>
#include <string>
#include <type_traits>

class BppClass;

/** @brief Place of an object in the global list. The generation changes when the place is used again. */
struct FObjectHandle {
    uint32_t Index = UINT32_MAX, Generation = 0;
    explicit operator bool() const { return Index != UINT32_MAX; }
    friend bool operator==(const FObjectHandle& a, const FObjectHandle& b) { return a.Index == b.Index && a.Generation == b.Generation; }
    friend bool operator!=(const FObjectHandle& a, const FObjectHandle& b) { return !(a == b); }
};

class BPP_CORE UObject {
public:
    UObject();
    /** A copy is an object of its own. */
    UObject(const UObject& other);
    UObject& operator=(const UObject& other) { Class = other.Class; return *this; }
    virtual ~UObject();

    /** Set by generated code: reflected class and the most derived object pointer. */
    const BppClass* Class = nullptr;
    void* Self = nullptr;

    /** @brief True for the class itself and everything that derives from it. */
    bool IsA(const std::string& ClassName) const;
    FObjectHandle GetHandle() const { return handle; }
    /** @brief Unique number, made when it is asked for the first time. */
    const FUuid& GetUuid() const { if (!uuid.IsValid()) uuid = FUuid::New(); return uuid; }
    void SetUuid(const FUuid& Id) { uuid = Id; }

    /** @brief New object of a reflected class that derives from UObject. Null for abstract and unknown classes. The caller owns it. */
    static UObject* New(const std::string& ClassName);
    /** @brief The object of a handle, or null when it does not exist any more. Safe on every thread. */
    static UObject* Find(FObjectHandle Handle);
    /** @brief Number of objects that exist now. A number that grows all the time shows a leak. */
    static size_t Count();
private:
    FObjectHandle handle;
    mutable FUuid uuid;
};

/** @brief Pointer that becomes null by itself when the object is destroyed. */
template<class T> class TWeakObjectPtr {
public:
    TWeakObjectPtr() = default;
    TWeakObjectPtr(T* object) : handle(object ? object->GetHandle() : FObjectHandle()) {}
    T* Get() const { return dynamic_cast<T*>(UObject::Find(handle)); }
    bool IsValid() const { return Get() != nullptr; }
    void Reset() { handle = {}; }
    explicit operator bool() const { return IsValid(); }
    T* operator->() const { return Get(); }
    friend bool operator==(const TWeakObjectPtr& a, const TWeakObjectPtr& b) { return a.handle == b.handle; }
    friend bool operator!=(const TWeakObjectPtr& a, const TWeakObjectPtr& b) { return !(a == b); }
private:
    FObjectHandle handle;
};

namespace BppDetail {
template<class T, BppClass* Type> UObject* MakeObject() { auto* object = new T(); object->Self = object; object->Class = Type; return object; }
/** @brief Function that creates an object, or null for classes whose constructor needs arguments. Used by generated code. */
template<class T, BppClass* Type> constexpr auto ObjectFactory() -> UObject* (*)() {
    if constexpr (std::is_default_constructible_v<T>) return &MakeObject<T, Type>;
    else return nullptr;
}
}
