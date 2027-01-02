#pragma once
#include "App/UI/AreaPanel.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief List of all objects. */
BppClass(Category="Studio")
class OutlinerPanel : public AreaPanel {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* ObjectCount = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* OutlinerSearch = nullptr;
    BppProperty(BindWidget)
    BPP::ListView* Outliner = nullptr;

    BppFunction(Category="Outliner")
    void SearchObjects(std::string Text);
    BppFunction(Category="Outliner")
    void SelectionChanged();
    BppFunction(Category="Outliner", Tooltip="Move the camera to the object")
    void ObjectActivated();
    BppFunction(Category="Outliner", Opens="PickerMenu", Tooltip="Filter, order and folders")
    void OpenFilter();
    void OnRefresh() override;
    void NativeOnInitialized() override;
private:
    std::vector<int> rowObjects;            ///< Object of each visible row, -1 for a folder.
    std::vector<std::string> rowKeys;       ///< Number of the object or path of the folder. Folders for a kind begin with '#'.
    std::set<std::string> closed;
    std::vector<int> ObjectsOf(int32_t row) const;
    void RowButton(int32_t row, int32_t button);
    bool MoveTo(int32_t from, int32_t to);
};
