#pragma once
#include "App/UI/AreaPanel.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Folders and files of the project. All content browsers show the same folder. */
BppClass(Category="Studio")
class ContentPanel : public AreaPanel {
public:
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
    BppProperty(BindWidgetOptional)
    BPP::Button* NewClassButton = nullptr;
    ~ContentPanel() override;

    BppFunction(Category="Content")
    void SearchAssets(std::string Text);
    BppFunction(Category="Content")
    void FolderChosen();

    void NativeTick(float seconds) override;
    void OnRefresh() override;
    bool OnDragOver(const BPP::FDragDropOperation&, const BPP::FPointerEvent&) override;
    void OnDragLeave() override;
    bool OnDrop(const BPP::FDragDropOperation&, const BPP::FPointerEvent&) override;
    void OnAreaResized(FVector2D size) override;
    /** The right button opens the menu of the folder. Tiles have a menu of their own. */
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
private:
    std::vector<std::unique_ptr<StudioWidget>> tiles;
    uint64_t assetRevision = 0;
    float tileSize = 0;
    bool rebuildTiles = true;
    void BuildTiles();
};
