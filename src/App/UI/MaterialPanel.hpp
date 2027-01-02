#pragma once
#include "App/UI/AreaPanel.hpp"
#include "App/UI/NodeCanvas.hpp"
#include "App/UI/PropertyRows.hpp"
#include "Core/ReflectionMarkers.hpp"
#include "Engine/Materials/MaterialGraph.hpp"

struct FMaterialDocument;


/**
 * @brief Material editor: nodes on the right, a preview and the values of the selected node on the left.
 * It also edits material functions, and the parameters of material instances.
 */
BppClass(Category="Studio")
class MaterialPanel : public AreaPanel {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* NameText = nullptr;
    BppProperty(BindWidget)
    BPP::Button* SaveButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Notice = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* SideBox = nullptr;
    BppProperty(BindWidget)
    BPP::Image* PreviewPicture = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* ShapeChoice = nullptr;
    BppProperty(BindWidget)
    BPP::ScrollBox* Scroll = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* Rows = nullptr;
    BppProperty(BindWidget)
    BPP::ColorPicker* NodeColor = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* CodeHost = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* CanvasHost = nullptr;
    ~MaterialPanel() override;

    BppFunction(Category="Material", Tooltip="Choose a material of the project")
    void ChooseMaterial();
    BppFunction(Category="Material", Tooltip="Create a material, a material function or an instance")
    void ChooseNew();
    BppFunction(Category="Material", Tooltip="Save the material  (Ctrl+S)")
    void Save();
    BppFunction(Category="Material", Tooltip="Give the material to the selected objects")
    void Assign();
    BppFunction(Category="Material")
    void Undo();
    BppFunction(Category="Material")
    void Redo();
    BppFunction(Category="Material", Tooltip="Add a node  (Space, or right click)")
    void AddNode();
    BppFunction(Category="Material")
    void ShapeChosen();
    BppFunction(Category="Material")
    void ColorChanged(BPP::FLinearColor Color);

    /** @brief The visible panel, or null. */
    static MaterialPanel* Current();
    /** @brief Show a material asset. False if it cannot be edited here. */
    bool Open(const std::string& name);
    /** @brief Edit a graph that has no file yet. */
    void ShowGraph(const std::string& name, const FMaterialGraph& graph);
    /** @brief A new asset with a simple graph. Returns its name. */
    std::string Create(bool function);
    /** @brief Write changed materials to build/Backup/Materials, because the program ends. */
    static void KeepUnsaved();
    static bool HasUnsaved();

    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void OnRefresh() override;
    void OnAreaResized(FVector2D size) override;
    void Focus() override;
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseWheel(const BPP::FPointerEvent& event) override;

    // For tests.
    NodeCanvas& Canvas() { return *canvas; }
    FMaterialGraph& Graph();
    /** @brief Call after the graph was changed. Changes with the same group become one step of the history. */
    void Changed(const std::string& group = {});
    FPropertyList& List() { return list; }
private:
    std::unique_ptr<NodeCanvas> canvas;
    std::unique_ptr<BPP::MultiLineEditableTextBox> code;
    std::shared_ptr<FMaterialDocument> document;
    FPropertyList list;
    std::string shownRows;                  ///< Which node the rows belong to.
    uint64_t revision = 0, errors = 0;
    int shape = 0;
    float width = 0;
    bool turning = false, filling = false;
    FVector2D turnFrom;

    void Show(std::shared_ptr<FMaterialDocument> next);
    void Describe();                        ///< Nodes and connections for the canvas.
    void Compile();
    void BuildRows();
    void PreparePreview();
    bool Editable();
    void Step(bool back);
    void OpenNodeMenu(FVector2D place, uint32_t from, int pin, bool fromOutput);
    void Command(const std::string& name);
    uint32_t SelectedNode() const;
};
