#include "App/UI/Menus.hpp"

void ContentMenu::OnRefresh() {
    auto& studio = Studio();
    const bool script = !studio.selectedScript.empty();
    const bool asset = !studio.selectedAsset.empty();
    Caption->Text = asset ? studio.selectedAsset.stem().u8string() : script ? studio.selectedScript : studio.writableFolder ? "Content folder" : "Read-only folder";
    RenameButton->bIsEnabled = DeleteButton->bIsEnabled = script && studio.writableFolder;
    ExportButton->bIsEnabled = asset;
    TrashButton->bIsEnabled = asset && studio.writableFolder;
    NewScriptButton->bIsEnabled = NewFolderButton->bIsEnabled = studio.writableFolder;
}
