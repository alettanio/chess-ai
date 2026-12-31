#pragma once
#include "Core/Project.hpp"
#include "Core/Json.hpp"
#include "Core/Reflection.hpp"
#include "Engine/Hud/hud.hpp"
#include <filesystem>
#include <map>

/** @brief A function that a widget event can call, as described by BppHeaderTool. */
struct FunctionInfo {
    struct Parameter { std::string name; EBppType type = EBppType::None; };
    std::string cls, name, category, tooltip;
    std::string opens; ///< Class of the page shown by the function. Custom takes the class from the argument.
    std::vector<Parameter> params;
};

/** @brief A class with C++ code. */
struct ClassInfo {
    std::string name, parent, file;
    bool widget = false;                 ///< Derives from UserWidget.
    std::vector<std::string> bindings;   ///< Names of widgets that BindWidget properties need.
};
/** New widget classes get their C++ files here. */
inline std::string WidgetCodeFolder() { return FProject::Get().Source("UI"); }

/**
 * @brief Functions and classes available to the editor.
 * They come from Reflection.json of the project, so the editor lists game code without containing it.
 */
class FunctionLibrary {
public:
    bool LoadText(const std::string& text) {
        FJson root;
        std::string error;
        if (!FJson::Parse(text, root, &error)) { LOG_ERR("Reflection.json: " + error); return false; }
        std::vector<FunctionInfo> loaded;
        std::vector<ClassInfo> found;
        for (const auto& [unused, cls] : root["classes"].Items()) {
            ClassInfo info;
            info.name = cls["name"].AsString();
            info.parent = cls["super"].AsString();
            info.file = cls["file"].AsString();
            info.widget = cls["widget"].AsBool();
            for (const auto& [unused2, property] : cls["properties"].Items())
                if (!property["meta"]["BindWidget"].IsNull()) info.bindings.push_back(property["name"].AsString());
            if (!info.name.empty()) found.push_back(std::move(info));
        }
        for (const auto& [unused, cls] : root["classes"].Items()) for (const auto& [unused2, fn] : cls["functions"].Items()) {
            FunctionInfo info;
            const auto& meta = fn["meta"];
            info.cls = cls["name"].AsString();
            info.name = fn["name"].AsString();
            info.category = meta["Category"].AsString();
            info.tooltip = meta["Tooltip"].AsString();
            info.opens = meta["Opens"].AsString();
            bool usable = !info.cls.empty() && !info.name.empty();
            for (const auto& [unused3, param] : fn["params"].Items()) {
                info.params.push_back({param["name"].AsString(), BppTypeFromName(param["type"].AsString())});
                // Objects exist only while the game runs, so a file cannot store them.
                usable &= info.params.back().type != EBppType::Object;
            }
            if (usable) loaded.push_back(std::move(info));
        }
        functions = std::move(loaded);
        classes = std::move(found);
        return true;
    }
    /** @brief Read the file again after the project was built. Returns true when the list changed. */
    bool Refresh(const std::string& name = FProject::Get().Intermediate("Reflection.json")) {
        std::error_code error;
        const auto path = std::filesystem::u8path(name);
        const auto written = std::filesystem::last_write_time(path, error);
        if (error || written == stamp) return false;
        std::ifstream file(path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (text.empty()) return false; // The header tool is still writing.
        stamp = written;
        return LoadText(text);
    }
    const FunctionInfo* Find(const std::string& cls, const std::string& name) const {
        for (const auto& fn : functions) if (fn.cls == cls && fn.name == name) return &fn;
        return nullptr;
    }
    const std::vector<FunctionInfo>& All() const { return functions; }
    /** @brief Widget names that the C++ class and its C++ parents are connected to. A tab without code uses the class it derives from. */
    std::vector<std::string> Bindings(const std::string& name, const std::string& parent) const {
        std::vector<std::string> result;
        const auto* info = FindClass(name);
        if (!info) info = FindClass(parent);
        for (int depth = 0; info && depth < 64; info = FindClass(info->parent), ++depth) result.insert(result.end(), info->bindings.begin(), info->bindings.end());
        return result;
    }
    const ClassInfo* FindClass(const std::string& name) const {
        for (const auto& info : classes) if (info.name == name) return &info;
        return nullptr;
    }
private:
    std::vector<FunctionInfo> functions;
    std::vector<ClassInfo> classes;
    std::filesystem::file_time_type stamp{};
};
