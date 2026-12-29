#pragma once
#include <cstdint>
namespace EditorHud {
    // Widget IDs below only locate widgets whose text or visibility changes. Commands are functions of StudioUI.
    constexpr uint32_t TopFile=20, TopAdd=22, Status=30, Fps=31, SceneCount=32, TransformName=33;
    constexpr uint32_t ObjectRowBase=1000, FieldRowBase=1100, EntryRowBase=1200;
    constexpr uint32_t Path=41, Page=42, ObjectPage=43, Sensitivity=44;
    constexpr uint32_t FileFirst=2000, FileLast=2019, AddFirst=2020, AddLast=2039, MeshFirst=2040, MeshLast=2059, SettingsFirst=2060, SettingsLast=2079;
    constexpr uint32_t LightFirst=2080, LightLast=2099, CameraFirst=2100, CameraLast=2119;
    constexpr uint32_t DrawerFirst=3000, DrawerLast=3099;
    constexpr int ObjectRows=5, EntryRows=6;
    constexpr int TitleHeight=28, StatusHeight=22, PanelWidth=252, DrawerHeight=192, FolderRows=5;
    constexpr uint32_t FolderRowBase=3040;
}
