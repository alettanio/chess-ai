#pragma once
#include "Core/Files.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

/**
 * @brief Small JSON document for tool files such as build/Reflection.json.
 * Members keep their order. Reading a missing member returns a null value, so callers need no existence checks.
 */
class FJson {
public:
    enum class EKind : uint8_t { Null, Bool, Number, String, Array, Object };

    FJson() = default;
    FJson(bool value) : kind(EKind::Bool), number(value) {}
    FJson(double value) : kind(EKind::Number), number(value) {}
    FJson(int value) : kind(EKind::Number), number(value) {}
    FJson(const char* value) : kind(EKind::String), text(value ? value : "") {}
    FJson(std::string value) : kind(EKind::String), text(std::move(value)) {}
    static FJson Array() { FJson j; j.kind = EKind::Array; return j; }
    static FJson Object() { FJson j; j.kind = EKind::Object; return j; }

    EKind Kind() const { return kind; }
    bool IsNull() const { return kind == EKind::Null; }
    bool IsArray() const { return kind == EKind::Array; }
    bool IsObject() const { return kind == EKind::Object; }
    bool AsBool(bool fallback = false) const { return kind == EKind::Bool ? number != 0 : fallback; }
    double AsNumber(double fallback = 0) const { return kind == EKind::Number ? number : fallback; }
    const std::string& AsString() const { static const std::string empty; return kind == EKind::String ? text : empty; }

    size_t Size() const { return items.size(); }
    const FJson& operator[](size_t index) const { return index < items.size() ? items[index].second : Missing(); }
    const FJson& operator[](const char* key) const {
        for (const auto& item : items) if (item.first == key) return item.second;
        return Missing();
    }
    /** @brief Name and value of every member. Names are empty in arrays. */
    const std::vector<std::pair<std::string, FJson>>& Items() const { return items; }
    void Add(FJson value) { kind = EKind::Array; items.emplace_back(std::string(), std::move(value)); }
    /** @brief True when a member with this name exists, also with the value null. */
    bool Has(const std::string& key) const { for (const auto& item : items) if (item.first == key) return true; return false; }
    bool Remove(const std::string& key) {
        for (size_t i = 0; i < items.size(); ++i) if (items[i].first == key) { items.erase(items.begin() + std::ptrdiff_t(i)); return true; }
        return false;
    }
    void SetAt(size_t index, FJson value) { if (index < items.size()) items[index].second = std::move(value); }
    void RemoveAt(size_t index) { if (index < items.size()) items.erase(items.begin() + std::ptrdiff_t(index)); }
    /** @brief The member with this name for changing it. It is added when it is missing. */
    FJson& Edit(const std::string& key) {
        kind = EKind::Object;
        for (auto& item : items) if (item.first == key) return item.second;
        items.emplace_back(key, FJson());
        return items.back().second;
    }
    void Set(const std::string& key, FJson value) {
        kind = EKind::Object;
        for (auto& item : items) if (item.first == key) { item.second = std::move(value); return; }
        items.emplace_back(key, std::move(value));
    }

    std::string ToString(int indent = 2) const { std::string out; Write(out, indent, 0); return out; }

    static bool Parse(const std::string& source, FJson& out, std::string* error = nullptr) {
        Reader reader{source};
        FJson value;
        if (reader.Value(value, 0)) {
            reader.Space();
            if (reader.at == source.size()) { out = std::move(value); return true; }
            reader.Fail("unexpected text after the document");
        }
        if (error) *error = reader.error;
        return false;
    }
    static bool Load(const std::string& path, FJson& out, std::string* error = nullptr) {
        std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
        if (!file) { if (error) *error = "cannot open " + path; return false; }
        return Parse(std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()), out, error);
    }
    /** @brief The old file stays complete until the new one is written, so a crash never leaves half a file. */
    bool Save(const std::string& path) const { return BPP::WriteFileSafely(std::filesystem::u8path(path), ToString() + '\n'); }
