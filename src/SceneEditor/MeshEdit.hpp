#pragma once
/*
 * Editable polygon mesh. It knows nothing about windows, cameras or the GPU, so every operation can be tested.
 * Vertices are shared by all faces that touch them. Texture coordinates belong to the corners of a face.
 */
#include "Engine/Objects/Objects.hpp"
#include "SceneEditor/Api.hpp"
#include <glm/glm.hpp>
#include <array>
#include <cfloat>
#include <cstdint>
#include <vector>

namespace BPP::SceneEditor {
enum class ESelect : uint8_t { Vertex, Edge, Face };
constexpr uint32_t NoIndex = UINT32_MAX;
/** @brief Normal as Vertex stores it. */
BPP_SCENE_EDITOR uint32_t PackNormal(glm::vec3 normal);
BPP_SCENE_EDITOR glm::vec3 UnpackNormal(uint32_t normal);
/** Objects use 16 bit indices. */
constexpr size_t MaxMeshVertices = 500000;
/** The result of modifiers is calculated again while options change, so it stays smaller. */
constexpr size_t MaxModifiedVertices = 65535;

struct EditVertex { glm::vec3 pos{0}; bool selected = false; };
struct EditCorner { uint32_t vertex = 0; glm::vec2 uv{0}; };
/** Polygon with at least 3 corners. They run counterclockwise when seen from outside. */
struct EditFace { uint32_t first = 0, count = 0; bool smooth = false, selected = false; };
struct EditEdge {
    uint32_t a = 0, b = 0;
    uint32_t faces[2]{NoIndex, NoIndex};   ///< The first two faces that use it.
    uint32_t count = 0;                    ///< Number of faces. 0 is a wire, 1 a border.
    bool selected = false;
};
/** Triangle of a face as indices of corners. */
struct EditTriangle { uint32_t corner[3]; uint32_t face; };

/** Movement of vertices and texture coordinates per unit of a mouse drag, for inset and bevel. */
struct MeshOffset {
    std::vector<glm::vec3> vertices;
    std::vector<glm::vec2> corners;
    float limit = FLT_MAX;                 ///< A larger amount would turn faces over.
};

class BPP_SCENE_EDITOR EditMesh {
public:
    std::vector<EditVertex> vertices;
    std::vector<EditCorner> corners;
    std::vector<EditFace> faces;
    std::vector<EditEdge> edges;           ///< Made by Connect. Wires without faces stay.
    std::vector<uint32_t> cornerEdge;      ///< Edge from each corner to the next one of its face.
    bool twoSided = false;                 ///< Open meshes are visible from both sides, for example planes.

