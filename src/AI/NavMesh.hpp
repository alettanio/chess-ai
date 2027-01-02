#pragma once
/*
 * Map of the places where somebody can stand, and the shortest ways between them.
 *
 *     FNavMesh Mesh;
 *     Mesh.Build(Settings, Input);                         // triangles of the level, volumes and links
 *     const auto Path = Mesh.FindPath(From, To);
 *     for (const auto& Point : Path.Points) ...
 *
 * The level is divided into tiles. Each tile turns its triangles into small cells, takes away everything that is too steep, too
 * low or too near to a wall, and joins the cells to rectangles. Only tiles that have changed are built again.
 * A finished mesh never changes: Update makes a new one that shares the other tiles. So paths can be searched in any thread.
 */
#include "AI/Api.hpp"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

/** @brief Who walks. Everything is in units of the world. */
struct FNavSettings {
    float CellSize = .2f;           ///< Smaller cells follow walls closer and need more time.
    float CellHeight = .1f;
    float Radius = .4f, Height = 1.8f;
    float MaxStep = .4f;            ///< Highest stair.
    float MaxSlope = 46;            ///< In degrees.
    float MinArea = .5f;            ///< Islands that are smaller are left out.
    int TileCells = 64;             ///< Cells along the side of a tile, 16 to 128.
    bool operator==(const FNavSettings& o) const { return CellSize == o.CellSize && CellHeight == o.CellHeight && Radius == o.Radius && Height == o.Height && MaxStep == o.MaxStep && MaxSlope == o.MaxSlope && MinArea == o.MinArea && TileCells == o.TileCells; }
    bool operator!=(const FNavSettings& o) const { return !(*this == o); }
    float TileSize() const { return CellSize * float(TileCells); }
};
/** Area 0 cannot be entered, 1 is the usual ground. Others get their costs from FNavFilter. */
constexpr uint8_t NavBlocked = 0, NavGround = 1, NavAreas = 32;
/** solid: number of a convex object whose triangles follow each other. Everything inside of it is filled. 0 is a surface. */
struct FNavTriangle { glm::vec3 a, b, c; uint8_t area = NavGround; uint32_t solid = 0; };
/** @brief A box that gives the ground inside of it another area, or blocks it. */
struct FNavVolume { glm::vec3 center{0}, half{1}; glm::mat3 axes{1}; uint8_t area = NavBlocked; };
/** @brief A way that is no ground, for example a jump, a ladder or a teleport. */
struct FNavLink { uint32_t id = 0; glm::vec3 from{0}, to{0}; float radius = 1; bool bothWays = true; float cost = 1; uint8_t area = NavGround; std::string name; };
struct FNavInput {
    std::vector<FNavTriangle> triangles;
    std::vector<FNavVolume> volumes;
    std::vector<FNavLink> links;
    /** Tiles outside of these boxes are not built. Empty means everything. */
    std::vector<std::pair<glm::vec3, glm::vec3>> bounds;
};
/** @brief What ways cost. A cost of 2 makes the same distance twice as long. */
struct FNavFilter {
    std::array<float, NavAreas> cost;
    uint32_t allowed = 0xFFFFFFFE;  ///< One bit for each area.
    bool links = true;
    FNavFilter() { cost.fill(1); }
};
enum class ENavPoint : uint8_t { Corner, LinkStart, LinkEnd, End };
struct FNavPathPoint { glm::vec3 position{0}; ENavPoint kind = ENavPoint::Corner; uint32_t link = 0; };
struct FNavPath {
    std::vector<FNavPathPoint> points;      ///< The first one is the start.
    float cost = 0, length = 0;
    bool complete = false;                  ///< False when the path only comes as near as possible.
    uint64_t version = 0;                   ///< Of the mesh it was made with.
    uint32_t visited = 0;                   ///< Polygons the search has looked at.
    bool IsValid() const { return !points.empty(); }
};
struct FNavHit { glm::vec3 position{0}, normal{0}; float distance = 0, cost = 0; bool blocked = false; };
/** 0 is no place. */
using FNavPlace = uint32_t;

