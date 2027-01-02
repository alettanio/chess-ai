#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Opens a project or makes a new one. Stays on the screen until a project is open. */
BppClass(Category="Studio")
class ProjectWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::Button* CloseButton = nullptr;
    BppProperty(BindWidget)
    BPP::ListView* Recent = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* RecentInfo = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* RecentNotice = nullptr;
    BppProperty(BindWidget)
    BPP::Button* OpenButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* RemoveButton = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* NameBox = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* FolderBox = nullptr;
    BppProperty(BindWidget)
    BPP::SegmentedControl* Template = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* TemplateInfo = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* CopyLibraries = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* CopyContent = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* CopyContentText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* PathText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Notice = nullptr;
    BppProperty(BindWidget)
    BPP::Button* CreateButton = nullptr;

    bool CanClose() const override;
    /** @brief Quits the program while no project is open. */
    void Close() override;
    BppFunction()
    void OpenItem();
    BppFunction()
    void Browse();
    BppFunction()
    void RemoveItem();
    BppFunction()
    void ItemChosen();
    BppFunction()
    void ChooseFolder();
    BppFunction()
    void Changed();
    BppFunction()
    void CreateProject();
    void NativeOnInitialized() override;
private:
    std::vector<FRecentProject> projects;
    const FRecentProject* Chosen() const;
    void ShowRecent();
    void OpenFile(const std::string& file);
};

/** @brief Settings of the open project and the finished game. */
BppClass(Category="Studio")
class GameWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::EditableTextBox* TitleBox = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* Level = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Width = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Height = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* Fullscreen = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* CopyLibraries = nullptr;
    BppProperty(BindWidget)
    BPP::Button* PackageButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* PackageText = nullptr;
    ~GameWindow() override;
    BppFunction()
    void InstallLibraries();
    BppFunction()
    void Changed();
    BppFunction()
    void Play();
    BppFunction()
    void Package();
    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void OnRefresh() override;
private:
    bool ready = false, unsaved = false, packaging = false;
    void Save();
};
