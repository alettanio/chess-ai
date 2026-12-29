#pragma once
#include "Engine/Hud/hud.hpp"
#include <algorithm>

/*
 * .hud files saved before version 1706 stored a number for every action. This table is used only while
 * such a file is opened: it writes the function name into the binding, and the next save keeps the name.
 */
namespace LegacyHudActions {
struct Entry { uint32_t Id; const char* Function; };
constexpr Entry Single[] = {
    {1, "Exit"}, {2, "Minimize"}, {3, "Maximize"}, {4, "ToggleFileMenu"}, {5, "ToggleAddMenu"}, {6, "OpenSettings"}, {7, "ToggleMeshMenu"},
    {8, "AddCube"}, {9, "AddSphere"}, {10, "AddPlane"}, {11, "ToggleDrawer"}, {12, "ParentFolder"}, {13, "PreviousEntries"}, {14, "NextEntries"},
    {15, "PreviousObjects"}, {16, "NextObjects"}, {17, "SensitivityDown"}, {18, "SensitivityUp"}, {19, "ToggleEngineFolder"}, {20, "Rescan"},
    {21, "PreviousFolders"}, {22, "NextFolders"}, {23, "AddPointLight"}, {24, "AddCamera"}, {25, "TogglePlay"}, {26, "TogglePreview"},
    {27, "CycleBodyMode"}, {28, "PhysicsDemo"}, {29, "Less"}, {30, "More"}, {31, "ToggleLightMenu"}, {32, "ToggleCameraMenu"}, {33, "AddWarmLight"},
    {34, "AddCoolLight"}, {35, "AddWideCamera"}, {36, "AddTeleCamera"}, {37, "AddCylinder"}, {38, "AddCone"}, {39, "AddTorus"}, {40, "SaveScene"},
    {41, "LoadScene"}, {400, "ShowDetails"}, {401, "ShowTextures"}, {402, "OpenImport"}, {403, "RemoveTexture"}, {404, "CloseTool"},
    {405, "StartSearch"}, {406, "ShowFirstTab"}, {407, "ShowSecondTab"}, {408, "PreviousToolPage"}, {409, "NextToolPage"}, {410, "OpenLibrary"}};
struct Range { uint32_t First, Count; const char* Function; };
/** Numbered rows became one function with the row as its argument. */
constexpr Range Rows[] = {{50, 5, "OpenFolder"}, {100, 5, "SelectObjectRow"}, {200, 9, "EditField"}, {300, 6, "OpenEntry"}, {420, 6, "SelectToolRow"}, {1000, 128, "OpenWindow"}};

inline bool Resolve(uint32_t id, BPP::FHudEventBinding& binding) {
    for (const auto& entry : Single) if (entry.Id == id) {
        binding.ClassName = "StudioUI";
        binding.FunctionName = entry.Function;
        binding.Args.clear();
        binding.LegacyId = 0;
        return true;
    }
    for (const auto& range : Rows) if (id >= range.First && id < range.First + range.Count) {
        binding.ClassName = "StudioUI";
        binding.FunctionName = range.Function;
        binding.Args = {BppValue(int32_t(id - range.First))};
        binding.LegacyId = 0;
        return true;
    }
    return false;
}
/** @return Number of converted bindings. Unknown numbers stay visible in HudEditor as unbound. */
inline int Upgrade(std::vector<BPP::FHudSaveRecord>& records) {
    int converted = 0;
    for (auto& record : records) for (auto& binding : record.Events)
        if (!binding.IsBound() && binding.LegacyId) converted += Resolve(binding.LegacyId, binding);
    return converted;
}
}
