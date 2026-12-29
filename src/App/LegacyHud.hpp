#pragma once
#include "Engine/Hud/WidgetLibrary.hpp"
#include <algorithm>
#include <map>
#include <set>

/*
 * .hud files saved before version 1707 had no classes. A page was a range of widget IDs, and files before
 * version 1706 stored a number for every action. This code runs only while such a file is opened: every range
 * becomes a class derived from UserWidget and every number becomes the name of a function.
 */
namespace LegacyHud {
struct Entry { uint32_t Id; const char* Function; };
constexpr Entry Actions[] = {
    {1, "Exit"}, {2, "Minimize"}, {3, "Maximize"}, {4, "ToggleFileMenu"}, {5, "ToggleAddMenu"}, {6, "OpenSettings"}, {7, "ToggleMeshMenu"},
    {8, "AddCube"}, {9, "AddSphere"}, {10, "AddPlane"}, {11, "ToggleDrawer"}, {12, "ParentFolder"}, {19, "ToggleEngineFolder"}, {20, "Rescan"},
    {23, "AddPointLight"}, {24, "AddCamera"}, {25, "TogglePlay"}, {26, "TogglePreview"}, {28, "PhysicsDemo"}, {31, "ToggleLightMenu"}, {32, "ToggleCameraMenu"},
    {33, "AddWarmLight"}, {34, "AddCoolLight"}, {35, "AddWideCamera"}, {36, "AddTeleCamera"}, {37, "AddCylinder"}, {38, "AddCone"}, {39, "AddTorus"},
    {40, "SaveScene"}, {41, "LoadScene"}, {402, "OpenImport"}, {403, "RemoveTexture"}, {404, "CloseWindow"}, {410, "OpenLibrary"}};
/** Pages of the old editor and the first ID of each. */
struct Page { uint32_t First, Count; const char* Name; const char* ClassName; };
constexpr Page Pages[] = {
    {2000, 20, "File", "FileMenu"}, {2020, 20, "Add", "AddMenu"}, {2040, 20, "Mesh", "MeshMenu"}, {2080, 20, "Light", "LightMenu"}, {2100, 20, "Camera", "CameraMenu"},
    {4000, 100, "Settings", "SettingsWindow"}, {4100, 100, "Import", "ImportWindow"}, {4200, 100, "Textures", "TextureWindow"}, {4300, 100, "Help", "HelpWindow"}, {4400, 100, "Scripts", "ScriptWindow"}};
constexpr uint32_t CustomFirst = 50000, CustomCount = 128, CustomStride = 100, OpenFirst = 1000;

/** @brief First ID of the page that owns an ID. 0 is the main page. */
inline uint32_t PageOf(uint32_t id) {
    if (id >= CustomFirst && id < CustomFirst + CustomCount * CustomStride) return id - (id - CustomFirst) % CustomStride;
    for (const auto& page : Pages) if (id >= page.First && id < page.First + page.Count) return page.First;
    return 0;
}
inline std::string CustomClass(uint32_t first) { return "CustomWindow" + std::to_string((first - CustomFirst) / CustomStride + 1); }

inline void Upgrade(BPP::FHudDocument& document) {
    using namespace BPP;
    auto& records = document.Records;
    if (!document.Classes.empty() || records.empty()) return;
    std::set<uint32_t> ids;
    uint32_t next = 1;
    for (const auto& record : records) { ids.insert(record.WidgetId); next = std::max(next, record.WidgetId + 1); }
    if (next < 100000) next = 100000;

    // Actions first. The argument of OpenWindow was the number of a page and is now the name of its class.
    for (auto& record : records) for (auto& binding : record.Events) {
        uint32_t window = UINT32_MAX;
        if (!binding.IsBound() && binding.LegacyId) {
            for (const auto& action : Actions) if (action.Id == binding.LegacyId) { binding.ClassName = "StudioUI"; binding.FunctionName = action.Function; binding.LegacyId = 0; break; }
            if (binding.LegacyId >= OpenFirst && binding.LegacyId < OpenFirst + CustomCount) { window = binding.LegacyId - OpenFirst; binding.LegacyId = 0; }
        }
        if (binding.ClassName == "StudioUI" && binding.FunctionName == "CloseTool") binding.FunctionName = "CloseWindow";
        if (binding.ClassName == "StudioUI" && binding.FunctionName == "OpenWindow" && !binding.Args.empty() && binding.Args[0].Type() != EBppType::String) window = uint32_t(std::max<int64_t>(0, binding.Args[0].AsInt()));
        if (window != UINT32_MAX) { binding.ClassName = "StudioUI"; binding.FunctionName = "OpenWindow"; binding.Args = {BppValue(CustomClass(CustomFirst + window * CustomStride))}; }
    }

    struct Root { uint32_t Id; bool Own; };
    std::map<uint32_t, Root> roots;
    std::vector<FHudSaveRecord> added;
    for (const auto& record : records) {
        const auto first = PageOf(record.WidgetId);
        if (roots.count(first)) continue;
        // Pages made with "+" already started with a UserWidget.
        const auto top = std::find_if(records.begin(), records.end(), [&](const auto& r) { return r.WidgetId == first && r.TypeMarker == 16; });
        const bool own = first && top != records.end();
        const uint32_t root = own ? first : next++;
        roots[first] = {root, own};
        if (!own) {
            FHudSaveRecord page;
            page.WidgetId = root;
            page.TypeMarker = 16;
            page.VisibilityState = Visibility::SelfHitTestInvisible;
            page.AnchorMax = {1, 1};
            page.Offsets = {};
            added.push_back(page);
            // The widgets of this page used the screen as their parent, which the canvas replaces.
            FHudSaveRecord canvas = page;
            canvas.WidgetId = next++;
            canvas.ParentId = root;
            canvas.TypeMarker = 1;
            added.push_back(canvas);
            roots[first].Id = canvas.WidgetId;
        }
        FWidgetBlueprint entry;
        entry.RootId = root;
        entry.Name = first ? "Window" : "HUD";
        entry.ClassName = first ? "" : "MainHud";
        for (const auto& page : Pages) if (page.First == first) { entry.Name = page.Name; entry.ClassName = page.ClassName; }
        if (first >= CustomFirst) { entry.ClassName = CustomClass(first); entry.Name = "Window " + std::to_string((first - CustomFirst) / CustomStride + 1); }
        document.Classes.push_back(std::move(entry));
    }
    for (auto& record : records) {
        const auto first = PageOf(record.WidgetId);
        const auto root = roots.at(first);
        if (root.Own && record.WidgetId == first) { record.ParentId = 0; if (record.VisibilityState == Visibility::Hidden) record.VisibilityState = Visibility::SelfHitTestInvisible; continue; }
        // Hidden belonged to closed pages. A page that does not exist needs no hidden widgets.
        if (first && !root.Own && record.VisibilityState == Visibility::Hidden) record.VisibilityState = record.TypeMarker == 5 ? Visibility::Visible : Visibility::HitTestInvisible;
        if (!ids.count(record.ParentId) || PageOf(record.ParentId) != first || record.ParentId == record.WidgetId || !record.ParentId) record.ParentId = root.Id;
    }
    records.insert(records.begin(), added.begin(), added.end());
}
}
