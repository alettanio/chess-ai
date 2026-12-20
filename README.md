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
g++ -std=c++17 -O3 -mwindows -Wl,--subsystem,windows src/HUDEditor/HudEditor.cpp -o hudeditor.exe -I"src" -I"third_party\glm" -L. -lPWidgetRenderer -lPWidget -lCore -luser32 -lgdi32 -lcomdlg32
```

## HUD editor

The editor opens a small Win32 window instead of a console menu. Click **Dodaj
widget** to open a dropdown containing all 12 widget types, including panels,
buttons, check boxes, text, images, lists, sliders, and progress bars. The
toolbar also provides save, remove, and clear actions. Left-clicking a check
box toggles it; right-click clears the current selection.

Widgets and the complete editor HUD are rendered through `PWidget.dll` and
`PWidgetRenderer.dll`. Text is rasterized by `TextEngine` using
`Engine/assets/Fonts/arial/ARIAL.TTF` (with the Windows Arial font as a fallback
when the project asset is absent). The editor uses the Core input queue for
mouse events and preserves the binary HUD v1500 record layout used by
`Engine/Hud/hud.cpp`.

## Validation performed

The changed modules and the graphical HUD editor were cross-compiled for
Windows x64 and linked with Core, PWidget, and PWidgetRenderer. The editor PE
uses the Windows GUI subsystem. Interactive testing with the project font and
on a physical Windows desktop still requires the local runtime assets.
