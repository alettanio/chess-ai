#pragma once
/*
 * Optional optimizations for scripts. All of them are off until somebody turns them on, because each one gives up a little:
 * exactness far away, sharpness, or the freedom to do anything anywhere.
 *
 *     void OnStart() override {
 *         UOptimization::ApplyPreset(EOptimizationPreset::Balanced);
 *         UOptimization::Set(EOptimization::TickByDistance, true);
 *         UOptimization::SetValue("g.TickFar", 80);
 *     }
 *
 * Every optimization is a console variable, so it can also be changed in Settings > Optimization or in the console
 * ("g.TickByDistance 1", "optimize balanced"). What a script changes during Play is given back when Play stops.
 */
#include "Core/Systems/Console.hpp"
#include "Gameplay/Api.hpp"
#include <string>
#include <vector>

enum class EOptimization {
    // Rendering
    DepthPrepass, RenderScale, DynamicResolution, LodMethod, LodTransition, LodBias, MaxDrawDistance, DistantShadows,
    // Scripts
    TickByDistance, TickBudget, ParallelTick,
    // Physics
    ParallelPhysics, ReuseRestingContacts, SleepSooner, SimpleFarPhysics, FreezeFarPhysics, PhysicsRate,
    // Program
    InactiveFrameRate, DrawOnlyChanges,
    Count
};
enum class EOptimizationPreset {
    /** Everything off, as if this file did not exist. */
    Off,
    /** Few frames and low resolution, for a quiet computer. */
    Battery,
    /** Only what cannot be seen: physics and parallel ticks on several processor cores, slow frames in the background. */
    Balanced,
    /** Everything that saves time, also what can be noticed far away. */
    MaxPerformance
};

struct FOptimizationInfo {
    EOptimization Id;
    std::string Name;           ///< As in EOptimization, for example "TickByDistance".
    std::string Variable;       ///< Name of the console variable.
    std::string Group, Help, Value;
    bool bEnabled = false;      ///< The value differs from the default.
    bool bAvailable = false;    ///< This version of the engine has the variable.
};

struct BPP_GAMEPLAY UOptimization {
    /** @brief Turn one on with its usual value, or off. False when this version of the engine does not have it. */
    static bool Set(EOptimization Optimization, bool bEnabled);
    static bool IsEnabled(EOptimization Optimization);
    /** @brief Change any console variable by name, for example a limit such as "g.TickFar". False for an unknown name. */
    static bool SetValue(const std::string& Variable, const BppValue& Value);
    /** @brief Value of a console variable. An empty value for an unknown name. */
    static BppValue GetValue(const std::string& Variable);
    /** @brief Turn everything off and then on what belongs to the preset. */
    static void ApplyPreset(EOptimizationPreset Preset);
    static std::vector<FOptimizationInfo> GetAll();
    static const char* GetVariable(EOptimization Optimization);
};

namespace BPP::Gameplay {
/** @brief Everything below is code of the game. Settings that change meanwhile belong to it. */
struct BPP_GAMEPLAY FScriptScope { FScriptScope(); ~FScriptScope(); FScriptScope(const FScriptScope&) = delete; FScriptScope& operator=(const FScriptScope&) = delete; };
/** @brief Start to remember the settings that scripts change. Called when Play starts. */
BPP_GAMEPLAY void WatchSettings();
/** @brief Give back the values from before. A setting that the user changed after the script keeps the value of the user. */
BPP_GAMEPLAY void RestoreSettings();
}
