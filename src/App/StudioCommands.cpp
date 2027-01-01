// Every shortcut and every option of the editor. The settings window is built from these two lists.
#include "SceneEditor/Bodies.hpp"
#include "Engine/Renderer/ViewModes.hpp"
#include "App/StudioUI.hpp"
#include "App/Areas.hpp"
#include "App/EditorHud.hpp"
#include "Core/Reflection.hpp"
#include "Core/Systems/Console.hpp"
#include <algorithm>
using namespace BPP;
using namespace BPP::SceneEditor;

// ---- Shortcuts -------------------------------------------------------------
void StudioUI::MapCommands() {
    enum EWhen { Always, WhenIdle, InView, WhileMoving, OnlyObjects, InViewOrOutliner };
    const auto map = [this](const char* name, const char* category, const char* label, const char* chord, EWhen when, std::function<void()> run, std::function<bool()> checked = {}, bool repeat = false) {
        Slate::FUICommand command;
        command.Name = name;
        command.Category = category;
        command.Label = label;
        command.DefaultChord = command.Chord = Slate::FKeyChord::Parse(chord);
        // X moves an object along one axis only while it is being moved, so it may mean something else at other times.
        command.Context = when == WhileMoving ? "Moving" : "Editor";
        command.Execute = std::move(run);
        command.IsChecked = std::move(checked);
        command.Repeatable = repeat;
        if (when == WhenIdle) command.CanExecute = [this] { return Idle(); };
        if (when == InView || when == InViewOrOutliner) command.CanExecute = [this, when] {
            if (!Idle() || scene.preview >= 0) return false;
            const auto [x, y] = GetMousePosition();
            return InViewport({x, y}) || (when == InViewOrOutliner && !edit.Active() && areas &&
                areas->EditorOf(areas->AreaAt(UiMouse())) == "Outliner");
        };
        if (when == WhileMoving) command.CanExecute = [this] { return Moving(); };
        if (when == OnlyObjects) command.CanExecute = [this] { const auto [x, y] = GetMousePosition(); return Idle() && !edit.Active() && scene.preview < 0 && InViewport({x, y}); };
        commands.Map(std::move(command));
    };
    const auto call = [this](void (StudioUI::*function)()) { return [this, function] { (this->*function)(); }; };

    map("Scene.Save", "Scene", "Save level", "Ctrl+S", WhenIdle, call(&StudioUI::SaveScene));
    map("Scene.New", "Scene", "New level", "Ctrl+N", WhenIdle, call(&StudioUI::NewLevel));
    map("Scene.Documents", "Scene", "Levels and prefabs", "Ctrl+Shift+N", WhenIdle, call(&StudioUI::OpenDocuments));
    map("Scene.Next", "Scene", "Next open level", "Ctrl+Tab", WhenIdle, call(&StudioUI::NextDocument));
    map("Scene.Close", "Scene", "Close the level", "Ctrl+W", WhenIdle, call(&StudioUI::CloseDocument));
    map("Scene.SaveAll", "Scene", "Save everything", "Ctrl+Alt+S", WhenIdle, call(&StudioUI::SaveEverything));
    map("Project.Copies", "Scene", "Copies of the project", "", WhenIdle, call(&StudioUI::OpenProjectCopies));
    map("Project.Check", "Scene", "Check the assets", "", WhenIdle, call(&StudioUI::CheckAssets));
    map("Scene.Copies", "Scene", "Copies of the editor", "", WhenIdle, call(&StudioUI::OpenBackups));
    map("Prefab.Edit", "Object", "Edit the prefab", "Ctrl+Shift+E", WhenIdle, call(&StudioUI::EditPrefab));
    map("Scene.SaveAs", "Scene", "Save level as", "Ctrl+Shift+S", WhenIdle, call(&StudioUI::SaveSceneAs));
    map("Scene.Open", "Scene", "Open saved level", "Ctrl+O", WhenIdle, call(&StudioUI::LoadScene));
    map("Project.Open", "Project", "Projects", "Ctrl+Shift+O", WhenIdle, call(&StudioUI::OpenProjects));
    map("Project.Game", "Project", "Game settings", "", WhenIdle, call(&StudioUI::OpenGameSettings));
    map("Project.Play", "Project", "Play in own window", "Alt+P", WhenIdle, call(&StudioUI::PlayGame));
    map("Edit.Undo", "Scene", "Undo", "Ctrl+Z", WhenIdle, call(&StudioUI::Undo), {}, true);
    map("Edit.Redo", "Scene", "Redo", "Ctrl+Shift+Z", WhenIdle, call(&StudioUI::Redo), {}, true);
    map("Edit.RedoSecond", "Scene", "Redo (second key)", "Ctrl+Y", WhenIdle, call(&StudioUI::Redo), {}, true);
    map("Scene.Add", "Scene", "Open the add menu", "Shift+A", InView, [this] { if (edit.Active()) return; ToggleMenuAtMouse("AddMenu"); });
    struct FAdd { const char *name, *label; void (StudioUI::*run)(); };
    for (const auto& add : {FAdd{"Cube", "Add cube", &StudioUI::AddCube}, {"Sphere", "Add sphere", &StudioUI::AddSphere}, {"Plane", "Add plane", &StudioUI::AddPlane}, {"Cylinder", "Add cylinder", &StudioUI::AddCylinder},
            {"Cone", "Add cone", &StudioUI::AddCone}, {"Torus", "Add torus", &StudioUI::AddTorus}, {"Capsule", "Add capsule", &StudioUI::AddCapsule}, {"PointLight", "Add point light", &StudioUI::AddPointLight},
            {"SpotLight", "Add spot light", &StudioUI::AddSpotLight}, {"AreaLight", "Add area light", &StudioUI::AddAreaLight}, {"Camera", "Add camera", &StudioUI::AddCamera}, {"Landscape", "Add landscape", &StudioUI::AddLandscape},
            {"Plants", "Add plants", &StudioUI::AddPlants}, {"Path", "Add path or road", &StudioUI::AddPath}})
        map((std::string("Add.") + add.name).c_str(), "Add", add.label, "", OnlyObjects, call(add.run));

    map("Selection.All", "Selection", "Select all", "A", InView, call(&StudioUI::SelectAll));
    map("Selection.None", "Selection", "Select nothing", "Alt+A", InView, call(&StudioUI::DeselectAll));
    map("Selection.Duplicate", "Selection", "Duplicate", "Shift+D", InView, call(&StudioUI::Duplicate));
    map("Selection.Delete", "Selection", "Delete", "Delete", InViewOrOutliner, call(&StudioUI::DeleteSelection));
    map("Selection.Hide", "Selection", "Hide selection", "H", OnlyObjects, call(&StudioUI::HideSelection));
    map("Selection.HideOthers", "Selection", "Hide everything else", "Shift+H", OnlyObjects, call(&StudioUI::HideOthers));
    map("Selection.ShowAll", "Selection", "Show all hidden objects", "Alt+H", InView, call(&StudioUI::ShowAll));
    map("Selection.Focus", "Selection", "Focus on selection", "F", InView, call(&StudioUI::FocusSelection));
    map("Selection.FocusSecond", "Selection", "Focus on selection (second key)", "NumDecimal", InView, call(&StudioUI::FocusSelection));

    map("Transform.Move", "Transform", "Move", "G", InView, call(&StudioUI::MoveTool), [this] { return scene.mode == Transform::Move || edit.Tool() == ETool::Move; });
    map("Transform.Rotate", "Transform", "Rotate", "R", InView, call(&StudioUI::RotateTool), [this] { return scene.mode == Transform::Rotate || edit.Tool() == ETool::Rotate; });
    map("Transform.Scale", "Transform", "Scale", "S", InView, call(&StudioUI::ScaleTool), [this] { return scene.mode == Transform::Scale || edit.Tool() == ETool::Scale; });
    map("Transform.Snap", "Transform", "Toggle snapping", "Shift+Tab", WhenIdle, call(&StudioUI::ToggleSnap), [this] { return scene.snap; });
    map("Snap.Menu", "Transform", "Snapping menu", "Shift+S", InView, call(&StudioUI::OpenSnapMenu));
    map("Transform.ClearLocation", "Transform", "Reset location", "Alt+G", OnlyObjects, [this] { scene.ClearTransform(Transform::Move); dirty = true; });
    map("Transform.ClearRotation", "Transform", "Reset rotation", "Alt+R", OnlyObjects, [this] { scene.ClearTransform(Transform::Rotate); dirty = true; });
    map("Transform.ClearScale", "Transform", "Reset scale", "Alt+S", OnlyObjects, [this] { scene.ClearTransform(Transform::Scale); dirty = true; });
    const char* axes[] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i) map((std::string("Transform.Axis") + axes[i]).c_str(), "Transform", (std::string("While moving: only along ") + axes[i]).c_str(), axes[i], WhileMoving, [this, i] { ConstrainAxis(i); });
    for (int i = 0; i < 3; ++i) map((std::string("Transform.Without") + axes[i]).c_str(), "Transform", (std::string("While moving: everywhere except ") + axes[i]).c_str(), (std::string("Shift+") + axes[i]).c_str(), WhileMoving, [this, i] { ConstrainAxis(i + 3); });

    map("Play.Toggle", "Play", "Play or pause", "F5", WhenIdle, call(&StudioUI::TogglePlay), [this] { return scene.playing; });
    map("Play.Stop", "Play", "Stop and restore the scene", "Shift+F5", WhenIdle, call(&StudioUI::StopPlay));
    map("Play.Step", "Play", "Advance one frame", "F6", WhenIdle, call(&StudioUI::StepPlay), {}, true);
    map("Play.Reload", "Play", "Build the scripts", "Ctrl+Alt+F11", WhenIdle, call(&StudioUI::ReloadScripts));

    constexpr float turn = .26179939f, half = 3.14159265f;
    map("Camera.Preview", "Camera", "Look through a scene camera", "C", WhenIdle, call(&StudioUI::TogglePreview), [this] { return scene.preview >= 0; });
    map("Camera.PreviewSecond", "Camera", "Look through a scene camera (second key)", "Num0", WhenIdle, call(&StudioUI::TogglePreview));
    map("Camera.Reset", "Camera", "Reset view", "Home", WhenIdle, call(&StudioUI::ResetView));
    map("Camera.FrameAll", "Camera", "Show all objects", "Shift+Home", WhenIdle, call(&StudioUI::FrameAll));
    map("Camera.Ortho", "Camera", "Perspective or orthographic", "Num5", InView, call(&StudioUI::ToggleOrtho), [this] { return scene.camera.ortho; });
    map("Camera.Front", "Camera", "Front view", "Num1", InView, [this] { Align(1); });
    map("Camera.Right", "Camera", "Right view", "Num3", InView, [this] { Align(3); });
    map("Camera.Top", "Camera", "Top view", "Num7", InView, [this] { Align(7); });
    map("Camera.Opposite", "Camera", "Opposite side", "Num9", InView, [this] { TurnCamera(half, -2 * scene.camera.pitch); });
    map("Camera.TurnLeft", "Camera", "Turn left", "Num4", InView, [this] { TurnCamera(-turn, 0); }, {}, true);
    map("Camera.TurnRight", "Camera", "Turn right", "Num6", InView, [this] { TurnCamera(turn, 0); }, {}, true);
    map("Camera.TurnUp", "Camera", "Turn up", "Num8", InView, [this] { TurnCamera(0, turn); }, {}, true);
    map("Camera.TurnDown", "Camera", "Turn down", "Num2", InView, [this] { TurnCamera(0, -turn); }, {}, true);

    map("View.Colliders", "Interface", "Show colliders", "Alt+C", WhenIdle, [this] { physicsView ^= ShowColliders; dirty = true; }, [this] { return (physicsView & ShowColliders) != 0; });
    map("View.Navigation", "Interface", "Show the navigation mesh", "Alt+N", WhenIdle, [this] { physicsView ^= ShowNavigation; dirty = true; }, [this] { return (physicsView & ShowNavigation) != 0; });
    map("View.Characters", "Interface", "Show paths and senses", "", WhenIdle, [this] { physicsView = physicsView & (ShowPaths | ShowSenses) ? physicsView & ~uint32_t(ShowPaths | ShowSenses) : physicsView | ShowPaths | ShowSenses; dirty = true; }, [this] { return (physicsView & (ShowPaths | ShowSenses)) != 0; });
    map("View.Physics", "Interface", "Physics debugger", "", WhenIdle, call(&StudioUI::OpenPhysicsViews), [this] { return physicsView != 0; });
    map("View.Bones", "Interface", "Show bones", "Alt+B", WhenIdle, [this] { physicsView ^= ShowBones; dirty = true; }, [this] { return (physicsView & ShowBones) != 0; });
    const char* kinds[]{"Only select", "Handles for moving", "Handles for rotating", "Handles for scaling"}, *kindNames[]{"Gizmo.None", "Gizmo.Move", "Gizmo.Rotate", "Gizmo.Scale"};
    for (int i = 0; i < 4; ++i) map(kindNames[i], "Transform", kinds[i], ("Alt+" + std::to_string(i + 1)).c_str(), WhenIdle, [this, i] { SetGizmo(i); }, [this, i] { return int(scene.gizmo) == i; });
    map("Gizmo.Options", "Transform", "Handles, axes and pivot", "Alt+Q", WhenIdle, call(&StudioUI::OpenTransformOptions));
    map("Gizmo.Space", "Transform", "Next kind of axes", "Alt+X", WhenIdle, call(&StudioUI::CycleSpace));
    map("Gizmo.Pivot", "Transform", "Next kind of pivot", "Alt+W", WhenIdle, call(&StudioUI::CyclePivot));
    map("Gizmo.PivotHere", "Transform", "Put the pivot here", "Alt+Shift+W", WhenIdle, call(&StudioUI::PivotHere));
    map("View.Modes", "Interface", "Kinds of view", "Alt+Shift+V", WhenIdle, call(&StudioUI::OpenViewModes), [this] { return viewMode != 0; });
    map("View.Frame", "Interface", "Shape of the picture", "", WhenIdle, call(&StudioUI::OpenFrameShapes), [this] { return frameShape != 0; });
    map("View.Grid", "Interface", "Grid", "Alt+Shift+G", WhenIdle, [this] { showGrid = !showGrid; SettingsChanged(); dirty = true; }, [this] { return showGrid; });
    map("View.SafeFrames", "Interface", "Safe frames", "", WhenIdle, [this] { safeFrames = !safeFrames; SettingsChanged(); dirty = true; }, [this] { return safeFrames; });
    map("View.Ruler", "Interface", "Ruler", "Alt+Shift+M", WhenIdle, call(&StudioUI::ToggleRuler), [this] { return measuring; });
    map("View.Commands", "Interface", "Search all commands", "F3", WhenIdle, call(&StudioUI::OpenCommandPalette));
    map("View.CommandsSecond", "Interface", "Search all commands (second key)", "Ctrl+Shift+Space", WhenIdle, call(&StudioUI::OpenCommandPalette));
    map("View.Side", "Interface", "Panel of the view: near, far and zoom", "N", InView, call(&StudioUI::ToggleViewPanel), [this] { return viewPanel; });
    map("View.ModesSecond", "Interface", "Kinds of view (second key)", "Z", InView, call(&StudioUI::OpenViewModes));
    map("Object.Lock", "Object", "Lock or unlock", "Alt+L", WhenIdle, call(&StudioUI::ToggleLock));
    map("Object.Folder", "Object", "Put into a folder", "Alt+F", WhenIdle, call(&StudioUI::MoveToFolder));
    map("Object.CopyProperties", "Object", "Copy properties", "Ctrl+Alt+C", WhenIdle, call(&StudioUI::CopyProperties));
    map("Object.PasteProperties", "Object", "Paste properties", "Ctrl+Alt+V", WhenIdle, call(&StudioUI::PasteProperties));
    map("Object.ResetProperties", "Object", "Reset properties", "", WhenIdle, call(&StudioUI::ResetProperties));
    map("Edit.History", "Scene", "History", "Ctrl+H", WhenIdle, call(&StudioUI::OpenHistory));
    map("View.Mode", "Interface", "Lit, unlit or normals", "Alt+V", WhenIdle, call(&StudioUI::CycleViewMode), [this] { return viewMode != 0; });
    map("View.Drawer", "Interface", "Show or hide content", "Shift+Space", WhenIdle, call(&StudioUI::ToggleDrawer), [this] { return areas->IsShown("Content"); });
    map("View.Settings", "Interface", "Settings", "Ctrl+Comma", WhenIdle, call(&StudioUI::OpenSettings));
    map("View.Keys", "Interface", "Key bindings", "Ctrl+K", WhenIdle, call(&StudioUI::OpenKeyBindings));
    map("View.Textures", "Interface", "Textures", "Ctrl+T", WhenIdle, call(&StudioUI::OpenLibrary));
    map("View.Import", "Interface", "Import a model, picture or sound", "Ctrl+I", WhenIdle, call(&StudioUI::OpenImport));
    map("Scene.Export", "Scene", "Export", "Ctrl+E", WhenIdle, call(&StudioUI::OpenExport));
    map("Object.Group", "Object", "Group", "Ctrl+G", WhenIdle, call(&StudioUI::GroupSelection));
    map("Object.Parent", "Object", "Attach to the active object", "Ctrl+P", WhenIdle, call(&StudioUI::ParentSelection));
    map("Object.Unparent", "Object", "Detach from the parent", "Ctrl+Shift+P", WhenIdle, call(&StudioUI::UnparentSelection));
    map("Object.Children", "Object", "Select the children too", "Shift+G", InView, call(&StudioUI::SelectChildren));
    map("Object.Prefab", "Object", "Save as prefab", "", WhenIdle, call(&StudioUI::SavePrefab));
    map("Object.Ungroup", "Object", "Dissolve the group", "Ctrl+Shift+G", WhenIdle, call(&StudioUI::UngroupSelection));
    map("View.Help", "Interface", "Help", "F1", WhenIdle, call(&StudioUI::OpenHelp));
    map("View.Profiler", "Interface", "Frame times", "Shift+F3", Always, call(&StudioUI::ToggleProfiler), [this] { return profiler.IsVisible(); });
    map("View.Console", "Interface", "Console", "", Always, call(&StudioUI::ToggleConsole), [this] { return console.IsOpen(); });
    map("Window.Exit", "Interface", "Close the program", "", Always, call(&StudioUI::Exit));

    map("Joint.Ball", "Joints", "Ball joint", "Ctrl+Alt+B", WhenIdle, call(&StudioUI::ConnectBall));
    map("Joint.Hinge", "Joints", "Hinge", "Ctrl+Alt+H", WhenIdle, call(&StudioUI::ConnectHinge));
    map("Joint.Fixed", "Joints", "Fixed joint", "Ctrl+Alt+F", WhenIdle, call(&StudioUI::ConnectFixed));
    map("Joint.Rope", "Joints", "Rope", "Ctrl+Alt+R", WhenIdle, call(&StudioUI::ConnectRope));
    map("Joint.Remove", "Joints", "Remove joints", "Ctrl+Alt+X", WhenIdle, call(&StudioUI::Disconnect));

    MapEditCommands();
    areas->MapCommands(commands);
    commands.AddToConsole();
    for (const auto& entry : commands.All()) consoleCommands.push_back(entry.first);
    slate.OnDropOutside = [this](const FDragDropOperation& operation, FVector2D place) { if (operation.Type == "Asset") DropAsset(operation.Payload, {place.X, place.Y}); };
    slate.OnUnhandledKey = [this](const FKeyEvent& event) { return HandleKey(event); };

    // Every function that a button can call is a console command as well.
    const auto* type = BppClassRegistry::Get().FindClass("StudioUI");
    if (!type) return;
    for (const auto& entry : type->Functions) {
        const BppFunction& function = entry.Value;
        const auto name = "Studio." + entry.Key;
        std::string help;
        if (const auto* tip = function.Meta.Find("Tooltip")) help = *tip;
        for (const auto& p : function.Params) help += (help.empty() ? "" : "  ") + ("<" + p.Name + ">");
        FConsole::Get().Command(name, help, [this, &function, name](const FConsole::FArguments& arguments) {
            if (arguments.size() < function.Params.size()) { FConsole::Get().Print(name + " needs " + std::to_string(function.Params.size()) + " value(s): " + FConsole::Get().HelpFor(name)); return; }
            std::vector<BppValue> values;
            for (size_t i = 0; i < function.Params.size(); ++i) values.push_back(BppValue::Parse(function.Params[i].Type, arguments[i]));
            function.Call(this, values.data(), values.size());
        });
        consoleCommands.push_back(name);
    }
}

