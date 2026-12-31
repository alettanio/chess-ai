#include "BuildTool/Graph.hpp"
#include "BuildTool/Process.hpp"
#include "Common/Files.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <queue>
#include <sstream>
#include <thread>

namespace ubt {
std::vector<std::string> ReadDependencies(const std::string& file) {
    std::string text;
    std::vector<std::string> result;
    if (!tool::ReadText(file, text)) return result;
    // The rule starts after the first colon followed by whitespace; "C:/" is part of a path.
    size_t i = 0;
    while (i < text.size() && !(text[i] == ':' && (i + 1 == text.size() || std::isspace((unsigned char)text[i + 1])))) ++i;
    std::string path;
    for (++i; i <= text.size(); ++i) {
        const char c = i < text.size() ? text[i] : ' ';
        if (c == '\\' && i + 1 < text.size()) {
            const char next = text[i + 1];
            if (next == '\r' || next == '\n') { if (next == '\r') ++i; ++i; }
            else if (next == ' ' || next == '#') { path += next; ++i; continue; }
            else { path += '/'; continue; }
        } else if (c == '$' && i + 1 < text.size() && text[i + 1] == '$') { path += '$'; ++i; continue; }
        else if (!std::isspace((unsigned char)c)) { path += c; continue; }
        if (!path.empty()) result.push_back(path);
        path.clear();
    }
    return result;
}

Executor::Executor(const Project& p, const Options& o) : project(p), options(o), database(p.intermediate + "/" + o.profile + "/commands.txt") {
    std::string text;
    if (!tool::ReadText(database, text)) return;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line.size() < 18 || line[16] != ' ') continue;
        commands[line.substr(17)] = std::strtoull(line.substr(0, 16).c_str(), nullptr, 16);
    }
}
Executor::~Executor() { try { Save(); } catch (...) {} }
void Executor::Save() {
    if (options.dryRun || commands.empty()) return;
    std::vector<std::string> lines;
    for (const auto& [output, hash] : commands) if (tool::fs::exists(output)) lines.push_back(tool::Hex(hash) + " " + output + "\n");
    std::sort(lines.begin(), lines.end());
    std::string text;
    for (const auto& line : lines) text += line;
    tool::WriteIfChanged(database, text);
}

