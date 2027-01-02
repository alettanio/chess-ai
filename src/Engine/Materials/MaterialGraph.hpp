#pragma once
/*
 * Materials made of connected nodes. A graph is stored as JSON in a material asset and becomes a function of the surface
 * shader. All functions are part of one shader, so objects with different materials are still drawn together.
 */
#include "Core/Json.hpp"
#include "Engine/Api.hpp"
#include <glm/glm.hpp>
#include <functional>
#include <string>
#include <vector>

/** An input or output of a node. */
struct FMaterialPin {
    std::string Name;
    int Width = 0;                              ///< Numbers it carries, 1 to 4. 0 takes the width of what is connected.
    glm::vec4 Default{0};                       ///< Used without a connection. The node can store another value under the name.
};
/** Something of a node that is chosen and not connected. */
struct FMaterialSetting {
    enum class EKind { Number, Vector, Text, Code, Texture, Function, Choice, Toggle };
    std::string Name, Label, Tooltip;
    EKind Kind = EKind::Number;
    glm::vec4 Default{0};
    std::vector<std::string> Choices;
    int Parts = 1;
};
struct FMaterialNodeType {
    std::string Name, Category, Tooltip;
    std::vector<FMaterialPin> Inputs, Outputs;
    std::vector<FMaterialSetting> Settings;
};
BPP_ENGINE const std::vector<FMaterialNodeType>& MaterialNodeTypes();
BPP_ENGINE const FMaterialNodeType* FindMaterialNode(const std::string& name);

struct FMaterialNode {
    uint32_t Id = 0;
    std::string Type;
    glm::vec2 Place{0};
    FJson Values = FJson::Object();             ///< Settings and values of inputs without a connection.
};
struct FMaterialLink { uint32_t From = 0; int Output = 0; uint32_t To = 0; int Input = 0; };

/** @brief How the result is mixed with what is behind it. */
enum class EMaterialBlend : uint8_t { Opaque, Holes, Translucent };

struct BPP_ENGINE FMaterialGraph {
    std::vector<FMaterialNode> Nodes;
    std::vector<FMaterialLink> Links;
    EMaterialBlend Blend = EMaterialBlend::Opaque;
    bool TwoSided = false;
    bool IsFunction = false;                    ///< Has FunctionOutput nodes instead of the surface, and is used by other graphs.

    /** @brief A graph with the node Surface, or an empty function. */
    static FMaterialGraph Create(bool function = false);
    FMaterialNode* Find(uint32_t id);
    const FMaterialNode* Find(uint32_t id) const { return const_cast<FMaterialGraph*>(this)->Find(id); }
    /** @brief Returns the number of the new node, or 0 for an unknown type and for a second surface. */
    uint32_t Add(const std::string& type, glm::vec2 place);
    bool Remove(uint32_t id);
    /** @brief Connect two nodes. An input has one connection, so an older one is replaced. Returns the reason when it is not possible, for example a circle. */
    std::string Connect(uint32_t from, int output, uint32_t to, int input);
    bool Disconnect(uint32_t to, int input);
    const FMaterialLink* LinkTo(uint32_t id, int input) const;
    /** @brief The second node receives something from the first one, directly or through others. */
    bool Reaches(uint32_t from, uint32_t to) const;
    FJson ToJson() const;
    static bool FromJson(const FJson& json, FMaterialGraph& graph);
};

/** A value that instances and games can change without a new shader. */
struct FMaterialParameter {
    std::string Name;
    enum class EKind : uint8_t { Scalar, Vector, Texture } Kind = EKind::Scalar;
    glm::vec4 Default{0};
    std::string Texture;                        ///< Name of the asset for Kind Texture.
    bool Numbers = false;                       ///< The texture contains no colors.
    bool Shown = true;                          ///< False for textures without a name of their own.
};
struct FMaterialProblem { uint32_t Node = 0; std::string Text; bool Warning = false; };
/** Result of a graph. */
struct FMaterialProgram {
    std::string Code;                           ///< Statements that fill `o`. NAME stands for the name of the function.
    std::string Globals;                        ///< Functions of nodes with own code.
    std::vector<FMaterialParameter> Parameters; ///< Every one uses one place in the parameter block, in this order.
    std::vector<FMaterialProblem> Problems;
    std::vector<std::string> Functions;         ///< Assets of the functions that were used.
    bool IsValid() const { for (const auto& p : Problems) if (!p.Warning) return false; return true; }
};
/** @brief Reads the graph of a material function by the name of its asset. */
using FMaterialFunctionLoader = std::function<bool(const std::string& name, FMaterialGraph& graph)>;
/** @param live Every number becomes a hidden parameter, so an editor can change it without a new shader. */
BPP_ENGINE FMaterialProgram CompileMaterial(const FMaterialGraph& graph, const FMaterialFunctionLoader& load = {}, bool live = false);
/** @brief Inputs and outputs of a node, which depend on the function for the node Function. */
BPP_ENGINE FMaterialNodeType PinsOf(const FMaterialNode& node, const FMaterialFunctionLoader& load = {});
