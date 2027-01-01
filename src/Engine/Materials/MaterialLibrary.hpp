#pragma once
#include "Engine/Materials/MaterialGraph.hpp"
#include "Engine/Objects/Objects.hpp"
#include <map>

/**
 * All materials made of nodes that are in use. Their functions become a part of the surface shader, and the values of their
 * parameters lie in one buffer. BppEngine compiles the shader in the background when a function changes. A material
 * whose code has an error is shown in pink, and all others go on.
 */
class BPP_ENGINE FMaterialLibrary {
public:
    static FMaterialLibrary& Get();

    /** @brief Number for a graph. Graphs with the same result share it. 0 when the graph has a problem. */
    uint32_t Graph(const std::string& name, const FMaterialProgram& program);
    /** @brief The one graph that an editor shows. Every call replaces it, and other numbers need no new shader. Returns its number, also while the program has a problem. */
    uint32_t Preview(const FMaterialProgram& program);
    /** @brief The shown code contains a clock, so pictures change without input. */
    bool IsAnimated() const { return animated; }
    /**
     * @brief Place of parameter values. Equal ones share it.
     * @param values Own values by name: a number, a list of numbers or the name of a texture. Others keep their default.
     * @param owner With a number only this one uses the place, and later calls change it without a new one.
     */
    uint32_t Parameters(uint32_t graph, const FJson& values, uint64_t owner = 0);
    /** @brief The owner needs its place no longer. */
    void Release(uint64_t owner);
    const std::vector<FMaterialParameter>* ParametersOf(uint32_t graph) const;
    std::string NameOf(uint32_t graph) const { return graph && graph <= graphs.size() ? graphs[graph - 1].name : std::string(); }

    // ---- For the renderer --------------------------------------------------
    /** @brief Changes with every new function. */
    uint64_t CodeRevision() const { return codeRevision; }
    /** @brief Functions for shader.frag. Those in the list are replaced by a pink color. */
    std::string Code(const std::vector<uint32_t>& broken = {}, uint32_t only = 0) const;
    const std::vector<glm::vec4>& Values() const { return values; }
    uint64_t ValueRevision() const { return valueRevision; }
    /** @brief Textures of all materials, so the streamer can keep them sharp. */
    std::vector<uint32_t> Textures() const;
    uint32_t NumGraphs() const { return uint32_t(graphs.size()); }
    /** @brief Message of the shader compiler for a graph, or empty. */
    std::string Error(uint32_t graph) const { const auto e = errors.find(graph); return e == errors.end() ? std::string() : e->second; }
    void SetError(uint32_t graph, const std::string& text) { if (text.empty()) errors.erase(graph); else errors[graph] = text; ++errorRevision; }
    uint64_t ErrorRevision() const { return errorRevision; }
    static constexpr uint32_t MaxValues = 16384;
private:
    struct FGraph { std::string name; FMaterialProgram program; uint64_t hash = 0; };
    struct FBlock { uint32_t graph = 0, place = 0, size = 0; uint64_t hash = 0, owner = 0; };
    bool Fill(const FGraph& graph, const FJson& own, uint32_t place);
    uint32_t Take(uint32_t size);
    std::vector<FGraph> graphs;
    std::vector<FBlock> blocks;
    std::vector<glm::vec4> values{glm::vec4(0)};
    std::map<uint32_t, std::vector<uint32_t>> free;     ///< Places by size.
    std::map<uint32_t, std::string> errors;
    uint32_t previewGraph = 0;
    bool animated = false;
    uint64_t codeRevision = 0, valueRevision = 1, errorRevision = 0;
};