struct FNavPolygon {
    uint16_t x0, z0, x1, z1;                ///< In cells of the tile, the second corner is outside.
    float y[4];                             ///< Heights at (x0,z0), (x1,z0), (x1,z1), (x0,z1).
    uint8_t area;
};

class BPP_AI FNavMesh {
public:
    FNavMesh();
    /** @brief Build all tiles. parallel(count, work) may call work(i) from several threads. */
    void Build(const FNavSettings& settings, const FNavInput& input, const std::function<void(int, const std::function<void(int)>&)>& parallel = {});
    /** @brief A new mesh in which the tiles that touch these boxes are built again. Everything else is shared. */
    FNavMesh Update(const FNavInput& input, const std::vector<std::pair<glm::vec3, glm::vec3>>& changed, const std::function<void(int, const std::function<void(int)>&)>& parallel = {}) const;

    bool IsEmpty() const;
    const FNavSettings& Settings() const;
    uint64_t Version() const;

    /** @brief The place on the mesh that is nearest to a point. 0 when there is none within reach. */
    FNavPlace Nearest(glm::vec3 point, glm::vec3 reach, glm::vec3* on = nullptr, const FNavFilter* filter = nullptr) const;
    /** @brief Shortest way. Both ends move to the mesh when they are within reach of it. */
    FNavPath FindPath(glm::vec3 from, glm::vec3 to, const FNavFilter& filter = {}, glm::vec3 reach = {1, 2, 1}, uint32_t limit = 20000) const;
    /** @brief Go straight until the mesh ends. */
    FNavHit Walk(glm::vec3 from, glm::vec3 to, const FNavFilter& filter = {}) const;
    /** @brief Move and slide along the borders of the mesh. */
    glm::vec3 Slide(glm::vec3 from, glm::vec3 to, const FNavFilter& filter = {}) const;
    /** @brief A random place within a distance that can be reached from the middle. False if the middle is not on the mesh. */
    bool RandomPoint(glm::vec3 middle, float radius, const std::function<float()>& random, glm::vec3& point, const FNavFilter& filter = {}) const;
    /** @brief Whether a way may exist. Much faster than a path. Links are not considered. */
    bool SameIsland(glm::vec3 a, glm::vec3 b, glm::vec3 reach = {1, 2, 1}) const;

    struct FStats { int tiles = 0, polygons = 0, portals = 0, links = 0; float area = 0; double milliseconds = 0; };
    FStats Stats() const;
    /** @brief Corners and area of every polygon, for drawing. */
    void Polygons(const std::function<void(const glm::vec3 (&corners)[4], uint8_t area)>& visit) const;
    /** @brief Edges of the mesh near a point, for example to keep away from walls. */
    void BordersNear(glm::vec3 point, float radius, const std::function<void(glm::vec3, glm::vec3)>& visit) const;
    /** @brief Edges where the mesh ends. */
    void Borders(const std::function<void(glm::vec3, glm::vec3)>& visit) const;
    const std::vector<FNavLink>& Links() const;

    /** @brief The same mesh in a file. Load returns false for damaged data. */
    std::string Save() const;
    bool Load(const std::string& data);
private:
    struct FPortal { uint32_t to = 0; glm::vec3 a{0}, b{0}; };
    struct FSideCell { int16_t polygon = -1; float y = 0; uint16_t cell = 0; };
    struct FTile {
        int x = 0, z = 0;
        std::vector<FNavPolygon> polygons;
        std::vector<std::vector<FPortal>> inside;       ///< Ways to polygons of the same tile. to is an index.
        std::array<std::vector<FSideCell>, 4> sides;    ///< Cells at x0, x1, z0 and z1 with their heights.
        std::vector<std::pair<glm::vec3, glm::vec3>> borders;
    };
    struct FData;
    std::shared_ptr<const FData> data;
    static std::shared_ptr<const FTile> BuildTile(const FNavSettings& settings, const FNavInput& input, const std::vector<uint32_t>& triangles, int x, int z);
    static void Connect(FData& data);
    friend struct FNavSearch;
};
