#pragma once

/*
 * Reflection data for classes, functions, properties and enums.
 *
 * BppHeaderTool.exe reads BppClass()/BppFunction()/BppProperty()/BppEnum() markers and
 * writes the registration code, so classes normally need nothing besides the markers:
 *
 *   BppClass(Category="Player")
 *   class PlayerController {
 *   public:
 *       BppFunction(Tooltip="Starts the game")
 *       void Play();
 *       BppFunction()
 *       void SetVolume(float Volume);
 *       BppProperty(Min=0, Max=1)
 *       float Volume = 1.f;
 *   };
 *
 * Calling through reflection resolves the function once and then uses a plain pointer:
 *
 *   const BppFunction* fn = PlayerControllerClass->FindFunction("SetVolume");
 *   BppValue args[] = {0.5f};
 *   fn->Call(&controller, args, 1);
 *
 * BPP_CLASS / BPP_IMPLEMENT_CLASS / BPP_FUNCTION remain for code built without the tool.
 */

#include <string>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>
#include "Core/Containers/array.hpp"
#include "Core/Types.hpp"
#include "Core/Value.hpp"

/** @brief Key/value pairs written inside a marker, for example Category="Scene". */
struct BppMeta {
    std::vector<std::pair<std::string, std::string>> Entries;
    const std::string* Find(const std::string& key) const {
        for (const auto& entry : Entries) if (entry.first == key) return &entry.second;
        return nullptr;
    }
    bool Has(const std::string& key) const { return Find(key) != nullptr; }
    std::string Get(const std::string& key, const std::string& fallback = {}) const {
        const auto* value = Find(key);
        return value ? *value : fallback;
    }
};

struct BppParam {
    std::string Name;
    EBppType Type = EBppType::None;
    std::string TypeName;   ///< Spelling used in the header, for example "EBodyMode".
};

class BppClass;
class UObject;
struct BppScript;
namespace BPP { class Widget; class UserWidget; }

/** @brief Reflected function (Unreal UFunction). */
struct BppFunction {
    using ExecFuncPtr = void(*)(void* Instance, void* Params);
    using CallFuncPtr = void(*)(void* Instance, const BppValue* Args, size_t Count, BppValue* Result);

    std::string Name;
    ExecFuncPtr Exec = nullptr;
    CallFuncPtr Thunk = nullptr;
    std::vector<BppParam> Params;
    EBppType ReturnType = EBppType::None;
    BppMeta Meta;
    const BppClass* Owner = nullptr;

    /** @brief Legacy entry point for functions taking nothing or one void*. */
    void Invoke(void* Instance, void* Params_ = nullptr) const {
        if (!Instance) return;
        if (Exec) Exec(Instance, Params_);
        else if (Thunk) Thunk(Instance, nullptr, 0, nullptr);
    }
    /**
     * @brief Call the method directly through its generated thunk.
     * Missing arguments are passed as default values of the parameter type.
     * @return False when there is no object or no code to run.
     */
    bool Call(void* Instance, const BppValue* Args = nullptr, size_t Count = 0, BppValue* Result = nullptr) const {
        if (!Instance || (!Thunk && !Exec)) return false;
        if (Thunk) Thunk(Instance, Args, Count, Result);
        else Exec(Instance, Count ? Args[0].AsObject() : nullptr);
        return true;
    }
};

/** @brief Reflected member variable (Unreal FProperty). */
struct BppProperty {
    using GetFuncPtr = BppValue(*)(const void* Instance);
    using SetFuncPtr = void(*)(void* Instance, const BppValue& Value);

    std::string Name;
    EBppType Type = EBppType::None;
    std::string TypeName;
    GetFuncPtr Getter = nullptr;
    SetFuncPtr Setter = nullptr;
    BppMeta Meta;
    /** Full description of the type. Lists, maps and structs have parts. */
    const BppTypeNode* Node = nullptr;
    FJson (*JsonGetter)(const void* Instance) = nullptr;
    bool (*JsonSetter)(void* Instance, const FJson& Value) = nullptr;
    /** @brief Lists, maps, structs, vectors and other types that BppValue carries as JSON text. */
    bool IsCompound() const { return Node && Node->Kind > EBppKind::Object; }
    FJson ToJson(const void* Instance) const { return JsonGetter && Instance ? JsonGetter(Instance) : FJson(); }
    /** @brief Like Set, with the limits of the marker. */
    bool FromJson(void* Instance, const FJson& Value) const;

