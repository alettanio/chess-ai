#include "Core/Systems/Console.hpp"
#include "Core/Text.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Core/Logger/Logger.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

namespace {
using BPP::Lower;
std::string Trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}
/** @brief Split words. Quotes keep spaces and semicolons inside one word. */
std::vector<std::vector<std::string>> Parse(const std::string& line) {
    std::vector<std::vector<std::string>> commands(1);
    std::string word;
    bool quoted = false, started = false;
    auto finish = [&] { if (started) commands.back().push_back(word); word.clear(); started = false; };
    for (const char c : line) {
        if (c == '"') { quoted = !quoted; started = true; }
        else if (!quoted && (c == ' ' || c == '\t')) finish();
        else if (!quoted && c == ';') { finish(); commands.emplace_back(); }
        else { word += c; started = true; }
    }
    finish();
    return commands;
}
struct FCommand { std::string name, help; std::function<void(const FConsole::FArguments&)> run; uint8_t flags; };
}

struct FConsole::Data {
    // Recursive because commands and change callbacks use the console again.
    mutable std::recursive_mutex guard;
    std::map<std::string, IConsoleVariable*> variables;
    std::map<std::string, FCommand> commands;
    std::map<std::string, std::string> pending;   ///< Config values whose variable does not exist yet.
    std::vector<std::string> history;
    std::deque<std::string> output;
    uint64_t revision = 0;
    bool cheats = false;
};

IConsoleVariable::IConsoleVariable(const char* n, BppValue v, const char* h, uint8_t f, double l, double u)
    : name(n), help(h), value(v), initial(std::move(v)), flags(f), low(l), high(u) { FConsole::Get().Register(this); }
IConsoleVariable::~IConsoleVariable() { FConsole::Get().Unregister(this); }
bool IConsoleVariable::Set(const BppValue& source) {
    auto next = source.ConvertTo(initial.Type());
    if (low < high && initial.Type() != EBppType::Bool && initial.Type() != EBppType::String) {
        const double number = next.AsFloat();
        if (!std::isfinite(number)) return false;
        next = BppValue(std::clamp(number, low, high)).ConvertTo(initial.Type());
    }
    if (next.AsString() == value.AsString()) return false;
    value = next;
    Store(value);
    // A callback may register another one, so the list is walked by index.
    for (size_t i = 0; i < changed.size(); ++i) changed[i](value);
    return true;
}

