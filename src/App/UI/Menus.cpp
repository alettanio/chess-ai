#include "App/UI/Menus.hpp"

void ContentMenu::OnRefresh() {
    auto& studio = Studio();
    const bool script = !studio.selectedScript.empty();
    Caption->Text = script ? studio.selectedScript : studio.writableFolder ? "Content folder" : "Read-only folder";
    RenameButton->bIsEnabled = DeleteButton->bIsEnabled = script && studio.writableFolder;
    NewScriptButton->bIsEnabled = NewFolderButton->bIsEnabled = studio.writableFolder;
}
