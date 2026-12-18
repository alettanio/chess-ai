# BPP Chess AI / HUD engine

Windows/Vulkan engine with a small, standalone HUD editor.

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
└── HUDEditor/           standalone HUD editor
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

- `8` — build only `hudeditor.exe` (standalone; no Vulkan/DLL required)
- `0` — build all DLLs, `app.exe`, and `hudeditor.exe`
- `3 4 5 6 7` — build the engine modules

`VULKAN_SDK` must point to the Vulkan SDK. The other dependency paths are at the
top of `bat.bat`.

The editor can also be built directly:

```bat
g++ -std=c++17 -O3 src/HUDEditor/HudEditor.cpp -o hudeditor.exe
```

For an optional Engine-backed tree verification, compile with
`BPP_HUDEDITOR_WITH_ENGINE` and link the engine modules. The normal executable
only needs the C++ runtime and validates the HUD container without loading the
Vulkan engine.

## HUD editor

The editor supports adding/removing widgets, displaying the hierarchy, saving
binary HUD v1500 files, and checking a file header. It uses the same record
layout as `Engine/Hud/hud.cpp`.

## Validation performed

The source modules were compiled as Windows objects with a MinGW-targeted
compiler. The HUD editor was also compiled as a Windows PE executable and its
add/save/header-check flow was exercised. A physical GPU/runtime test still
requires the Windows Vulkan dependencies and a GPU.
