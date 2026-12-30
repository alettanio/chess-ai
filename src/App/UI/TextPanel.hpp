#pragma once
#include "App/UI/AreaPanel.hpp"
#include "Core/ReflectionMarkers.hpp"

struct FTextDocument;

/** @brief Edits text files of Engine/Content. Several areas may show the same file. */
BppClass(Category="Studio")
class TextPanel : public AreaPanel {
public:
    BppProperty(BindWidget)
    BPP::ComboBoxString* Files = nullptr;
    BppProperty(BindWidget)
    BPP::Button* SaveButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Notice = nullptr;
    /** Line numbers and the text are created by the code. */
    BppProperty(BindWidget)
    BPP::SizeBox* NumberHost = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* TextHost = nullptr;
    ~TextPanel() override;

    BppFunction(Category="Text", Tooltip="Read the list of files again")
    void ListFiles();
    BppFunction(Category="Text")
    void FileChosen();
    BppFunction(Category="Text", Tooltip="Save the file  (Ctrl+S)")
    void Save();
    BppFunction(Category="Text", Tooltip="Save all changed files")
    void SaveAll();

    /** @brief Show a file. False when it is no text or too large. */
    bool Open(const std::filesystem::path& path, int line = 0);
    void GoToLine(int line);
    /** @brief Write changed files to build/Backup/Text, because the program ends. */
    static void KeepUnsaved();

    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void OnRefresh() override;
    void OnAreaResized(FVector2D size) override;
    void Focus() override;
    BPP::FReply OnKeyDown(const BPP::FKeyEvent& event) override;
private:
    std::unique_ptr<BPP::MultiLineEditableTextBox> text;
    std::unique_ptr<BPP::Widget> numbers;
    std::vector<std::filesystem::path> files;
    std::shared_ptr<FTextDocument> document;
    uint64_t revision = 0;          ///< Version of the document that the text box shows.
    int goTo = 0;                   ///< Line to show when the size of the text box is known.
    float checkTime = 0;
    bool listing = false;

    void Show(std::shared_ptr<FTextDocument> next);
    void Edited();
    bool Write(FTextDocument& target);
};
