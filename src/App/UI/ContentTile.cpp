#include "App/UI/ContentTile.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
#include "Engine/Assets/Assets.hpp"
using namespace BPP;

void ContentTile::Setup(const StudioUI::Asset& asset, float size) {
    path = asset.path;
    hudClass = asset.hudClass;
    folder = asset.directory;
    script = asset.pair ? path.stem().u8string() : std::string();
    Size->WidthOverride = size;
    Size->HeightOverride = size + 24;
    const auto extension = path.extension().string();
    const auto type = asset.directory ? EAssetType::None : FAssets::TypeOf(path.u8string());
    const bool picture = type == EAssetType::Texture;
    SetShown(Picture, picture);
    SetShown(Icon, !picture);
    // A multiple of eight is drawn without filtering.
    if (auto* slot = dynamic_cast<BoxSlot*>(Icon->Slot)) slot->DesiredSize = FVector2D(1, 1) * std::max(24.f, std::round(size * .56f / 8) * 8);
    if (picture) {
        Picture->Brush.ResourceName = path.generic_u8string();
    } else {
        const bool code = extension == ".cpp" || extension == ".hpp";
        static const char* const icons[size_t(EAssetType::Count)] = {::Icon::File, ::Icon::Texture, ::Icon::Mesh, ::Icon::Material, ::Icon::Cube, ::Icon::Scene, ::Icon::Sound, ::Icon::Cube, ::Icon::File, ::Icon::Character, ::Icon::Play, ::Icon::Link, ::Icon::Modifier, ::Icon::World, ::Icon::Grid};
        Icon->Icon = !hudClass.empty() ? ::Icon::Monitor : asset.directory ? ::Icon::Folder : code ? ::Icon::Code : icons[size_t(type)];
        Icon->ColorAndOpacity = asset.directory ? Colors::Rgb(0xE3B45B) : code ? Colors::AxisZ : type != EAssetType::None ? Colors::Accent : Colors::Soft;
    }
    // Long names end with dots instead of covering the next tile.
    const auto full = !hudClass.empty() ? hudClass : asset.pair ? script : (type != EAssetType::None ? path.stem() : path.filename()).u8string();
    auto text = full;
    while (text.size() > 4 && MeasureTextWidth(text == full ? text : text + "...", Label->Font) > size - 8) {
        do text.pop_back(); while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80);
        if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
    }
    Label->Text = text == full ? text : text + "...";
    if (!hudClass.empty()) ToolTipText = full + "\nHUD / UserWidget";
    else if (type != EAssetType::None) ToolTipText = full + "\n" + AssetTypeName(type); else if (text != full) ToolTipText = full;
}
void ContentTile::NativeOnInitialized() {
    // Assets can be dragged into the scene and on properties.
    if (auto* button = GetWidget<Button>("OpenButton")) button->DragPayload = [this](FDragDropOperation& operation) {
        if (folder || FAssets::TypeOf(path.u8string()) == EAssetType::None) return false;
        operation.Type = "Asset";
        operation.Payload = path.u8string();
        operation.Label = path.stem().u8string();
        return true;
    };
}
bool ContentTile::OnDragOver(const FDragDropOperation& operation, const FPointerEvent&) {
    if (!folder || operation.Type != "Asset" || !Studio().writableFolder || Studio().showEngine) return false;
    Icon->ColorAndOpacity = Colors::Accent;
    return true;
}
void ContentTile::OnDragLeave() {
    if (folder) Icon->ColorAndOpacity = Colors::Rgb(0xE3B45B);
}
bool ContentTile::OnDrop(const FDragDropOperation& operation, const FPointerEvent&) {
    OnDragLeave();
    return folder && operation.Type == "Asset" && Studio().DropInFolder(operation.Payload, path);
}
void ContentTile::Open() { if (hudClass.empty()) Studio().OpenAsset(path); else Studio().EditPage(path,hudClass); }
FReply ContentTile::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 1) return FReply::Unhandled();
    Studio().selectedScript = script;
    Studio().selectedAsset = hudClass.empty() && script.empty() ? path : std::filesystem::path();
    Studio().OpenContentMenu();
    return FReply::Handled();
}
