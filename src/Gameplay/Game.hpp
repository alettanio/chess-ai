#pragma once
/*
 * Everything for game code. A script needs only this line:
 *
 *     #include "Gameplay/Game.hpp"
 *
 * Classes:  AActor (code on an object), APawn, ACharacter, AParticleEmitter, BppScript (one object for the whole game),
 *           BPP::UserWidget (interface page made in HudEditor)
 * World:    GetWorld()->SpawnActor<T>(), FindActor(), LineTraceSingle(), SetViewTarget(), OpenLevel()
 * Speed:    UOptimization, GetWorld()->AcquireActor<T>(), GetActorsInRadius<T>(), ParallelFor(), TSoaArray
 * Helpers:  FVector, FRotator, FMath, Print(), UGameplayStatics, FInputComponent
 * All functions are described in docs/PROGRAMOWANIE.md.
 */
#include "Core/Project.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Core/GameplayTags.hpp"
#include "Gameplay/Character.hpp"
#include "Gameplay/Components.hpp"
#include "Gameplay/Animation.hpp"
#include "Gameplay/Movement.hpp"
#include "Gameplay/Framework.hpp"
#include "Gameplay/AI.hpp"
#include "Gameplay/WorldPartition.hpp"
#include "Gameplay/Particles.hpp"
#include "Gameplay/Optimization.hpp"
#include "Core/Systems/Parallel.hpp"
#include "Core/Systems/SpatialGrid.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Core/Logger/Logger.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "PWidget/Widgets.hpp"
#include "Slate/Animation.hpp"
#include "Slate/Declarative.hpp"
#include "Slate/Notifications.hpp"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
// The markers come last, see ReflectionMarkers.hpp.
#include "Core/ReflectionMarkers.hpp"
