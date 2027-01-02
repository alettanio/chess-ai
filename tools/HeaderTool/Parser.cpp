#include "HeaderTool/Lexer.hpp"
#include "HeaderTool/Model.hpp"
#include "Common/Files.hpp"
#include <map>
#include <set>

namespace uht {
namespace {
/** Value types of the engine that write themselves as JSON, see TBppJson in Core/Types.hpp. */
bool IsValueType(std::string name) {
    if (const auto scope = name.rfind("::"); scope != std::string::npos) name.erase(0, scope + 2);
    static const std::set<std::string> known = {"FVector", "FRotator", "FTransform", "FLinearColor", "FUuid", "FGameplayTag", "FGameplayTagContainer"};
    return known.count(name) != 0;
}
std::string Compact(const std::string& type) { std::string text; for (const char c : type) if (c != ' ') text += c; return text; }
/**
 * @brief Reflected type name, or an empty string when the type cannot cross the reflection boundary.
 * "value" is every type that travels as JSON text. Marked types inside of it are added to parts.
 */
std::string Classify(std::string type, std::vector<std::string>& parts) {
    std::string compact;
    for (const auto& part : tool::Split(type, ' ')) if (part != "const" && part != "&" && part != "volatile") compact += (compact.empty() ? "" : " ") + part;
    const bool pointer = !compact.empty() && compact.back() == '*';
    if (pointer) {
        if (compact.find("char") != std::string::npos) return {};
        return std::count(compact.begin(), compact.end(), '*') == 1 ? "object" : "";
    }
    static const std::map<std::string, const char*> known = {
        {"void", "void"}, {"bool", "bool"}, {"float", "float"}, {"double", "float"},
        {"int", "int"}, {"unsigned", "int"}, {"unsigned int", "int"}, {"long", "int"}, {"long long", "int"}, {"unsigned long long", "int"},
        {"short", "int"}, {"unsigned short", "int"}, {"size_t", "int"}, {"std :: size_t", "int"},
        {"int8_t", "int"}, {"int16_t", "int"}, {"int32_t", "int"}, {"int64_t", "int"}, {"int32", "int"},
        {"uint8_t", "int"}, {"uint16_t", "int"}, {"uint32_t", "int"}, {"uint64_t", "int"}, {"uint32", "int"},
        {"std :: string", "string"}, {"string", "string"}};
    auto it = known.find(compact);
    if (it != known.end()) return it->second;
    // Enums and structs are resolved after every header has been read.
    const auto open = compact.find('<');
    if (open == std::string::npos) return compact.empty() ? "" : IsValueType(Compact(compact)) ? "value" : "?" + compact;
    // The parts between the outer brackets.
    const auto close = compact.rfind('>');
    if (close == std::string::npos || !Compact(compact.substr(close + 1)).empty()) return {};
    auto name = Compact(compact.substr(0, open));
    if (name.rfind("std::", 0) == 0) name.erase(0, 5);
    // Classes of actors and kinds of assets are checked by the compiler.
    if (name == "TActorRef" || name == "TAssetRef" || name == "TWeakObjectPtr") return name == "TWeakObjectPtr" ? "" : "value";
    if (name != "vector" && name != "set" && name != "map") return {};
    std::vector<std::string> arguments(1);
    int depth = 0;
    for (size_t i = open + 1; i < close; ++i) {
        const char c = compact[i];
        if (c == '<' || c == '(') ++depth;
        if (c == '>' || c == ')') --depth;
        if (c == ',' && !depth) arguments.emplace_back(); else arguments.back() += c;
    }
    if (arguments.size() != (name == "map" ? 2u : 1u)) return {};
    for (const auto& argument : arguments) {
        const auto inner = Classify(tool::Trim(argument), parts);
        if (inner.empty() || inner == "object" || inner == "void") return {};
        if (inner[0] == '?') parts.push_back(Compact(inner.substr(1)));
    }
    return "value";
}

class Parser {
public:
    Parser(std::string path, const std::string& source, Module& target, Diagnostics& out)
        : file(std::move(path)), tokens(Tokenize(source, file)), module(target), diagnostics(out) {}

