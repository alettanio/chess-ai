#pragma once
#include "Animation/AnimationAssets.hpp"
#include "App/UI/AreaPanel.hpp"
#include "App/UI/NodeCanvas.hpp"
#include "App/UI/PropertyRows.hpp"
#include "App/UI/TimelineView.hpp"
#include "Core/ReflectionMarkers.hpp"

struct FAnimationDocument;

/**
 * @brief Animation editor. A clip has a time line, curves and bones that can be posed. A graph has nodes, state machines,
 * blend spaces and montages. Both are shown on a character at once.
 */
BppClass(Category="Studio")
class AnimationPanel : public AreaPanel {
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
    BPP::Image* PlayIcon = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* SpeedBox = nullptr;
    BppProperty(BindWidget)
    BPP::Button* LoopButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* BonesButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* BackButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* BackText = nullptr;
    BppProperty(BindWidget)
    BPP::ScrollBox* Scroll = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* Rows = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* MainHost = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* LowerHost = nullptr;
    ~AnimationPanel() override;

    BppFunction(Category="Animation", Tooltip="Choose an animation or animation graph")
    void ChooseAsset();
    BppFunction(Category="Animation", Tooltip="Create an animation or an animation graph")
    void ChooseNew();
    BppFunction(Category="Animation", Tooltip="Save  (Ctrl+S)")
    void Save();
    BppFunction(Category="Animation", Tooltip="Give it to the active character")
    void Assign();
    BppFunction(Category="Animation")
    void Undo();
    BppFunction(Category="Animation")
    void Redo();
    BppFunction(Category="Animation", Tooltip="Play or pause  (Space)")
    void TogglePlay();
    BppFunction(Category="Animation", Tooltip="Go to the start")
    void ToStart();
    BppFunction(Category="Animation", Tooltip="Repeat")
    void ToggleLoop();
    BppFunction(Category="Animation", Tooltip="Show the bones instead of the mesh")
    void ToggleBones();
    BppFunction(Category="Animation")
    void SpeedChanged(float Value);
    BppFunction(Category="Animation", Tooltip="Choose the character of the preview")
    void ChooseCharacter();
    BppFunction(Category="Animation", Tooltip="Add an event, a curve, a node or a state")
    void AddThing();
    BppFunction(Category="Animation", Tooltip="Back to the nodes")
    void Back();

    static AnimationPanel* Current();
    /** @brief Show an animation or animation graph. */
    bool Open(const std::string& name);
    void ShowClip(const std::string& name, const FAnimationClip& clip, std::shared_ptr<const FSkeleton> skeleton);
    void ShowGraph(const std::string& name, const FAnimationGraph& graph, std::shared_ptr<const FSkeleton> skeleton);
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
    TimelineView& Timeline() { return *timeline; }
    FAnimationClip& Clip();
    FAnimationGraph& Graph();
    FAnimationPlayer& Player() { return player; }
    void OpenMachine(const std::string& name);
    void OpenSpace(int index);
    void OpenMontage(int index);
    /** @brief Call after a change. Changes with the same group become one step of the history. */
    void Changed(const std::string& group = {});
    FPropertyList& List() { return list; }
private:
    std::unique_ptr<NodeCanvas> canvas;
    std::unique_ptr<TimelineView> timeline;
    std::unique_ptr<CurveView> curves;
    std::unique_ptr<SpaceView> space;
    std::shared_ptr<FAnimationDocument> document;
    FAnimationPlayer player;
    FPropertyList list;
    std::string shownRows, machine, hostState;
    int spaceIndex = -1, montageIndex = -1, sample = -1, transition = -1;
    uint64_t revision = 0;
    float time = 0, playSpeed = 1, noticeLeft = 0;
    std::string eventText;
    bool playing = true, loop = true, bonesOnly = false, turning = false, moved = false, stale = true;
    FVector2D turnFrom;
    std::string character;
    std::vector<std::vector<float>> movedTimes;     ///< Keys before they were dragged.
    int curveMode = 0;                              ///< 0 rotation, 1 position, 2 scale of the chosen bone.
    float editValue = 0;

    void Show(std::shared_ptr<FAnimationDocument> next);
    void Hosts();
    void Sync();                                    ///< Bring the widgets to the state of the document. Never while the page is painted.
    void Describe();
    void DescribeClip();
    void BuildRows();
    void ClipRows(std::vector<FPropertyField>& fields);
    void GraphRows(std::vector<FPropertyField>& fields);
    void PreparePreview();
    void Pose(float seconds);
    void Step(bool back);
    void Command(const std::string& name);
    void OpenNodeMenu(FVector2D place, uint32_t from);
    void SetKey(int part, int axis, float value);
    std::string SelectedBone() const;
    int BoneAt(FVector2D place) const;
    FAnimationMachine* Machine();
    float Length() const;
};