FConsole& FConsole::Get() { static FConsole* console = new FConsole; return *console; }
FConsole::FConsole() : data(new Data) {
    Command("help", "List commands and variables. help <text> filters the list", [this](const FArguments& args) {
        const auto filter = args.empty() ? "" : Lower(args[0]);
        auto matches = [&](const std::string& name) { return filter.empty() || Lower(name).find(filter) != std::string::npos; };
        for (const auto& [key, command] : data->commands) if (matches(key)) Print(command.name + "  -  " + command.help);
        for (const auto& [key, variable] : data->variables) if (matches(key)) Print(variable->Name() + " = " + variable->Value().AsString() + "  -  " + variable->Help());
    });
    Command("reset", "Restore the default value of a variable", [this](const FArguments& args) {
        auto* variable = args.empty() ? nullptr : Find(args[0]);
        if (!variable) { Print("reset <variable>"); return; }
        variable->Set(variable->Default());
        Print(variable->Name() + " = " + variable->Value().AsString());
    });
    Command("toggle", "Switch a variable between 0 and 1", [this](const FArguments& args) {
        auto* variable = args.empty() ? nullptr : Find(args[0]);
        if (!variable) { Print("toggle <variable>"); return; }
        Execute(variable->Name() + " " + (variable->Value().AsBool() ? "0" : "1"));
    });
    Command("cheats", "Allow variables and commands marked as cheats", [this](const FArguments& args) {
        if (!args.empty()) data->cheats = args[0] != "0";
        Print(data->cheats ? "Cheats are on" : "Cheats are off");
    });
    Command("clear", "Clear the console", [this](const FArguments&) { ClearOutput(); });
    Command("exec", "Run the lines of a file", [this](const FArguments& args) {
        std::ifstream file(args.empty() ? "" : args[0]);
        if (!file) { Print("Cannot open the file"); return; }
        static thread_local int depth = 0;
        if (depth >= 8) { Print("Too many nested files"); return; }
        ++depth;
        for (std::string line; std::getline(file, line);) if (line = Trim(line); !line.empty() && line[0] != '#') Execute(line);
        --depth;
    });
    Command("profile", "Turn the profiler on or off: profile 1", [this](const FArguments& args) {
        const bool on = args.empty() ? !FProfiler::Get().IsEnabled() : args[0] != "0";
        FProfiler::Get().SetEnabled(on);
        Print(on ? "Profiler on" : "Profiler off");
    });
    Command("profile.start", "Record all threads", [this](const FArguments&) { FProfiler::Get().BeginCapture(); Print("Recording"); });
    Command("profile.stop", "Save the recording for ui.perfetto.dev", [this](const FArguments& args) {
        const std::string path = args.empty() ? "build/trace.json" : args[0];
        Print(FProfiler::Get().EndCapture(path) ? "Saved " + path : "Nothing was recorded");
    });
}
void FConsole::Register(IConsoleVariable* variable) {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    data->variables[Lower(variable->Name())] = variable;
}
bool FConsole::ApplyPending(IConsoleVariable* variable) {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    const auto it = data->pending.find(Lower(variable->Name()));
    if (it == data->pending.end()) return false;
    const auto text = it->second;
    data->pending.erase(it);
    return variable->Set(BppValue::Parse(variable->Default().Type(), text));
}
void FConsole::Unregister(IConsoleVariable* variable) {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    const auto it = data->variables.find(Lower(variable->Name()));
    if (it != data->variables.end() && it->second == variable) data->variables.erase(it);
}
void FConsole::Command(const std::string& name, const std::string& help, std::function<void(const FArguments&)> run, uint8_t flags) {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    data->commands[Lower(name)] = {name, help, std::move(run), flags};
}
void FConsole::RemoveCommand(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    data->commands.erase(Lower(name));
}
IConsoleVariable* FConsole::Find(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    const auto it = data->variables.find(Lower(name));
    return it == data->variables.end() ? nullptr : it->second;
}
bool FConsole::Execute(const std::string& line) {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    if (Trim(line).empty()) return false;
    static thread_local int depth = 0;
    if (!depth && (data->history.empty() || data->history.back() != line)) {
        data->history.push_back(line);
        if (data->history.size() > 100) data->history.erase(data->history.begin());
    }
    ++depth;
    bool known = true;
    for (auto& words : Parse(line)) {
        if (words.empty()) continue;
        const auto name = words.front();
        words.erase(words.begin());
        // "name = value" is accepted because config files are written that way.
        if (!words.empty() && words.front() == "=") words.erase(words.begin());
        if (const auto it = data->commands.find(Lower(name)); it != data->commands.end()) {
            if ((it->second.flags & ConsoleCheat) && !data->cheats) { Print(name + " needs cheats 1"); continue; }
            // Copied, because a command may replace itself.
            const auto run = it->second.run;
            try { run(words); } catch (const std::exception& e) { Print(name + ": " + e.what()); }
        } else if (auto* variable = Find(name)) {
            if (words.empty()) { Print(variable->Name() + " = " + variable->Value().AsString() + "   default " + variable->Default().AsString() + "   " + variable->Help()); continue; }
            if (variable->Flags() & ConsoleReadOnly) { Print(variable->Name() + " is read-only"); continue; }
            if ((variable->Flags() & ConsoleCheat) && !data->cheats) { Print(variable->Name() + " needs cheats 1"); continue; }
            variable->Set(BppValue::Parse(variable->Default().Type(), words.front()));
            Print(variable->Name() + " = " + variable->Value().AsString());
        } else { Print("Unknown command: " + name); known = false; }
    }
    --depth;
    return known;
}
std::vector<std::string> FConsole::Complete(const std::string& text, size_t limit) const {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    const auto wanted = Lower(text);
    std::vector<std::string> first, second;
    auto visit = [&](const std::string& key, const std::string& name) {
        const auto at = key.find(wanted);
        if (at == 0) first.push_back(name); else if (at != std::string::npos) second.push_back(name);
    };
    for (const auto& [key, command] : data->commands) visit(key, command.name);
    for (const auto& [key, variable] : data->variables) visit(key, variable->Name());
    first.insert(first.end(), second.begin(), second.end());
    if (first.size() > limit) first.resize(limit);
    return first;
}
std::string FConsole::HelpFor(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    if (const auto it = data->commands.find(Lower(name)); it != data->commands.end()) return it->second.help;
    if (const auto* variable = Find(name)) return variable->Value().AsString() + "   " + variable->Help();
    return "";
}
const std::vector<std::string>& FConsole::History() const { return data->history; }
void FConsole::Print(const std::string& text) {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    data->output.push_back(text);
    if (data->output.size() > 500) data->output.pop_front();
    ++data->revision;
}
std::vector<std::string> FConsole::Output() const { std::lock_guard<std::recursive_mutex> lock(data->guard); return {data->output.begin(), data->output.end()}; }
uint64_t FConsole::OutputRevision() const { std::lock_guard<std::recursive_mutex> lock(data->guard); return data->revision; }
void FConsole::ClearOutput() { std::lock_guard<std::recursive_mutex> lock(data->guard); data->output.clear(); ++data->revision; }

