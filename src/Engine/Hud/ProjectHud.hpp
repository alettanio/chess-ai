#pragma once
#include "Core/Project.hpp"
#include "Core/Assets/Package.hpp"
#include <filesystem>

namespace BPP {
inline std::string ProjectHudFile() { return FProject::Get().Content("UI/ProjectHUD.hud"); }
inline std::string ProjectHudPackage() { return FProject::Get().Content("UI/ProjectHUD") + AssetExtension; }
inline bool IsProjectHud(const std::string& path) {
    return FProject::Get().IsOpen() && std::filesystem::absolute(std::filesystem::u8path(path)).lexically_normal() ==
        std::filesystem::u8path(ProjectHudFile()).lexically_normal();
}
inline const FAssetRecord* HudRecord(const FPackageReader& package) {
    const auto* record = package.Find("");
    return record && record->Type == EAssetType::Data && record->Meta == std::vector<uint8_t>{'H','U','D',1} ? record : nullptr;
}
inline bool PackProjectHud(const std::vector<uint8_t>& bytes, const std::string& target = ProjectHudPackage()) {
    FPackageReader old;
    if (std::filesystem::exists(std::filesystem::u8path(target)) && (!old.Open(target) || !HudRecord(old))) return false;
    FAssetRecord record;
    record.Name = "ProjectHUD";
    record.Type = EAssetType::Data;
    record.Meta = {'H','U','D',1};
    FPackageWriter package;
    package.Add(record, {bytes});
    return package.Save(target);
}
}
