#pragma once
/** Sizes of the main areas in pixels. The layout itself is stored in Engine/assets/hud/hud.hud. */
namespace EditorHud {
constexpr int TitleHeight = 36, ToolbarHeight = 42, TopHeight = TitleHeight + ToolbarHeight, StatusHeight = 24;
constexpr int ModeWidth = 126, EditWidth = 610;       ///< Button for Edit Mode and its toolbar in the viewport.
/** Order of the pages in the viewport. Only pages at or above an open window react to input. */
/** Smallest window of the editor in pixels. */
constexpr int MinWindowWidth = 760, MinWindowHeight = 480;
constexpr int MainLayer = 0, MenuLayer = 10, WindowLayer = 50;
}
