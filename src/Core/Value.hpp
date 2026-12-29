#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <type_traits>
#include <utility>

/** @brief Types understood by reflected parameters, properties and HUD payloads. */
enum class EBppType : uint8_t { None = 0, Bool, Int, Float, String, Object };

inline const char* BppTypeName(EBppType type) {
    switch (type) {
        case EBppType::Bool: return "bool";
        case EBppType::Int: return "int";
        case EBppType::Float: return "float";
        case EBppType::String: return "string";
        case EBppType::Object: return "object";
        default: return "void";
    }
}
inline EBppType BppTypeFromName(const std::string& name) {
    if (name == "bool") return EBppType::Bool;
    if (name == "int") return EBppType::Int;
    if (name == "float") return EBppType::Float;
    if (name == "string") return EBppType::String;
    if (name == "object") return EBppType::Object;
    return EBppType::None;
}

/**
 * @brief Small tagged value used to call a reflected function without knowing its signature.
 * Every accessor converts, so a payload typed as "3" still reaches a float parameter as 3.0.
 */
class BppValue {
public:
    BppValue() = default;
    BppValue(bool value) : type(EBppType::Bool), integer(value) {}
    BppValue(float value) : type(EBppType::Float), real(value) {}
    BppValue(double value) : type(EBppType::Float), real(value) {}
    BppValue(const char* value) : type(EBppType::String), text(value ? value : "") {}
    BppValue(std::string value) : type(EBppType::String), text(std::move(value)) {}
    template<class T, std::enable_if_t<(std::is_integral_v<T> && !std::is_same_v<T, bool>) || std::is_enum_v<T>, int> = 0>
    BppValue(T value) : type(EBppType::Int), integer(static_cast<int64_t>(value)) {}
    static BppValue FromObject(void* pointer) {
        BppValue value;
        value.type = EBppType::Object;
        value.object = pointer;
        return value;
    }
    /** @brief Parse text into the requested type. Used by the editor and by .hud payloads. */
    static BppValue Parse(EBppType wanted, const std::string& source) {
        return BppValue(source).ConvertTo(wanted);
    }

    EBppType Type() const { return type; }
    bool IsSet() const { return type != EBppType::None; }

    bool AsBool() const {
        switch (type) {
            case EBppType::Bool: case EBppType::Int: return integer != 0;
            case EBppType::Float: return real != 0;
            case EBppType::String: return text == "true" || text == "True" || text == "1";
            case EBppType::Object: return object != nullptr;
            default: return false;
        }
    }
    int64_t AsInt() const {
        switch (type) {
            case EBppType::Bool: case EBppType::Int: return integer;
            // A NaN or out-of-range double has no defined integer conversion.
            case EBppType::Float: return std::isfinite(real) && std::abs(real) < 9.0e18 ? static_cast<int64_t>(real) : 0;
            case EBppType::String: return std::strtoll(text.c_str(), nullptr, 0);
            default: return 0;
        }
    }
    double AsFloat() const {
        switch (type) {
            case EBppType::Bool: case EBppType::Int: return static_cast<double>(integer);
            case EBppType::Float: return real;
            case EBppType::String: return std::strtod(text.c_str(), nullptr);
            default: return 0.0;
        }
    }
    std::string AsString() const {
        switch (type) {
            case EBppType::Bool: return integer ? "true" : "false";
            case EBppType::Int: return std::to_string(integer);
            case EBppType::Float: {
                char buffer[48];
                std::snprintf(buffer, sizeof buffer, "%.7g", real);
                return buffer;
            }
            case EBppType::String: return text;
            default: return {};
        }
    }
    void* AsObject() const { return type == EBppType::Object ? object : nullptr; }

    BppValue ConvertTo(EBppType wanted) const {
        switch (wanted) {
            case EBppType::Bool: return BppValue(AsBool());
            case EBppType::Int: return BppValue(AsInt());
            case EBppType::Float: return BppValue(AsFloat());
            case EBppType::String: return BppValue(AsString());
            case EBppType::Object: return FromObject(AsObject());
            default: return {};
        }
    }
    bool operator==(const BppValue& other) const {
        if (type != other.type) return false;
        switch (type) {
            case EBppType::Bool: case EBppType::Int: return integer == other.integer;
            case EBppType::Float: return real == other.real;
            case EBppType::String: return text == other.text;
            case EBppType::Object: return object == other.object;
            default: return true;
        }
    }
    bool operator!=(const BppValue& other) const { return !(*this == other); }

private:
    EBppType type = EBppType::None;
    int64_t integer = 0;
    double real = 0;
    void* object = nullptr;
    std::string text;
};

/** @brief Compile-time mapping between C++ types and BppValue. */
template<class T, class = void> struct TBppType;
template<> struct TBppType<bool> {
    static constexpr EBppType Type = EBppType::Bool;
    static bool Get(const BppValue& v) { return v.AsBool(); }
    static BppValue Make(bool v) { return BppValue(v); }
};
template<class T> struct TBppType<T, std::enable_if_t<(std::is_integral_v<T> && !std::is_same_v<T, bool>) || std::is_enum_v<T>>> {
    static constexpr EBppType Type = EBppType::Int;
    static T Get(const BppValue& v) { return static_cast<T>(v.AsInt()); }
    static BppValue Make(T v) { return BppValue(v); }
};
template<class T> struct TBppType<T, std::enable_if_t<std::is_floating_point_v<T>>> {
    static constexpr EBppType Type = EBppType::Float;
    static T Get(const BppValue& v) { return static_cast<T>(v.AsFloat()); }
    static BppValue Make(T v) { return BppValue(double(v)); }
};
template<> struct TBppType<std::string> {
    static constexpr EBppType Type = EBppType::String;
    static std::string Get(const BppValue& v) { return v.AsString(); }
    static BppValue Make(const std::string& v) { return BppValue(v); }
};
template<class T> struct TBppType<T*> {
    static constexpr EBppType Type = EBppType::Object;
    static T* Get(const BppValue& v) { return static_cast<T*>(v.AsObject()); }
    static BppValue Make(T* v) { return BppValue::FromObject(const_cast<std::remove_const_t<T>*>(v)); }
};
