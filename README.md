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

- `8` — build a self-contained `hudeditor.exe` without project DLL dependencies
- `0` — build all DLLs, `app.exe`, and `hudeditor.exe`
- `3 4 5 6 7` — build the engine modules

`VULKAN_SDK` must point to the Vulkan SDK. The other dependency paths are at the
top of `bat.bat`.

The editor can also be built directly as a standalone executable:

```bat
set "hudeditor_files=src/HUDEditor/HudEditor.cpp src/Engine/Hud/hud.cpp src/PWidget/Pannels.cpp src/PWidget/TextEngine.cpp src/PWidgetRenderer/PWidgetRenderer.cpp src/Core/winApi32.cpp src/Core/Logger/Logger.cpp src/Core/Functions.cpp src/Core/Events/Events.cpp"
g++ -std=c++17 -O3 -static-libgcc -static-libstdc++ -DBPP_HUD_EDITOR_STANDALONE -DBPP_CORE_EXPORTS -DBUILD_PANNELS_DLL -DBPP_PWIDGET_RENDERER_EXPORTS -DBPP_ENGINE_EXPORTS -mwindows -Wl,--subsystem,windows %hudeditor_files% -o hudeditor.exe -I"src" -I"include" -I"third_party\glm" -luser32 -lgdi32 -lcomdlg32 -lkernel32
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

HUD and editor-preview text use `TextEngine.cpp` and `PWidgetRenderer.cpp`
with `Engine/assets/Fonts/arial/ARIAL.TTF` (Windows Arial is the fallback).
Native Win32 property controls and owner-drawn menus also use Arial 10 px.
Target `[8]` compiles the editor, HUD parser, widgets, renderer and required
Core code into a standalone `hudeditor.exe`, without requiring project DLLs,
Vulkan or Engine.dll. The executable statically links the MinGW runtime and
needs only Windows system DLLs. Other build targets still use the Core,
PWidget and PWidgetRenderer DLLs.

Startup initializes `Core/Logger/Logger.cpp` and writes a fresh `hudeditor.log` beside
the executable (or in the working directory if that location is not writable).
Messages are also mirrored to the Windows debugger. Only key `CreateUi` stages
and errors are logged, including font/HUD failures and fatal exceptions. A
missing font is non-fatal: the editor continues with fallback text measurements.

## Validation performed

The standalone HUD editor and the separate DLL modules were cross-compiled for
Windows x64. The editor PE uses the Windows GUI subsystem and imports no
Core/PWidget/PWidgetRenderer/Engine DLL or Vulkan dependency. A native ASan/UBSan
test of the `CreateUi` widget-creation sequence also passed.
Native tests cover all 12 HUD widget types, nested button/dropdown children,
canvas/grid/box/scroll slots, empty and invalid files, function signatures,
colors, an editor `SaveHud` to engine `InitHud` roundtrip, widget-model
conversion/rebuild, and event-binding persistence. Interactive testing of the
actual window still requires a physical Windows desktop and the local runtime
assets.
