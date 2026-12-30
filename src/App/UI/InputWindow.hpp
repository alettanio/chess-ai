#pragma once
#include "App/UI/SettingsWindow.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Heading with a button that adds a row below it. */
BppClass(Category="Studio")
class InputHeading : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Title = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Info = nullptr;
    int Kind = 0;
    BppFunction()
    void Add();
};

/** @brief One key of the game: what it does on the left, the key on the right. */
BppClass(Category="Studio")
class InputRow : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::EditableTextBox* NameBox = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* Function = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* Arguments = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* Event = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* Source = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Scale = nullptr;
    BppProperty(BindWidget)
    BPP::InputKeySelector* Key = nullptr;

    size_t Index = 0;
    void Setup(size_t index);
    BppFunction()
    void Changed();
    BppFunction()
    void Remove();
private:
    bool ready = false;
};

/** @brief Keys of the game, stored in Engine/Config/Input.json. Changes work at once, also while the game runs. */
BppClass(Category="Studio")
class InputWindow : public StudioWindow {
public:
    enum EKind { Action, Axis, Call };
    struct FEntry { int Kind = Action; std::string Name, Key, Arguments; float Scale = 1; bool Released = false; };
    BppProperty(BindWidget)
    BPP::ScrollBox* Rows = nullptr;
    std::vector<FEntry> Entries;
    ~InputWindow() override;

    BppFunction(Tooltip="Restore the keys for walking, looking and jumping")
    void ResetAll();
    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void Rebuild() { rebuild = true; }
    /** @brief Give the entries to the game and save them. */
    void Store();
private:
    std::vector<std::unique_ptr<StudioWidget>> rows;
    bool rebuild = false;
    void Read();
    void Clear();
};
