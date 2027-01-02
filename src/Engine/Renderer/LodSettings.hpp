#pragma once
/*
 * How an object is drawn from a distance. Everything here is off until it is chosen in code, in Details > Mesh or with
 * a console variable:
 *
 *     FLodSettings lod;
 *     lod.method = ELodMethod::AveragePosition;        // groups of vertices become one in their middle
 *     lod.share = {.5f, .25f, .1f};                    // vertices that are left in level 1, 2 and 3
 *     lod.distance = {10, 25, 60};                     // where these levels begin
 *     lod.transition = ELodTransition::Smooth;         // vertices glide to their new places
 *     scene.SetLodSettings(index, lod);                // or SetLodSettings(lod) in an actor
 */
#include "Engine/Api.hpp"
#include <array>
#include <cstdint>
#include <string>

constexpr uint32_t MaxMeshLods = 8;
/** One level of detail as read by compute.comp (std430). */
/** Set in MeshLod::indexCount on the graphics card when the level has more than 65536 vertices and therefore 32 bit indices. */
constexpr uint32_t WideIndices = 0x80000000u;
struct MeshLod {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    float error = 0;            ///< Largest distance from the full mesh in local units. In the table of an object with FLodSettings::distance the start of the level.
    uint32_t vertexOffset = 0;  ///< Every level has vertices of its own.
};
static_assert(sizeof(MeshLod) == 16, "MeshLod must match std430 shader layout");

/** @brief Way to make a mesh simpler. New ones are appended, because scenes store the number. */
enum class ELodMethod : uint8_t {
    Default,            ///< What r.LodMethod says, normally Collapse.
    Collapse,           ///< Removes the edges that are seen least. Stays closest to the old surface.
    AveragePosition,    ///< Neighbours are joined to one vertex with the average position, normal and texture coordinate.
    Custom              ///< A function of the game, see BPP::Mesh::SetLodBuilder.
};
enum class ELodTransition : uint8_t {
    Default,            ///< What r.LodTransition says, normally Instant.
    Instant,            ///< The next level replaces the last one at once.
    Smooth              ///< Every vertex moves to its place in the next level before that one is drawn.
};

/** @brief Levels of detail of one object. The default values change nothing. */
struct FLodSettings {
    ELodMethod method = ELodMethod::Default;
    ELodTransition transition = ELodTransition::Default;
    /** Name of the function for ELodMethod::Custom. */
    std::string builder;
    /** Largest number of levels with the full mesh, 1 to 8. 0 leaves it to the engine. */
    int levels = 0;
    /** Part of the vertices that level 1, 2, ... keeps, in falling order. All 0: every level has about half of the last one. */
    std::array<float, MaxMeshLods - 1> share{};
    /**
     * Distance between camera and object at which level 1, 2, ... begins. All 0: a level is used when its error cannot be
     * seen, see r.LodPixels. Levels without a value of their own begin at twice the distance of the last one.
     */
    std::array<float, MaxMeshLods - 1> distance{};
    /** Simpler levels earlier: 1 uses them at half of the distance, -1 at twice the distance. */
    float bias = 0;
    /** This level is always drawn. -1 chooses by distance. */
    int forcedLevel = -1;
    /** The object disappears beyond this distance between camera and object. 0 has no limit. */
    float maxDrawDistance = 0;
    /** AveragePosition: large triangles count more, so places with many small ones do not pull the vertices. False takes the plain average. */
    bool areaWeighted = true;

    bool operator==(const FLodSettings& o) const {
        return SameMesh(o) && distance == o.distance && bias == o.bias && forcedLevel == o.forcedLevel && maxDrawDistance == o.maxDrawDistance;
    }
    bool operator!=(const FLodSettings& o) const { return !(*this == o); }
    /** @brief False when the levels have to be calculated again. All other values only choose between them. */
    bool SameMesh(const FLodSettings& o) const {
        return method == o.method && transition == o.transition && builder == o.builder && levels == o.levels && share == o.share && areaWeighted == o.areaWeighted;
    }
};

struct CullingView;
struct ObjectData;
namespace BPP::Mesh {
struct Cooked;
/** @brief Values inside of their limits, and shares that never rise. */
BPP_ENGINE FLodSettings CheckLodSettings(FLodSettings settings);
/** @brief Console variables that concern all objects. */
struct FLodGlobals {
    uint32_t mesh = 0;              ///< Changes when levels have to be calculated again.
    float bias = 0, maxDrawDistance = 0;
};
BPP_ENGINE FLodGlobals LodGlobals();
/** @brief The same settings with the values of the console variables instead of Default, and with their bias and distance. Gaps between distances are filled. */
BPP_ENGINE FLodSettings ResolveLodSettings(const FLodSettings& settings);
/**
 * @brief Table of an object for the culling pass: when does which level begin?
 * @param lods Receives MaxMeshLods entries with the places in the buffers unchanged.
 * @return Rule of the object, see ObjectBounds::lod.
 */
BPP_ENGINE uint32_t MakeLodTable(const Cooked& mesh, const FLodSettings& resolved, MeshLod* lods);
/** @brief Level that compute.comp chooses, without its memory of the last frame. -1 if the object is too small or too far away. */
BPP_ENGINE int ChooseLod(const CullingView& view, const ObjectData& object, uint32_t rule, const MeshLod* lods);
}
