#pragma once
/*
 * Commands with shortcuts (Unreal FUICommandInfo and FUICommandList). Menus, toolbars and the keyboard
 * share one definition, and the user can change every shortcut.
 */
#include "Core/Json.hpp"
#include "PWidget/KeyChord.hpp"
#include "Slate/Slate.hpp"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace BPP::Slate {
using BPP::FKeyChord;

struct FUICommand {
    std::string Name, Label, ToolTip;       ///< Name is the permanent key, for example "Scene.Save".
    std::string Category;                   ///< Heading in the list of key bindings.
    /** Commands of different contexts may share a key, for example X in the viewport and X while moving an object. */
    std::string Context;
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
    /** @brief Change a shortcut. A command of the same context that already uses it loses it; its name is returned. */
    std::string Rebind(const std::string& name, FKeyChord chord);
    /** @brief Command of the same context that already uses the key, or null. */
    const FUICommand* FindConflict(const std::string& name, FKeyChord chord) const;
    void ResetChord(const std::string& name);
    void ResetAllChords();
    /** @brief All commands in the order they were added, which keeps related ones together. */
    std::vector<const FUICommand*> Ordered() const;
    /** Called after every change of a shortcut. */
    std::function<void()> OnChordsChanged;
    /** @brief Only shortcuts that differ from the defaults. */
    FJson SaveChords() const;
    void LoadChords(const FJson& json);
    /** @brief Every command also becomes a console command with its own name. */
    void AddToConsole() const;
    const std::map<std::string, FUICommand>& All() const { return commands; }
private:
    std::map<std::string, FUICommand> commands;
    std::map<std::string, FKeyChord> saved;
    std::vector<std::string> order;
};
}
