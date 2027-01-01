#pragma once

#include "Core/Core.h"
#include <vector>
#include <functional>
#include <utility>
#include <algorithm>
#include <cstring>

/**
 * @brief Multicast Delegate system supporting broadcast arguments, bound payloads, and unbinding.
 *
 * @tparam BroadcastArgs Types of arguments passed dynamically when Broadcast() is called.
 */
template<typename... BroadcastArgs>
class TMulticastDelegate
{
private:
    struct FDelegateEntry
    {
        uint64_t Id = 0;
        const void* ObjectPtr = nullptr;
        std::vector<unsigned char> MethodBytes;
        std::function<void(BroadcastArgs...)> Callback;
    };

    std::vector<FDelegateEntry> InvocationList;
    uint64_t LastId = 0;

    uint64_t Insert(FDelegateEntry&& Entry)
    {
        Entry.Id = ++LastId;
        InvocationList.push_back(std::move(Entry));
        return LastId;
    }

    template<typename MemFuncPtr>
    static std::vector<unsigned char> SerializeMethodPtr(MemFuncPtr Func)
    {
        std::vector<unsigned char> Bytes(sizeof(MemFuncPtr));
        std::memcpy(Bytes.data(), &Func, sizeof(MemFuncPtr));
        return Bytes;
    }

public:
    TMulticastDelegate() = default;

    /**
     * @brief Binds a free function, static function, or lambda. The result ends the binding with Remove.
     */
    template<typename FuncType, typename... PayloadArgs>
    uint64_t Add(FuncType&& Func, PayloadArgs... payload)
    {
        FDelegateEntry Entry;
        Entry.Callback = [Func = std::forward<FuncType>(Func), payload...](BroadcastArgs... bArgs)
        {
            Func(std::forward<BroadcastArgs>(bArgs)..., payload...);
        };

        return Insert(std::move(Entry));
    }

    /**
     * @brief Binds a non-const member function of an object instance.
     */
    template<typename T, typename... ParamTypes, typename... PayloadArgs>
    uint64_t AddDynamic(T* UserObject, void (T::*Func)(ParamTypes...), PayloadArgs... payload)
    {
        if (!UserObject || !Func) return 0;

        FDelegateEntry Entry;
        Entry.ObjectPtr = static_cast<const void*>(UserObject);
        Entry.MethodBytes = SerializeMethodPtr(Func);
        Entry.Callback = [UserObject, Func, payload...](BroadcastArgs... bArgs)
        {
            (UserObject->*Func)(std::forward<BroadcastArgs>(bArgs)..., payload...);
        };

        return Insert(std::move(Entry));
    }

    /**
     * @brief Binds a const member function of an object instance.
     */
    template<typename T, typename... ParamTypes, typename... PayloadArgs>
    uint64_t AddDynamic(T* UserObject, void (T::*Func)(ParamTypes...) const, PayloadArgs... payload)
    {
        if (!UserObject || !Func) return 0;

        FDelegateEntry Entry;
        Entry.ObjectPtr = static_cast<const void*>(UserObject);
        Entry.MethodBytes = SerializeMethodPtr(Func);
        Entry.Callback = [UserObject, Func, payload...](BroadcastArgs... bArgs)
        {
            (UserObject->*Func)(std::forward<BroadcastArgs>(bArgs)..., payload...);
        };

        return Insert(std::move(Entry));
    }

    /**
     * @brief Unbinds a specific non-const member function of an object instance.
     */
    template<typename T, typename... ParamTypes>
    void RemoveDynamic(T* UserObject, void (T::*Func)(ParamTypes...))
    {
        if (!UserObject || !Func) return;

        const void* TargetObj = static_cast<const void*>(UserObject);
        auto TargetBytes = SerializeMethodPtr(Func);

        InvocationList.erase(
            std::remove_if(InvocationList.begin(), InvocationList.end(),
                [&](const FDelegateEntry& Entry)
                {
                    return Entry.ObjectPtr == TargetObj && Entry.MethodBytes == TargetBytes;
                }),
            InvocationList.end()
        );
    }

    /**
     * @brief Unbinds a specific const member function of an object instance.
     */
    template<typename T, typename... ParamTypes>
    void RemoveDynamic(T* UserObject, void (T::*Func)(ParamTypes...) const)
    {
        if (!UserObject || !Func) return;

        const void* TargetObj = static_cast<const void*>(UserObject);
        auto TargetBytes = SerializeMethodPtr(Func);

        InvocationList.erase(
            std::remove_if(InvocationList.begin(), InvocationList.end(),
                [&](const FDelegateEntry& Entry)
                {
                    return Entry.ObjectPtr == TargetObj && Entry.MethodBytes == TargetBytes;
                }),
            InvocationList.end()
        );
    }

    /**
     * @brief Unbinds all member functions belonging to the specified object instance.
     */
    template<typename T>
    void RemoveAll(T* UserObject)
    {
        if (!UserObject) return;

        const void* TargetObj = static_cast<const void*>(UserObject);

        InvocationList.erase(
            std::remove_if(InvocationList.begin(), InvocationList.end(),
                [&](const FDelegateEntry& Entry)
                {
                    return Entry.ObjectPtr == TargetObj;
                }),
            InvocationList.end()
        );
    }

    /** @brief Ends one binding made with Add or AddDynamic. */
    bool Remove(uint64_t Id)
    {
        const auto Found = std::find_if(InvocationList.begin(), InvocationList.end(), [&](const FDelegateEntry& Entry) { return Entry.Id == Id; });
        if (Found == InvocationList.end()) return false;
        InvocationList.erase(Found);
        return true;
    }

    bool IsBound() const
    {
        return !InvocationList.empty();
    }

    void Clear()
    {
        InvocationList.clear();
    }

    /**
     * @brief Executes all bound callbacks sequentially with broadcast arguments.
     * A callback may add and remove bindings. One that was removed meanwhile is not called any more, so its object may be gone.
     */
    void Broadcast(BroadcastArgs... args) const
    {
        auto ListCopy = InvocationList;
        for (const auto& Entry : ListCopy)
        {
            const bool Alive = std::any_of(InvocationList.begin(), InvocationList.end(), [&](const FDelegateEntry& Now) { return Now.Id == Entry.Id; });
            if (Alive && Entry.Callback) Entry.Callback(args...);
        }
    }
};

using FMulticastDelegate = TMulticastDelegate<>;

#define DECLARE_DYNAMIC_MULTICAST_DELEGATE(DelegateName) \
    class DelegateName : public TMulticastDelegate<> {};

#define DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(DelegateName, ...) \
    class DelegateName : public TMulticastDelegate<__VA_ARGS__> {};