    // ---- Conversion --------------------------------------------------------
    /** @brief Weld equal positions and join coplanar triangles to quads and flat fans to polygons. */
    static EditMesh FromTriangles(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
    /** @brief Make triangles with normals. False if more than MaxMeshVertices would be needed; the vectors stay unchanged. */
    bool ToTriangles(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const;
    std::vector<EditTriangle> Triangulate() const;
    /** @brief Find edges again after faces changed. Selected edges stay selected. */
    void Connect();
    /** @brief Add a face. Call Connect after the last one. */
    void AddFace(const std::vector<EditCorner>& corners, bool smooth = false, bool selected = false);
    void AddWire(uint32_t a, uint32_t b, bool selected = false);
    /** @brief False if an index, a number or the size of a face is not usable. */
    bool Valid() const;

    // ---- Facts -------------------------------------------------------------
    uint32_t Next(uint32_t face, uint32_t corner) const { const auto& f = faces[face]; return corner + 1 == f.first + f.count ? f.first : corner + 1; }
    uint32_t Previous(uint32_t face, uint32_t corner) const { const auto& f = faces[face]; return corner == f.first ? f.first + f.count - 1 : corner - 1; }
    /** @brief Normal multiplied by the area. */
    glm::vec3 AreaVector(uint32_t face) const;
    glm::vec3 Normal(uint32_t face) const;
    glm::vec3 Center(uint32_t face) const;
    /** @brief Every edge has two faces that use it in opposite directions. */
    bool Closed() const;
    /** @brief Positive while the faces of a closed mesh look outside. */
    float Volume() const;
    bool Bounds(glm::vec3& low, glm::vec3& high) const;
    bool SelectionBounds(glm::vec3& low, glm::vec3& high) const;
    /** @brief Average position of the selected vertices. */
    glm::vec3 SelectionCenter() const;
    struct Counts { size_t vertices = 0, edges = 0, faces = 0; };
    Counts Selected() const;

    // ---- Selection ---------------------------------------------------------
    /** @brief Derive the other kinds of elements from the one that is selected in this mode. */
    void Flush(ESelect mode);
    void SelectAll(bool selected);
    void Invert(ESelect mode);
    void Grow(ESelect mode);
    void Shrink(ESelect mode);
    /** @brief Everything connected to the selection. */
    void SelectLinked();
    void SelectLinked(uint32_t vertex, bool selected);
    /** @brief Edges that continue an edge straight on over vertices with four edges, or along a border. */
    std::vector<uint32_t> EdgeLoop(uint32_t edge) const;
    /** @brief Edges opposite to each other in a strip of quads, and the faces between them. */
    std::vector<uint32_t> EdgeRing(uint32_t edge, std::vector<uint32_t>* strip = nullptr, bool* closed = nullptr) const;

    // ---- Operations on the selection. False: nothing changed. --------------
    /** @brief New geometry on top of the selected faces, edges or vertices. It is selected and has not moved yet. */
    bool Extrude(ESelect mode);
    /** @brief Every selected face separately, along its own normal. */
    bool ExtrudeFaces(MeshOffset& offset, glm::vec3 scale = glm::vec3(1));
    /** @brief Smaller copies of the selected faces, surrounded by quads. The scale of the object keeps the border even. */
    bool Inset(MeshOffset& offset, bool individual = false, glm::vec3 scale = glm::vec3(1));
    /** @brief Replace selected edges by faces. Without edges the corners at selected vertices are cut off. */
    bool Bevel(MeshOffset& offset, bool verticesOnly = false, glm::vec3 scale = glm::vec3(1));
    /** @brief Direction of every selected vertex for a move along its normal. */
    bool AlongNormals(MeshOffset& offset, glm::vec3 scale = glm::vec3(1)) const;
    /** @brief Positions and texture coordinates of base moved by the amount. Both meshes have the same topology. */
    void Apply(const EditMesh& base, const MeshOffset& offset, float amount);
    /** @brief Cut a strip of quads. slide -1 to 1 moves the cuts to the ends of the edge. */
    bool LoopCut(uint32_t edge, int cuts = 1, float slide = 0);
    /** @brief Lines that LoopCut would make, as pairs of points. Empty when the edge has no quad beside it. */
    std::vector<glm::vec3> LoopCutLines(uint32_t edge, int cuts) const;
    bool Subdivide();
    bool MergeAt(glm::vec3 position);
    /** @brief Join selected vertices that are closer than the distance. Returns the number of removed vertices. */
    size_t MergeByDistance(float distance);
    /** @brief Close selected border loops, join selected faces, or connect vertices to a face or a wire. */
    bool Fill(glm::vec3 towards = {0, 1, 0});
    /** @brief Split faces between selected vertices. */
    bool ConnectVertices();
    bool Delete(ESelect mode);
    /** @brief Remove elements and keep the surface closed. */
    bool Dissolve(ESelect mode) { return Dissolve(mode, -1); }
    /** @brief Join faces that lie in one plane, up to this angle in degrees. Without a selection the whole mesh is simplified. */
    bool DissolveFlat(float degrees = 5);
    /** @brief Remove only faces. Their edges stay as wires. */
    bool DeleteOnlyFaces();
    /** @brief Pull the ends of every group of connected selected edges together to one vertex. */
    bool Collapse();
    bool Duplicate();
    /** @brief Move the selected faces to another mesh. */
    bool Separate(EditMesh& part);
    /** @brief Add another mesh. Only the new part is selected. */
    void Append(const EditMesh& other, const glm::mat4& transform = glm::mat4(1));
    /** @brief Same direction for connected faces and outward for closed parts. Uses all faces without a selection. */
    bool RecalculateNormals();
    bool FlipNormals();
    bool SetSmooth(bool smooth);
    bool SplitToTriangles();
    bool JoinToQuads();
    /** @brief New texture coordinates from the direction of each face. One unit is one texture. */
    bool ProjectUV(glm::vec3 scale = glm::vec3(1));
    /** @brief Mirror selected vertices, or everything, at a plane across an axis. Faces keep looking outside. */
    bool Mirror(int axis, float position = 0);
    /** @brief Apply a matrix to all vertices. */
    void Transform(const glm::mat4& matrix);

private:
    void SetFaces(std::vector<EditFace>&& faces, std::vector<EditCorner>&& corners);
    /** Drop marked vertices and every face and wire that uses them. */
    void RemoveVertices(const std::vector<char>& remove);
    /** Drop vertices of the list that nothing uses any more. */
    void RemoveUnused(const std::vector<uint32_t>& candidates);
    void Weld(const std::vector<uint32_t>& target);
    bool ExtrudeRegion(bool individual, bool keepBottom, bool flatUv, std::vector<uint32_t>& sourceCorner);
    bool DissolveRegions(const std::vector<uint32_t>& region, size_t count);
    bool Dissolve(ESelect mode, float flat);
    float Limit(const std::vector<glm::vec3>& rates, glm::vec3 scale) const;
};

/** @brief Index of the first vertex within the distance for each position. */
BPP_SCENE_EDITOR std::vector<uint32_t> WeldPositions(const std::vector<glm::vec3>& positions, float distance);
/** @brief Ear clipping. Returns indices into the polygon, three for each triangle. */
BPP_SCENE_EDITOR std::vector<uint32_t> TriangulatePolygon(const std::vector<glm::vec3>& points);
}
