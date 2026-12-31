#pragma once
/*
 * Modifiers change the shape of an object without changing its own mesh. Every object has a list of them, and each one
 * works on the result of the one before. The own mesh stays editable in Edit Mode.
 *
 *   scene.AddModifier(object, "Array");
 *   scene.SetModifierOption(object, 0, "Count", 5);
 *
 * All modifiers are described by one table. The Details panel, scene files and scripts read it, so a new modifier needs
 * only one new entry: a name, its options and a function that changes an EditMesh.
 */
#include "Core/Value.hpp"
#include "SceneEditor/Api.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace BPP::SceneEditor {
/** @brief One entry in the list of an object. */
struct FModifier {
    std::string type;                      ///< Name in the table, for example "Array".
    bool enabled = true;
    bool inEditMode = true;                ///< Also applied while the vertices of the object are edited.
    bool expanded = true;                  ///< Its card in the Details panel is open.
    /** Options that differ from the table. A choice is stored as its index and a switch as 0 or 1. */
    std::vector<std::pair<std::string, float>> values;

    /** @brief Same result. The state of the card does not count. */
    bool Same(const FModifier& other) const { return type == other.type && enabled == other.enabled && inEditMode == other.inEditMode && values == other.values; }
};

enum class EModifierOption : uint8_t { Number, Integer, Toggle, Choice };
struct FModifierOption {
    std::string name, label, tooltip;
    EModifierOption type = EModifierOption::Number;
    float low = 0, high = 1, step = .01f, value = 0;     ///< Limits and default.
    std::vector<std::string> choices;
    /** 0 to 2 for the parts X, Y and Z of a vector. They follow each other and share one row. */
    int axis = -1;
    /** The option matters only while another one has one of these values, or is not 0 when the list is empty. */
    std::string dependsOn;
    std::vector<int> dependsValues;
};

/** @brief Reads options with the defaults of the table. Unknown names are 0. */
class BPP_SCENE_EDITOR FModifierValues {
public:
    FModifierValues(const struct FModifierType& type, const FModifier& modifier) : type(type), modifier(modifier) {}
    float Number(const char* name) const;
    int Integer(const char* name) const;
    bool Is(const char* name) const { return Number(name) != 0; }
    /** @brief The options nameX, nameY and nameZ. */
    glm::vec3 Vector(const char* name) const;
private:
    const FModifierType& type;
    const FModifier& modifier;
};

struct FModifierType {
    std::string name, label, icon, category, tooltip;
    std::vector<FModifierOption> options;
    /**
     * Change the mesh. Nothing is selected when it starts. The edges are connected and have to be connected again when it returns.
     * A false result keeps the previous shape. The message explains it, or tells about a limit that was reached.
     */
    std::function<bool(EditMesh& mesh, const FModifierValues& values, std::string& message)> apply;

    const FModifierOption* Find(const std::string& option) const { for (const auto& o : options) if (o.name == option) return &o; return nullptr; }
};

/** @brief The table, in the order of the menu. */
BPP_SCENE_EDITOR const std::vector<FModifierType>& ModifierTypes();
BPP_SCENE_EDITOR const FModifierType* FindModifierType(const std::string& name);
/** @brief Add a modifier of a game or replace one. Remove it before the library with its function is unloaded. */
BPP_SCENE_EDITOR void RegisterModifier(FModifierType type);
BPP_SCENE_EDITOR void UnregisterModifier(const std::string& name);
/** @brief Whether the option has an effect with the present values. */
BPP_SCENE_EDITOR bool ModifierOptionUsed(const FModifierType& type, const FModifier& modifier, const FModifierOption& option);

/** @brief What one modifier did. */
struct FModifierReport {
    std::string message;                   ///< Empty without a problem.
    bool skipped = false;                  ///< The shape went through unchanged because of the message.
    size_t vertices = 0, faces = 0;        ///< After this modifier.
};
/** @brief Shape of an object after its modifiers. Copies of the object share it. */
struct FModifiedShape {
    glm::vec3 center{0}, half{.5f};
    bool round = false;
    std::vector<FModifierReport> reports;  ///< One for each modifier.
};
/** @brief The own shape of an object that was never edited, kept while modifiers hide it. */
struct FBaseShape {
    EditMesh mesh;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
};

/** Results of the last calculation. Modifiers in front of the first changed one do not run again. */
struct FModifierCache {
    struct FStage { FModifier modifier; bool active = true; std::shared_ptr<const EditMesh> mesh; FModifierReport report; };
    std::shared_ptr<const EditMesh> base;
    std::vector<FStage> stages;
    uint32_t table = 0;                    ///< Grows when a type is added or removed.
};
/** @brief Shape after all modifiers. The result always fits into the vertex limit of an object when the input does. */
BPP_SCENE_EDITOR std::shared_ptr<const EditMesh> RunModifiers(std::shared_ptr<const EditMesh> base, const std::vector<FModifier>& modifiers,
                                                              bool editing, FModifierCache& cache);
/** @brief Number of vertices that the renderer needs. Texture seams and flat faces need more than the mesh has. */
BPP_SCENE_EDITOR size_t RenderVertices(const EditMesh& mesh);
}
