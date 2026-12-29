#pragma once
/*
 * Commands with shortcuts (Unreal FUICommandInfo and FUICommandList). Menus, toolbars and the keyboard
 * share one definition, and the user can change every shortcut.
 */
#include "Core/Json.hpp"
#include "PWidget/Pannels.hpp"
#include "Slate/Slate.hpp"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace BPP::Slate {
struct SLATE_API FKeyChord {
    uint32_t Key = 0;
    bool Ctrl = false, Shift = false, Alt = false;

    bool IsValid() const { return Key != 0; }
    bool Matches(const FKeyEvent& e) const { return Key && e.Key == Key && e.Ctrl == Ctrl && e.Shift == Shift && e.Alt == Alt; }
    bool operator==(const FKeyChord& o) const { return Key == o.Key && Ctrl == o.Ctrl && Shift == o.Shift && Alt == o.Alt; }
    /** @brief For example "Ctrl+Shift+S". */
    std::string ToString() const;
    /** @brief Invalid when the text names no known key. */
    static FKeyChord Parse(const std::string& text);
};

struct FUICommand {
    std::string Name, Label, ToolTip;       ///< Name is the permanent key, for example "Scene.Save".
    FKeyChord Chord, DefaultChord;
    std::function<void()> Execute;
    std::function<bool()> CanExecute;       ///< Missing means always.
    std::function<bool()> IsChecked;        ///< Present for toggles.
    bool Repeatable = false;                ///< Runs again while the key is held.
};

class SLATE_API FUICommandList {
public:
    /** @brief Add or replace a command. A saved shortcut wins over the given one. */
    FUICommand& Map(FUICommand command);
    FUICommand* Find(const std::string& name);
    bool CanExecute(const std::string& name) const;
    bool Execute(const std::string& name);
    /** @brief Run the command of a key press. Returns true when the key was used. */
    bool ProcessKey(const FKeyEvent& event);
    /** @brief Commands whose label or name contains the text, for a command palette. */
    std::vector<const FUICommand*> Search(const std::string& text) const;
    /** @brief Change a shortcut. A command that already uses it loses it; its name is returned. */
    std::string Rebind(const std::string& name, FKeyChord chord);
    /** @brief Only shortcuts that differ from the defaults. */
    FJson SaveChords() const;
    void LoadChords(const FJson& json);
    /** @brief Every command also becomes a console command with its own name. */
    void AddToConsole() const;
    const std::map<std::string, FUICommand>& All() const { return commands; }
private:
    std::map<std::string, FUICommand> commands;
    std::map<std::string, FKeyChord> saved;
};
}
