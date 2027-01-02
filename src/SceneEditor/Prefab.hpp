#pragma once
/* Objects as JSON: the base of prefabs, and of everything that compares or copies properties. */
#include "SceneEditor/SceneEditor.hpp"
#include "Core/Reflection.hpp"

namespace BPP::SceneEditor {
/** @brief Add the names of all assets that the values of a script contain, also inside of lists and structs. */
void AddUses(const FScriptSlot& script, std::vector<std::string>& uses);
}
