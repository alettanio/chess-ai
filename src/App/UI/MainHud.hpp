#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief The editor window: title bar, toolbar, outliner with details, content browser and status bar. */
BppClass(Category="Studio")
class MainHud : public StudioWidget {
public:
    // ---- Areas -------------------------------------------------------------
    BppProperty(BindWidget)
    BPP::Border* Inspector = nullptr;
    BppProperty(BindWidget)
    BPP::Border* Drawer = nullptr;
    BppProperty(BindWidget)
    BPP::HorizontalBox* ViewInfo = nullptr;
    BppProperty(BindWidget)
    BPP::Image* AxisX = nullptr;
    BppProperty(BindWidget)
    BPP::Image* AxisY = nullptr;
    BppProperty(BindWidget)
    BPP::Image* AxisZ = nullptr;

    // ---- Edit Mode. Layouts without these widgets still work ---------------
    BppProperty(BindWidgetOptional)
    BPP::Border* ModeBar = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::TextBlock* ModeText = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Border* EditBar = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::TextBlock* EditStats = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::TextBlock* EditHint = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Border* SelectionBox = nullptr;

    // ---- Bars --------------------------------------------------------------
    BppProperty(BindWidget)
    BPP::Image* MaximizeIcon = nullptr;
    BppProperty(BindWidget)
    BPP::Image* PlayIcon = nullptr;
    BppProperty(BindWidget)
    BPP::Image* ViewIcon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* ViewTitle = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* ViewHint = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* StatusText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* SceneInfo = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* FpsText = nullptr;

    // ---- Outliner ----------------------------------------------------------
    BppProperty(BindWidget)
    BPP::TextBlock* ObjectCount = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* OutlinerSearch = nullptr;
    BppProperty(BindWidget)
    BPP::ListView* Outliner = nullptr;

    // ---- Details -----------------------------------------------------------
    BppProperty(BindWidget)
    BPP::TextBlock* NothingSelected = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* Details = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* ObjectName = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* ObjectVisible = nullptr;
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
    BPP::ExpandableArea* MaterialSection = nullptr;
    BppProperty(BindWidget)
    BPP::Image* TexturePicture = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* TextureText = nullptr;
    BppProperty(BindWidget)
    BPP::ExpandableArea* BodySection = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* BodyMode = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Mass = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Bounce = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Friction = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* GravityScale = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* LockRotation = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* IsTrigger = nullptr;
    BppProperty(BindWidget)
    BPP::ExpandableArea* JointSection = nullptr;
    BppProperty(BindWidget)
    BPP::ExpandableArea* LightSection = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* LightPower = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* LightRange = nullptr;
    BppProperty(BindWidget)
    BPP::ColorPicker* LightColor = nullptr;
    BppProperty(BindWidget)
    BPP::ExpandableArea* LensSection = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* FieldOfView = nullptr;

    // ---- Content browser ---------------------------------------------------
    BppProperty(BindWidget)
    BPP::TextBlock* PathText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* ContentInfo = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* AssetSearch = nullptr;
    BppProperty(BindWidget)
    BPP::ListView* Folders = nullptr;
    BppProperty(BindWidget)
    BPP::ScrollBox* TileScroll = nullptr;
    BppProperty(BindWidget)
    BPP::WrapBox* Tiles = nullptr;
    BppProperty(BindWidget)
    BPP::Button* EngineButton = nullptr;
    ~MainHud() override;

    BppFunction(Category="Outliner")
    void SearchObjects(std::string Text);
    BppFunction(Category="Outliner")
    void SelectionChanged();
    BppFunction(Category="Outliner", Tooltip="Move the camera to the object")
    void ObjectActivated();
    BppFunction(Category="Details")
    void Rename(std::string Name);
    BppFunction(Category="Details")
    void SetObjectVisible(bool Visible);
    BppFunction(Category="Details", Tooltip="Axis is 0, 1 or 2")
    void SetPosition(float Value, int32_t Axis);
    BppFunction(Category="Details", Tooltip="Axis is 0, 1 or 2")
    void SetRotation(float Value, int32_t Axis);
    BppFunction(Category="Details", Tooltip="Axis is 0, 1 or 2")
    void SetScale(float Value, int32_t Axis);
    BppFunction(Category="Details")
    void SetBodyMode();
    BppFunction(Category="Details")
    void SetMass(float Value);
    BppFunction(Category="Details")
    void SetBounce(float Value);
    BppFunction(Category="Details")
    void SetFriction(float Value);
    BppFunction(Category="Details")
    void SetGravityScale(float Value);
    BppFunction(Category="Details")
    void SetLockRotation(bool Locked);
    BppFunction(Category="Details")
    void SetTrigger(bool Trigger);
    BppFunction(Category="Details")
    void SetLightPower(float Value);
    BppFunction(Category="Details")
    void SetLightRange(float Value);
    BppFunction(Category="Details")
    void SetLightColor();
    BppFunction(Category="Details")
    void SetFieldOfView(float Value);
    BppFunction(Category="Content")
    void SearchAssets(std::string Text);
    BppFunction(Category="Content")
    void FolderChosen();

    void NativeTick(float seconds) override;
    void OnRefresh() override;
    /** @brief Place the areas for the present window and settings. */
    void Resize(bool dockLeft, float panelWidth, float drawerHeight);
private:
    std::vector<int> rowObjects;            ///< Object of each visible row in the outliner.
    std::vector<std::unique_ptr<StudioWidget>> tiles;
    uint64_t assetRevision = 0;
    float tileSize = 0;
    bool rebuildTiles = true;

    BPP::SceneEditor::Component* Selected();
    void Changed();
    void RefreshOutliner();
    void RefreshDetails();
    void RefreshGuides();
    void RefreshEditMode();
    void BuildTiles();
};
