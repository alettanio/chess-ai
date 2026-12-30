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
    void OnRefresh() override;
private:
    std::vector<int> rowObjects;            ///< Object of each visible row.
};
