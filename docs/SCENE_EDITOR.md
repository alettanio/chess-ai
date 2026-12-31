# BPP Studio: scene editing

- LMB: select the nearest mesh surface; Shift+LMB toggles selection; click empty space to clear.
- MMB drag: orbit; Shift+MMB drag: pan; wheel: zoom. Numpad 1/3/7: orient view, F or Numpad decimal: focus the selected object.
- G/R/S: translate/rotate/scale. X/Y/Z toggles an axis lock. Move the mouse; LMB/Enter confirms, RMB/Esc cancels.
- Shift+D duplicates the selection. Delete removes selected objects while retaining at least one. Ctrl+Z undoes and Ctrl+Shift+Z redoes edits.
- H hides the selection, Shift+H isolates it and Alt+H restores visibility. Numpad 5 toggles orthographic view.
- F5 toggles physics. Shift+F5 restores the snapshot taken when simulation started.
- A: select all; Alt+A: deselect; Shift+A: Add menu.
- Transform: click an X/Y/Z field, type a value, Enter commits and Esc cancels.
- Settings has pages for saving, keys, viewport, rendering, physics, interface and performance. Key Bindings lists every action on the left and its key on the right; click the key and press a new one. Ctrl+S saves Engine/Content/Studio.scene. Ctrl+O replaces the active scene with that file.
- Orbit vertically through either pole. Home restores the initial editor view and keeps mouse sensitivity.
- G preserves camera-space depth. The active object follows the cursor in screen pixels. X/Y/Z explicitly constrain motion to a world axis.
- Add > Light offers Point Light, Warm and Cool. Add > Camera offers Standard, Wide and Telephoto. C hides light icons in camera preview.
- Add > Mesh: Cube, UV Sphere, Plane, Cylinder, Cone, Torus, Capsule. The scene supports up to 2048 objects.
- Content shows Content and Source of the open project. Engine files switches to Engine, including assets. Only the project supports file operations in the browser. Refresh reloads external changes.
- The folder list shows the current path and child folders. Matching .cpp and .hpp files are one C++ entry. Click to open the source in the system editor or Shift+click for the header.
- Right-click in Content to open the menu with file actions. Use a unique C++ identifier starting with an ASCII letter. Right-click a pair to rename or remove it. Only the two files are updated. Review references in other files manually. Earlier copies go to build/Trash, which may be cleared when cleaning the build.
- Every HUD Editor tab is a class deriving from UserWidget. "+" adds a class and saving creates its C++ files in Source/UI of the project. Ctrl+S writes two files: hud.hud for the engine and hud.names with the names for the editor. File > Save as writes any other pair; the engine loads every .hud file in Engine/assets/hud. Ctrl+Z and Ctrl+Shift+Z undo and redo entire drags. F4 shows hidden widgets.

`bat.bat`: [0] build all, [12] tests, [9] SceneEditor.dll, [10] regenerate default HUD (overwrites the current hud.hud, so use only deliberately).

## Edit Mode

Tab edits the vertices of the active mesh and Tab returns to whole objects. The session is one undo step of the scene; inside of it Ctrl+Z and Ctrl+Shift+Z have their own history. Physics must be stopped. Changing the object in Details, loading, adding or playing leaves Edit Mode and keeps the changes.

- 1/2/3: vertices, edges, faces. Click, Shift+click, drag a rectangle (Shift adds, Ctrl removes), Alt+click selects a loop, Ctrl+Alt+click a ring. A, Alt+A, Ctrl+I, L, Ctrl+L, Ctrl+Num+ and Ctrl+Num-. Hidden elements react only with X-ray (Alt+Z).
- G/R/S, E, I, Ctrl+B, Ctrl+R and Alt+S follow the mouse. X/Y/Z lock an axis, digits set an exact value, Enter or the left button confirms, Escape or the right button restores the mesh. The wheel changes the number of loop cuts or the radius of proportional editing (O).
- W subdivides, M opens the merge menu, F fills, J connects, X opens the delete menu, Ctrl+X dissolves, P separates, Shift+N repairs normals. The right button and Q open a menu with the rest.
- In Object Mode the right button or Q offers Join, Mirror, Copies in a row, Apply rotation and scale, Origin to the middle and Drop to the surface below.

`EditMesh` (SceneEditor/MeshEdit.hpp) holds polygons and has no connection to the interface. `Scene::Mesh(i)` returns the polygons of an object, `Scene::SetMesh(i, mesh)` replaces them together with bounds and collision. A mesh may use 65535 vertices after its hard edges and texture seams are split. Edited bodies collide as a box around their middle, or as a ball while they are still round. Scene files have version 2 with a MESHES part; version 1 still opens.

## C++ scripts

Close the app and build target 2 in bat.bat after changing code. The editor compiles all .cpp files under Source of the project recursively. Only put trusted source there. BppHeaderTool reads annotated classes using this syntax.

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
