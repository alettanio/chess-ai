#include "App/UI/ContentPanel.hpp"
#include "Core/Text.hpp"
#include "App/Areas.hpp"
#include "App/UI/ContentTile.hpp"
#include "App/UI/Icons.hpp"
#include <algorithm>
#include <cctype>
using namespace BPP;

namespace {
using BPP::Lower;
bool Contains(const std::string& text, const std::string& search) { return search.empty() || Lower(text).find(Lower(search)) != std::string::npos; }
}
ContentPanel::~ContentPanel() { RemoveFromParent(); if (Tiles) Tiles->ClearChildren(); }
void ContentPanel::OnAreaResized(FVector2D size) {
    // The list of folders needs more space than it is worth in a narrow area.
    const bool folders = size.X >= 460;
    SetShown(Folders, folders);
    SetShown(ContentInfo, size.X >= 760);
    if (ContentInfo->IsVisible()) ContentInfo->VisibilityState = Visibility::HitTestInvisible;
    SetShown(EngineButton, size.X >= 620);
    SetShown(AssetSearch, size.X >= 330);
    if (NewClassButton) SetShown(NewClassButton, size.X >= 540);
    // A wrap box needs its width to know how tall it is inside a scroll box.
    Tiles->WrapSize = std::max(100.f, size.X - (folders ? 250.f : 40.f));
}
void ContentPanel::OnRefresh() {
    auto& studio = Studio();
    const auto shown = studio.assetPath.lexically_relative(studio.assetRoot.parent_path()).generic_u8string();
    PathText->Text = shown.empty() ? studio.assetPath.generic_u8string() : shown;
    ContentInfo->Text = std::to_string(studio.assets.size()) + " items" + (studio.writableFolder ? "" : "   read only");
    SetActive(EngineButton, studio.showEngine);
    std::vector<std::string> items, icons;
    std::vector<int32_t> depths;
    int current = -1;
    for (size_t i = 0; i < studio.folders.size(); ++i) {
        const auto& path = studio.folders[i].path;
        if (path == studio.assetPath) current = int(i);
        items.push_back(path.filename().u8string());
        icons.push_back(path == studio.assetPath ? Icon::Open : Icon::Folder);
        depths.push_back(path.parent_path() == studio.assetPath);
    }
    if (Folders->Items != items) Folders->Items = std::move(items);
    Folders->ItemIcons = std::move(icons);
    Folders->Depths = std::move(depths);
    Folders->Selection.clear();
    if (current >= 0) Folders->Selection.insert(current);
}
void ContentPanel::SearchAssets(std::string) { rebuildTiles = true; }
bool ContentPanel::OnDragOver(const FDragDropOperation& operation, const FPointerEvent& event) {
    auto& studio = Studio();
    if (operation.Type != "Asset" || !studio.writableFolder || studio.showEngine || !Folders->IsVisible()) return false;
    const auto rect = studio.slate.GeometryOf(Folders);
    if (!rect.Contains(event.Position)) return false;
    const int row = Folders->RowAt({event.Position, rect});
    if (row < 0 || size_t(row) >= studio.folders.size()) return false;
    Folders->bDropOnRows = true;
    Folders->DropRow = row;
    return true;
}
void ContentPanel::OnDragLeave() { Folders->DropRow = -1; }
bool ContentPanel::OnDrop(const FDragDropOperation& operation, const FPointerEvent& event) {
    const bool valid = OnDragOver(operation, event);
    const int row = Folders->DropRow;
    OnDragLeave();
    return valid && Studio().DropInFolder(operation.Payload, Studio().folders[size_t(row)].path);
}
void ContentPanel::FolderChosen() {
    const auto row = Folders->CurrentRow;
    if (row >= 0 && size_t(row) < Studio().folders.size()) Studio().Navigate(Studio().folders[size_t(row)].path);
}
void ContentPanel::NativeTick(float) {
    if (!rebuildTiles && assetRevision == Studio().assetRevision && tileSize == Studio().tileSize) return;
    if (assetRevision != Studio().assetRevision) TileScroll->ScrollToStart();
    assetRevision = Studio().assetRevision;
    tileSize = Studio().tileSize;
    rebuildTiles = false;
    BuildTiles();
}
void ContentPanel::BuildTiles() {
    Tiles->ClearChildren();
    tiles.clear();
    for (const auto& asset : Studio().assets) {
        if (!Contains(asset.hudClass.empty() ? asset.path.filename().u8string() : asset.hudClass, AssetSearch->Text)) continue;
        auto tile = CreateWidget<ContentTile>();
        // Folders with thousands of files stay fast. The search finds the rest.
        if (!tile || !tile->MissingWidgets.empty() || tiles.size() >= 400) break;
        tile->Setup(asset, tileSize);
        Tiles->AddChild(tile.get());
        tiles.push_back(std::move(tile));
    }
    Studio().Areas().RebuildPage();
}
FReply ContentPanel::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 1) return FReply::Unhandled();
    Studio().OpenContentMenu();
    return FReply::Handled();
}
