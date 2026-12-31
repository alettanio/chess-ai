#pragma once
#include "App/UI/AreaPanel.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Messages of the program and a command line. It uses the same console as the window that opens with the key left of 1. */
BppClass(Category="Studio")
class ConsolePanel : public AreaPanel {
public:
    BppProperty(BindWidget)
    BPP::SizeBox* OutputHost = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* InputHost = nullptr;
    ~ConsolePanel() override;

    BppFunction(Category="Console")
    void FilterChanged(std::string Text);
    BppFunction(Category="Console", Tooltip="Remove all lines")
    void Clear();
    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void Focus() override;
    /** @brief Like Focus(), but the key that was pressed is not typed. */
    void FocusFromKey();
private:
    std::unique_ptr<BPP::Slate::FConsoleView> console;
};
