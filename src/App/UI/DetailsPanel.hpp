#pragma once
#include "App/UI/DetailsCard.hpp"
#include "App/UI/PropertyRows.hpp"
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"
#include <map>
#include <set>

/**
 * @brief Properties of the active object and of the scene. The tabs on the left show only what the object can have.
 * Parts that always exist are placed in HudEditor. Everything that depends on the object is a list of rows and cards,
 * which DetailsTabs.cpp describes and BuildTab creates again when the object, the tab or the list changes.
 */
BppClass(Category="Studio")
class DetailsPanel : public StudioWidget {
public:
    /** Order of the setting Interface.DetailsTab. The names of the widgets are the same with "Tab" and "Page". */
    enum class ETab { Object, Modifiers, Physics, Joints, Material, Mesh, Scripts, Light, Camera, Scene, Look, Ground };
    static constexpr int TabCount = int(ETab::Ground) + 1;

    BppProperty(BindWidget)
    BPP::HorizontalBox* Header = nullptr;
    BppProperty(BindWidget)
    BPP::Image* KindIcon = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* ObjectName = nullptr;
    BppProperty(BindWidget)
    BPP::Button* VisibleButton = nullptr;
    BppProperty(BindWidget)
    BPP::Image* VisibleIcon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* TabTitle = nullptr;
    BppProperty(BindWidget)
    BPP::ScrollBox* DetailScroll = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Hint = nullptr;
    // Object
    BppProperty(BindWidget)
    BPP::SpinBox* PositionX = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* PositionY = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* PositionZ = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* RotationX = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* RotationY = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* RotationZ = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* ScaleX = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* ScaleY = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* ScaleZ = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* ObjectRows = nullptr;
    // Lists
    BppProperty(BindWidget)
    BPP::VerticalBox* ModifierCards = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* ModifierRows = nullptr;
    BppProperty(BindWidget)
    BPP::Button* ApplyAllButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* CopyButton = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* PhysicsAdd = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* PhysicsCards = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* JointAdd = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* JointTarget = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* JointCards = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* MeshRows = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* ScriptCards = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* CameraRows = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* SceneRows = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* LookRows = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::VerticalBox* GroundRows = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* LightRows = nullptr;
    // Material
    BppProperty(BindWidget)
    BPP::Image* TexturePicture = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* TextureText = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* MaterialRows = nullptr;
    BppProperty(BindWidget)
    BPP::ColorPicker* MaterialColor = nullptr;
    // Light
    BppProperty(BindWidget)
    BPP::SpinBox* LightPower = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* LightRange = nullptr;
    BppProperty(BindWidget)
    BPP::ColorPicker* LightColor = nullptr;

    ~DetailsPanel() override;
    BppFunction(Category="Details", Tooltip="Number of the tab, 0 is Object")
    void ChooseTab(int32_t Tab);
    BppFunction(Category="Details")
    void Rename(std::string Name);
    BppFunction(Category="Details")
    void ToggleVisible();
    BppFunction(Category="Details")
    void SearchProperties(std::string Text);
    /** Assets from the content browser: textures, materials, meshes, skeletons and animations are used by the selected object. */
    bool OnDragOver(const BPP::FDragDropOperation& operation, const BPP::FPointerEvent& event) override;
    bool OnDrop(const BPP::FDragDropOperation& operation, const BPP::FPointerEvent& event) override;
    BppFunction(Category="Details", Tooltip="Axis is 0, 1 or 2")
    void SetPosition(float Value, int32_t Axis);
    BppFunction(Category="Details", Tooltip="Axis is 0, 1 or 2")
    void SetRotation(float Value, int32_t Axis);
    BppFunction(Category="Details", Tooltip="Axis is 0, 1 or 2")
    void SetScale(float Value, int32_t Axis);
    BppFunction(Category="Details")
    void SetLightPower(float Value);
    BppFunction(Category="Details")
    void SetLightRange(float Value);
    BppFunction(Category="Details")
    void SetLightColor();
    BppFunction(Category="Details")
    void SetMaterialColor();
    BppFunction(Category="Details", Tooltip="List of all modifiers at the mouse")
    void OpenModifierList();
    BppFunction(Category="Details", Tooltip="Write all modifiers into the mesh")
    void ApplyModifiers();
    BppFunction(Category="Details", Tooltip="Give the same modifiers to the other selected meshes")
    void CopyModifiers();
    BppFunction(Category="Details", Tooltip="1 dynamic, 2 static, 3 kinematic, 4 trigger, 5 character, 0 removes")
    void AddPhysics(int32_t Kind);
    BppFunction(Category="Details", Tooltip="List of all script classes at the mouse")
    void OpenScriptList();

    /** @brief Tab that is visible now. It differs from the chosen one when the object does not have it. */
    ETab Shown() const { return shown; }
    size_t CardCount() const { return cards.size(); }
    /** @brief Rows of a page without cards. */
    FPropertyList& Rows() { return rows; }
    DetailsCard* Card(size_t index) const { return index < cards.size() ? cards[index].get() : nullptr; }
    const FPropertyList& List() const { return rows; }
    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void OnRefresh() override;
private:
    using FFields = std::vector<FPropertyField>;
    /** Default values of a script class, read once for each version of the class. */
    using FDefaults = std::map<std::string, BppValue>;

    ETab chosen = ETab::Object, shown = ETab::Scene;
    std::string built;                      ///< Structure for which the rows and cards were made.
    float width = 250;                      ///< Of the area for rows, measured in the last picture.
    FPropertyList rows;
    std::vector<std::unique_ptr<DetailsCard>> cards;
    std::set<std::string> closed;           ///< Cards without a place in the scene that remembers it.
    struct FCounts { const void *own = nullptr, *result = nullptr, *triangles = nullptr; size_t size = 0, vertices = 0, edges = 0, faces = 0; std::string solid; } counts;
    const void* levels = nullptr;           ///< Levels of detail that the Mesh tab shows. They may be ready later than the rest.

    BPP::SceneEditor::Component* Selected();
    void Changed();
    bool Has(ETab tab);
    /** @brief Text that changes when other rows or cards are needed. */
    std::string Structure();
    void Clear();
    void BuildTab();
    void AddCard(BPP::VerticalBox* container, FCard card);
    std::function<bool()> IsOpen(const std::string& key);
    std::function<void(bool)> SetOpen(const std::string& key);

    // ---- Descriptions, see DetailsTabs.cpp ---------------------------------
    FFields ObjectFields();
    FFields MeshFields();
    FFields MaterialFields();
    FFields LodFields();
    FFields CameraFields();
    FFields SceneFields();
    FFields GroundFields();
    FFields LandFields();
    std::string LandStructure() const;
    FFields LookFields();
    FFields LightFields();
    FFields BodyFields();
    FCard ModifierCard(int index);
    FCard BodyCard();
    FCard MatterCard();
    FCard JointCard(uint32_t handle);
    FCard ScriptCard(size_t slot);
    std::string ScriptStructure();
    void Reconnect(uint32_t handle, uint32_t other);
};