int64_t Executor::Time(const std::string& path) {
    if (auto it = times.find(path); it != times.end()) return it->second;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    int64_t value = 0;
    if (GetFileAttributesExW(tool::fs::path(path).c_str(), GetFileExInfoStandard, &data))
        value = (int64_t(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
    return times[path] = value;
}
void Executor::Forget(const std::string& path) { times.erase(path); }
uint64_t Executor::Signature(const Action& action) {
    return tool::Hash(action.responseText, tool::Hash(JoinCommand(action.command)));
}

std::string Executor::Outdated(const Action& action) {
    if (options.force) return "forced";
    int64_t oldest = INT64_MAX;
    for (const auto& output : action.outputs) {
        // An untouched import library may be older than its DLL by design.
        if (output == action.library) { if (!Time(output)) return output + " is missing"; continue; }
        const auto time = Time(output);
        if (!time) return output + " is missing";
        oldest = std::min(oldest, time);
    }
    const auto known = commands.find(action.outputs[0]);
    if (known == commands.end() || known->second != Signature(action)) return "command changed";
    auto newer = [&](const std::string& input) -> std::string {
        const auto time = Time(input);
        if (!time) return input + " is missing";
        return time > oldest ? input + " changed" : "";
    };
    for (const auto& input : action.inputs) if (auto why = newer(input); !why.empty()) return why;
    if (!action.dependencyFile.empty()) {
        if (!Time(action.dependencyFile)) return action.dependencyFile + " is missing";
        for (const auto& input : ReadDependencies(action.dependencyFile)) if (auto why = newer(input); !why.empty()) return why;
    }
    return {};
}

namespace {
/** @brief Windows can rename a loaded DLL or EXE, so a running editor does not block linking. */
void MoveLockedOutput(const std::string& output, const std::string& folder) {
    if (!tool::fs::exists(output)) return;
    HANDLE file = CreateFileW(tool::fs::path(output).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) { CloseHandle(file); return; }
    tool::fs::create_directories(folder);
    for (int i = 0; i < 100; ++i) {
        const auto target = tool::fs::path(folder) / (tool::fs::path(output).filename().string() + "." + std::to_string(i));
        std::error_code error;
        tool::fs::remove(target, error);
        if (tool::fs::exists(target)) continue;
        tool::fs::rename(output, target, error);
        if (!error) return;
    }
}
}

Summary Executor::Run(std::vector<Action>& actions) {
    Summary summary;
    const auto started = std::chrono::steady_clock::now();
    const unsigned limit = options.jobs ? options.jobs : std::max(1u, std::thread::hardware_concurrency());
    std::vector<size_t> waiting(actions.size());
    std::vector<std::vector<size_t>> dependents(actions.size());
    std::vector<char> bad(actions.size());
    for (size_t i = 0; i < actions.size(); ++i) {
        waiting[i] = actions[i].after.size();
        for (auto other : actions[i].after) dependents[other].push_back(i);
    }
    std::deque<size_t> ready;
    for (size_t i = 0; i < actions.size(); ++i) if (!waiting[i]) ready.push_back(i);
    size_t finished = 0, started_ = 0, running = 0;
    bool stop = false;
    std::condition_variable changed;
    std::vector<std::pair<double, std::string>> times_;
    const bool terminal = GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_CHAR;

    auto complete = [&](size_t index, bool failed) {
        ++finished;
        if (failed) { bad[index] = 1; if (!options.keepGoing) stop = true; }
        for (auto next : dependents[index]) {
            if (bad[index]) bad[next] = 1;
            if (!--waiting[next]) ready.push_back(next);
        }
        changed.notify_all();
    };
    auto work = [&] {
        std::unique_lock<std::mutex> lock(guard);
        for (;;) {
            changed.wait(lock, [&] { return !ready.empty() || finished == actions.size() || stop; });
            if (stop || finished == actions.size()) return;
            const size_t index = ready.front();
            ready.pop_front();
            auto& action = actions[index];
            if (bad[index]) { complete(index, false); continue; }
            // Checked only now: a rebuilt dependency may have left its import library unchanged.
            const auto reason = Outdated(action);
            if (reason.empty()) { ++summary.skipped; complete(index, false); continue; }
            ++started_;
            std::cout << "[" << (finished + running + 1) << "/" << actions.size() << "] " << action.label;
            if (options.verbose) std::cout << "\n    " << reason << "\n    " << JoinCommand(action.command);
            std::cout << std::endl;
            if (options.dryRun) { ++summary.executed; complete(index, false); continue; }
            ++running;
            lock.unlock();
            ProcessResult result;
            try {
                for (const auto& output : action.outputs)
                    if (tool::fs::path(output).has_parent_path()) tool::fs::create_directories(tool::fs::path(output).parent_path());
                if (!action.responseFile.empty()) tool::WriteIfChanged(action.responseFile, action.responseText);
                if (action.link) MoveLockedOutput(action.outputs[0], project.intermediate + "/replaced");
                result = RunProcess(action.command, action.folder);
                if (!result.code && !action.stagedLibrary.empty()) {
                    std::string text;
                    if (!tool::ReadText(action.stagedLibrary, text)) throw std::runtime_error("Missing " + action.stagedLibrary);
                    tool::WriteIfChanged(action.library, text);
                }
                // A partial output would look current next time.
                if (result.code) { std::error_code error; tool::fs::remove(action.outputs[0], error); }
            } catch (const std::exception& error) {
                result.code = 1;
                result.output += std::string(error.what()) + "\n";
            }
            lock.lock();
            --running;
            for (const auto& output : action.outputs) Forget(output);
            if (!action.dependencyFile.empty()) Forget(action.dependencyFile);
            if (!result.output.empty()) {
                for (size_t at = result.output.find("warning:"); at != std::string::npos; at = result.output.find("warning:", at + 1)) ++summary.warnings;
                std::cout << result.output << std::flush;
            }
            times_.emplace_back(result.seconds, action.label);
            if (result.code) {
                ++summary.failed;
                commands.erase(action.outputs[0]);
                if (terminal) SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), FOREGROUND_RED | FOREGROUND_INTENSITY);
                std::cout << "FAILED: " << action.label << " (exit code " << result.code << ")" << std::endl;
                if (terminal) SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
                complete(index, true);
            } else {
                ++summary.executed;
                commands[action.outputs[0]] = Signature(action);
                complete(index, false);
            }
        }
    };
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < std::min<size_t>(limit, actions.size()); ++i) workers.emplace_back(work);
    for (auto& worker : workers) worker.join();
    Save();
    summary.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    if (options.timing) {
        std::sort(times_.rbegin(), times_.rend());
        std::cout << "Slowest actions:\n";
        for (size_t i = 0; i < std::min<size_t>(10, times_.size()); ++i) printf("  %6.2f s  %s\n", times_[i].first, times_[i].second.c_str());
        fflush(stdout);
    }
    return summary;
}
}
