#pragma once
#include "BuildTool/Config.hpp"
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace ubt {
struct Action {
    std::string label;                      ///< "Compile src/Slate/Slate.cpp"
    std::string target;
    std::vector<std::string> command;
    std::vector<std::string> inputs;        ///< Explicit inputs. Headers come from the dependency file.
    std::vector<std::string> outputs;
    std::string dependencyFile;
    std::string responseFile, responseText; ///< Text file written before the command, for example long linker arguments.
    std::string folder;                     ///< The command runs here. Empty is the folder of the engine.
    std::string stagedLibrary, library;     ///< Import library kept untouched while its bytes are the same.
    std::vector<size_t> after;              ///< Actions that must finish first.
    bool link = false;
};
struct Options {
    std::string profile = "Release";
    unsigned jobs = 0;
    bool verbose = false, keepGoing = false, dryRun = false, timing = false, force = false;
};
struct Summary { size_t executed = 0, skipped = 0, failed = 0, warnings = 0; double seconds = 0; };

/** @brief Turns targets into compile and link actions. */
class Planner {
public:
    Planner(const Project& project, const Options& options);
    std::vector<Action> Plan(const std::vector<const Target*>& targets, const std::map<std::string, std::string>& generated) const;
    std::string CompileCommands(const std::vector<Action>& actions) const;
    std::string IntermediateFolder(const Target& target) const;
private:
    const Project& project;
    const Options& options;
    const Profile& profile;
    std::vector<std::string> CompileFlags(const Target& target) const;
};

/** @brief Runs outdated actions in parallel and remembers the command that produced each output. */
class Executor {
public:
    Executor(const Project& project, const Options& options);
    ~Executor();
    Summary Run(std::vector<Action>& actions);
    /** @brief Explain why an action has to run. Returns an empty string when it is current. */
    std::string Outdated(const Action& action);
private:
    const Project& project;
    const Options& options;
    std::string database;
    std::unordered_map<std::string, uint64_t> commands;
    std::unordered_map<std::string, int64_t> times;     ///< 0 marks a missing file.
    std::mutex guard;
    int64_t Time(const std::string& path);
    void Forget(const std::string& path);
    static uint64_t Signature(const Action& action);
    void Save();
};
/** @brief Settings, tasks and snippets for Visual Studio Code. Settings of the user are kept. */
void WriteEditorFiles(const Project& project, const std::string& profile);
/** @brief Read a make-style dependency file written by GCC. */
std::vector<std::string> ReadDependencies(const std::string& file);
}
