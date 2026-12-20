# BPP Chess AI / HUD engine

Windows/Vulkan engine with a small, clickable HUD editor.

## Source layout

```text
src/
├── App/                 application entry point and frame loop
├── Core/                Win32 platform, logging, math and assembly helpers
├── Engine/
│   ├── Engine.cpp       Vulkan device, resources and frame orchestration
│   ├── Renderer/
│   │   ├── SceneRenderer.cpp   depth-tested 3D/indirect rendering
│   │   └── HudRenderer.cpp     HUD pipeline recording
│   ├── Objects/         mesh and GPU buffer construction
│   ├── Hud/             binary HUD loader
│   └── fxaa.*           offscreen scene and FXAA passes
├── PWidget/             widget/layout and text engine (PWidget.dll)
├── PWidgetRenderer/     CPU HUD geometry (PWidgetRenderer.dll)
├── TextureEngine/       BC7 and texture loading (TextureEngine.dll)
└── HUDEditor/           clickable Win32 HUD editor
```

The old duplicate `Engine/Engine.cpp` and `objectsfiles` copies were removed;
the active implementations are the files listed above. Shader sources remain in
`src/shaders` because the engine loads them at runtime from that path.

## Build on Windows

Install NASM, MinGW-w64 `g++`, the Vulkan SDK, GLFW and shaderc, then run:

```bat
bat.bat
```

Useful menu choices:

- `8` — build `hudeditor.exe` and its required Core/PWidget/Renderer DLLs
- `0` — build all DLLs, `app.exe`, and `hudeditor.exe`
- `3 4 5 6 7` — build the engine modules

`VULKAN_SDK` must point to the Vulkan SDK. The other dependency paths are at the
top of `bat.bat`.

The editor can also be built directly after the required DLLs have been built:

```bat
g++ -std=c++17 -O3 -static-libgcc -static-libstdc++ -DBPP_ENGINE_EXPORTS -mwindows -Wl,--subsystem,windows src/HUDEditor/HudEditor.cpp src/Engine/Hud/hud.cpp -o hudeditor.exe -I"src" -I"third_party\glm" -L. -lPWidgetRenderer -lPWidget -lCore -luser32 -lgdi32 -lcomdlg32
```

## HUD editor

The editor opens a visible Win32 window and loads
`Engine/assets/hud/hud.hud` through the same `InitHud` parser used by the
engine. An empty or invalid file produces a status message and leaves a safe
blank document instead of failing to open the window.

The toolbar contains all 12 widget types, load, save, remove, clear and
properties actions. The dropdown and right-click menus measure their contents
and use the normal Arial font at 10 px. Left-clicking a widget starts dragging;
clicking empty canvas is a no-op. Right-clicking a widget opens its properties
and places **Usuń** at the bottom of the menu. Panels, buttons, check boxes and
string dropdowns can contain child widgets.

The properties window edits common transforms, colors and type-specific
settings. Event-capable widgets also have an event name and a function signature
such as `nazwafunckji(int a, int b)`. Parsing that signature creates default
value fields labelled `int a:` and `int b:`. Event metadata is stored in a
companion `<name>.hud.events` file so the HUD payload remains binary v1500.
The v1500 format does not serialize grid/box `DesiredSize`; for non-canvas
children the editor exposes the serialized render scale for size editing.

HUD and editor-preview text use `PWidget.dll`, `TextEngine.cpp` and
`PWidgetRenderer.dll` with `Engine/assets/Fonts/arial/ARIAL.TTF` (Windows Arial
is the fallback). Native Win32 property controls and owner-drawn menus also use
Arial 10 px. Target `[8]` builds `hudeditor.exe`, Core, PWidget,
PWidgetRenderer and the HUD parser without requiring Vulkan or Engine.dll.
Keep `Core.dll`, `PWidget.dll`, and `PWidgetRenderer.dll` next to
`hudeditor.exe`; the build statically links the MinGW runtime libraries. The
editor DLLs use only Win32 system libraries, not GLFW, Vulkan, or shaderc at
load time.

Startup writes `hudeditor.log` beside the executable (or in the temp directory
if that location is not writable) and mirrors messages to the Windows debugger.
The log records `WinMain`, DLL/UI initialization, font loading, HUD loading, and
fatal exceptions. A missing font is non-fatal: the editor continues with
fallback text measurements.

## Validation performed

The changed modules and the graphical HUD editor were cross-compiled for
Windows x64 and linked with Core, PWidget, and PWidgetRenderer. The editor PE
uses the Windows GUI subsystem and imports no Engine.dll/Vulkan dependency.
Native tests cover all 12 HUD widget types, nested button/dropdown children,
canvas/grid/box/scroll slots, empty and invalid files, function signatures,
colors, an editor `SaveHud` to engine `InitHud` roundtrip, widget-model
conversion/rebuild, and event-binding persistence. Interactive testing of the
actual window still requires a physical Windows desktop and the local runtime
assets.
