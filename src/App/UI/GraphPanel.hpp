#pragma once
#include "App/UI/AreaPanel.hpp"
#include "App/UI/NodeCanvas.hpp"
#include "App/UI/PickerMenu.hpp"
#include "App/UI/PropertyRows.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/Json.hpp"
#include "Core/ReflectionMarkers.hpp"

/**
 * @brief Nodes of one asset. The graph editor shows every kind of asset that has such a document, for example behavior trees.
 * Documents stay in memory when their area is closed, so changes are not lost.
 */
struct FGraphDocument {
    std::string name, saved, present, group;
    std::vector<std::string> before, after;
    uint64_t revision = 1;
    virtual ~FGraphDocument() = default;
    bool Changed() const { return present != saved; }

    virtual EAssetType Type() const = 0;
    virtual std::string Text() const = 0;
    virtual void Read(const std::string& text) = 0;
    virtual bool Write(std::string& message) = 0;
    /** @brief The text is different now, for example to show it in the running game. */
    virtual void Applied() {}

    virtual void Describe(NodeCanvas& canvas) = 0;
    virtual void Move(uint32_t node, FVector2D place) = 0;
    /** @brief Returns the reason when it is impossible. */
    virtual std::string Connect(uint32_t from, int output, uint32_t to, int input) = 0;
    virtual bool Disconnect(const FLinkView& link) = 0;
    virtual bool Remove(uint32_t node) = 0;
    /** @brief Nodes for the menu. from is a node whose connection ended in empty space, or 0. */
    virtual std::vector<FPickerItem> Types(uint32_t from, int pin, bool fromOutput) const = 0;
    virtual uint32_t Add(const std::string& type, FVector2D place) = 0;
    /** @brief Connects a new node with the one the mouse came from. */
    virtual std::string Attach(uint32_t from, int pin, bool fromOutput, uint32_t fresh) { return fromOutput ? Connect(from, pin, fresh, 0) : Connect(fresh, 0, from, pin); }
    virtual FJson Copy(const std::set<uint32_t>& nodes) const = 0;
    virtual std::set<uint32_t> Paste(const FJson& json, FVector2D place, bool usePlace) = 0;
    /** @brief Rows for a node, or for the whole asset when it is 0. */
    virtual std::vector<FPropertyField> Rows(uint32_t node) = 0;
    /** @brief The rows are built again when this text changes. */
    virtual std::string RowsKey(uint32_t node) const = 0;
    virtual std::string Notice() const { return {}; }
    virtual void Opened(uint32_t node) { (void)node; }
    /** @brief Called in every frame. True when the nodes look different now. */
    virtual bool Live() { return false; }
    virtual const char* UseText() const { return "Use"; }
    virtual void Use() {}
};
/** @brief How the graph editor makes the document of an asset. */
struct FGraphKind {
    EAssetType Type;
    std::string Label, Icon, ToolTip, NewName;
    std::function<std::shared_ptr<FGraphDocument>(const std::string& name)> Load;
    /** Writes a small beginning and returns false with a message when that fails. */
    std::function<bool(const std::string& name, std::string& message)> Create;
};
const std::vector<FGraphKind>& GraphKinds();
const FGraphKind* FindGraphKind(EAssetType type);
FGraphKind BehaviorGraphKind();
FGraphKind ProceduralGraphKind();

/** @brief Editor for assets made of nodes: nodes on the right, values of the selected one on the left. */
BppClass(Category="Studio")
class GraphPanel : public AreaPanel {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* NameText = nullptr;
    BppProperty(BindWidget)
    BPP::Button* SaveButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Notice = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* UseText = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* SideBox = nullptr;
    BppProperty(BindWidget)
    BPP::ScrollBox* Scroll = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* Rows = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* CanvasHost = nullptr;
    ~GraphPanel() override;

    BppFunction(Category="Graph", Tooltip="Choose a behavior tree or another asset with nodes")
    void ChooseAsset();
    BppFunction(Category="Graph", Tooltip="Create an asset with nodes")
    void ChooseNew();
    BppFunction(Category="Graph", Tooltip="Save  (Ctrl+S)")
    void Save();
    BppFunction(Category="Graph", Tooltip="Save it and give it to the active object")
    void Use();
    BppFunction(Category="Graph")
    void Undo();
    BppFunction(Category="Graph")
    void Redo();
    BppFunction(Category="Graph", Tooltip="Add a node  (Space, or right click)")
    void AddNode();

    /** @brief The visible panel, or null. */
    static GraphPanel* Current();
    bool Open(const std::string& name);
    /** @brief A new asset. Returns its name. */
    std::string Create(EAssetType type);
    static void KeepUnsaved();

    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void OnRefresh() override;
    void OnAreaResized(FVector2D size) override;
    void Focus() override;

    NodeCanvas& Canvas() { return *canvas; }
    FPropertyList& List() { return list; }
    FGraphDocument* Document() { return document.get(); }
    /** @brief Call after the document was changed. Changes with the same group become one step of the history. */
    void Changed(const std::string& group = {});
private:
    std::unique_ptr<NodeCanvas> canvas;
    std::shared_ptr<FGraphDocument> document;
    FPropertyList list;
    std::string shownRows;
    uint64_t revision = 0;
    float width = 0;
    void Show(std::shared_ptr<FGraphDocument> next);
    void Step(bool back);
    void BuildRows();
    void OpenNodeMenu(FVector2D place, uint32_t from, int pin, bool fromOutput);
    void Command(const std::string& name);
};
