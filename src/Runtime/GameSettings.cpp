#include "Runtime/GameSettings.hpp"
#include "Core/Systems/Console.hpp"
#include <algorithm>

FSetting& FSettingBuilder::Add(const char* name, const char* label, const char* description, EType type, std::function<double()> get, std::function<void(double)> set) {
    FSetting setting;
    setting.Name = name; setting.Category = category; setting.Section = section; setting.Label = label; setting.Description = description;
    setting.Type = type; setting.Get = std::move(get); setting.Set = std::move(set); setting.Game = Game;
    settings.Add(std::move(setting));
    return *settings.Find(name);
}
void FSettingBuilder::Toggle(const char* name, const char* label, const char* description, bool& value, std::function<void()> after) {
    Add(name, label, description, EType::Toggle, [&value] { return double(value); }, [&value, after](double v) { value = v != 0; if (after) after(); });
}
void FSettingBuilder::NumberOf(const char* name, const char* label, const char* description, double low, double high, double step, int digits, std::function<double()> get, std::function<void(double)> set) {
    auto& setting = Add(name, label, description, EType::Number, std::move(get), std::move(set));
    setting.Min = low; setting.Max = high; setting.Step = step; setting.Digits = digits;
}
void FSettingBuilder::Number(const char* name, const char* label, const char* description, float& value, double low, double high, double step, int digits) {
    NumberOf(name, label, description, low, high, step, digits, [&value] { return double(value); }, [&value](double v) { value = float(v); });
}
void FSettingBuilder::Integer(const char* name, const char* label, const char* description, int& value, double low, double high, double step, std::function<void()> after) {
    NumberOf(name, label, description, low, high, step, 0, [&value] { return double(value); }, [&value, after](double v) { value = int(v + (v < 0 ? -.5 : .5)); if (after) after(); });
}
void FSettingBuilder::Choice(const char* name, const char* label, const char* description, std::vector<std::string> options, std::function<double()> get, std::function<void(double)> set) {
    Add(name, label, description, EType::Choice, std::move(get), std::move(set)).Options = std::move(options);
}
void FSettingBuilder::Variable(const char* name, const char* label, const char* description, EType type, double low, double high, double step, int digits) {
    auto* target = FConsole::Get().Find(name);
    if (!target) return;
    auto& setting = Add(name, label, description, type, [target] { return target->Value().AsFloat(); }, [target](double v) { target->Set(BppValue(v)); });
    setting.Min = low; setting.Max = high; setting.Step = step; setting.Digits = digits;
    setting.Saved = !(target->Flags() & ConsoleSave);
    setting.Default = target->Default().AsFloat();
}

void MapGameCamera(FSettingBuilder& add, BPP::SceneEditor::Scene& scene) {
    add.Game = true;
    add.Number("Camera.FieldOfView", "Field of view", "Vertical angle in degrees", scene.camera.fov, 20, 120, 1, 0);
    add.Number("Camera.NearPlane", "Near plane", "Nothing closer to the camera is drawn", scene.camera.nearPlane, .0001, 100, .01, 4);
    add.Number("Camera.FarPlane", "Far plane", "Nothing farther away is drawn", scene.camera.farPlane, 1, 1000000, 10, 0);
    add.Game = false;
}
void MapGameImage(FSettingBuilder& add, BppEngine& engine, FGameLook& look) {
    add.Game = true;
    add.Number("Rendering.Exposure", "Exposure", "Brightness of lit surfaces", look.Exposure, .1, 5, .05, 2);
    add.Number("Rendering.Ambient", "Ambient light", "Light that reaches every surface", look.Ambient, 0, 1, .01, 2);
    add.Toggle("Rendering.SoftHighlights", "Soft highlights", "Bright colors become white slowly instead of being cut off", look.bSoftHighlights);
    add.Choice("Rendering.Background", "Background", "Color behind the scene", {"Night", "Graphite", "Blue", "Gray"}, [&look] { return double(look.Background); }, [&engine, &look](double v) {
        static const glm::vec3 colors[] = {{.012f, .016f, .023f}, {.027f, .027f, .03f}, {.02f, .05f, .11f}, {.19f, .2f, .21f}};
        look.Background = std::clamp(int(v), 0, 3);
        engine.clearColor = colors[look.Background];
    });
    add.Game = false;
}
void MapGamePhysics(FSettingBuilder& add, BPP::SceneEditor::Scene& scene) {
    add.Game = true;
    add.Begin("Physics", "World");
    add.NumberOf("Physics.Gravity", "Gravity", "Vertical acceleration. Earth is -9.81", -50, 50, .1, 2, [&scene] { return double(scene.gravity.y); }, [&scene](double v) { scene.gravity.y = float(v); });
    add.Variable("p.TimeScale", "Time scale", "1 is normal speed. 0 pauses physics and scripts for this session", FSetting::EType::Number, 0, 8, .05, 2);
    add.Begin("Physics", "Solver");
    add.Integer("Physics.Iterations", "Iterations", "More make stacks and joints stiffer", scene.physics.iterations, 1, 64, 1);
    add.Integer("Physics.Substeps", "Largest number of substeps", "Fast objects are divided into smaller steps", scene.physics.maxSubsteps, 1, 32, 1);
    add.Number("Physics.BounceSpeed", "Bounce threshold", "Slower impacts do not bounce", scene.physics.restitutionThreshold, 0, 5, .05, 2);
    add.Number("Physics.SleepSpeed", "Sleep speed", "Slower objects fall asleep and cost nothing", scene.physics.sleepVelocity, 0, 1, .01, 2);
    add.Number("Physics.SleepTime", "Sleep delay", "Seconds of rest before an object sleeps", scene.physics.sleepTime, 0, 5, .05, 2);
    add.Game = false;
}
void MapGameFrameRate(FSettingBuilder& add, BppEngine& engine, FGameLook& look) {
    add.Game = true;
    add.Choice("Performance.Sync", "Vertical sync", "Automatic avoids tearing without waiting, On uses the least energy", {"Automatic", "On", "Off"}, [&engine] { return double(int(engine.presentMode)); }, [&engine](double v) {
        if (int(engine.presentMode) == int(v)) return;
        engine.presentMode = EPresentMode(int(v));
        engine.flags.Set(Event::WindowResize);
    });
    add.Integer("Performance.FrameLimit", "Frame limit", "Frames per second. 0 means no limit", look.FrameLimit, 0, 500, 5);
    add.Game = false;
}