    bool Run() {
        struct Scope { std::string name; int depth; };
        std::vector<Scope> scopes;
        int depth = 0;
        bool found = false;
        while (Now().kind != Tok::End) {
            if (Now().Is("namespace")) {
                Next();
                std::string name;
                while (Now().kind == Tok::Identifier || Now().Is("::")) { name += Now().text; Next(); }
                if (Now().Is("{")) { ++depth; scopes.push_back({name, depth}); Next(); }
                continue;
            }
            if (Now().Is("{")) { ++depth; Next(); continue; }
            if (Now().Is("}")) {
                if (!scopes.empty() && scopes.back().depth == depth) scopes.pop_back();
                --depth; Next(); continue;
            }
            const bool isStruct = Marker("BppStruct"), isClass = Marker("BppClass") || isStruct, isEnum = Marker("BppEnum");
            if (!isClass && !isEnum) {
                if (Marker("BppFunction") || Marker("BppProperty"))
                    diagnostics.Error(file, Now().line, Now().text + "() is only allowed inside a class marked with BppClass()");
                Next();
                continue;
            }
            std::string scope;
            for (const auto& s : scopes) if (!s.name.empty()) scope += (scope.empty() ? "" : "::") + s.name;
            if (depth != int(scopes.size())) {
                diagnostics.Error(file, Now().line, "Marked types must be declared at namespace scope");
                Next();
                continue;
            }
            found = true;
            if (isClass) ParseClass(scope, isStruct); else ParseEnum(scope);
        }
        return found;
    }

private:
    std::string file;
    std::vector<Token> tokens;
    size_t at = 0;
    Module& module;
    Diagnostics& diagnostics;

    const Token& Now(size_t offset = 0) const { return tokens[std::min(at + offset, tokens.size() - 1)]; }
    void Next() { if (at + 1 < tokens.size()) ++at; }
    bool Marker(const char* name) const { return Now().Is(name) && Now(1).Is("("); }

    /** @brief Read "(Key, Key=Value, Key="Text")" after a marker. */
    Meta ReadMeta() {
        Meta meta;
        const std::string comment = Now().comment;
        const int line = Now().line;
        Next(); Next();
        while (!Now().Is(")") && Now().kind != Tok::End) {
            if (Now().Is(",")) { Next(); continue; }
            std::string key = Now().text, value;
            if (Now().kind != Tok::Identifier) diagnostics.Error(file, Now().line, "Expected a specifier name, found '" + key + "'");
            Next();
            if (Now().Is("=")) {
                Next();
                while (!Now().Is(",") && !Now().Is(")") && Now().kind != Tok::End) { value += Now().text; Next(); }
            }
            for (const auto& entry : meta) if (entry.first == key) diagnostics.Error(file, line, "Duplicate specifier " + key);
            meta.emplace_back(key, value);
        }
        Next();
        if (!comment.empty() && std::none_of(meta.begin(), meta.end(), [](auto& e) { return e.first == "Tooltip"; }))
            meta.emplace_back("Tooltip", comment);
        return meta;
    }
    void SkipAttributes() {
        while (Now().Is("[") && Now(1).Is("[")) {
            while (Now().kind != Tok::End && !(Now().Is("]") && Now(1).Is("]"))) Next();
            Next(); Next();
        }
    }
    /** @brief Skip a balanced region. The current token must be the opening symbol. */
    void SkipBalanced(const char* open, const char* close) {
        int depth = 0;
        do {
            if (Now().Is(open)) ++depth;
            if (Now().Is(close)) --depth;
            Next();
        } while (depth > 0 && Now().kind != Tok::End);
    }

    void ParseEnum(const std::string& scope) {
        EnumInfo info;
        info.line = Now().line;
        info.meta = ReadMeta();
        info.file = file;
        info.scope = scope;
        if (!Now().Is("enum")) { diagnostics.Error(file, Now().line, "BppEnum() must be followed by an enum"); return; }
        Next();
        if (Now().Is("class") || Now().Is("struct")) { info.scoped = true; Next(); }
        SkipAttributes();
        info.name = Now().text;
        Next();
        while (!Now().Is("{") && !Now().Is(";") && Now().kind != Tok::End) Next();
        if (!Now().Is("{")) { diagnostics.Error(file, info.line, "Enum " + info.name + " has no body"); return; }
        Next();
        while (!Now().Is("}") && Now().kind != Tok::End) {
            if (Now().kind == Tok::Identifier) info.values.push_back(Now().text);
            int depth = 0;
            while (Now().kind != Tok::End && (depth || (!Now().Is(",") && !Now().Is("}")))) {
                if (Now().Is("(") || Now().Is("{")) ++depth;
                if (Now().Is(")") || Now().Is("}")) --depth;
                Next();
            }
            if (Now().Is(",")) Next();
        }
        Next();
        module.enums.push_back(std::move(info));
    }

