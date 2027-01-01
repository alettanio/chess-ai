#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace uht {
using Meta = std::vector<std::pair<std::string, std::string>>;
struct ParamInfo { std::string name, type, spelling; std::vector<std::string> parts; };
struct FunctionInfo {
    std::string name, returnType, returnSpelling;
    std::vector<std::string> returnParts;
    std::vector<ParamInfo> params;
    Meta meta;
    bool isStatic = false, isVoidPointer = false;
    int line = 0;
};
struct PropertyInfo {
    std::string name, type, spelling;
    Meta meta;
    /** Names inside of a list, map or handle that must be marked types, for example FItem in std::vector<FItem>. */
    std::vector<std::string> parts;
    bool readOnly = false;
    bool bindWidget = false, optional = false;  ///< Pointer to a widget of the same name.
    int line = 0;
};
struct ClassInfo {
    std::string name, scope, super;     ///< scope is "BPP::Game" for nested namespaces.
    std::string file;
    std::vector<FunctionInfo> functions;
    std::vector<PropertyInfo> properties;
    Meta meta;
    bool abstract = false, script = false, widget = false;
    bool actor = false;                 ///< Runs on an object of the scene, so it is not created automatically.
    bool object = false;                ///< Derives from UObject, so it can be created by its name.
    bool isStruct = false;              ///< Marked with BppStruct(): a value for properties.
    int line = 0;
    std::string Qualified() const { return scope.empty() ? name : scope + "::" + name; }
};
struct EnumInfo {
    std::string name, scope, file;
    std::vector<std::string> values;
    Meta meta;
    bool scoped = false;
    int line = 0;
    std::string Qualified() const { return scope.empty() ? name : scope + "::" + name; }
};
struct Module {
    std::string name;
    std::vector<ClassInfo> classes;
    std::vector<EnumInfo> enums;
    std::vector<std::string> headers;
    std::vector<std::string> sources;
    /** Test code: compiled as usual but not offered by HudEditor. */
    bool unlisted = false;
};
struct Diagnostics {
    std::vector<std::string> errors, warnings;
    void Error(const std::string& file, int line, const std::string& message) {
        errors.push_back(file + "(" + std::to_string(line) + "): error: " + message);
    }
    void Warning(const std::string& file, int line, const std::string& message) {
        warnings.push_back(file + "(" + std::to_string(line) + "): warning: " + message);
    }
};
/** @brief Read one header and append its marked declarations. Returns false when nothing was marked. */
bool ParseHeader(const std::string& file, const std::string& source, Module& module, Diagnostics& diagnostics);
/** @brief Check names, base classes and parameter types across the whole module. Base classes and enums may come from other modules. */
void Validate(Module& module, const std::vector<const Module*>& all, Diagnostics& diagnostics);
std::string GenerateSource(const Module& module, const std::vector<const Module*>& all, const std::string& output, bool scripts);
std::string GenerateManifest(const std::vector<Module>& modules);
}
