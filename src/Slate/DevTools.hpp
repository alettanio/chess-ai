#pragma once
#include "PWidget/Pannels.hpp"
#include "Slate/Slate.hpp"
#include <memory>

namespace BPP::Slate {
class FSlateApplication;

/** @brief Console window with history, completion and help. It runs the commands of FConsole. */
class SLATE_API FConsoleWindow {
public:
    explicit FConsoleWindow(FSlateApplication& application);
    ~FConsoleWindow();
    void Toggle() { SetOpen(!IsOpen()); }
    void SetOpen(bool open);
    bool IsOpen() const;
    /** @brief Open the console with the key left of 1. Call it for keys that no widget used. */
    bool OnKey(const FKeyEvent& event);
    /** @brief Show new output. Call once per frame after FSlateApplication::Tick. */
    void Tick();
    /** Share of the window height that the console covers. */
    float Height = 0.42f;
private:
    struct Data;
    std::unique_ptr<Data> data;
};

/**
 * @brief Output and command line of FConsole for any page, for example an area of the editor.
 * The page places both widgets. It must remove them from its panels before this object is destroyed.
 */
class SLATE_API FConsoleView {
public:
    FConsoleView();
    ~FConsoleView();
    Widget* Output() const;
    Widget* Input() const;
    /** @brief Show only lines that contain the text. */
    void SetFilter(const std::string& text);
    /** @brief Show new output. Call once per frame. Returns true after a change. */
    bool Tick();
    /** @brief Call before the focus is given by the key left of 1, because that key also types a character. */
    void IgnoreNextKey();
    /** @brief True once after Escape or the console key was pressed in the command line. */
    bool ConsumeClose();
private:
    struct Data;
    std::unique_ptr<Data> data;
};
/** @brief The content of FProfilerOverlay as a widget for a page. */
SLATE_API std::unique_ptr<Widget> CreateProfilerView();

/** @brief Frame graph, scopes of FProfiler and its counters in a corner of the viewport. */
class SLATE_API FProfilerOverlay {
public:
    FProfilerOverlay();
    ~FProfilerOverlay();
    void SetVisible(bool visible);
    bool IsVisible() const;
    /** @brief Upper right corner of the overlay in window pixels, measured from the right edge. */
    void SetPosition(FVector2D offset);
private:
    struct Data;
    std::unique_ptr<Data> data;
};
}
