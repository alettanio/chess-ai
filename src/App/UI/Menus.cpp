#include "App/UI/Menus.hpp"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"

void SnapMenu::NativeOnInitialized() {
    using Field = FPropertyField;
    std::vector<Field> fields{Field::Setting("Snap.Enabled"), Field::Setting("Snap.To"), Field::Heading("Used for"), Field::Setting("Snap.Moves"), Field::Setting("Snap.Turns"), Field::Setting("Snap.Sizes")};
    fields[0].Label = "Snapping";
    const auto steps = [] { return !Studio().scene.SnapsToThings(); };
    auto heading = Field::Heading("Steps");
    heading.Shown = steps;
    fields.push_back(heading);
    for (const char* name : {"Snap.Move", "Snap.Rotate", "Snap.Scale"}) fields.push_back(Field::Setting(name).When(steps));
    fields.push_back(Field::Setting("Snap.Align").When([] { return Studio().scene.snapTo == BPP::SceneEditor::ESnapTo::Surface; }));
    rows.Build(Rows, fields);
    RebuildTree();
}
void SnapMenu::OnRefresh() { rows.Refresh(264); }

void ContentMenu::OnRefresh() {
    auto& studio = Studio();
    const bool script = !studio.selectedScript.empty();
    const auto& path = studio.selectedAsset;
    const auto type = path.empty() ? EAssetType::None : FAssets::TypeOf(path.u8string());
    const bool asset = type != EAssetType::None;
    const bool editable = studio.writableFolder && (script || !path.empty());
    Caption->Text = script ? studio.selectedScript : !path.empty() ? (asset ? path.stem() : path.filename()).u8string()
        : studio.writableFolder ? "Content" : "Read-only folder";
    SetShown(GetWidgetFromName("RenameButton"), editable);
    SetShown(GetWidgetFromName("DeleteButton"), editable);
    SetShown(GetWidgetFromName("CopyAssetButton"), editable && asset);
    SetShown(GetWidgetFromName("UsesButton"), asset);
    SetShown(GetWidgetFromName("EditPrefabButton"), type == EAssetType::Prefab);
    SetShown(GetWidgetFromName("EditMaterialButton"), type == EAssetType::Material);
    SetShown(GetWidgetFromName("ExportButton"), type == EAssetType::Model || type == EAssetType::Mesh ||
        type == EAssetType::Texture || type == EAssetType::Sound);
    SetShown(ContentAddButton, studio.writableFolder);
}

void ContentAddMenu::OnRefresh() {
    SetShown(GetWidgetFromName("NewHudButton"), FProject::Get().IsOpen());
    auto& studio = Studio();
    const auto& scene = studio.scene;
    const bool selected = scene.active >= 0;
    const bool mesh = selected && BPP::SceneEditor::IsMesh(scene.components[scene.active].kind);
    SetShown(GetWidgetFromName("InstanceButton"), !studio.selectedAsset.empty() &&
        FAssets::TypeOf(studio.selectedAsset.u8string()) == EAssetType::Material);
    SetShown(GetWidgetFromName("SelectionLabel"), selected);
    SetShown(GetWidgetFromName("SaveAssetButton"), mesh);
    SetShown(GetWidgetFromName("SaveMaterialButton"), mesh);
    SetShown(GetWidgetFromName("PrefabButton"), selected);
}
