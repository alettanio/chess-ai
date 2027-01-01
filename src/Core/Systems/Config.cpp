#include "Core/Systems/Config.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include <filesystem>
#include <map>
#include <memory>

namespace {
std::map<std::string, std::unique_ptr<FConfig>>& Files() { static std::map<std::string, std::unique_ptr<FConfig>> files; return files; }
/** {"A":{"B":value}} for the path A/B. */
FJson Nested(const std::string& path, FJson value) {
    const auto slash = path.find('/');
    auto json = FJson::Object();
    if (slash == std::string::npos) json.Set(path, std::move(value)); else json.Set(path.substr(0, slash), Nested(path.substr(slash + 1), std::move(value)));
    return json;
}
bool RemoveAt(FJson& json, const std::string& path) {
    const auto slash = path.find('/');
    if (slash == std::string::npos) return json.Remove(path);
    const auto first = path.substr(0, slash);
    if (!json.Has(first)) return false;
    auto inner = json[first.c_str()];
    if (!RemoveAt(inner, path.substr(slash + 1))) return false;
    if (inner.Size()) json.Set(first, std::move(inner)); else json.Remove(first);
    return true;
}
}
FConfig& FConfig::File(const std::string& name) {
    auto& file = Files()[name];
    if (!file) { file = std::make_unique<FConfig>(); file->name = name; file->Reload(); }
    return *file;
}
void FConfig::Forget() { Files().clear(); }
std::string FConfig::PathOf(ELayer layer) const {
    const auto& project = FProject::Get();
    const auto file = name + ".json";
    return layer == ELayer::Engine ? "Engine/Config/" + file : layer == ELayer::Project ? project.Config(file) : project.Saved("Config/" + file);
}
void FConfig::Merge() {
    merged = FJson::Object();
    for (const auto& layer : layers) if (layer.IsObject()) MergeJson(merged, layer);
}
void FConfig::Reload() {
    for (int i = 0; i < 3; ++i) {
        const auto path = PathOf(ELayer(i));
        layers[i] = FJson::Object();
        changed[i] = false;
        std::error_code error;
        // Without a project both first layers are the same file.
        if ((i == 1 && path == PathOf(ELayer::Engine)) || !std::filesystem::exists(std::filesystem::u8path(path), error)) continue;
        std::string problem;
        if (!FJson::Load(path, layers[i], &problem) || !layers[i].IsObject()) { LOG_ERR(path + ": " + problem); layers[i] = FJson::Object(); }
    }
    Merge();
    if (OnChanged) OnChanged({});
}
const FJson& FConfig::Find(const std::string& path) const {
    const FJson* at = &merged;
    for (size_t from = 0; from <= path.size();) { const auto slash = std::min(path.find('/', from), path.size()); at = &(*at)[path.substr(from, slash - from).c_str()]; from = slash + 1; }
    return *at;
}
void FConfig::SetJson(const std::string& path, FJson value, ELayer layer) {
    if (path.empty() || EqualJson(Find(path), value)) return;
    MergeJson(layers[int(layer)], Nested(path, std::move(value)));
    changed[int(layer)] = true;
    Merge();
    if (OnChanged) OnChanged(path);
}
void FConfig::Reset(const std::string& path, ELayer layer) {
    if (!RemoveAt(layers[int(layer)], path)) return;
    changed[int(layer)] = true;
    Merge();
    if (OnChanged) OnChanged(path);
}
bool FConfig::Save() {
    bool ok = true;
    for (int i = 0; i < 3; ++i) if (changed[i]) {
        const auto path = PathOf(ELayer(i));
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::u8path(path).parent_path(), error);
        if (layers[i].Save(path)) changed[i] = false; else { LOG_ERR(path + " could not be written"); ok = false; }
    }
    return ok;
}
