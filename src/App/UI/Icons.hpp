#pragma once
/** Names of pictures in Engine/assets/icons. Give them to the Icon property of an Image or a Button, not to a text. */
namespace Icon {
constexpr const char *Save = "save", *Open = "open", *Undo = "undo", *Redo = "redo", *Move = "move", *Rotate = "rotate", *Scale = "scale", *Snap = "snap",
    *Play = "play", *Pause = "pause", *Stop = "stop", *Camera = "camera", *Light = "light", *Mesh = "mesh", *Settings = "settings", *Help = "help", *Add = "add",
    *Close = "close", *Minimize = "minimize", *Maximize = "maximize", *Restore = "restore", *Search = "search", *Refresh = "refresh", *Up = "arrow_up", *Folder = "folder",
    *Code = "code", *File = "file", *Picture = "picture", *Delete = "delete", *Rename = "rename", *Hidden = "hidden", *Eye = "eye", *Keyboard = "keyboard", *Gamepad = "gamepad",
    *Import = "import", *Sound = "sound", *Monitor = "monitor", *Speed = "speed", *Physics = "physics", *Layout = "layout", *Reset = "reset", *Right = "chevron_right", *Console = "console",
    *Scene = "scene", *Exit = "exit", *Drawer = "drawer", *Details = "details", *Rope = "rope",
    // Edit mode
    *EditMode = "edit_mode", *Vertex = "vertex", *Edge = "edge", *Face = "face", *Extrude = "extrude", *Inset = "inset", *Bevel = "bevel", *LoopCut = "loop_cut",
    *Subdivide = "subdivide", *Merge = "merge", *Fill = "fill", *Dissolve = "dissolve", *FlipNormals = "flip_normals", *Smooth = "smooth", *Proportional = "proportional", *XRay = "xray",
    // Shapes and lights
    *Cube = "cube", *Sphere = "sphere", *Plane = "plane", *Cylinder = "cylinder", *Cone = "cone", *Torus = "torus", *Capsule = "capsule", *Sun = "sun",
    *CameraWide = "camera_wide", *CameraTele = "camera_tele",
    // Other
    *Step = "step", *Shading = "shading", *Texture = "texture", *NewFolder = "new_folder", *Edit = "edit", *Copy = "copy", *Paste = "paste", *Cut = "cut", *Export = "export",
    *Link = "link", *Lock = "lock", *Unlock = "unlock", *Check = "check", *Info = "info", *Success = "success", *Warning = "warning", *Error = "error", *Progress = "progress",
    *Down = "arrow_down", *Left = "arrow_left", *Next = "arrow_right", *Home = "home", *Star = "star", *Grid = "grid", *Focus = "focus", *Select = "select",
    *Filter = "filter", *List = "list", *Menu = "menu", *More = "more", *Chart = "chart",
    // Areas
    *Expand = "chevron_down", *SplitVertical = "split_vertical", *SplitHorizontal = "split_horizontal", *Swap = "swap", *Float = "float",
    // Details panel. Pictures of modifiers are named in SceneEditor/Modifiers.cpp.
    *Modifier = "modifier", *World = "world", *Material = "material", *BodyDynamic = "body_dynamic", *BodyStatic = "body_static", *Trigger = "body_trigger", *Character = "character";
}
