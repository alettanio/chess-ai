#pragma once
// Data shared by World.cpp and WorldOptimization.cpp. Not for scripts, see Optimization.hpp.
#include "Core/Systems/SpatialGrid.hpp"
#include "Gameplay/Optimization.hpp"
#include "Gameplay/World.hpp"

extern TConsoleVariable<float> CVarTickBudget;
/** @brief True when a console variable changes who ticks. */
bool TickOptions();

/** @brief Places of all objects and the actors that belong to them. */
struct UWorld::FIndex {
    FSpatialGrid grid{4};
    std::vector<uint32_t> uids;
    // Actors of object i are list[first[i]] up to list[first[i + 1]].
    std::vector<uint32_t> first;
    std::vector<AActor*> list;
    bool stale = true;      ///< Something moved that the grid was not told about, for example by physics.
    bool changed = true;    ///< Actors appeared or disappeared.
};
