#include "Slate/Commands.hpp"
#include "Core/Systems/Console.hpp"
#include <algorithm>
#include <cctype>

namespace BPP::Slate {
namespace {
std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
}
FUICommand& FUICommandList::Map(FUICommand command) {
    command.DefaultChord = command.Chord;
    if (command.Label.empty()) command.Label = command.Name;
    const auto name = command.Name;
    if (!commands.count(name)) order.push_back(name);
    auto& entry = commands[name] = std::move(command);
    if (const auto it = saved.find(name); it != saved.end()) entry.Chord = it->second;
    return entry;
}
FUICommand* FUICommandList::Find(const std::string& name) { const auto it = commands.find(name); return it == commands.end() ? nullptr : &it->second; }
bool FUICommandList::CanExecute(const std::string& name) const {
    const auto it = commands.find(name);
    return it != commands.end() && it->second.Execute && (!it->second.CanExecute || it->second.CanExecute());
}
bool FUICommandList::Execute(const std::string& name) {
    if (!CanExecute(name)) return false;
    // The command may change the list, for example by loading other shortcuts.
    const auto run = commands.at(name).Execute;
    run();
    return true;
}
bool FUICommandList::ProcessKey(const FKeyEvent& event) {
    // Several contexts may use the key. The first one that is active now wins.
    for (const auto& name : order) {
        const auto& command = commands.at(name);
        if (!command.Chord.Matches(event) || !CanExecute(name)) continue;
        if (event.Repeat && !command.Repeatable) return true;
        return Execute(name);
    }
    return false;
}
std::vector<const FUICommand*> FUICommandList::Search(const std::string& text) const {
    const auto wanted = Lower(text);
    std::vector<std::pair<size_t, const FUICommand*>> found;
    for (const auto& [name, command] : commands) {
        const auto at = std::min(Lower(command.Label).find(wanted), Lower(name).find(wanted));
        if (at != std::string::npos) found.emplace_back(at, &command);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<const FUICommand*> result;
    for (const auto& [at, command] : found) result.push_back(command);
    return result;
}
const FUICommand* FUICommandList::FindConflict(const std::string& name, FKeyChord chord) const {
    const auto own = commands.find(name);
    if (own == commands.end() || !chord.IsValid()) return nullptr;
    for (const auto& [other, entry] : commands) if (other != name && entry.Chord == chord && entry.Context == own->second.Context) return &entry;
    return nullptr;
}
std::string FUICommandList::Rebind(const std::string& name, FKeyChord chord) {
    auto* command = Find(name);
    if (!command) return {};
    std::string previous;
    while (const auto* conflict = FindConflict(name, chord)) { previous = conflict->Name; commands.at(previous).Chord = {}; }
    command->Chord = chord;
    if (OnChordsChanged) OnChordsChanged();
    return previous;
}
void FUICommandList::ResetChord(const std::string& name) { if (const auto* command = Find(name)) Rebind(name, command->DefaultChord); }
void FUICommandList::ResetAllChords() {
    saved.clear();
    for (auto& [name, command] : commands) command.Chord = command.DefaultChord;
    if (OnChordsChanged) OnChordsChanged();
}
std::vector<const FUICommand*> FUICommandList::Ordered() const {
    std::vector<const FUICommand*> result;
    for (const auto& name : order) result.push_back(&commands.at(name));
    return result;
}
FJson FUICommandList::SaveChords() const {
    FJson json = FJson::Object();
    for (const auto& [name, chord] : saved) if (!commands.count(name)) json.Set(name, chord.ToString());
    for (const auto& [name, command] : commands) if (!(command.Chord == command.DefaultChord)) json.Set(name, command.Chord.ToString());
    return json;
}
void FUICommandList::LoadChords(const FJson& json) {
    saved.clear();
    for (const auto& [name, value] : json.Items()) saved[name] = FKeyChord::Parse(value.AsString());
    for (auto& [name, command] : commands) command.Chord = command.DefaultChord;
    for (const auto& [name, chord] : saved) if (auto* command = Find(name)) command->Chord = chord;
}
void FUICommandList::AddToConsole() const {
    for (const auto& [name, command] : commands) {
        const auto run = command.Execute;
        const auto allowed = command.CanExecute;
        FConsole::Get().Command(name, command.Label + (command.Chord.IsValid() ? " (" + command.Chord.ToString() + ")" : ""), [run, allowed, title = name](const FConsole::FArguments&) {
            if (allowed && !allowed()) FConsole::Get().Print(title + " is not available now");
            else if (run) run();
        });
    }
}
}
