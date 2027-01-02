#pragma once
#include "Core/ReflectionMarkers.hpp"
#include <cstdint>

/** What the colors of the scene show, see inspect() in shader.frag. */
BppEnum()
enum class EViewMode : uint8_t { Lit, Unlit, Normals, Wireframe, Depth, UV, Levels, Lights, Cost, XRay };
constexpr int ViewModeCount = 10;
/** Names for menus, in the same order. */
constexpr const char* ViewModeNames[ViewModeCount]{"Lit", "Unlit", "Normals", "Wireframe", "Depth", "Texture coordinates", "Levels of detail", "Number of lamps", "Shader cost", "X-ray"};
constexpr const char* ViewModeHelp[ViewModeCount]{
    "The finished picture", "Colors and textures without light", "Direction of each surface: red is X, green Y, blue Z", "Only the edges of the triangles",
    "Near is bright, far is dark", "Red to the right, green downwards. One square is a tenth of the texture", "White is the full mesh, then green, blue, yellow, orange, red and violet",
    "Black without a lamp, blue for one, red for eight, white from ten on", "Estimate from maps, nodes, lamps and shadows. Blue is cheap, red is expensive", "Everything is transparent, so hidden objects can be seen"};
