#include "Gameplay/Optimization.hpp"
#include "Gameplay/World.hpp"
#include <map>
#include <set>

namespace {
struct FEntry {
    EOptimization id;
    const char *name, *variable, *group;
    /** Values for Set(true), Battery, Balanced and MaxPerformance. Null leaves it off. */
    const char *on, *battery, *balanced, *performance;
};
// The variables belong to the parts of the engine that use them. One that does not exist is skipped.
constexpr FEntry Entries[] = {
    {EOptimization::DepthPrepass, "DepthPrepass", "r.DepthPrepass", "Rendering", "1", nullptr, nullptr, nullptr},
    {EOptimization::RenderScale, "RenderScale", "r.RenderScale", "Rendering", ".75", ".75", nullptr, nullptr},
    {EOptimization::DynamicResolution, "DynamicResolution", "r.DynamicResolution", "Rendering", "1", nullptr, nullptr, "1"},
    {EOptimization::LodMethod, "LodMethod", "r.LodMethod", "Rendering", "1", nullptr, nullptr, nullptr},
    {EOptimization::LodTransition, "LodTransition", "r.LodTransition", "Rendering", "1", nullptr, nullptr, nullptr},
    {EOptimization::LodBias, "LodBias", "r.LodBias", "Rendering", "1", "1", nullptr, "1"},
    {EOptimization::MaxDrawDistance, "MaxDrawDistance", "r.MaxDrawDistance", "Rendering", "200", "200", nullptr, "300"},
    {EOptimization::DistantShadows, "DistantShadows", "r.ShadowInterval", "Rendering", "3", "4", nullptr, "2"},
    {EOptimization::TickByDistance, "TickByDistance", "g.TickByDistance", "Scripts", "1", "1", nullptr, "1"},
    {EOptimization::TickBudget, "TickBudget", "g.TickBudgetMs", "Scripts", "4", nullptr, nullptr, "4"},
    {EOptimization::ParallelTick, "ParallelTick", "g.ParallelTick", "Scripts", "1", nullptr, "1", "1"},
    {EOptimization::ParallelPhysics, "ParallelPhysics", "p.Parallel", "Physics", "1", nullptr, "1", "1"},
    {EOptimization::ReuseRestingContacts, "ReuseRestingContacts", "p.ReuseResting", "Physics", "1", "1", "1", "1"},
    {EOptimization::SleepSooner, "SleepSooner", "p.SleepScale", "Physics", "3", "3", nullptr, "2"},
    {EOptimization::SimpleFarPhysics, "SimpleFarPhysics", "p.FarDistance", "Physics", "60", "40", nullptr, "60"},
    {EOptimization::FreezeFarPhysics, "FreezeFarPhysics", "p.FreezeDistance", "Physics", "200", "150", nullptr, "250"},
    {EOptimization::PhysicsRate, "PhysicsRate", "p.StepRate", "Physics", "60", "60", nullptr, nullptr},
    {EOptimization::InactiveFrameRate, "InactiveFrameRate", "app.InactiveFps", "Program", "15", "10", "20", nullptr},
    {EOptimization::DrawOnlyChanges, "DrawOnlyChanges", "app.DrawOnlyChanges", "Program", "1", "1", nullptr, nullptr},
};
static_assert(sizeof Entries / sizeof *Entries == size_t(EOptimization::Count));
/** Limits that only matter while something above is on. Presets give them their defaults back. */
constexpr const char* Limits[] = {"g.TickNear", "g.TickFar", "g.TickFarInterval", "g.TickOffscreen", "p.FarIterations", "r.TargetFps"};

const FEntry& Find(EOptimization id) { return Entries[size_t(id) < size_t(EOptimization::Count) ? size_t(id) : 0]; }
bool Differs(const IConsoleVariable& variable) { return variable.Value().AsString() != variable.Default().AsString(); }

// ---- Settings that belong to the game --------------------------------------
struct FChange { std::string before, mine; };
int s_ScriptDepth = 0;
bool s_Watching = false;
std::map<std::string, std::string> s_Last;      // value of every saved variable
std::map<std::string, FChange> s_Changes;       // by scripts, since Play started
}
BPP::Gameplay::FScriptScope::FScriptScope() { ++s_ScriptDepth; }
BPP::Gameplay::FScriptScope::~FScriptScope() { --s_ScriptDepth; }
void BPP::Gameplay::WatchSettings() {
    auto& console = FConsole::Get();
    // Variables of new script code appear at any time, so the list is made again for every game.
    static std::set<IConsoleVariable*> hooked;
    for (const auto& name : console.Complete("", SIZE_MAX)) {
        auto* variable = console.Find(name);
        if (!variable || !(variable->Flags() & ConsoleSave)) continue;
        s_Last[name] = variable->Value().AsString();
        if (!hooked.insert(variable).second) continue;
        variable->OnChanged([name](const BppValue& value) {
            const auto now = value.AsString();
            const auto before = std::exchange(s_Last[name], now);
            if (!s_Watching) return;
            // A change by the user is meant to stay, also when the game had changed the same setting.
            if (!s_ScriptDepth) { s_Changes.erase(name); return; }
            s_Changes.try_emplace(name, FChange{before, now}).first->second.mine = now;
        });
    }
    s_Changes.clear();
    s_Watching = true;
}
void BPP::Gameplay::RestoreSettings() {
    s_Watching = false;
    for (const auto& [name, change] : std::exchange(s_Changes, {}))
        if (auto* variable = FConsole::Get().Find(name)) variable->Set(BppValue::Parse(variable->Default().Type(), change.before));
}

