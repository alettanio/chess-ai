#include "Slate/Commands.hpp"
#include "Core/Systems/Console.hpp"
#include <algorithm>
#include <cctype>

namespace BPP::Slate {
namespace {
struct KeyName { const char* name; uint32_t key; };
constexpr KeyName KeyNames[]{
    {"Escape", VK_ESCAPE}, {"Enter", VK_RETURN}, {"Tab", VK_TAB}, {"Space", VK_SPACE}, {"Backspace", VK_BACK}, {"Delete", VK_DELETE}, {"Insert", VK_INSERT},
    {"Home", VK_HOME}, {"End", VK_END}, {"PageUp", VK_PRIOR}, {"PageDown", VK_NEXT}, {"Left", VK_LEFT}, {"Right", VK_RIGHT}, {"Up", VK_UP}, {"Down", VK_DOWN},
    {"Plus", VK_OEM_PLUS}, {"Minus", VK_OEM_MINUS}, {"Comma", VK_OEM_COMMA}, {"Period", VK_OEM_PERIOD}, {"Tilde", VK_OEM_3}};
std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
}
std::string FKeyChord::ToString() const {
    if (!Key) return {};
    std::string text = std::string(Ctrl ? "Ctrl+" : "") + (Shift ? "Shift+" : "") + (Alt ? "Alt+" : "");
    if ((Key >= 'A' && Key <= 'Z') || (Key >= '0' && Key <= '9')) return text + char(Key);
    if (Key >= VK_F1 && Key <= VK_F24) return text + "F" + std::to_string(Key - VK_F1 + 1);
    for (const auto& k : KeyNames) if (k.key == Key) return text + k.name;
    return text + "Key" + std::to_string(Key);
}
FKeyChord FKeyChord::Parse(const std::string& text) {
    FKeyChord chord;
    for (size_t begin = 0; begin <= text.size();) {
        const auto end = std::min(text.find('+', begin), text.size());
        const auto part = Lower(text.substr(begin, end - begin));
        begin = end + 1;
        if (part == "ctrl") { chord.Ctrl = true; continue; }
        if (part == "shift") { chord.Shift = true; continue; }
        if (part == "alt") { chord.Alt = true; continue; }
        if (chord.Key || part.empty()) return {};
        const auto number = [&](size_t from) { return part.size() > from && part.size() < from + 4 && part.find_first_not_of("0123456789", from) == std::string::npos ? std::stoi(part.substr(from)) : -1; };
        if (part.size() == 1 && std::isalnum(static_cast<unsigned char>(part[0]))) chord.Key = uint32_t(std::toupper(static_cast<unsigned char>(part[0])));
        else if (part[0] == 'f' && number(1) >= 1 && number(1) <= 24) chord.Key = uint32_t(VK_F1 + number(1) - 1);
        else if (part.rfind("key", 0) == 0 && number(3) > 0 && number(3) < 256) chord.Key = uint32_t(number(3));
        else for (const auto& k : KeyNames) if (Lower(k.name) == part) chord.Key = k.key;
        if (!chord.Key) return {};
    }
    return chord.Key ? chord : FKeyChord{};
}

FUICommand& FUICommandList::Map(FUICommand command) {
    command.DefaultChord = command.Chord;
    if (command.Label.empty()) command.Label = command.Name;
    const auto name = command.Name;
    auto& entry = commands[name] = std::move(command);
    if (const auto it = saved.find(name); it != saved.end()) Rebind(name, it->second);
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
    for (const auto& [name, command] : commands) {
        if (!command.Chord.Matches(event)) continue;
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
std::string FUICommandList::Rebind(const std::string& name, FKeyChord chord) {
    auto* command = Find(name);
    if (!command) return {};
    std::string previous;
    if (chord.IsValid()) for (auto& [other, entry] : commands) if (other != name && entry.Chord == chord) { entry.Chord = {}; previous = other; }
    command->Chord = chord;
    return previous;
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
    for (const auto& [name, chord] : saved) Rebind(name, chord);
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