    BppValue Get(const void* Instance) const { return Getter && Instance ? Getter(Instance) : BppValue{}; }
    /** @brief Applies the Min and Max limits declared in the marker. */
    bool Set(void* Instance, const BppValue& Value) const {
        if (!Setter || !Instance) return false;
        if (Type == EBppType::Int || Type == EBppType::Float) {
            double number = Value.AsFloat();
            bool limited = false;
            if (const auto* low = Meta.Find("Min")) { double v = std::strtod(low->c_str(), nullptr); if (number < v) { number = v; limited = true; } }
            if (const auto* high = Meta.Find("Max")) { double v = std::strtod(high->c_str(), nullptr); if (number > v) { number = v; limited = true; } }
            if (limited) { Setter(Instance, BppValue(number)); return true; }
        }
        Setter(Instance, Value);
        return true;
    }
};

/** @brief Reflected struct (Unreal UScriptStruct). */
struct BppStructInfo {
    std::string Name;
    const std::type_info* NativeType = nullptr;
    std::vector<BppProperty> Properties;
    BppMeta Meta;
};

/** @brief Reflected enumeration (Unreal UEnum). */
struct BppEnumInfo {
    std::string Name;
    std::vector<std::pair<std::string, int64_t>> Values;
    const std::string* NameOf(int64_t value) const {
        for (const auto& entry : Values) if (entry.second == value) return &entry.first;
        return nullptr;
    }
    bool ValueOf(const std::string& name, int64_t& value) const {
        for (const auto& entry : Values) if (entry.first == name) { value = entry.second; return true; }
        return false;
    }
};

/** @brief Pointer member filled with the widget of the same name, from BppProperty(BindWidget). */
struct BppWidgetBinding {
    std::string Name, TypeName;
    bool Optional = false;
    /** Returns false when the widget has another type. The member is null then. */
    bool (*Assign)(void* Instance, BPP::Widget* Value) = nullptr;
};

/** @brief Reflected class metadata (Unreal UClass). */
class BppClass {
public:
    std::string Name;
    std::string SuperName;
    Keymapfinder<std::string, BppFunction> Functions;
    std::vector<BppProperty> Properties;
    BppMeta Meta;
    void* (*Create)() = nullptr;          ///< Null for abstract classes or classes without a default constructor.
    void (*Destroy)(void*) = nullptr;
    /** New object of a class deriving from BppScript with Class and Self set. */
    BppScript* (*CreateScript)() = nullptr;
    /** New object of any class deriving from UObject with Class and Self set. See UObject::New. */
    UObject* (*CreateObject)() = nullptr;
    const std::type_info* NativeType = nullptr;     ///< Null for classes that exist only in a .hud file.
    // Classes deriving from UserWidget. Generated code fills these, so Core does not depend on widgets.
    BPP::UserWidget* (*CreateUserWidget)() = nullptr;
    void* (*FromUserWidget)(BPP::UserWidget*) = nullptr;
    std::vector<BppWidgetBinding> WidgetBindings;

    BppClass() = default;
    explicit BppClass(std::string InName) : Name(std::move(InName)) {}

    /** @brief Allow creation by name. Does nothing for classes that need constructor arguments. */
    template <class T> void SetFactory() {
        if constexpr (std::is_default_constructible_v<T> && std::is_destructible_v<T>) {
            Create = []() -> void* { return new T(); };
            Destroy = [](void* object) { delete static_cast<T*>(object); };
        }
    }

