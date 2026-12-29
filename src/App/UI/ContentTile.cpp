#include "App/UI/ContentTile.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
using namespace BPP;

void ContentTile::Setup(const StudioUI::Asset& asset, float size) {
    path = asset.path;
    script = asset.pair ? path.stem().u8string() : std::string();
    Size->WidthOverride = size;
    Size->HeightOverride = size + 24;
    const auto extension = path.extension().string();
    const bool picture = extension == ".bc7";
    SetShown(Picture, picture);
    SetShown(Icon, !picture);
    // A multiple of eight is drawn without filtering.
    if (auto* slot = dynamic_cast<BoxSlot*>(Icon->Slot)) slot->DesiredSize = FVector2D(1, 1) * std::max(24.f, std::round(size * .56f / 8) * 8);
    if (picture) {
        std::error_code ignored;
        const auto relative = std::filesystem::relative(path, ignored);
        Picture->Brush.ResourceName = (ignored ? path : relative).generic_string();
    } else {
        const bool code = extension == ".cpp" || extension == ".hpp";
        Icon->Icon = asset.directory ? ::Icon::Folder : code ? ::Icon::Code : extension == ".scene" ? ::Icon::Scene : ::Icon::File;
        Icon->ColorAndOpacity = asset.directory ? Colors::Rgb(0xE3B45B) : code ? Colors::AxisZ : extension == ".scene" ? Colors::Accent : Colors::Soft;
    }
    // Long names end with dots instead of covering the next tile.
    const auto full = asset.pair ? script : path.filename().u8string();
    auto text = full;
    while (text.size() > 4 && MeasureTextWidth(text == full ? text : text + "...", Label->Font) > size - 8) {
        do text.pop_back(); while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80);
        if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
    }
    Label->Text = text == full ? text : text + "...";
    if (text != full) ToolTipText = full;
}
void ContentTile::Open() { Studio().OpenAsset(path); }
FReply ContentTile::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 1) return FReply::Unhandled();
    Studio().selectedScript = script;
    Studio().OpenContentMenu();
    return FReply::Handled();
}