bool FConsole::LoadConfig(const std::string& path) {
    std::ifstream file(std::filesystem::u8path(path));
    if (!file) return false;
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    for (std::string line; std::getline(file, line);) {
        line = Trim(line);
        const auto equals = line.find('=');
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[' || equals == std::string::npos) continue;
        const auto name = Trim(line.substr(0, equals)), text = Trim(line.substr(equals + 1));
        if (auto* variable = Find(name)) variable->Set(BppValue::Parse(variable->Default().Type(), text));
        else data->pending[Lower(name)] = text;
    }
    return true;
}
bool FConsole::SaveConfig(const std::string& path) const {
    std::lock_guard<std::recursive_mutex> lock(data->guard);
    std::map<std::string, IConsoleVariable*> left;
    for (const auto& [key, variable] : data->variables) if (variable->Flags() & ConsoleSave) left[key] = variable;
    std::vector<std::string> lines;
    {
        std::ifstream file(std::filesystem::u8path(path));
        for (std::string line; std::getline(file, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto equals = line.find('=');
            const auto it = equals == std::string::npos || line[0] == '#' ? left.end() : left.find(Lower(Trim(line.substr(0, equals))));
            if (it == left.end()) { lines.push_back(line); continue; }
            lines.push_back(it->second->Name() + " = " + it->second->Value().AsString());
            left.erase(it);
        }
    }
    for (const auto& [key, variable] : left) if (variable->Value().AsString() != variable->Default().AsString())
        lines.push_back(variable->Name() + " = " + variable->Value().AsString());
    if (lines.empty()) return true;
    std::error_code error;
    if (const auto folder = std::filesystem::u8path(path).parent_path(); !folder.empty()) std::filesystem::create_directories(folder, error);
    // The old file stays valid until the new one is complete.
    const auto temporary = path + ".tmp";
    {
        std::ofstream file(std::filesystem::u8path(temporary), std::ios::binary);
        for (const auto& line : lines) file << line << "\n";
        if (!file) return false;
    }
    std::filesystem::rename(std::filesystem::u8path(temporary), std::filesystem::u8path(path), error);
    if (error) LOG_ERR("Cannot save " + path);
    return !error;
}
