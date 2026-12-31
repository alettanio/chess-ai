#include "App/UI/ContentTile.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
#include "Engine/Assets/Assets.hpp"
using namespace BPP;

void ContentTile::Setup(const StudioUI::Asset& asset, float size) {
    path = asset.path;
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
        static const char* const icons[size_t(EAssetType::Count)] = {::Icon::File, ::Icon::Texture, ::Icon::Mesh, ::Icon::Material, ::Icon::Cube, ::Icon::Scene, ::Icon::Sound};
        Icon->Icon = asset.directory ? ::Icon::Folder : code ? ::Icon::Code : icons[size_t(type)];
        Icon->ColorAndOpacity = asset.directory ? Colors::Rgb(0xE3B45B) : code ? Colors::AxisZ : type != EAssetType::None ? Colors::Accent : Colors::Soft;
    }
    // Long names end with dots instead of covering the next tile.
    const auto full = asset.pair ? script : (type != EAssetType::None ? path.stem() : path.filename()).u8string();
    auto text = full;
    while (text.size() > 4 && MeasureTextWidth(text == full ? text : text + "...", Label->Font) > size - 8) {
        do text.pop_back(); while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80);
        if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
    }
    Label->Text = text == full ? text : text + "...";
    if (type != EAssetType::None) ToolTipText = full + "\n" + AssetTypeName(type); else if (text != full) ToolTipText = full;
}
void ContentTile::Open() { Studio().OpenAsset(path); }
FReply ContentTile::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 1) return FReply::Unhandled();
    Studio().selectedScript = script;
    Studio().selectedAsset = FAssets::TypeOf(path.u8string()) != EAssetType::None ? path : std::filesystem::path();
    Studio().OpenContentMenu();
    return FReply::Handled();
}
