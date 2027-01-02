#pragma once
#include "Core/Core.h"
#include "Core/Object.hpp"
#include "Core/Reflection.hpp"
#include <memory>
#include <vector>

namespace BPP::SceneEditor { class Scene; }
struct BppScript : UObject {
    BPP::SceneEditor::Scene* scene = nullptr;
    virtual void OnStart() {}
    virtual void OnUpdate(float) {}
    virtual void OnFixedUpdate(float) {}
    virtual void OnStop() {}
    bool Down(FKey key) const { return IsInputKeyDown(key); }
    bool Pressed(FKey key) const { return WasInputKeyJustPressed(key); }
};
using BppScripts = std::vector<std::unique_ptr<BppScript>>;
/** @brief One object of every script class that does not belong to an object in the scene (see AActor). */
BppScripts CreateScripts();

// Markers consumed by BppHeaderTool.exe before compiling Content.
#include "Core/ReflectionMarkers.hpp"