// ---- Options ---------------------------------------------------------------
void StudioUI::MapSettings() {
    // Rows of the game itself come from Runtime/GameSettings.cpp, so the finished game knows them too.
    FSettingBuilder rows(settings);
    const auto begin = [&](const char* category, const char* section) { rows.Begin(category, section); };
    const auto toggle = [&](auto&&... row) { rows.Toggle(row...); };
    const auto numberOf = [&](auto&&... row) { rows.NumberOf(row...); };
    const auto number = [&](auto&&... row) { rows.Number(row...); };
    const auto integer = [&](auto&&... row) { rows.Integer(row...); };
    const auto choice = [&](const char* name, const char* label, const char* description, std::vector<std::string> options, std::function<double()> get, std::function<void(double)> set) { rows.Choice(name, label, description, std::move(options), std::move(get), std::move(set)); };
    const auto variable = [&](auto&&... row) { rows.Variable(row...); };

    begin("General", "Saving");
    toggle("General.Autosave", "Copies of changes", "Keeps the last three copies of every changed level in Saved/Autosave. The level itself is not touched", autosave);
    toggle("General.ProjectCopies", "Copy of the project every day", "Assets, scripts and settings. Lies in Saved/Backups and only needs room for changes", projectCopies);
    toggle("General.Session", "Open the last levels", "The editor starts with the levels and prefabs that were open", restoreSession);
    number("General.AutosaveMinutes", "Autosave interval", "Minutes between two copies", autosaveMinutes, 1, 60, 1, 0);
    numberOf("General.UndoSteps", "Undo steps", "More steps need more memory in large scenes", 1, 200, 1, 0, [this] { return double(scene.undoLimit); }, [this](double v) { scene.undoLimit = size_t(v + .5); });
    begin("General", "Scripts");
    toggle("Scripts.BuildOnSave", "Build when a script is saved", "Errors appear at once and Play starts without waiting", game.BuildOnSave);
    toggle("Scripts.KeepRunning", "Continue the game with new code", "Off starts the game again after a script was saved", game.KeepRunning);
    begin("General", "Behavior");
    toggle("General.Notifications", "Notifications", "Messages in the corner. Errors are always shown", notifications);
    variable("app.HotReload", "Hot reload", "Loads the interface and shaders again after their files changed", FSetting::EType::Toggle, 0, 1, 1, 0);
    numberOf("General.ToolTipDelay", "Tooltip delay", "Seconds before an explanation appears", 0, 3, .05, 2, [this] { return double(slate.ToolTipDelay); }, [this](double v) { slate.ToolTipDelay = float(v); });

    begin("Viewport", "Camera");
    // Near and far have their place beside the view itself, see ViewportPanel.
    MapGameCamera(rows, scene);
    toggle("Camera.AutoClip", "Near and far follow the zoom", "The planes of the editor view fit to the distance of what you look at", scene.camera.autoClip);
    for (const char* name : {"Camera.NearPlane", "Camera.FarPlane", "Camera.AutoClip"}) settings.Find(name)->Hidden = true;
    settings.Find("Camera.AutoClip")->Default = 1;
    scene.camera.autoClip = true;
    number("Camera.Sensitivity", "Mouse sensitivity", "Speed of orbit, pan and zoom", scene.camera.sensitivity, .1, 5, .05, 2);
    number("Camera.ZoomSpeed", "Zoom speed", "Additional factor for the mouse wheel", scene.camera.zoomSpeed, .1, 5, .05, 2);
    toggle("Camera.InvertX", "Invert horizontal orbit", "The view turns against the mouse", scene.camera.invertX);
    toggle("Camera.InvertY", "Invert vertical orbit", "The view turns against the mouse", scene.camera.invertY);
    choice("Camera.OrbitButton", "Orbit button", "Hold it in the viewport to turn the view", {"Middle button", "Right button"}, [this] { return double(orbitButton); }, [this](double v) { orbitButton = int(v); });
    toggle("Camera.WrapMouse", "Endless mouse", "The cursor continues on the other side while the view turns", wrapMouse);
    begin("Viewport", "Snapping");
    toggle("Snap.Enabled", "Toggle snapping", "Rounds changes made with the mouse", scene.snap);
    choice("Snap.To", "Snap to", "Steps round the movement. Surfaces and corners look at the scene under the mouse", {"Steps", "Surface", "Vertex", "Edge", "Edge midpoint", "Face center", "World grid"}, [this] { return double(scene.snapTo); }, [this](double v) { scene.snapTo = ESnapTo(int(v)); });
    toggle("Snap.Align", "Turn to the surface", "The upper side of an object looks away from the surface it snaps to", scene.snapAlign);
    toggle("Snap.Moves", "Move", "Snapping works while something is moved", scene.snapMoves);
    toggle("Snap.Turns", "Rotate", "Snapping works while something is turned", scene.snapTurns);
    toggle("Snap.Sizes", "Scale", "Snapping works while something is scaled", scene.snapSizes);
    number("Snap.Move", "Move step", "In units", scene.snapMove, .001, 100, .05, 3);
    number("Snap.Rotate", "Rotate step", "In degrees", scene.snapRotate, 1, 90, 1, 0);
    number("Snap.Scale", "Scale step", "As a factor", scene.snapScale, .01, 1, .01, 2);
    begin("General", "Objects");
    toggle("Objects.Together", "Change all selected objects", "A change in Details reaches every selected object of the same kind", editTogether);
    choice("Objects.Order", "Order of the list", "Of the objects in the scene", {"Scene", "Name", "Kind"}, [this] { return double(outlinerOrder); }, [this](double v) { outlinerOrder = int(v); });
    begin("Viewport", "Handles");
    choice("Gizmo.Kind", "Handles", "What is shown at the selection", {"None", "Move", "Rotate", "Scale"}, [this] { return double(scene.gizmo); }, [this](double v) { scene.gizmo = Transform(int(v)); });
    choice("Gizmo.Axes", "Axes", "Directions while something is moved", {"World", "Object", "Parent"}, [this] { return scene.space == ESpace::View ? 0. : double(scene.space); }, [this](double v) { scene.space = v > 2.5 ? ESpace::World : ESpace(int(v)); });
    choice("Gizmo.PivotKind", "Pivot", "Point around which objects turn and grow", {"Middle", "Active object", "Each object", "Chosen place"}, [this] { return double(scene.pivotMode); }, [this](double v) { scene.pivotMode = EPivot(int(v)); });
    begin("Viewport", "Picture");
    choice("Viewport.Frame", "Shape of the picture", "For looking at the scene like in a window of the game", FrameShapeNames(), [this] { return double(frameShape); }, [this](double v) { frameShape = int(v); if (areas) areas->Arrange(); });
    toggle("Viewport.Grid", "Grid", "Grid spacing follows the move step", showGrid);
    toggle("Viewport.SafeFrames", "Safe frames", "Borders for important things and for texts", safeFrames);
    begin("Viewport", "Edit Mode");
    number("Edit.MergeDistance", "Merge distance", "Vertices that are closer are joined", mergeDistance, .0001, 1, .001, 4);
    numberOf("Edit.DotSize", "Size of vertices", "In pixels", 3, 20, .5, 1, [this] { return double(edit.dotSize); }, [this](double v) { edit.dotSize = float(v); overlayRevision = 0; });
    numberOf("Edit.LineSize", "Width of edges", "In pixels", .5, 6, .1, 1, [this] { return double(edit.lineSize); }, [this](double v) { edit.lineSize = float(v); overlayRevision = 0; });
    integer("Object.ArrayCopies", "Copies in a row", "First number for the array tool", arrayCopies, 1, 64, 1);

    begin("Rendering", "Image");
    choice("Rendering.ViewMode", "View mode", "What the colors of objects show", std::vector<std::string>(ViewModeNames, ViewModeNames + ViewModeCount), [this] { return double(viewMode); }, [this](double v) { viewMode = int(v); });
    MapGameImage(rows, engine, look);
    number("Rendering.SelectionColor", "Selection highlight", "Strength of the color on selected objects", highlight, 0, 1, .01, 2);
    choice("Rendering.Quality", "Quality", "Sets everything on this page for a slow or a fast graphics card", {"Own values", "Low", "Medium", "High", "Ultra"}, [] { return double(BppEngine::CurrentQuality() + 1); }, [](double v) { if (v > .5) BppEngine::ApplyQuality(int(v + .5) - 1); });
    settings.Find("Rendering.Quality")->Saved = false;
    begin("Rendering", "Edges and resolution");
    choice("Rendering.AntiAliasing", "Smooth edges", "MSAA is the best and draws several samples per pixel. FXAA costs almost nothing and works on the finished picture. Temporal joins several frames, which also calms small details", {"Off", "FXAA", "MSAA 2x", "MSAA 4x", "MSAA 8x", "Temporal (TAA)"},
        [] { if (FConsole::Get().Find("r.TAA")->Value().AsBool()) return 5.; const auto samples = FConsole::Get().Find("r.MSAA")->Value().AsInt(); return samples >= 8 ? 4. : samples >= 4 ? 3. : samples >= 2 ? 2. : FConsole::Get().Find("r.FXAA")->Value().AsInt() ? 1. : 0.; },
        [](double v) { const int mode = int(v); FConsole::Get().Find("r.TAA")->Set(BppValue(mode == 5)); if (mode == 5) return; FConsole::Get().Find("r.MSAA")->Set(BppValue(mode < 2 ? 1 : 1 << (mode - 1))); if (mode < 2) FConsole::Get().Find("r.FXAA")->Set(BppValue(mode)); });
    // The console stores both values.
    settings.Find("Rendering.AntiAliasing")->Saved = false;
    settings.Find("Rendering.AntiAliasing")->Default = 4;
    variable("r.RenderScale", "Render scale", "Resolution of the scene. 2 is the sharpest, below 1 is faster", FSetting::EType::Number, .25, 2, .05, 2);
    variable("r.Upscaler", "Enlarge a small picture", "Along edges is sharper. Temporal smoothing has a way of its own", FSetting::EType::Choice, 0, 1, 1, 0);
    settings.Find("r.Upscaler")->Options = {"Evenly", "Along edges (FSR 1)"};
    variable("r.HDR", "Range of light", "Bright places keep their light for glow and reflections. Less needs less memory", FSetting::EType::Choice, 0, 2, 1, 0);
    settings.Find("r.HDR")->Options = {"Up to white", "Without a limit, 32 bits", "Without a limit, 64 bits"};
    variable("r.Sharpen", "Sharpen", "Useful with a small render scale", FSetting::EType::Number, 0, 1, .05, 2);
    begin("Rendering", "Effects");
    // The look of a scene decides whether an effect is used. These switches decide whether this computer shows it.
    variable("r.SkyLight", "Light of the surroundings", "Light and mirrors from the sky, pictures and probes", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.AmbientOcclusion", "Ambient occlusion", "Half resolution is faster and hardly differs", FSetting::EType::Choice, 0, 2, 1, 0);
    settings.Find("r.AmbientOcclusion")->Options = {"Off", "Half resolution", "Full resolution"};
    variable("r.ScreenReflections", "Screen reflections", "Smooth surfaces mirror what is visible", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.ContactShadows", "Contact shadows", "Small shadows where things touch", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.SoftShadows", "Soft shadows", "Edges become softer with the distance", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.VolumetricFog", "Light in fog", "Rays of the sun and of lamps", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.Bloom", "Glow", "Also lens flares", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.DepthOfField", "Focus", "Blur in front of and behind the focus", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.MotionBlur", "Motion blur", "Trace of fast movements", FSetting::EType::Toggle, 0, 1, 1, 0);
    begin("Rendering", "Shadows");
    variable("r.LampShadows", "Shadows of lamps", "Every lamp has its own switch in Details, Light", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.LampShadowSize", "Resolution for lamps", "All lamps share one map of this size", FSetting::EType::Number, 512, 8192, 512, 0);
    variable("r.Shadows", "Shadows of the sun", "Set the sun in Details, Scene", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.ShadowSize", "Resolution", "Side of each shadow map in pixels", FSetting::EType::Number, 256, 8192, 256, 0);
    variable("r.ShadowDistance", "Distance", "Objects farther from the camera have no shadows", FSetting::EType::Number, 1, 5000, 5, 0);
    variable("r.ShadowCascades", "Cascades", "Maps from near to far. More are sharper and cost more", FSetting::EType::Number, 1, 4, 1, 0);
    variable("r.ShadowSoftness", "Softness", "Width of soft edges", FSetting::EType::Number, 0, 4, .1, 1);
    begin("Rendering", "Level of detail");
    variable("r.LodPixels", "Simplification", "Largest visible error in pixels. 0 always draws full meshes", FSetting::EType::Number, 0, 64, .1, 1);
    variable("r.MinPixels", "Smallest object", "Objects below this size in pixels are skipped", FSetting::EType::Number, 0, 64, .1, 1);
    begin("Rendering", "Textures");
    variable("r.Anisotropy", "Anisotropic filtering", "Sharpness on surfaces seen from the side. 1 turns it off", FSetting::EType::Number, 1, 16, 1, 0);
    variable("r.TextureBias", "Texture detail", "1 halves the size of all textures, negative values make distant ones sharper", FSetting::EType::Number, -2, 6, .25, 2);
    variable("r.MaxTextureSize", "Largest texture", "Side in pixels. 0 means no limit", FSetting::EType::Number, 0, 16384, 256, 0);

    MapGamePhysics(rows, scene);

    begin("Interface", "Size");
    numberOf("Interface.Scale", "Size of the interface", "Everything together: bars, areas, menus, windows and texts", .6, 2, .05, 2, [this] { return double(interfaceScale); }, [this](double v) { interfaceScale = float(v); if (areas) Resize(); });
    numberOf("Interface.Fit", "", "", 0, 1, 1, 0, [this] { return double(fitInterface); }, [this](double v) { fitInterface = v > .5; if (areas) Resize(); });
    {
        auto& fit = *settings.Find("Interface.Fit");
        fit.Type = FSetting::EType::Toggle;
        fit.Label = "Smaller in small windows";
        fit.Description = "The interface shrinks by itself when the window has no room for all areas";
    }
    begin("Interface", "Details");
    choice("Interface.DetailsTab", "Details tab", "Part of the Details panel that opens first. It follows the last one you chose", {"Object", "Modifiers", "Physics", "Joints", "Material", "Mesh", "Scripts", "Light", "Camera", "Scene", "Look", "Landscape"}, [this] { return double(detailsTab); }, [this](double v) { detailsTab = int(v); });
    // Places and sizes of the windows belong to the workspaces in Engine/Config/Layout.json.
    begin("Interface", "Content browser");
    number("Interface.TileSize", "Size of file icons", "Only the pictures of files, at the normal size of the interface", tileSize, 64, 180, 4, 0);
    begin("Interface", "Information");
    toggle("Interface.ViewPanel", "Panel of the view", "Near and far plane, field of view and zoom at the right side of the viewport", viewPanel);
    toggle("Interface.Hints", "Mouse hints", "Short help in the viewport", showHints);
    toggle("Interface.Fps", "FPS counter", "Frames per second in the status bar", showFps);

    begin("Performance", "Frame rate");
    MapGameFrameRate(rows, engine, look);
    begin("Performance", "Graphics card");
    choice("r.Occlusion", "Skip hidden objects", "Objects behind others. Automatic measures whether it saves time", {"Never", "Automatic", "Always"}, [] { return FConsole::Get().Find("r.Occlusion")->Value().AsFloat(); }, [](double v) { FConsole::Get().Find("r.Occlusion")->Set(BppValue(v)); });
    // The console stores the value and knows the default.
    settings.Find("r.Occlusion")->Saved = false;
    settings.Find("r.Occlusion")->Default = FConsole::Get().Find("r.Occlusion")->Default().AsFloat();
    variable("r.TextureStreaming", "Texture streaming", "Only sizes that can be seen are kept in graphics memory", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.TextureBudgetMB", "Texture memory", "Limit in megabytes. Textures become smaller when it is reached", FSetting::EType::Number, 8, 16384, 64, 0);
    variable("r.AutoTextureBudget", "Respect other programs", "Textures become smaller when Windows gives this program less graphics memory", FSetting::EType::Toggle, 0, 1, 1, 0);
    begin("Performance", "Processor");
    numberOf("Performance.Workers", "Worker threads", "Threads for meshes, textures and shaders", 0, double(NwxWorkerLimit()), 1, 0, [] { return double(NwxWorkers()); }, [](double v) { NwxSetWorkers(uint32_t(v + .5)); });

    // Everything here is off at first. Each option gives something up, and its text says what. See Gameplay/Optimization.hpp.
    // The render scale is on the page Rendering, because it also makes the picture better.
    const auto option = [&](const char* name, const char* label, const char* description) { variable(name, label, description, FSetting::EType::Toggle, 0, 1, 1, 0); };
    const auto amount = [&](const char* name, const char* label, const char* description, double low, double high, double step, int digits = 0) { variable(name, label, description, FSetting::EType::Number, low, high, step, digits); };
    begin("Optimization", "Image");
    option("r.DynamicResolution", "Dynamic resolution", "Draws fewer pixels while the graphics card is too slow for the wanted frame rate");
    amount("r.TargetFps", "Wanted frame rate", "Goal of the dynamic resolution", 10, 500, 5);
    amount("r.MinRenderScale", "Lowest scale", "Dynamic resolution never goes below this part", .25, 1, .05, 2);
    option("r.AutoQuality", "Automatic quality", "Switches off expensive effects step by step while the graphics card is too slow for the wanted frame rate");
    option("r.LightClusters", "Sort lamps", "Every pixel only looks at the lamps that reach it. Turn it off to compare");
    option("r.DepthPrepass", "Depth first", "Lights every pixel only once. Helps with many lamps and objects in front of each other");
    amount("r.ShadowInterval", "Pause of distant shadows", "In frames. 1 draws all shadow maps every time", 1, 16, 1);
    begin("Optimization", "Distance");
    amount("r.MaxDrawDistance", "Draw distance", "Objects farther away are not drawn. 0 draws all of them", 0, 10000, 10);
    variable("r.LodMethod", "Simpler meshes", "Average joins neighbours to one vertex in their middle", FSetting::EType::Choice, 0, 1, 1, 0);
    settings.Find("r.LodMethod")->Options = {"Remove edges", "Average vertices"};
    variable("r.LodTransition", "Change between levels", "Smooth moves every vertex to its place in the next level", FSetting::EType::Choice, 0, 1, 1, 0);
    settings.Find("r.LodTransition")->Options = {"At once", "Smooth"};
    amount("r.LodBias", "Bias", "1 uses simpler meshes at half of the distance, -1 at twice the distance", -4, 4, .1, 2);
    begin("Optimization", "Scripts");
    option("g.TickByDistance", "Tick by distance", "Actors far away or outside of the view tick less often, with the whole time in between");
    amount("g.TickNear", "Near distance", "Up to here actors tick every frame", 0, 10000, 5);
    amount("g.TickFar", "Far distance", "From here actors tick as rarely as allowed", 1, 100000, 10);
    amount("g.TickFarInterval", "Longest pause", "Seconds between two ticks of a far actor", 0, 10, .05, 2);
    amount("g.TickOffscreen", "Outside of the view", "Actors that are not in the view count as this many times farther away", 1, 100, .5, 1);
    amount("g.TickBudgetMs", "Time for ticks", "Milliseconds per frame. Other actors follow in the next frames. 0 is no limit", 0, 100, .5, 1);
    option("g.ParallelTick", "Parallel ticks", "Runs ParallelTick on several processor cores. Only for actors that ask for it");
    begin("Optimization", "Physics");
    option("p.Parallel", "Use several processor cores", "Groups that do not touch are calculated at the same time. The result is exactly the same");
    option("p.ReuseResting", "Remember resting objects", "Their contacts are not searched again. The result is exactly the same");
    amount("p.SleepScale", "Sleep sooner", "Slow objects fall asleep this many times sooner", 1, 10, .5, 1);
    amount("p.FarDistance", "Simple physics from", "Distance to the camera. High stacks are less exact there. 0 is off", 0, 100000, 10);
    amount("p.FarIterations", "Solver passes far away", "Fewer are faster and less exact", 1, 64, 1);
    amount("p.FreezeDistance", "Freeze from", "Moving objects farther away stop until the camera comes closer. 0 is off", 0, 100000, 10);
    amount("p.StepRate", "Steps per second", "60 costs half as much as 120, but stacks and fast objects are less stable", 30, 240, 10);
    begin("Optimization", "Program");
    amount("app.InactiveFps", "Frame limit in the background", "Frames per second while another program is in front. 0 is no limit", 0, 240, 5);
    option("app.DrawOnlyChanges", "Draw only changes", "No new frame while nothing changes. Saves energy, but not while the game runs");
}
