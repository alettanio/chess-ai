// Entry point of Game.dll. BPP Studio looks it up after loading the module.
#include "Gameplay/Game.hpp"
#include "Gameplay/ModuleStamp.hpp"

/** Read before the module is loaded, so scripts of another version of the engine never run. */
extern "C" { extern __declspec(dllexport) const uint64_t BppModuleStamp; const uint64_t BppModuleStamp = BppDetail::MakeModuleStamp(); }
/** @brief One object of every global script. Classes register themselves while the module is loaded. */
extern "C" __declspec(dllexport) void BppCreateScripts(BppScripts& out) { out = CreateScripts(); }
