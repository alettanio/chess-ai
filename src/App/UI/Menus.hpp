#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

BppClass(Category="Studio")
class FileMenu : public StudioMenu {};
BppClass(Category="Studio")
class AddMenu : public StudioMenu {};
BppClass(Category="Studio")
class MeshMenu : public StudioMenu {};
BppClass(Category="Studio")
class LightMenu : public StudioMenu {};
BppClass(Category="Studio")
class CameraMenu : public StudioMenu {};
/** @brief Menus of Edit Mode and of the selected objects. They open at the mouse, see EditMode.cpp. */
BppClass(Category="Studio")
class MergeMenu : public StudioMenu {};
BppClass(Category="Studio")
class MeshDeleteMenu : public StudioMenu {};
BppClass(Category="Studio")
class EditMenu : public StudioMenu {};
BppClass(Category="Studio")
class ObjectMenu : public StudioMenu {};
/** @brief Commands of the content browser at the mouse. */
BppClass(Category="Studio")
class ContentMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Caption = nullptr;
    BppProperty(BindWidget)
    BPP::Button* RenameButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* DeleteButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* NewScriptButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* NewFolderButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* ExportButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* TrashButton = nullptr;
    void OnRefresh() override;
};
