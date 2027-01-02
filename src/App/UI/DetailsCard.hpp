#pragma once
#include "App/UI/PropertyRows.hpp"

/** @brief What a card shows and does. Functions that are not set hide their button. */
struct FCard {
    std::string Icon, Title;
    std::vector<FPropertyField> Fields;
    std::function<std::string()> Name;              ///< Replaces the title while it can change.
    std::function<bool()> Expanded, Enabled, InEditMode;
    std::function<void(bool)> Expand, Enable, UseInEditMode;
    std::function<void()> Up, Down, Duplicate, Apply, Open, Remove;
    std::string ApplyTip, RemoveTip;
    /** Problem that is shown above the values, or an empty text. */
    std::function<std::string()> Message;
};

/** @brief Part of the Details panel with a head that opens and closes it: a modifier, a script, a joint or a body. */
BppClass(Category="Studio")
class DetailsCard : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::Image* Chevron = nullptr;
    BppProperty(BindWidget)
    BPP::Image* Icon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Title = nullptr;
    BppProperty(BindWidget)
    BPP::Button* EnableButton = nullptr;
    BppProperty(BindWidget)
    BPP::Image* EnableIcon = nullptr;
    BppProperty(BindWidget)
    BPP::Button* EditButton = nullptr;
    BppProperty(BindWidget)
    BPP::Image* EditIcon = nullptr;
    BppProperty(BindWidget)
    BPP::Button* RemoveButton = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* Body = nullptr;
    BppProperty(BindWidget)
    BPP::HorizontalBox* MessageRow = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* MessageText = nullptr;
    BppProperty(BindWidget)
    BPP::HorizontalBox* Actions = nullptr;
    BppProperty(BindWidget)
    BPP::Button* ApplyButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* OpenButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* UpButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* DownButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* DuplicateButton = nullptr;
    BppProperty(BindWidget)
    BPP::VerticalBox* Rows = nullptr;

    void Setup(FCard card);
    /** @param width Room for the card in pixels. */
    void Refresh(float width);
    /** @brief Show only rows with this text in their name. False when none is left. */
    bool SetFilter(const std::string& text);
    BppFunction()
    void ToggleExpanded();
    BppFunction()
    void ToggleEnabled();
    BppFunction()
    void ToggleInEditMode();
    BppFunction()
    void MoveUp();
    BppFunction()
    void MoveDown();
    BppFunction()
    void DuplicateCard();
    BppFunction()
    void ApplyCard();
    BppFunction()
    void OpenCode();
    BppFunction()
    void RemoveCard();
    const FPropertyList& List() const { return rows; }
private:
    FCard card;
    FPropertyList rows;
    bool searched = false;
};
