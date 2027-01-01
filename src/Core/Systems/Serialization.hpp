#pragma once
/*
 * Binary data with checked bounds, versions and migrations.
 *
 *     FBinaryWriter Out;
 *     Out.Begin("PLAYER", 2);                  // name and version of the section
 *     Out << Name << Health << Items;
 *     Out.End();
 *     BPP::WriteFileSafely(path, Out.Text());
 *
 *     FBinaryReader In(text);
 *     if (const int Version = In.Begin("PLAYER")) { In >> Name >> Health; if (Version >= 2) In >> Items; In.End(); }
 *     if (!In.IsValid()) ...                   // damaged or cut off. Nothing was read behind the end
 *
 * Numbers have the byte order of x64. A section that the program does not know is skipped by End().
 */
#include "Core/Json.hpp"
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

class FBinaryWriter {
public:
    void Bytes(const void* data, size_t size) { if (size) out.append(static_cast<const char*>(data), size); }
    /** @brief Small numbers need one byte. */
    void Count(uint64_t value) { do { const auto part = uint8_t(value & 127); value >>= 7; out += char(part | (value ? 128 : 0)); } while (value); }
    template<class T> std::enable_if_t<std::is_arithmetic_v<T> || std::is_enum_v<T>, FBinaryWriter&> operator<<(T value) { Bytes(&value, sizeof value); return *this; }
    FBinaryWriter& operator<<(const std::string& text) { Count(text.size()); Bytes(text.data(), text.size()); return *this; }
    FBinaryWriter& operator<<(const char* text) { return *this << std::string(text); }
    template<class T> FBinaryWriter& operator<<(const std::vector<T>& list) {
        Count(list.size());
        if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) Bytes(list.data(), list.size() * sizeof(T));
        else for (const auto& item : list) *this << item;
        return *this;
    }
    template<class K, class T> FBinaryWriter& operator<<(const std::map<K, T>& map) { Count(map.size()); for (const auto& [key, value] : map) *this << key << value; return *this; }
    FBinaryWriter& operator<<(const FJson& json) {
        *this << uint8_t(json.Kind());
        switch (json.Kind()) {
            case FJson::EKind::Bool: *this << json.AsBool(); break;
            case FJson::EKind::Number: *this << json.AsNumber(); break;
            case FJson::EKind::String: *this << json.AsString(); break;
            case FJson::EKind::Array: Count(json.Size()); for (const auto& item : json.Items()) *this << item.second; break;
            case FJson::EKind::Object: Count(json.Size()); for (const auto& item : json.Items()) *this << item.first << item.second; break;
            default: break;
        }
        return *this;
    }
    /** @brief Start a section. Sections may contain others. */
    void Begin(const std::string& name, uint32_t version) { *this << name; Count(version); open.push_back(out.size()); *this << uint32_t(0); }
    void End() { const uint32_t size = uint32_t(out.size() - open.back() - 4); std::memcpy(&out[open.back()], &size, 4); open.pop_back(); }
    const std::string& Text() const { return out; }
    std::string Take() { return std::move(out); }
private:
    std::string out;
    std::vector<size_t> open;
};