    void ParseClass(const std::string& scope, bool isStruct) {
        ClassInfo info;
        info.isStruct = isStruct;
        info.line = Now().line;
        info.meta = ReadMeta();
        info.file = file;
        info.scope = scope;
        bool isPublic = Now().Is("struct");
        if (!isPublic && !Now().Is("class")) { diagnostics.Error(file, Now().line, "BppClass() must be followed by a class or struct"); return; }
        Next();
        SkipAttributes();
        // The last identifier before ':', '{' or 'final' is the name; earlier ones are export macros.
        while (Now().kind == Tok::Identifier && !Now().Is("final")) { info.name = Now().text; Next(); }
        if (Now().Is("final")) Next();
        if (Now().Is(":")) {
            Next();
            bool first = true;
            std::string base;
            while (!Now().Is("{") && Now().kind != Tok::End) {
                if (Now().Is(",")) first = false;
                else if (first && !Now().Is("public") && !Now().Is("virtual") && !Now().Is("private") && !Now().Is("protected")) base += Now().text;
                Next();
            }
            info.super = base;
        }
        if (!Now().Is("{") || info.name.empty()) { diagnostics.Error(file, info.line, "BppClass() needs a class definition, not a forward declaration"); return; }
        Next();
        for (const auto& entry : info.meta) if (entry.first == "Abstract") info.abstract = true;
        int depth = 1;
        while (depth > 0 && Now().kind != Tok::End) {
            if (Now().Is("{")) { ++depth; Next(); continue; }
            if (Now().Is("}")) { --depth; Next(); continue; }
            if (depth == 1 && Now(1).Is(":") && (Now().Is("public") || Now().Is("private") || Now().Is("protected"))) {
                isPublic = Now().Is("public");
                Next(); Next();
                continue;
            }
            const bool function = Marker("BppFunction"), property = Marker("BppProperty");
            if (!function && !property) { Next(); continue; }
            if (depth != 1) { diagnostics.Error(file, Now().line, "Markers inside nested types are not supported"); Next(); continue; }
            const int line = Now().line;
            auto meta = ReadMeta();
            if (!isPublic) diagnostics.Error(file, line, std::string(function ? "BppFunction()" : "BppProperty()") + " must be declared in a public section");
            if (function && isStruct) diagnostics.Error(file, line, "A struct has only BppProperty()");
            if (function) ParseFunction(info, std::move(meta), line);
            else ParseProperty(info, std::move(meta), line);
        }
        module.classes.push_back(std::move(info));
    }

    std::string JoinType(size_t first, size_t last) const {
        std::string type;
        for (size_t i = first; i < last; ++i) {
            const auto& text = tokens[i].text;
            if (text == "virtual" || text == "inline" || text == "static" || text == "constexpr" || text == "explicit" || text == "mutable") continue;
            type += (type.empty() ? "" : " ") + text;
        }
        return type;
    }