// ---- For scripts -----------------------------------------------------------
const char* UOptimization::GetVariable(EOptimization id) { return Find(id).variable; }
bool UOptimization::SetValue(const std::string& name, const BppValue& value) {
    auto* variable = FConsole::Get().Find(name);
    if (!variable || variable->Flags() & ConsoleReadOnly) return false;
    // A key binding or a button of the game calls this outside of Tick.
    const BPP::Gameplay::FScriptScope scope;
    variable->Set(value.Type() == EBppType::String ? BppValue::Parse(variable->Default().Type(), value.AsString()) : value);
    return true;
}
BppValue UOptimization::GetValue(const std::string& name) { const auto* variable = FConsole::Get().Find(name); return variable ? variable->Value() : BppValue(); }
bool UOptimization::Set(EOptimization id, bool enabled) {
    const auto& entry = Find(id);
    const auto* variable = FConsole::Get().Find(entry.variable);
    if (!variable) return false;
    // A value that the user or the script has chosen is not replaced by the usual one.
    if (enabled && Differs(*variable)) return true;
    return SetValue(entry.variable, enabled ? BppValue(std::string(entry.on)) : variable->Default());
}
bool UOptimization::IsEnabled(EOptimization id) { const auto* variable = FConsole::Get().Find(Find(id).variable); return variable && Differs(*variable); }
void UOptimization::ApplyPreset(EOptimizationPreset preset) {
    for (const char* name : Limits) if (const auto* variable = FConsole::Get().Find(name)) SetValue(name, variable->Default());
    for (const auto& entry : Entries) {
        const auto* variable = FConsole::Get().Find(entry.variable);
        if (!variable) continue;
        const char* value = preset == EOptimizationPreset::Battery ? entry.battery : preset == EOptimizationPreset::Balanced ? entry.balanced : preset == EOptimizationPreset::MaxPerformance ? entry.performance : nullptr;
        SetValue(entry.variable, value ? BppValue(std::string(value)) : variable->Default());
    }
    // The card is slowed down only until this many frames are reached.
    if (preset == EOptimizationPreset::MaxPerformance) SetValue("r.TargetFps", 60);
}
std::vector<FOptimizationInfo> UOptimization::GetAll() {
    std::vector<FOptimizationInfo> all;
    for (const auto& entry : Entries) {
        const auto* variable = FConsole::Get().Find(entry.variable);
        all.push_back({entry.id, entry.name, entry.variable, entry.group, variable ? variable->Help() : "Not part of this version", variable ? variable->Value().AsString() : "", variable && Differs(*variable), variable != nullptr});
    }
    return all;
}

namespace {
/** "optimize" lists everything, "optimize balanced" chooses a preset. */
const bool s_Command = [] {
    FConsole::Get().Command("optimize", "List optional optimizations, or choose a preset: off, battery, balanced, performance", [](const FConsole::FArguments& arguments) {
        static const std::map<std::string, EOptimizationPreset> presets{{"off", EOptimizationPreset::Off}, {"battery", EOptimizationPreset::Battery}, {"balanced", EOptimizationPreset::Balanced}, {"performance", EOptimizationPreset::MaxPerformance}};
        if (!arguments.empty()) {
            const auto found = presets.find(arguments[0]);
            if (found == presets.end()) { FConsole::Get().Print("optimize off | battery | balanced | performance"); return; }
            // Typed by the user it stays after Play. A script may run the command as well.
            const int depth = s_ScriptDepth;
            if (!depth) s_ScriptDepth = -1;
            UOptimization::ApplyPreset(found->second);
            s_ScriptDepth = depth;
        }
        for (const auto& item : UOptimization::GetAll()) if (item.bAvailable) FConsole::Get().Print(std::string(item.bEnabled ? "on   " : "off  ") + item.Variable + " = " + item.Value + "   " + item.Help);
    });
    return true;
}();
}