private:
    EKind kind = EKind::Null;
    double number = 0;
    std::string text;
    std::vector<std::pair<std::string, FJson>> items;

    static const FJson& Missing() { static const FJson missing; return missing; }
    static void Quote(std::string& out, const std::string& value) {
        out += '"';
        for (const char c : value) {
            if (c == '"' || c == '\\') { out += '\\'; out += c; }
            else if (c == '\n') out += "\\n";
            else if (c == '\t') out += "\\t";
            else if (c == '\r') out += "\\r";
            else if (static_cast<unsigned char>(c) < 32) { char code[8]; std::snprintf(code, sizeof code, "\\u%04x", c); out += code; }
            else out += c;
        }
        out += '"';
    }
    void Write(std::string& out, int indent, int depth) const {
        switch (kind) {
            case EKind::Null: out += "null"; break;
            case EKind::Bool: out += number != 0 ? "true" : "false"; break;
            case EKind::Number: {
                // JSON has no representation for infinity or NaN.
                if (!std::isfinite(number)) { out += "null"; break; }
                char buffer[32];
                std::snprintf(buffer, sizeof buffer, number == std::floor(number) && std::abs(number) < 1e15 ? "%.0f" : "%.9g", number);
                out += buffer;
                break;
            }
            case EKind::String: Quote(out, text); break;
            default: {
                const bool object = kind == EKind::Object;
                out += object ? '{' : '[';
                for (size_t i = 0; i < items.size(); ++i) {
                    if (i) out += ',';
                    if (indent) { out += '\n'; out.append(size_t(indent) * size_t(depth + 1), ' '); }
                    if (object) { Quote(out, items[i].first); out += indent ? ": " : ":"; }
                    items[i].second.Write(out, indent, depth + 1);
                }
                if (indent && !items.empty()) { out += '\n'; out.append(size_t(indent) * size_t(depth), ' '); }
                out += object ? '}' : ']';
            }
        }
    }

    struct Reader {
        const std::string& source;
        size_t at = 0;
        std::string error{};

        bool Fail(const std::string& message) {
            size_t line = 1;
            for (size_t i = 0; i < at && i < source.size(); ++i) line += source[i] == '\n';
            if (error.empty()) error = "line " + std::to_string(line) + ": " + message;
            return false;
        }
        void Space() { while (at < source.size() && (source[at] == ' ' || source[at] == '\n' || source[at] == '\r' || source[at] == '\t')) ++at; }
        bool Take(char c) { Space(); if (at < source.size() && source[at] == c) { ++at; return true; } return false; }
        bool Word(const char* word) {
            const std::string expected(word);
            if (source.compare(at, expected.size(), expected) != 0) return false;
            at += expected.size();
            return true;
        }
        bool Hex(uint32_t& code) {
            code = 0;
            for (int i = 0; i < 4; ++i, ++at) {
                const char c = at < source.size() ? source[at] : ' ';
                const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                if (digit < 0) return Fail("invalid \\u escape");
                code = code * 16 + uint32_t(digit);
            }
            return true;
        }
        static void Utf8(std::string& out, uint32_t c) {
            if (c < 0x80) out += char(c);
            else if (c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 63)); }
            else if (c < 0x10000) { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 63)); out += char(0x80 | (c & 63)); }
            else { out += char(0xF0 | (c >> 18)); out += char(0x80 | ((c >> 12) & 63)); out += char(0x80 | ((c >> 6) & 63)); out += char(0x80 | (c & 63)); }
        }
        bool String(std::string& out) {
            if (!Take('"')) return Fail("expected a string");
            while (at < source.size() && source[at] != '"') {
                char c = source[at++];
                if (c != '\\') { out += c; continue; }
                if (at == source.size()) break;
                c = source[at++];
                switch (c) {
                    case 'n': out += '\n'; break;
                    case 't': out += '\t'; break;
                    case 'r': out += '\r'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case '"': case '\\': case '/': out += c; break;
                    case 'u': {
                        uint32_t code, low;
                        if (!Hex(code)) return false;
                        // Characters outside the basic plane are written as two escapes.
                        if (code >= 0xD800 && code < 0xDC00 && Word("\\u")) {
                            if (!Hex(low)) return false;
                            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                        }
                        Utf8(out, code);
                        break;
                    }
                    default: return Fail("unknown escape");
                }
            }
            if (at == source.size()) return Fail("unterminated string");
            ++at;
            return true;
        }
        bool Value(FJson& out, int depth) {
            // Protects the stack from hostile or damaged files.
            if (depth > 64) return Fail("nesting is too deep");
            Space();
            if (at == source.size()) return Fail("unexpected end");
            const char c = source[at];
            if (c == '"') { out.kind = EKind::String; return String(out.text); }
            if (c == '{' || c == '[') {
                const bool object = c == '{';
                const char close = object ? '}' : ']';
                ++at;
                out.kind = object ? EKind::Object : EKind::Array;
                if (Take(close)) return true;
                do {
                    std::pair<std::string, FJson> item;
                    if (object) {
                        Space();
                        if (!String(item.first)) return false;
                        if (!Take(':')) return Fail("expected ':'");
                    }
                    if (!Value(item.second, depth + 1)) return false;
                    out.items.push_back(std::move(item));
                } while (Take(','));
                return Take(close) || Fail(object ? "expected ',' or '}'" : "expected ',' or ']'");
            }
            if (Word("true")) { out = FJson(true); return true; }
            if (Word("false")) { out = FJson(false); return true; }
            if (Word("null")) { out = FJson(); return true; }
            if (c == '-' || (c >= '0' && c <= '9')) {
                char* end = nullptr;
                out = FJson(std::strtod(source.c_str() + at, &end));
                at = size_t(end - source.c_str());
                return true;
            }
            return Fail("unexpected character");
        }
    };
};