    void ParseFunction(ClassInfo& owner, Meta meta, int line) {
        SkipAttributes();
        FunctionInfo fn;
        fn.meta = std::move(meta);
        fn.line = line;
        const size_t first = at;
        while (!Now().Is("(") && !Now().Is(";") && !Now().Is("{") && Now().kind != Tok::End) {
            if (Now().Is("static")) fn.isStatic = true;
            if (Now().Is("<")) { SkipBalanced("<", ">"); continue; }
            Next();
        }
        if (!Now().Is("(") || at < first + 2) { diagnostics.Error(file, line, "BppFunction() must be followed by a method declaration"); return; }
        fn.name = tokens[at - 1].text;
        fn.returnSpelling = JoinType(first, at - 1);
        fn.returnType = Classify(fn.returnSpelling, fn.returnParts);
        if (tokens[at - 1].kind != Tok::Identifier || Now(0).Is("operator")) { diagnostics.Error(file, line, "Operators cannot be reflected"); return; }
        if (fn.isStatic) diagnostics.Error(file, line, "Static method " + fn.name + " cannot be reflected");
        Next();
        while (!Now().Is(")") && Now().kind != Tok::End) {
            const size_t start = at;
            int depth = 0;
            size_t nameEnd = 0;
            while (Now().kind != Tok::End && (depth || (!Now().Is(",") && !Now().Is(")")))) {
                if (Now().Is("(") || Now().Is("<") || Now().Is("{")) ++depth;
                if (Now().Is(")") || Now().Is(">") || Now().Is("}")) --depth;
                if (!nameEnd && Now().Is("=")) nameEnd = at;
                Next();
            }
            if (!nameEnd) nameEnd = at;
            ParamInfo param;
            static const std::set<std::string> words = {"int", "float", "bool", "double", "unsigned", "long", "short", "char", "const"};
            const bool named = nameEnd - start >= 2 && tokens[nameEnd - 1].kind == Tok::Identifier &&
                !words.count(tokens[nameEnd - 1].text) && !tokens[nameEnd - 2].Is("::") && !tokens[nameEnd - 2].Is("const");
            param.name = named ? tokens[nameEnd - 1].text : "Param" + std::to_string(fn.params.size());
            param.spelling = JoinType(start, named ? nameEnd - 1 : nameEnd);
            param.type = Classify(param.spelling, param.parts);
            if (param.spelling != "void") fn.params.push_back(std::move(param));
            if (Now().Is(",")) Next();
        }
        Next();
        while (!Now().Is(";") && !Now().Is("{") && Now().kind != Tok::End) Next();
        if (Now().Is("{")) SkipBalanced("{", "}"); else Next();
        fn.isVoidPointer = fn.params.size() == 1 && fn.params[0].spelling == "void *";
        owner.functions.push_back(std::move(fn));
    }