    BppFunction* FindFunction(const std::string& FuncName) { return Functions.Find(FuncName); }
    const BppFunction* FindFunction(const std::string& FuncName) const { return Functions.Find(FuncName); }
    const BppProperty* FindProperty(const std::string& PropertyName) const {
        for (const auto& property : Properties) if (property.Name == PropertyName) return &property;
        return nullptr;
    }
    void RegisterFunction(const std::string& FuncName, BppFunction::ExecFuncPtr ExecFn) {
        BppFunction function;
        function.Name = FuncName;
        function.Exec = ExecFn;
        RegisterFunction(std::move(function));
    }
    void RegisterFunction(BppFunction Function) {
        Function.Owner = this;
        const std::string key = Function.Name;
        Functions.Insert(key, std::move(Function));
    }
    void RegisterProperty(BppProperty Property) {
        for (auto& existing : Properties) if (existing.Name == Property.Name) { existing = std::move(Property); return; }
        Properties.push_back(std::move(Property));
    }
};

/**
 * Global class registry shared by Core.dll, Engine.dll and executables.
 * Generated code registers everything before main().
 */
class BPP_CORE BppClassRegistry {
public:
    static BppClassRegistry& Get();

    void RegisterClass(BppClass* Cls) {
        if (!Cls || Cls->Name.empty()) return;
        Classes.Insert(Cls->Name, Cls);
    }
    void UnregisterClass(const BppClass* Cls) {
        if (Cls && FindClass(Cls->Name) == Cls) Classes.Remove(Cls->Name);
    }
    BppClass* FindClass(const std::string& ClassName) const {
        BppClass* const* Found = Classes.Find(ClassName);
        return Found ? *Found : nullptr;
    }
    BppClass* FindClass(const std::type_info& Type) const {
        for (const auto& entry : Classes) if (entry.Value->NativeType && *entry.Value->NativeType == Type) return entry.Value;
        return nullptr;
    }
    bool IsChildOf(const BppClass* Cls, const std::string& BaseName) const {
        for (int depth = 0; Cls && depth < 64; ++depth, Cls = Cls->SuperName.empty() ? nullptr : FindClass(Cls->SuperName))
            if (Cls->Name == BaseName || Cls->SuperName == BaseName) return true;
        return false;
    }
    const BppFunction* FindFunction(const std::string& ClassName, const std::string& FunctionName) const {
        for (const BppClass* cls = FindClass(ClassName); cls; cls = cls->SuperName.empty() ? nullptr : FindClass(cls->SuperName))
            if (const auto* fn = cls->FindFunction(FunctionName)) return fn;
        return nullptr;
    }
    const Keymapfinder<std::string, BppClass*>& GetAllClasses() const { return Classes; }

    /** @brief A struct with the same name is replaced, for example by a new build of the scripts. */
    void RegisterStruct(BppStructInfo* Info) { if (Info && !Info->Name.empty()) Structs.Insert(Info->Name, Info); }
    const BppStructInfo* FindStruct(const std::string& StructName) const {
        BppStructInfo* const* found = Structs.Find(StructName);
        return found ? *found : nullptr;
    }
    const BppStructInfo* FindStruct(const std::type_info& Type) const {
        for (const auto& entry : Structs) if (entry.Value->NativeType && *entry.Value->NativeType == Type) return entry.Value;
        return nullptr;
    }
    /** @brief Names of all classes that derive from another one and can be created, sorted. */
    std::vector<std::string> ChildrenOf(const std::string& BaseName) const;

    void RegisterEnum(BppEnumInfo* Info) { if (Info && !Info->Name.empty()) Enums.Insert(Info->Name, Info); }
    const BppEnumInfo* FindEnum(const std::string& EnumName) const {
        BppEnumInfo* const* found = Enums.Find(EnumName);
        return found ? *found : nullptr;
    }

private:
    BppClassRegistry() = default;
    Keymapfinder<std::string, BppClass*> Classes;
    Keymapfinder<std::string, BppEnumInfo*> Enums;
    Keymapfinder<std::string, BppStructInfo*> Structs;
};

/** @brief All properties of an object as JSON, or only those that differ from another object of the class. */
BPP_CORE FJson SaveProperties(const BppClass& Class, const void* Instance, const void* Defaults = nullptr);
/** @brief Give the properties that a JSON object names their values. Unknown names are ignored. */
BPP_CORE void LoadProperties(const BppClass& Class, void* Instance, const FJson& Data);

