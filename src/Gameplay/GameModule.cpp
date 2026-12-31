// Entry point of Game.dll. BPP Studio looks it up after loading the module.
#include "Gameplay/Game.hpp"

/** @brief One object of every global script. Classes register themselves while the module is loaded. */
extern "C" __declspec(dllexport) void BppCreateScripts(BppScripts& out) { out = CreateScripts(); }
