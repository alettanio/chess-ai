#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Asks what happens to changes before a level or the editor closes. */
BppClass(Category="Studio")
class UnsavedWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Names = nullptr;
    void OnRefresh() override;
};

/** @brief Chooses an image of the computer and converts it to a texture. */
BppClass(Category="Studio")
class ImportWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* PathText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Notice = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* SearchBox = nullptr;
    BppProperty(BindWidget)
    BPP::ListView* Files = nullptr;
    BppFunction()
    void OpenItem();
    BppFunction()
    void ParentFolder();
    BppFunction()
    void SearchChanged(std::string Text);
    void NativeOnInitialized() override;
private:
    std::filesystem::path folder;
    std::vector<std::filesystem::path> items;
    void Scan();
};

/** @brief Textures of the project as pictures. A click assigns one to the selected mesh. */
BppClass(Category="Studio")
class TextureWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Notice = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* SearchBox = nullptr;
    BppProperty(BindWidget)
    BPP::WrapBox* Tiles = nullptr;
    ~TextureWindow() override;
    BppFunction()
    void SearchChanged(std::string Text);
    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
private:
    std::vector<std::unique_ptr<StudioWidget>> rows;
    bool rebuild = true;
};

/** @brief All shortcuts with the keys that are valid now. */
BppClass(Category="Studio")
class HelpWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::RichTextBlock* LeftColumn = nullptr;
    BppProperty(BindWidget)
    BPP::RichTextBlock* RightColumn = nullptr;
    void OnRefresh() override;
};

/** @brief Asks for a name before a script, a folder or a level is created, renamed or removed. */
BppClass(Category="Studio")
class ScriptWindow : public StudioWindow {
public:
    enum class EAction { Create, Rename, Delete, Folder, Level, Asset, RenameEntry, TrashEntry, Hud };
    BppProperty(BindWidget)
    BPP::TextBlock* Title = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Info = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Notice = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* NameBox = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* ApplyText = nullptr;
    BppProperty(BindWidget)
    BPP::SegmentedControl* Kind = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* KindInfo = nullptr;
    void Setup(EAction action);
    BppFunction()
    void Apply();
    BppFunction()
    void KindChanged();
private:
    EAction action = EAction::Create;
};
