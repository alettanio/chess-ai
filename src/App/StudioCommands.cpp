// Every shortcut and every option of the editor. The settings window is built from these two lists.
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
    enum EWhen { Always, WhenIdle, InView, WhileMoving, OnlyObjects };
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
        if (when == InView) command.CanExecute = [this] { const auto [x, y] = GetMousePosition(); return Idle() && scene.preview < 0 && InViewport({x, y}); };
        if (when == WhileMoving) command.CanExecute = [this] { return Moving(); };
        if (when == OnlyObjects) command.CanExecute = [this] { const auto [x, y] = GetMousePosition(); return Idle() && !edit.Active() && scene.preview < 0 && InViewport({x, y}); };
        commands.Map(std::move(command));
    };
    const auto call = [this](void (StudioUI::*function)()) { return [this, function] { (this->*function)(); }; };

    map("Scene.Save", "Scene", "Save scene", "Ctrl+S", WhenIdle, call(&StudioUI::SaveScene));
    map("Scene.Open", "Scene", "Open saved scene", "Ctrl+O", WhenIdle, call(&StudioUI::LoadScene));
    map("Edit.Undo", "Scene", "Undo", "Ctrl+Z", WhenIdle, call(&StudioUI::Undo), {}, true);
    map("Edit.Redo", "Scene", "Redo", "Ctrl+Shift+Z", WhenIdle, call(&StudioUI::Redo), {}, true);
    map("Edit.RedoSecond", "Scene", "Redo (second key)", "Ctrl+Y", WhenIdle, call(&StudioUI::Redo), {}, true);
    map("Scene.Add", "Scene", "Open the add menu", "Shift+A", InView, call(&StudioUI::ToggleAddMenu));

    map("Selection.All", "Selection", "Select all", "A", InView, call(&StudioUI::SelectAll));
    map("Selection.None", "Selection", "Select nothing", "Alt+A", InView, call(&StudioUI::DeselectAll));
    map("Selection.Duplicate", "Selection", "Duplicate", "Shift+D", InView, call(&StudioUI::Duplicate));
    map("Selection.Delete", "Selection", "Delete", "Delete", InView, call(&StudioUI::DeleteSelection));
    map("Selection.Hide", "Selection", "Hide selection", "H", OnlyObjects, call(&StudioUI::HideSelection));
    map("Selection.HideOthers", "Selection", "Hide everything else", "Shift+H", OnlyObjects, call(&StudioUI::HideOthers));
    map("Selection.ShowAll", "Selection", "Show all hidden objects", "Alt+H", InView, call(&StudioUI::ShowAll));
    map("Selection.Focus", "Selection", "Focus on selection", "F", InView, call(&StudioUI::FocusSelection));
    map("Selection.FocusSecond", "Selection", "Focus on selection (second key)", "NumDecimal", InView, call(&StudioUI::FocusSelection));

    map("Transform.Move", "Transform", "Move", "G", InView, call(&StudioUI::MoveTool), [this] { return scene.mode == Transform::Move || edit.Tool() == ETool::Move; });
    map("Transform.Rotate", "Transform", "Rotate", "R", InView, call(&StudioUI::RotateTool), [this] { return scene.mode == Transform::Rotate || edit.Tool() == ETool::Rotate; });
    map("Transform.Scale", "Transform", "Scale", "S", InView, call(&StudioUI::ScaleTool), [this] { return scene.mode == Transform::Scale || edit.Tool() == ETool::Scale; });
    map("Transform.Snap", "Transform", "Snap to steps", "Ctrl+Shift+Tab", WhenIdle, call(&StudioUI::ToggleSnap), [this] { return scene.snap; });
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

    map("View.Mode", "Interface", "Lit, unlit or normals", "Alt+V", WhenIdle, call(&StudioUI::CycleViewMode), [this] { return viewMode != 0; });
    map("View.Drawer", "Interface", "Show or hide content", "Shift+Space", WhenIdle, call(&StudioUI::ToggleDrawer), [this] { return areas->IsShown("Content"); });
    map("View.Settings", "Interface", "Settings", "Ctrl+Comma", WhenIdle, call(&StudioUI::OpenSettings));
    map("View.Keys", "Interface", "Key bindings", "Ctrl+K", WhenIdle, call(&StudioUI::OpenKeyBindings));
    map("View.Input", "Interface", "Project input (keys of the game)", "Ctrl+Shift+K", WhenIdle, call(&StudioUI::OpenProjectInput));
    map("View.Textures", "Interface", "Textures", "Ctrl+T", WhenIdle, call(&StudioUI::OpenLibrary));
    map("View.Import", "Interface", "Import image", "Ctrl+I", WhenIdle, call(&StudioUI::OpenImport));
    map("View.Help", "Interface", "Help", "F1", WhenIdle, call(&StudioUI::OpenHelp));
    map("View.Profiler", "Interface", "Frame times", "F3", Always, call(&StudioUI::ToggleProfiler), [this] { return profiler.IsVisible(); });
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
    std::string category, section;
    const auto begin = [&](const char* c, const char* s) { category = c; section = s; };
    const auto add = [&](const char* name, const char* label, const char* description, FSetting::EType type, std::function<double()> get, std::function<void(double)> set) -> FSetting {
        FSetting setting;
        setting.Name = name; setting.Category = category; setting.Section = section; setting.Label = label; setting.Description = description;
        setting.Type = type; setting.Get = std::move(get); setting.Set = std::move(set);
        return setting;
    };
    const auto toggle = [&](const char* name, const char* label, const char* description, bool& value, std::function<void()> after = {}) {
        settings.Add(add(name, label, description, FSetting::EType::Toggle, [&value] { return double(value); }, [&value, after](double v) { value = v != 0; if (after) after(); }));
    };
    const auto numberOf = [&](const char* name, const char* label, const char* description, double low, double high, double step, int digits, std::function<double()> get, std::function<void(double)> set) {
        auto setting = add(name, label, description, FSetting::EType::Number, std::move(get), std::move(set));
        setting.Min = low; setting.Max = high; setting.Step = step; setting.Digits = digits;
        settings.Add(std::move(setting));
    };
    const auto number = [&](const char* name, const char* label, const char* description, float& value, double low, double high, double step, int digits) {
        numberOf(name, label, description, low, high, step, digits, [&value] { return double(value); }, [&value](double v) { value = float(v); });
    };
    const auto integer = [&](const char* name, const char* label, const char* description, int& value, double low, double high, double step, std::function<void()> after = {}) {
        numberOf(name, label, description, low, high, step, 0, [&value] { return double(value); }, [&value, after](double v) { value = int(v + (v < 0 ? -.5 : .5)); if (after) after(); });
    };
    const auto choice = [&](const char* name, const char* label, const char* description, std::vector<std::string> options, std::function<double()> get, std::function<void(double)> set) {
        auto setting = add(name, label, description, FSetting::EType::Choice, std::move(get), std::move(set));
        setting.Options = std::move(options);
        settings.Add(std::move(setting));
    };
    // Console variables have a file of their own.
    const auto variable = [&](const char* name, const char* label, const char* description, FSetting::EType type, double low, double high, double step, int digits) {
        auto* target = FConsole::Get().Find(name);
        if (!target) return;
        auto setting = add(name, label, description, type, [target] { return target->Value().AsFloat(); }, [target](double v) { target->Set(BppValue(v)); });
        setting.Min = low; setting.Max = high; setting.Step = step; setting.Digits = digits;
        setting.Saved = !(target->Flags() & ConsoleSave);
        settings.Add(std::move(setting));
        settings.Find(name)->Default = target->Default().AsFloat();
    };

    begin("General", "Saving");
    toggle("General.Autosave", "Autosave", "Writes Engine/Content/Autosave.scene while physics is stopped", autosave);
    number("General.AutosaveMinutes", "Autosave interval", "Minutes between two copies", autosaveMinutes, 1, 60, 1, 0);
    toggle("General.LoadOnStart", "Open last scene on start", "Opens Studio.scene when the program starts", loadOnStart);
    numberOf("General.UndoSteps", "Undo steps", "More steps need more memory in large scenes", 1, 200, 1, 0, [this] { return double(scene.undoLimit); }, [this](double v) { scene.undoLimit = size_t(v + .5); });
    begin("General", "Scripts");
    toggle("Scripts.BuildOnSave", "Build when a script is saved", "Errors appear at once and Play starts without waiting", game.BuildOnSave);
    toggle("Scripts.KeepRunning", "Continue the game with new code", "Off starts the game again after a script was saved", game.KeepRunning);
    begin("General", "Behavior");
    toggle("General.Notifications", "Notifications", "Messages in the corner. Errors are always shown", notifications);
    variable("app.HotReload", "Hot reload", "Loads the interface and shaders again after their files changed", FSetting::EType::Toggle, 0, 1, 1, 0);
    numberOf("General.ToolTipDelay", "Tooltip delay", "Seconds before an explanation appears", 0, 3, .05, 2, [this] { return double(slate.ToolTipDelay); }, [this](double v) { slate.ToolTipDelay = float(v); });

    begin("Viewport", "Camera");
    number("Camera.FieldOfView", "Field of view", "Vertical angle in degrees", scene.camera.fov, 20, 120, 1, 0);
    number("Camera.FarPlane", "View distance", "Objects farther away are not drawn", scene.camera.farPlane, 50, 5000, 10, 0);
    number("Camera.Sensitivity", "Mouse sensitivity", "Speed of orbit, pan and zoom", scene.camera.sensitivity, .1, 5, .05, 2);
    number("Camera.ZoomSpeed", "Zoom speed", "Additional factor for the mouse wheel", scene.camera.zoomSpeed, .1, 5, .05, 2);
    toggle("Camera.InvertX", "Invert horizontal orbit", "The view turns against the mouse", scene.camera.invertX);
    toggle("Camera.InvertY", "Invert vertical orbit", "The view turns against the mouse", scene.camera.invertY);
    choice("Camera.OrbitButton", "Orbit button", "Hold it in the viewport to turn the view", {"Middle button", "Right button"}, [this] { return double(orbitButton); }, [this](double v) { orbitButton = int(v); });
    toggle("Camera.WrapMouse", "Endless mouse", "The cursor continues on the other side while the view turns", wrapMouse);
    begin("Viewport", "Snapping");
    toggle("Snap.Enabled", "Snap to steps", "Rounds changes made with the mouse", scene.snap);
    number("Snap.Move", "Move step", "In units", scene.snapMove, .01, 10, .05, 2);
    number("Snap.Rotate", "Rotate step", "In degrees", scene.snapRotate, 1, 90, 1, 0);
    number("Snap.Scale", "Scale step", "As a factor", scene.snapScale, .01, 1, .01, 2);
    begin("Viewport", "Edit Mode");
    number("Edit.MergeDistance", "Merge distance", "Vertices that are closer are joined", mergeDistance, .0001, 1, .001, 4);
    numberOf("Edit.DotSize", "Size of vertices", "In pixels", 3, 20, .5, 1, [this] { return double(edit.dotSize); }, [this](double v) { edit.dotSize = float(v); overlayRevision = 0; });
    numberOf("Edit.LineSize", "Width of edges", "In pixels", .5, 6, .1, 1, [this] { return double(edit.lineSize); }, [this](double v) { edit.lineSize = float(v); overlayRevision = 0; });
    integer("Object.ArrayCopies", "Copies in a row", "First number for the array tool", arrayCopies, 1, 64, 1);

    begin("Rendering", "Image");
    choice("Rendering.ViewMode", "View mode", "What the colors of objects show", {"Lit", "Unlit", "Normals"}, [this] { return double(viewMode); }, [this](double v) { viewMode = int(v); });
    number("Rendering.Exposure", "Exposure", "Brightness of lit surfaces", exposure, .1, 5, .05, 2);
    number("Rendering.Ambient", "Ambient light", "Light that reaches every surface", ambient, 0, 1, .01, 2);
    toggle("Rendering.SoftHighlights", "Soft highlights", "Bright colors become white slowly instead of being cut off", softHighlights);
    number("Rendering.SelectionColor", "Selection highlight", "Strength of the color on selected objects", highlight, 0, 1, .01, 2);
    choice("Rendering.Background", "Background", "Color behind the scene", {"Night", "Graphite", "Blue", "Gray"}, [this] { return double(background); }, [this](double v) {
        static const glm::vec3 colors[] = {{.012f, .016f, .023f}, {.027f, .027f, .03f}, {.02f, .05f, .11f}, {.19f, .2f, .21f}};
        background = std::clamp(int(v), 0, 3);
        engine.clearColor = colors[background];
    });
    begin("Rendering", "Edges and resolution");
    choice("Rendering.AntiAliasing", "Smooth edges", "MSAA is the best and draws several samples per pixel. FXAA costs almost nothing and works on the finished picture", {"Off", "FXAA", "MSAA 2x", "MSAA 4x", "MSAA 8x"},
        [] { const auto samples = FConsole::Get().Find("r.MSAA")->Value().AsInt(); return samples >= 8 ? 4. : samples >= 4 ? 3. : samples >= 2 ? 2. : FConsole::Get().Find("r.FXAA")->Value().AsInt() ? 1. : 0.; },
        [](double v) { const int mode = int(v); FConsole::Get().Find("r.MSAA")->Set(BppValue(mode < 2 ? 1 : 1 << (mode - 1))); if (mode < 2) FConsole::Get().Find("r.FXAA")->Set(BppValue(mode)); });
    // The console stores both values.
    settings.Find("Rendering.AntiAliasing")->Saved = false;
    settings.Find("Rendering.AntiAliasing")->Default = 4;
    variable("r.RenderScale", "Render scale", "Resolution of the scene. 2 is the sharpest, below 1 is faster", FSetting::EType::Number, .25, 2, .05, 2);
    variable("r.Sharpen", "Sharpen", "Useful with a small render scale", FSetting::EType::Number, 0, 1, .05, 2);
    begin("Rendering", "Shadows");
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

    begin("Physics", "World");
    numberOf("Physics.Gravity", "Gravity", "Vertical acceleration. Earth is -9.81", -50, 50, .1, 2, [this] { return double(scene.gravity.y); }, [this](double v) { scene.gravity.y = float(v); });
    variable("p.TimeScale", "Time scale", "Speed of physics and scripts", FSetting::EType::Number, 0, 8, .05, 2);
    begin("Physics", "Solver");
    integer("Physics.Iterations", "Iterations", "More make stacks and joints stiffer", scene.physics.iterations, 1, 64, 1);
    integer("Physics.Substeps", "Largest number of substeps", "Fast objects are divided into smaller steps", scene.physics.maxSubsteps, 1, 32, 1);
    number("Physics.BounceSpeed", "Bounce threshold", "Slower impacts do not bounce", scene.physics.restitutionThreshold, 0, 5, .05, 2);
    number("Physics.SleepSpeed", "Sleep speed", "Slower objects fall asleep and cost nothing", scene.physics.sleepVelocity, 0, 1, .01, 2);
    number("Physics.SleepTime", "Sleep delay", "Seconds of rest before an object sleeps", scene.physics.sleepTime, 0, 5, .05, 2);

    begin("Interface", "Details");
    choice("Interface.DetailsTab", "Details tab", "Part of the Details panel that opens first. It follows the last one you chose", {"Object", "Modifiers", "Physics", "Joints", "Material", "Mesh", "Scripts", "Light", "Camera", "Scene"}, [this] { return double(detailsTab); }, [this](double v) { detailsTab = int(v); });
    // Places and sizes of the windows belong to the workspaces in Engine/Config/Layout.json.
    begin("Interface", "Content browser");
    number("Interface.TileSize", "Size of file icons", "In pixels", tileSize, 64, 180, 4, 0);
    begin("Interface", "Information");
    toggle("Interface.Hints", "Mouse hints", "Short help in the viewport", showHints);
    toggle("Interface.Fps", "FPS counter", "Frames per second in the status bar", showFps);

    begin("Performance", "Frame rate");
    choice("Performance.Sync", "Vertical sync", "Automatic avoids tearing without waiting, On uses the least energy", {"Automatic", "On", "Off"}, [this] { return double(int(engine.presentMode)); }, [this](double v) {
        if (int(engine.presentMode) == int(v)) return;
        engine.presentMode = EPresentMode(int(v));
        engine.flags.Set(Event::WindowResize);
    });
    integer("Performance.FrameLimit", "Frame limit", "Frames per second. 0 means no limit", frameLimit, 0, 500, 5);
    begin("Performance", "Graphics card");
    choice("r.Occlusion", "Skip hidden objects", "Objects behind others. Automatic measures whether it saves time", {"Never", "Automatic", "Always"}, [] { return FConsole::Get().Find("r.Occlusion")->Value().AsFloat(); }, [](double v) { FConsole::Get().Find("r.Occlusion")->Set(BppValue(v)); });
    // The console stores the value and knows the default.
    settings.Find("r.Occlusion")->Saved = false;
    settings.Find("r.Occlusion")->Default = FConsole::Get().Find("r.Occlusion")->Default().AsFloat();
    variable("r.TextureStreaming", "Texture streaming", "Only sizes that can be seen are kept in graphics memory", FSetting::EType::Toggle, 0, 1, 1, 0);
    variable("r.TextureBudgetMB", "Texture memory", "Limit in megabytes. Textures become smaller when it is reached", FSetting::EType::Number, 8, 16384, 64, 0);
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