class FBinaryReader {
public:
    FBinaryReader(const void* data, size_t size) : at(static_cast<const char*>(data)), end(at + size) {}
    /** The text has to live as long as the reader. */
    explicit FBinaryReader(const std::string& text) : FBinaryReader(text.data(), text.size()) {}
    explicit FBinaryReader(std::string&&) = delete;
    /** @brief False as soon as something was missing or impossible. Everything that is read after that is zero. */
    bool IsValid() const { return good; }
    bool AtEnd() const { return at == Limit(); }
    size_t Left() const { return size_t(Limit() - at); }
    void Fail() { good = false; at = Limit(); }
    bool Bytes(void* data, size_t size) { if (size > Left() || !good) { std::memset(data, 0, size); Fail(); return false; } std::memcpy(data, at, size); at += size; return true; }
    uint64_t Count() {
        uint64_t value = 0;
        for (int shift = 0; shift < 64; shift += 7) { uint8_t part = 0; if (!Bytes(&part, 1)) return 0; value |= uint64_t(part & 127) << shift; if (!(part & 128)) return value; }
        Fail();
        return 0;
    }
    template<class T> std::enable_if_t<std::is_arithmetic_v<T> || std::is_enum_v<T>, FBinaryReader&> operator>>(T& value) { if constexpr (std::is_same_v<T, bool>) { uint8_t v = 0; Bytes(&v, 1); value = v != 0; } else Bytes(&value, sizeof value); return *this; }
    FBinaryReader& operator>>(std::string& text) { const auto size = Count(); if (size > Left()) { text.clear(); Fail(); return *this; } text.assign(at, size_t(size)); at += size; return *this; }
    template<class T> FBinaryReader& operator>>(std::vector<T>& list) {
        const auto count = Count();
        list.clear();
        if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) {
            if (count > Left() / sizeof(T)) { Fail(); return *this; }
            list.resize(size_t(count));
            if (count) Bytes(list.data(), size_t(count) * sizeof(T));
        } else {
            // Every item has at least one byte, so a wrong number cannot ask for all memory.
            if (count > Left()) { Fail(); return *this; }
            for (uint64_t i = 0; i < count && good; ++i) { T item{}; *this >> item; list.push_back(std::move(item)); }
        }
        return *this;
    }
    template<class K, class T> FBinaryReader& operator>>(std::map<K, T>& map) { const auto count = Count(); map.clear(); if (count > Left()) { Fail(); return *this; } for (uint64_t i = 0; i < count && good; ++i) { K key{}; T value{}; *this >> key >> value; map[std::move(key)] = std::move(value); } return *this; }
    FBinaryReader& operator>>(FJson& json) { json = ReadJson(0); return *this; }
    /** @brief Enter a section. Returns its version, or 0 when the next one has another name. Nothing is skipped then. */
    uint32_t Begin(const std::string& name) {
        const auto* before = at;
        const auto wasGood = good;
        std::string found;
        *this >> found;
        const auto version = uint32_t(Count());
        uint32_t size = 0;
        *this >> size;
        if (!good || found != name) { at = before; good = wasGood; return 0; }
        if (size > Left()) { Fail(); return 0; }
        limits.push_back(at + size);
        return std::max(1u, version);
    }
    /** @brief Leave the section. What a newer program wrote at its end is skipped. */
    void End() { if (limits.empty()) return; if (good) at = limits.back(); limits.pop_back(); if (!good) at = Limit(); }
    /** @brief Name of the next section, or empty. */
    std::string Next() { const auto* before = at; const auto was = good; std::string name; *this >> name; at = before; if (!good) name.clear(); good = was; return name; }
    /** @brief Jump over the next section. */
    void Skip() { if (const auto name = Next(); Begin(name)) End(); else Fail(); }
private:
    const char *at, *end;
    std::vector<const char*> limits;
    bool good = true;
    const char* Limit() const { return limits.empty() ? end : limits.back(); }
    FJson ReadJson(int depth) {
        uint8_t kind = 0;
        *this >> kind;
        if (!good || depth > 64) { Fail(); return {}; }
        switch (FJson::EKind(kind)) {
            case FJson::EKind::Null: return {};
            case FJson::EKind::Bool: { bool v; *this >> v; return FJson(v); }
            case FJson::EKind::Number: { double v; *this >> v; return FJson(v); }
            case FJson::EKind::String: { std::string v; *this >> v; return FJson(std::move(v)); }
            case FJson::EKind::Array: { auto json = FJson::Array(); const auto count = Count(); for (uint64_t i = 0; i < count && good; ++i) json.Add(ReadJson(depth + 1)); return json; }
            case FJson::EKind::Object: { auto json = FJson::Object(); const auto count = Count(); for (uint64_t i = 0; i < count && good; ++i) { std::string key; *this >> key; json.Set(key, ReadJson(depth + 1)); } return json; }
        }
        Fail();
        return {};
    }
};

/**
 * @brief Steps that bring old data to the present version.
 *
 *     static FMigrations Steps = FMigrations().Add(1, [](FJson& Save) { Save.Set("Gold", Save["Money"]); Save.Remove("Money"); });
 *     if (!Steps.Run(Save, 2)) ...      // made by a newer version of the game
 *
 * The version is the member "Version". Data without it has version 1.
 */
class FMigrations {
public:
    /** @brief From this version to the next one. */
    FMigrations& Add(int from, std::function<void(FJson&)> step) { steps[from] = std::move(step); return *this; }
    /** @brief False for data of a newer version. Steps that are missing change nothing. */
    bool Run(FJson& data, int to) const {
        int version = int(data["Version"].AsNumber(1));
        if (version > to) return false;
        for (; version < to; ++version) if (const auto step = steps.find(version); step != steps.end()) step->second(data);
        data.Set("Version", to);
        return true;
    }
private:
    std::map<int, std::function<void(FJson&)>> steps;
};