    void ParseProperty(ClassInfo& owner, Meta meta, int line) {
        SkipAttributes();
        PropertyInfo property;
        property.line = line;
        const size_t first = at;
        size_t end = 0;
        int depth = 0, angle = 0;
        while (Now().kind != Tok::End && (depth || !Now().Is(";"))) {
            if (!end && (Now().Is("=") || Now().Is("{"))) end = at;
            if (Now().Is("const") && at == first) property.readOnly = true;
            if (Now().Is("(") && !end) { diagnostics.Error(file, line, "BppProperty() must be followed by a member variable"); return; }
            if (Now().Is(",") && !depth && !angle) { diagnostics.Error(file, line, "Declare one variable per BppProperty()"); return; }
            // Only before the value: "<" in a default value is a comparison.
            if (!end) for (const char c : Now().text) { if (c == '<') ++angle; if (c == '>') --angle; }
            if (Now().Is("{") || Now().Is("(")) ++depth;
            if (Now().Is("}") || Now().Is(")")) --depth;
            Next();
        }
        if (!end) end = at;
        Next();
        if (end < first + 2 || tokens[end - 1].kind != Tok::Identifier) { diagnostics.Error(file, line, "BppProperty() must be followed by a member variable"); return; }
        property.name = tokens[end - 1].text;
        property.spelling = JoinType(first, end - 1);
        property.type = Classify(property.spelling, property.parts);
        for (const auto& entry : meta) {
            if (entry.first == "ReadOnly") property.readOnly = true;
            if (entry.first == "BindWidget" || entry.first == "BindWidgetOptional") property.bindWidget = true;
            if (entry.first == "BindWidgetOptional") property.optional = true;
        }
        property.meta = std::move(meta);
        owner.properties.push_back(std::move(property));
    }
};
}

bool ParseHeader(const std::string& file, const std::string& source, Module& module, Diagnostics& diagnostics) {
    // Most headers contain no marker, so avoid tokenising them.
    if (source.find("BppClass(") == std::string::npos && source.find("BppEnum(") == std::string::npos && source.find("BppStruct(") == std::string::npos) return false;
    return Parser(file, source, module, diagnostics).Run();
}

void Validate(Module& module, const std::vector<const Module*>& all, Diagnostics& diagnostics) {
    std::map<std::string, const EnumInfo*> enums;
    for (const auto& info : module.enums) {
        if (!enums.emplace(info.name, &info).second) diagnostics.Error(info.file, info.line, "Duplicate enum " + info.name);
        enums.emplace(info.Qualified(), &info);
    }
    std::map<std::string, const ClassInfo*> classes;
    for (const auto& info : module.classes)
        if (auto [it, added] = classes.emplace(info.name, &info); !added)
            diagnostics.Error(info.file, info.line, "Duplicate class " + info.name + ", first declared in " + it->second->file);
    for (const auto* other : all) if (other != &module && !other->unlisted) {
        for (const auto& info : other->classes) classes.emplace(info.name, &info);
        for (const auto& info : other->enums) { enums.emplace(info.name, &info); enums.emplace(info.Qualified(), &info); }
    }
    std::set<std::string> structs;
    for (const auto& [name, info] : classes) if (info->isStruct) { structs.insert(name); structs.insert(info->Qualified()); }
    auto resolve = [&](std::string& type, const std::vector<std::string>& parts, const std::string& spelling, const std::string& what, const std::string& file, int line) {
        for (const auto& part : parts) if (!enums.count(part) && !structs.count(part)) diagnostics.Error(file, line, what + " uses " + part + ". Mark it with BppStruct() or BppEnum()");
        if (type.empty()) { diagnostics.Error(file, line, what + " has unsupported type '" + spelling + "'"); return; }
        if (type[0] != '?') return;
        std::string name;
        for (char c : type.substr(1)) if (c != ' ') name += c;
        if (enums.count(name)) { type = "enum:" + enums[name]->name; return; }
        if (structs.count(name)) { type = "value"; return; }
        diagnostics.Error(file, line, what + " has unsupported type '" + spelling + "'. Use bool, a number, std::string, FVector, a pointer, std::vector, std::set, std::map, or a type marked with BppEnum() or BppStruct()");
    };
    for (auto& info : module.classes) {
        std::set<std::string> names;
        for (auto& fn : info.functions) {
            if (!names.insert(fn.name).second) diagnostics.Error(info.file, fn.line, "Reflected method " + info.name + "::" + fn.name + " cannot be overloaded");
            resolve(fn.returnType, fn.returnParts, fn.returnSpelling, "Return value of " + fn.name, info.file, fn.line);
            for (auto& param : fn.params) resolve(param.type, param.parts, param.spelling, "Parameter " + param.name + " of " + fn.name, info.file, fn.line);
        }
        for (auto& property : info.properties) {
            if (!names.insert(property.name).second) diagnostics.Error(info.file, property.line, "Duplicate reflected name " + property.name);
            if (property.bindWidget) {
                // "BPP :: TextBlock *" becomes "TextBlock".
                std::string type;
                for (char c : property.spelling) if (c != ' ') type += c;
                if (type.empty() || type.back() != '*') diagnostics.Error(info.file, property.line, "BindWidget needs a pointer to a widget: " + property.name);
                else type.pop_back();
                if (const auto scope = type.rfind("::"); scope != std::string::npos) type.erase(0, scope + 2);
                property.type = type;
                continue;
            }
            resolve(property.type, property.parts, property.spelling, "Property " + property.name, info.file, property.line);
            if (property.type == "void") diagnostics.Error(info.file, property.line, "A property cannot be void");
        }
        std::set<std::string> visited;
        for (const ClassInfo* base = &info; base;) {
            if (!visited.insert(base->name).second) { diagnostics.Error(info.file, info.line, "Class inheritance contains a cycle"); break; }
            if (base->name == "AActor" || base->super == "AActor") info.actor = true;
            if (base->super == "BppScript") { info.script = info.object = true; break; }
            if (base->super == "UObject") { info.object = true; break; }
            if (base->super == "UserWidget" || base->super == "BPP::UserWidget") { info.widget = true; break; }
            const auto scope = base->super.rfind("::");
            auto it = classes.find(scope == std::string::npos ? base->super : base->super.substr(scope + 2));
            base = it == classes.end() ? nullptr : it->second;
        }
        for (const auto& property : info.properties)
            if (property.bindWidget && !info.widget) diagnostics.Error(info.file, property.line, "BindWidget works only in classes deriving from UserWidget: " + property.name);
    }
}
}
