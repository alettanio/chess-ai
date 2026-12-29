# BPP Studio: scene editing

- LMB: select the nearest mesh surface; Shift+LMB toggles selection; click empty space to clear.
- MMB drag: orbit; Shift+MMB drag: pan; wheel: zoom. Numpad 1/3/7: orient view, F or Numpad decimal: focus the selected object.
- G/R/S: translate/rotate/scale. X/Y/Z toggles an axis lock. Move the mouse; LMB/Enter confirms, RMB/Esc cancels.
- Shift+D duplicates the selection. Delete removes selected objects while retaining at least one. Ctrl+Z undoes and Ctrl+Shift+Z redoes edits.
- H hides the selection, Shift+H isolates it and Alt+H restores visibility. Numpad 5 toggles orthographic view.
- F5 toggles physics. Shift+F5 restores the snapshot taken when simulation started.
- A: select all; Alt+A: deselect; Shift+A: Add menu.
- Transform: click an X/Y/Z field, type a value, Enter commits and Esc cancels.
- File > Settings: camera sensitivity. Ctrl+S saves Engine/Content/Studio.scene. Ctrl+O replaces the active scene with that file.
- Orbit vertically through either pole. Home restores the initial editor view and keeps mouse sensitivity.
- G preserves camera-space depth. The active object follows the cursor in screen pixels. X/Y/Z explicitly constrain motion to a world axis.
- Add > Light offers Point Light, Warm and Cool. Add > Camera offers Standard, Wide and Telephoto. C hides light icons in camera preview.
- Add > Mesh: Cube, UV Sphere, Plane, Cylinder, Cone, Torus, Capsule. The scene supports up to 2048 objects.
- Content opens at Engine/Content. Show Engine switches to Engine, including assets. Only Content supports file operations in the browser. Refresh reloads external changes.
- The left pane shows the current path and child folders. The right pane groups matching .cpp and .hpp files into one C++ entry. Click to open the source in the system editor or Shift+click for the header.
- Right-click in Content to show actions in the drawer. Choose New C++ class or press Esc to return to the files. Use a unique C++ identifier starting with an ASCII letter. Right-click a pair to rename or remove it. Only the two files are updated. Review references in other files manually. Earlier copies go to build/Trash, which may be cleared when cleaning the build.
- HUD Editor tabs isolate menus and tool windows. Drag the background or Alt-drag a control to move a whole popup. Ctrl+S saves all layouts in hud.hud. Ctrl+Z and Ctrl+Shift+Z undo and redo entire drags. F4 previews hidden widgets on the HUD tab.

`bat.bat`: [0] build all, [12] tests, [9] SceneEditor.dll, [10] regenerate default HUD (overwrites the current hud.hud, so use only deliberately).

## C++ scripts

Close the app and build target 2 in bat.bat after changing code. The build compiles all .cpp files under Engine/Content recursively. Only put trusted source there. BppHeaderTool reads annotated classes using this syntax.

```cpp
#include "Core/Script.hpp"

BppClass()
class CameraRig : public BppScript {
public:
    BppFunction()
    void OnStart() override {}
    void OnUpdate(float dt) override {}
};
```

Each class needs a default constructor. The application creates one instance per class, assigns its scene pointer, calls OnStart once and OnUpdate each active frame. dt is measured in seconds and capped at 0.1. Include SceneEditor/SceneEditor.hpp in the source to access scene members. BppFunction() registers public void methods taking no arguments or a void* in BppClassRegistry. The annotation scanner does not expand macros or evaluate preprocessor conditions.
