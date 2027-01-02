#pragma once
#include "App/UI/PropertyRows.hpp"
#include "App/UI/Templates.hpp"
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
BppClass(Category="Studio")
class VertexMenu : public StudioMenu {};
BppClass(Category="Studio")
class EdgeMenu : public StudioMenu {};
BppClass(Category="Studio")
class FaceMenu : public StudioMenu {};
BppClass(Category="Studio")
class NormalsMenu : public StudioMenu {};
BppClass(Category="Studio")
class MeshSelectMenu : public StudioMenu {};
BppClass(Category="Studio")
class ApplyMenu : public StudioMenu {};
BppClass(Category="Studio")
class MirrorMenu : public StudioMenu {};
/** @brief What snapping looks for and when it works, beside the switch in the header of the viewport. */
BppClass(Category="Studio")
class SnapMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    BPP::VerticalBox* Rows = nullptr;
    ~SnapMenu() override { RemoveFromParent(); rows.Clear(); }
    void NativeOnInitialized() override;
    void OnRefresh() override;
private:
    FPropertyList rows;
};
/** @brief Commands of the content browser at the mouse. */
BppClass(Category="Studio")
class ContentMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Caption = nullptr;
    BppProperty(BindWidget)
    MenuItem* ContentAddButton = nullptr;
    void OnRefresh() override;
};
BppClass(Category="Studio")
class ContentAddMenu : public StudioMenu {
public:
    void OnRefresh() override;
};