/** Helper structs used by macros and generated code for registration before main(). */
struct BppClassAutoRegistrar {
    explicit BppClassAutoRegistrar(BppClass* Cls) { BppClassRegistry::Get().RegisterClass(Cls); }
};
struct BppFunctionAutoRegistrar {
    BppFunctionAutoRegistrar(BppClass* Cls, const char* FuncName, BppFunction::ExecFuncPtr ExecFn) {
        if (Cls) Cls->RegisterFunction(FuncName, ExecFn);
    }
};

/** Adapts both void(T::*)() and void(T::*)(void*) methods into an exec thunk. */
template<typename ClassType, typename MethodPtr>
inline void BppInvokeExecAdapter(void* Instance, void* Params, MethodPtr Method) {
    ClassType* Obj = static_cast<ClassType*>(Instance);
    if constexpr (std::is_invocable_v<MethodPtr, ClassType*, void*>) {
        (Obj->*Method)(Params);
    } else {
        (void)Params;
        (Obj->*Method)();
    }
}

namespace BppDetail {
template<class T> using Plain = std::remove_cv_t<std::remove_reference_t<T>>;

template<class R, class C, class... A> struct MethodTraits {
    using Args = std::tuple<Plain<A>...>;
    template<class M, size_t... I>
    static void Call(void* instance, M method, const BppValue* args, size_t count, BppValue* result, std::index_sequence<I...>) {
        static const BppValue empty;
        (void)args; (void)count;
        C* object = static_cast<C*>(instance);
        if constexpr (std::is_void_v<R>) {
            (object->*method)(TBppType<Plain<A>>::Get(I < count ? args[I] : empty)...);
            if (result) *result = BppValue{};
        } else {
            auto value = (object->*method)(TBppType<Plain<A>>::Get(I < count ? args[I] : empty)...);
            if (result) *result = TBppType<Plain<R>>::Make(value);
        }
    }
};
template<class C, class R, class Base, class... A>
void CallMethod(void* instance, R (Base::*method)(A...), const BppValue* args, size_t count, BppValue* result) {
    MethodTraits<R, C, A...>::Call(instance, method, args, count, result, std::index_sequence_for<A...>{});
}
template<class C, class R, class Base, class... A>
void CallMethod(void* instance, R (Base::*method)(A...) const, const BppValue* args, size_t count, BppValue* result) {
    MethodTraits<R, C, A...>::Call(instance, method, args, count, result, std::index_sequence_for<A...>{});
}
}

/** @brief Generated code uses this to build a typed thunk: no parsing and no lookup per call. */
#define BPP_METHOD_THUNK(ClassName, MethodName) \
    [](void* Instance, const BppValue* Args, size_t Count, BppValue* Result) { \
        BppDetail::CallMethod<ClassName>(Instance, &ClassName::MethodName, Args, Count, Result); \
    }

// ============================================================================
//  Manual registration macros (used by code compiled without BppHeaderTool)
// ============================================================================

/** Place inside a class body to expose StaticClass() reflection metadata. */
#define BPP_CLASS(ClassName) \
    static BppClass* StaticClass();

/** Place once in a .cpp file to define and auto-register ClassName before main(). */
#define BPP_IMPLEMENT_CLASS(ClassName) \
    BppClass* ClassName::StaticClass() { \
        static BppClass Instance(#ClassName); \
        return &Instance; \
    } \
    static BppClassAutoRegistrar g_BppClassReg_##ClassName(ClassName::StaticClass());

/** Generates execMethodName(void*, void*) thunk and registers it on ClassName before main(). */
#define BPP_FUNCTION(ClassName, MethodName) \
    static void exec##ClassName##_##MethodName(void* Instance, void* Params) { \
        BppInvokeExecAdapter<ClassName>(Instance, Params, &ClassName::MethodName); \
    } \
    static BppFunctionAutoRegistrar g_BppFuncReg_##ClassName##_##MethodName( \
        ClassName::StaticClass(), #MethodName, &exec##ClassName##_##MethodName);
