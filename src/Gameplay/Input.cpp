#include "Gameplay/Input.hpp"
#include "Core/Logger/Logger.hpp"
#include "PWidget/KeyChord.hpp"
#include <filesystem>

FInputChord ParseInputChord(const std::string& name) {
    const auto chord = BPP::FKeyChord::Parse(name);
    if (!chord.IsValid()) return FInputChord(EKeys::Invalid);
    return FInputChord(FKey(static_cast<InputValue>(chord.Key)), chord.Shift, chord.Ctrl, chord.Alt);
}
FProjectInput& FProjectInput::Get() { static FProjectInput input; return input; }
void FProjectInput::SetDefaults() {
    Actions = {{"Jump", {"Space"}}, {"Sprint", {"Shift"}}, {"Fire", {"LeftMouse"}}, {"Use", {"E"}}};
    Axes = {{"MoveForward", {{"W", 1.f}, {"S", -1.f}, {"Up", 1.f}, {"Down", -1.f}}}, {"MoveRight", {{"D", 1.f}, {"A", -1.f}, {"Right", 1.f}, {"Left", -1.f}}},
        {"Turn", {{"MouseX", 1.f}}}, {"LookUp", {{"MouseY", 1.f}}}, {"Zoom", {{"MouseWheel", 1.f}}}};
    Functions.clear();
    ++Revision;
}
FJson FProjectInput::ToJson() const {
    auto root = FJson::Object(), actions = FJson::Array(), axes = FJson::Array(), functions = FJson::Array();
    for (const auto& action : Actions) {
        auto item = FJson::Object(), keys = FJson::Array();
        for (const auto& key : action.Keys) keys.Add(key);
        item.Set("name", action.Name);
        item.Set("keys", std::move(keys));
        actions.Add(std::move(item));
    }
    for (const auto& axis : Axes) {
        auto item = FJson::Object(), keys = FJson::Array();
        for (const auto& [key, scale] : axis.Keys) { auto entry = FJson::Object(); entry.Set("key", key); entry.Set("scale", double(scale)); keys.Add(std::move(entry)); }
        item.Set("name", axis.Name);
        item.Set("keys", std::move(keys));
        axes.Add(std::move(item));
    }
    for (const auto& function : Functions) {
        auto item = FJson::Object(), arguments = FJson::Array();
        for (const auto& argument : function.Arguments) arguments.Add(argument.AsString());
        item.Set("key", function.Key);
        item.Set("event", function.Released ? "released" : "pressed");
        item.Set("class", function.ClassName);
        item.Set("function", function.Function);
        if (arguments.Size()) item.Set("arguments", std::move(arguments));
        functions.Add(std::move(item));
    }
    root.Set("actions", std::move(actions));
    root.Set("axes", std::move(axes));
    root.Set("functions", std::move(functions));
    return root;
}
bool FProjectInput::FromJson(const FJson& root) {
    if (!root.IsObject()) return false;
    Actions.clear();
    Axes.clear();
    Functions.clear();
    for (const auto& [unused, item] : root["actions"].Items()) {
        FAction action{item["name"].AsString(), {}};
        for (const auto& [unused2, key] : item["keys"].Items()) action.Keys.push_back(key.AsString());
        if (!action.Name.empty()) Actions.push_back(std::move(action));
    }
    for (const auto& [unused, item] : root["axes"].Items()) {
        FAxis axis{item["name"].AsString(), {}};
        for (const auto& [unused2, key] : item["keys"].Items()) axis.Keys.emplace_back(key["key"].AsString(), float(key["scale"].AsNumber(1)));
        if (!axis.Name.empty()) Axes.push_back(std::move(axis));
    }
    for (const auto& [unused, item] : root["functions"].Items()) {
        FKeyFunction function;
        function.Key = item["key"].AsString();
        function.Released = item["event"].AsString() == "released";
        function.ClassName = item["class"].AsString();
        function.Function = item["function"].AsString();
        for (const auto& [unused2, argument] : item["arguments"].Items()) function.Arguments.push_back(BppValue(argument.AsString()));
        Functions.push_back(std::move(function));
    }
    ++Revision;
    return true;
}
bool FProjectInput::Load(const std::string& path) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) { SetDefaults(); return true; }
    FJson root;
    std::string why;
    if (!FJson::Load(path, root, &why) || !root.IsObject()) {
        LOG_ERR(path + ": " + why + ". The keys stay as they are");
        if (Actions.empty() && Axes.empty()) SetDefaults();
        return false;
    }
    return FromJson(root);
}
bool FProjectInput::Save(const std::string& path) const {
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
    return ToJson().Save(path);
}
FProjectInput::FAction* FProjectInput::FindAction(const std::string& name) { for (auto& action : Actions) if (action.Name == name) return &action; return nullptr; }
FProjectInput::FAxis* FProjectInput::FindAxis(const std::string& name) { for (auto& axis : Axes) if (axis.Name == name) return &axis; return nullptr; }
void FProjectInput::Apply() const {
    FInputSettings::ClearMappings();
    for (const auto& action : Actions) for (const auto& name : action.Keys) {
        const auto chord = ParseInputChord(name);
        // Jumping has to work while the player holds Shift to run, so a key without modifiers accepts all of them.
        const bool plain = !chord.bShift && !chord.bCtrl && !chord.bAlt;
        for (int i = 0; chord.Key.IsValid() && i < (plain ? 8 : 1); ++i)
            FInputSettings::AddActionMapping(action.Name, plain ? FInputChord(chord.Key, i & 1, i & 2, i & 4) : chord);
        if (chord.Key.IsValid()) continue;
        if (!name.empty()) LOG_ERR("Input: action " + action.Name + " has the unknown key " + name);
    }
    // Mouse movement is added by the world, see UWorld::UpdateMouse.
    for (const auto& axis : Axes) for (const auto& [name, scale] : axis.Keys) if (name.rfind("Mouse", 0) != 0) {
        const auto chord = ParseInputChord(name);
        if (chord.Key.IsValid()) FInputSettings::AddAxisMapping(axis.Name, chord.Key, scale);
        else if (!name.empty()) LOG_ERR("Input: axis " + axis.Name + " has the unknown key " + name);
    }
}
