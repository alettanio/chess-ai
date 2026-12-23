#pragma once

#include "Core.h"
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
class BPP_CORE TMulticastDelegate
{
private:
    struct FDelegateEntry
    {
        const void* ObjectPtr = nullptr;
        std::vector<unsigned char> MethodBytes;
        std::function<void(BroadcastArgs...)> Callback;
    };

    std::vector<FDelegateEntry> InvocationList;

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
     * @brief Binds a free function, static function, or lambda.
     */
    template<typename FuncType, typename... PayloadArgs>
    void Add(FuncType&& Func, PayloadArgs... payload)
    {
        FDelegateEntry Entry;
        Entry.Callback = [Func = std::forward<FuncType>(Func), payload...](BroadcastArgs... bArgs)
        {
            Func(std::forward<BroadcastArgs>(bArgs)..., payload...);
        };

        InvocationList.push_back(std::move(Entry));
    }

    /**
     * @brief Binds a non-const member function of an object instance.
     */
    template<typename T, typename... ParamTypes, typename... PayloadArgs>
    void AddDynamic(T* UserObject, void (T::*Func)(ParamTypes...), PayloadArgs... payload)
    {
        if (!UserObject || !Func) return;

        FDelegateEntry Entry;
        Entry.ObjectPtr = static_cast<const void*>(UserObject);
        Entry.MethodBytes = SerializeMethodPtr(Func);
        Entry.Callback = [UserObject, Func, payload...](BroadcastArgs... bArgs)
        {
            (UserObject->*Func)(std::forward<BroadcastArgs>(bArgs)..., payload...);
        };

        InvocationList.push_back(std::move(Entry));
    }

    /**
     * @brief Binds a const member function of an object instance.
     */
    template<typename T, typename... ParamTypes, typename... PayloadArgs>
    void AddDynamic(T* UserObject, void (T::*Func)(ParamTypes...) const, PayloadArgs... payload)
    {
        if (!UserObject || !Func) return;

        FDelegateEntry Entry;
        Entry.ObjectPtr = static_cast<const void*>(UserObject);
        Entry.MethodBytes = SerializeMethodPtr(Func);
        Entry.Callback = [UserObject, Func, payload...](BroadcastArgs... bArgs)
        {
            (UserObject->*Func)(std::forward<BroadcastArgs>(bArgs)..., payload...);
        };

        InvocationList.push_back(std::move(Entry));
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
     */
    void Broadcast(BroadcastArgs... args) const
    {
        auto ListCopy = InvocationList;
        for (const auto& Entry : ListCopy)
        {
            if (Entry.Callback)
            {
                Entry.Callback(args...);
            }
        }
    }
};

using FMulticastDelegate = TMulticastDelegate<>;

#define DECLARE_DYNAMIC_MULTICAST_DELEGATE(DelegateName) \
    class DelegateName : public TMulticastDelegate<> {};

#define DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(DelegateName, ...) \
    class DelegateName : public TMulticastDelegate<__VA_ARGS__> {};
