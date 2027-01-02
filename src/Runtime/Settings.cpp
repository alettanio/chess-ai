#include "Runtime/Settings.hpp"
#include "Core/Text.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>

namespace {
using BPP::Lower;
bool Write(const FJson& json, const std::string& path) {
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::u8path(path).parent_path(), ignored);
    return json.Save(path);
}
}
void FSetting::Apply(double value) const {
    if (!std::isfinite(value)) return;
    if (Type == EType::Toggle) value = value != 0;
    else if (Type == EType::Choice) value = std::clamp(std::round(value), 0.0, double(Options.empty() ? 0 : Options.size() - 1));
    else value = std::clamp(value, Min, Max);
    Set(value);
}
void FEditorSettings::Add(FSetting setting) {
    setting.Default = setting.Get();
    items.push_back(std::move(setting));
}
FSetting* FEditorSettings::Find(const std::string& name) {
    for (auto& item : items) if (item.Name == name) return &item;
    return nullptr;
}
std::vector<std::string> FEditorSettings::Categories() const {
    std::vector<std::string> names;
    for (const auto& item : items) if (!item.Hidden && std::find(names.begin(), names.end(), item.Category) == names.end()) names.push_back(item.Category);
    return names;
}
std::vector<const FSetting*> FEditorSettings::Search(const std::string& category, const std::string& text) const {
    std::vector<const FSetting*> found;
    const auto wanted = Lower(text);
    for (const auto& item : items) {
        if (item.Hidden) continue;
        if (wanted.empty() ? item.Category == category : Lower(item.Category + " " + item.Section + " " + item.Label + " " + item.Description).find(wanted) != std::string::npos) found.push_back(&item);
    }
    return found;
}
void FEditorSettings::ResetCategory(const std::string& category) {
    for (const auto& item : items) if (item.Category == category && !item.Hidden) item.Apply(item.Default);
}
bool FEditorSettings::Load(const std::string& path) {
    FJson json;
    if (!FJson::Load(path, json)) return false;
    for (const auto& item : items) {
        const auto& value = json[item.Name.c_str()];
        if (!item.Saved || value.Kind() != FJson::EKind::Number) continue;
        // Older versions saved a paused clock, freezing every subsequent play session.
        const double number = value.AsNumber();
        item.Apply(item.Name == "p.TimeScale" && number <= 0 ? item.Default : number);
    }
    return true;
}
bool FEditorSettings::Save(const std::string& path) const {
    auto json = FJson::Object();
    for (const auto& item : items) if (item.Saved && item.Name != "p.TimeScale" && !item.IsDefault()) json.Set(item.Name, item.Get());
    return Write(json, path);
}
bool FEditorSettings::SaveGame(const std::string& path) const {
    auto json = FJson::Object();
    for (const auto& item : items) if (item.Game) {
        const double value = item.Get();
        json.Set(item.Name, item.Name == "p.TimeScale" && value <= 0 ? item.Default : value);
    }
    return Write(json, path);
}
