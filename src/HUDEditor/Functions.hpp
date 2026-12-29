#pragma once
#include "Core/Json.hpp"
#include "Core/Reflection.hpp"
#include "Engine/Hud/hud.hpp"
#include <filesystem>
#include <map>

/** @brief A function that a widget event can call, as described by BppHeaderTool. */
struct FunctionInfo {
    struct Parameter { std::string name; EBppType type = EBppType::None; };
    std::string cls, name, category, tooltip;
    std::string opens; ///< Window shown by the function: a tool name, HUD or Custom.
    std::vector<Parameter> params;
};

/**
 * @brief Functions available to the editor.
 * They come from build/Reflection.json, so the editor lists game code without containing it.
 */
class FunctionLibrary {
public:
    bool LoadText(const std::string& text) {
        FJson root;
        std::string error;
        if (!FJson::Parse(text, root, &error)) { LOG_ERR("Reflection.json: " + error); return false; }
        std::vector<FunctionInfo> loaded;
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
        return true;
    }
    /** @brief Read the file again after the project was built. Returns true when the list changed. */
    bool Refresh(const std::string& path = "build/Reflection.json") {
        std::error_code error;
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
private:
    std::vector<FunctionInfo> functions;
    std::filesystem::file_time_type stamp{};
};
