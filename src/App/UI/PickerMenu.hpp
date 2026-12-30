#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief One row of a PickerMenu. Rows of the same category belong together. */
struct FPickerItem {
    std::string Label, Value, Icon, Category, ToolTip;
};

/** @brief List with a search field, for modifiers, scripts and objects. Open it with StudioUI::OpenPicker. */
BppClass(Category="Studio")
class PickerMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Caption = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* SearchBox = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* ListSize = nullptr;
    BppProperty(BindWidget)
    BPP::ListView* List = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Info = nullptr;

    void Setup(const std::string& title, std::vector<FPickerItem> items, std::function<void(const std::string&)> chosen);
    BppFunction()
    void SearchChanged(std::string Text);
    BppFunction(Tooltip="Take the first row that fits to the search")
    void ChooseFirst();
    BppFunction()
    void RowChosen();
    void NativeTick(float seconds) override;
private:
    int hovered = -2;
    std::vector<FPickerItem> items;
    std::vector<int> rows;                  ///< Item of each row, -1 for the name of a category.
    std::function<void(const std::string&)> chosen;
    void BuildRows();
    void Choose(int item);
};
