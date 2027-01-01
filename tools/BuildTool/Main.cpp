/*
 * BppBuildTool: builds BPP Engine from *.build files (Unreal Build Tool equivalent).
 *
 *   BppBuildTool [build] [target...] [--config Release|Debug|Shipping] [options]
 *   BppBuildTool rebuild app        clean the target and its modules, then build
 *   BppBuildTool clean [target...]  delete outputs produced by this tool
 *   BppBuildTool run app -- --demo  build and start a program
 *   BppBuildTool test [name...]     build and run tests
 *   BppBuildTool scripts            build only Game.dll, used by the Play button
 *   BppBuildTool list | graph | commands | vscode
 *
 * Options: -j N, -v, --keep-going, --dry-run, --timing, --no-gpu, --only
 */
#include "BuildTool/Graph.hpp"
#include "BuildTool/Process.hpp"
#include "Common/Files.hpp"
#include "Core/LibraryImports.hpp"
#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <set>
#include <thread>

using namespace ubt;
namespace {
const char* help =
    "BppBuildTool [command] [target...] [options]\n\n"
    "Commands:\n"
    "  build       Build the given targets, or the default targets (default command)\n"
    "  rebuild     Clean, then build\n"
    "  clean       Delete files produced for the given targets, or for every target\n"
    "  run         Build a program and start it. Arguments follow --\n"
    "  test        Build and run tests, or only the named ones\n"
    "  list        Show all targets\n"
    "  graph       Print the module graph in Graphviz format\n"
    "  commands    Write compile_commands.json for code editors\n"
    "  vscode      Set up Visual Studio Code: completion, build tasks and snippets\n"
    "  scripts     Build only the scripts of a game (Binaries/Game.dll in its folder)\n\n"
    "Options:\n"
    "  --config X  Release (default), Debug or Shipping\n"
    "  -j N        Number of parallel jobs\n"
    "  -v          Show commands and the reason for every action\n"
    "  --keep-going, --dry-run, --timing, --no-gpu\n"
    "  --only      Do not look at the modules that the targets use\n"
    "  --project X Folder or .bppproject file of a game, for scripts and vscode\n";

struct Request {
    std::string command = "build";
    std::vector<std::string> targets, arguments;
    Options options;
    std::string game;
    bool gpu = true, relaunched = false, only = false;
};
Request ParseArguments(const std::vector<std::string>& given) {
    static const std::set<std::string> commands = {"build", "rebuild", "clean", "run", "test", "list", "graph", "commands", "vscode", "scripts", "help"};
    Request request;
    bool commandSeen = false;
    for (size_t i = 0; i < given.size(); ++i) {
        const auto& text = given[i];
        auto value = [&]() -> std::string {
            if (++i >= given.size()) throw std::runtime_error("error: " + text + " needs a value");
            return given[i];
        };
        if (text == "--") { for (++i; i < given.size(); ++i) request.arguments.push_back(given[i]); break; }
        if (text == "--config") request.options.profile = value();
        else if (text == "-j") {
            const auto number = value();
            request.options.jobs = unsigned(std::strtoul(number.c_str(), nullptr, 10));
            if (!request.options.jobs || request.options.jobs > 256) throw std::runtime_error("error: -j expects a number from 1 to 256");
        }
        else if (text == "-v" || text == "--verbose") request.options.verbose = true;
        else if (text == "--keep-going") request.options.keepGoing = true;
        else if (text == "--dry-run") request.options.dryRun = true;
        else if (text == "--timing") request.options.timing = true;
        else if (text == "--no-gpu") request.gpu = false;
        else if (text == "--project") request.game = value();
        else if (text == "--only") request.only = true;
        else if (text == "--relaunched") request.relaunched = true;
        else if (text == "--help" || text == "-h") request.command = "help";
        else if (text[0] == '-') throw std::runtime_error("error: Unknown option " + text);
        else if (!commandSeen && commands.count(text)) { request.command = text; commandSeen = true; }
        else request.targets.push_back(text);
    }
    return request;
}

/** @brief Two builds at once would write the same files, for example a task of the code editor and the Play button. */
struct BuildLock {
    HANDLE mutex = nullptr;
    void Take() {
        mutex = CreateMutexW(nullptr, FALSE, (L"BppBuildTool." + tool::fs::path(tool::Hex(tool::Hash(tool::Lower(tool::Slashes(tool::fs::current_path()))))).wstring()).c_str());
        if (!mutex || WaitForSingleObject(mutex, 0) != WAIT_TIMEOUT) return;
        std::cout << "Waiting for another build" << std::endl;
        WaitForSingleObject(mutex, INFINITE);
    }
    void Release() { if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); mutex = nullptr; } }
};
BuildLock lock;

// Only stage DLLs actually imported by the game or one of its private dependencies.
void StageGameLibraries(const Project& project) {
    namespace fs = tool::fs;
    const auto& game = project.Find("Game");
    auto folders = game.libraryPaths;
    for (const auto& name : game.libraries) {
        const fs::path file(name);
        if (file.is_absolute()) folders.push_back(tool::Slashes(file.parent_path()));
    }
    if (folders.empty()) return;
    std::set<std::string> seen{"game.dll"};
    std::vector<fs::path> pending{game.Output()};
    while (!pending.empty()) {
        const auto file = pending.back();
        pending.pop_back();
        for (const auto& name : BPP::LibraryImports(file)) {
            const fs::path leaf(name);
            if (leaf != leaf.filename() || tool::Lower(leaf.extension().string()) != ".dll" ||
                !seen.insert(tool::Lower(name)).second || fs::exists(fs::path(project.binaryFolder) / leaf)) continue;
            for (const auto& folder : folders) {
                const auto source = fs::path(folder) / leaf;
                if (!fs::is_regular_file(source)) continue;
                const auto dest = fs::path(game.outputFolder) / leaf;
                if (!fs::exists(dest) || fs::file_size(source) != fs::file_size(dest) ||
                    fs::last_write_time(source) != fs::last_write_time(dest)) {
                    if (!CopyFileW(source.c_str(), dest.c_str(), FALSE))
                        throw std::runtime_error("error: Cannot copy " + source.string() + " to " + dest.string());
                }
                pending.push_back(source);
                break;
            }
        }
    }
}

struct Builder {
    Project& project;
    Request& request;
    Summary total;

    bool Execute(const std::vector<const Target*>& targets, const std::map<std::string, std::string>& generated, bool database = false) {
        Planner planner(project, request.options);
        auto actions = planner.Plan(targets, generated);
        if (database) tool::WriteIfChanged(Database(), planner.CompileCommands(actions));
        Executor executor(project, request.options);
        const auto summary = executor.Run(actions);
        total.executed += summary.executed;
        total.skipped += summary.skipped;
        total.failed += summary.failed;
        total.warnings += summary.warnings;
        total.seconds += summary.seconds;
        return !summary.failed;
    }
    /** @brief List of compiler commands for code editors, in the folder that the user opens there. */
    std::string Database() const { return (project.gameFolder.empty() ? "" : project.gameFolder + "/") + "compile_commands.json"; }
    void WriteDatabase(const std::map<std::string, std::string>& generated) {
        Planner planner(project, request.options);
        std::vector<const Target*> targets;
        if (!project.gameFolder.empty()) targets = {&project.Find("Game")};
        else {
            std::vector<std::string> all;
            for (const auto& entry : project.targets) all.push_back(entry.first);
            targets = project.Closure(all);
        }
        tool::WriteIfChanged(Database(), planner.CompileCommands(planner.Plan(targets, generated)));
    }
    /** @brief Build the tools first. Replacing this program requires starting the new copy. */
    bool BuildTools(const std::vector<std::string>& arguments, int& code) {
        std::vector<std::string> names;
        for (const char* name : {"BppHeaderTool", "BppBuildTool"}) if (project.targets.count(name)) names.push_back(name);
        if (names.empty()) return true;
        auto time = [] {
            std::error_code error;
            return tool::fs::last_write_time("BppBuildTool.exe", error);
        };
        const auto before = time();
        if (!Execute(project.Closure(names), {})) { code = 1; return false; }
        if (request.options.dryRun || request.relaunched || time() == before) return true;
        std::cout << "BppBuildTool was updated, continuing with the new version" << std::endl;
        std::vector<std::string> command{tool::Slashes(tool::fs::absolute("BppBuildTool.exe")), "--relaunched"};
        command.insert(command.end(), arguments.begin(), arguments.end());
        lock.Release();
        code = RunProcess(command, {}, true).code;
        return false;
    }
    /** @brief Run BppHeaderTool for every module that declares Reflect. */
    bool Reflect(std::map<std::string, std::string>& generated) {
        std::vector<std::string> command{tool::Slashes(tool::fs::absolute("BppHeaderTool.exe")), "--manifest", project.manifest};
        for (const auto& [name, target] : project.targets) {
            if (target.reflect.empty()) continue;
            const auto output = project.GeneratedFile(target);
            generated[name] = output;
            command.insert(command.end(), {"--module", name});
            command.insert(command.end(), target.reflect.begin(), target.reflect.end());
            command.insert(command.end(), {"--out", output});
            if (target.scripts) command.push_back("--scripts");
            if (target.kind == Kind::Test) command.push_back("--unlisted");
        }
        if (generated.empty()) return true;
        if (request.options.dryRun) return true;
        const auto result = RunProcess(command);
        if (result.code || request.options.verbose || result.output.find(" 0 files updated") == std::string::npos) std::cout << result.output << std::flush;
        return !result.code;
    }
    /**
     * @brief Let programs find the DLLs in another folder.
     * Windows treats the folder as a private assembly: "Binaries/Binaries.manifest" lists the DLLs and
     * every program carries a manifest that asks for it. No PATH change and no copy is needed.
     */
    void WriteAssembly() {
        if (project.binaryFolder.empty() || request.options.dryRun) return;
        const auto name = tool::fs::path(project.binaryFolder).filename().string();
        const std::string head = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n";
        const std::string identity = "<assemblyIdentity type=\"win32\" name=\"" + name + "\" version=\"1.0.0.0\" processorArchitecture=\"amd64\"/>\n";
        std::string modules = head + "  " + identity;
        for (const auto& entry : project.targets) if (entry.second.kind == Kind::SharedLibrary) modules += "  <file name=\"" + entry.second.FileName() + "\"/>\n";
        tool::fs::create_directories(project.binaryFolder);
        tool::WriteIfChanged(project.binaryFolder + "/" + name + ".manifest", modules + "</assembly>\n");
        for (const auto& entry : project.targets) {
            const auto& target = entry.second;
            if (!project.NeedsAssembly(target)) continue;
            const auto resource = project.AssemblyResource(target), manifest = resource.substr(0, resource.size() - 2) + "manifest";
            tool::fs::create_directories(tool::fs::path(resource).parent_path());
            tool::WriteIfChanged(manifest, head +
                "  <assemblyIdentity type=\"win32\" name=\"" + project.name + "." + target.name + "\" version=\"1.0.0.0\" processorArchitecture=\"amd64\"/>\n"
                "  <dependency><dependentAssembly>\n    " + identity + "  </dependentAssembly></dependency>\n"
                "  <trustInfo xmlns=\"urn:schemas-microsoft-com:asm.v3\"><security><requestedPrivileges>\n"
                "    <requestedExecutionLevel level=\"asInvoker\" uiAccess=\"false\"/>\n  </requestedPrivileges></security></trustInfo>\n"
                "  <compatibility xmlns=\"urn:schemas-microsoft-com:compatibility.v1\"><application>\n"
                "    <supportedOS Id=\"{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}\"/>\n  </application></compatibility>\n</assembly>\n");
            tool::WriteIfChanged(resource, "// Generated by BppBuildTool. Do not edit.\n1 24 \"" + manifest + "\"\n");
        }
    }
    bool Build(const std::vector<std::string>& names, bool database = false) {
        std::map<std::string, std::string> generated;
        WriteAssembly();
        if (!Reflect(generated)) return false;
        // New files appear in the completion of the code editor right away.
        if (!request.options.dryRun && (!project.gameFolder.empty() || tool::fs::exists(Database()))) WriteDatabase(generated);
        if (!request.only) return Execute(project.Closure(names), generated, database);
        std::vector<const Target*> targets;
        for (const auto& name : names) targets.push_back(&project.Find(name));
        if (!Execute(targets, generated, database)) return false;
        if (!project.gameFolder.empty() && !request.options.dryRun &&
            std::find(targets.begin(), targets.end(), &project.Find("Game")) != targets.end()) StageGameLibraries(project);
        return true;
    }
    void Clean(const std::vector<std::string>& names) {
        Planner planner(project, request.options);
        size_t removed = 0;
        std::vector<const Target*> targets;
        if (names.empty()) for (const auto& entry : project.targets) targets.push_back(&entry.second);
        else targets = project.Closure(names);
        for (const auto* target : targets) {
            // The tools stay: they are needed to build everything again.
            if (target->name == "BppBuildTool" || target->name == "BppHeaderTool") continue;
            std::error_code error;
            for (const auto& file : {target->Output(), target->ImportLibrary()}) removed += tool::fs::remove(file, error);
            const auto count = tool::fs::remove_all(planner.IntermediateFolder(*target), error);
            if (!error) removed += size_t(count);
        }
        std::cout << "Removed " << removed << " files" << std::endl;
    }
    int Test(const std::vector<std::string>& names) {
        std::vector<const Target*> tests;
        for (const auto& [name, target] : project.targets)
            if (target.kind == Kind::Test && (names.empty() || std::any_of(names.begin(), names.end(), [&, &test = name](const auto& n) { return tool::Lower(n) == tool::Lower(test); }))) {
                if (target.needsGpu && !request.gpu) { std::cout << "SKIPPED " << name << " (needs a GPU)" << std::endl; continue; }
                tests.push_back(&target);
            }
        if (tests.empty()) throw std::runtime_error("error: No matching tests");
        // Tests can touch the executables, so the default programs are built with them.
        std::vector<std::string> build;
        for (const auto* test : tests) build.push_back(test->name);
        if (!Build(build)) return 1;
        lock.Release();
        // Child processes find engine DLLs through PATH when they run in a fresh directory.
        AddKnownToolFolders({tool::fs::absolute(project.binaryFolder.empty() ? "." : project.binaryFolder).string()});
        std::mutex output;
        std::atomic<size_t> next{0}, failed{0};
        const auto root = tool::fs::current_path();
        std::vector<std::string> longRunning;
        auto run = [&] {
            for (size_t index = next++; index < tests.size(); index = next++) {
                const auto& test = *tests[index];
                std::string folder;
                if (test.freshDirectory) {
                    folder = tool::Slashes(root / project.intermediate / "test" / test.name);
                    std::error_code error;
                    tool::fs::remove_all(folder, error);
                    tool::fs::create_directories(folder);
                }
                std::vector<std::string> command{tool::Slashes(root / test.Output())};
                command.insert(command.end(), test.runArguments.begin(), test.runArguments.end());
                const auto result = RunProcess(command, folder, false, 180);
                std::lock_guard<std::mutex> lock(output);
                const bool passed = result.code == 0;
                if (!passed) ++failed;
                printf("%s %s (%.2f s)\n", passed ? "PASSED" : "FAILED", test.name.c_str(), result.seconds);
                if (!passed || request.options.verbose) std::cout << result.output;
                if (result.timedOut) std::cout << "Stopped after 180 seconds\n";
                std::cout << std::flush;
                fflush(stdout);
            }
        };
        std::vector<std::thread> workers;
        const unsigned count = std::min<unsigned>(request.options.jobs ? request.options.jobs : 4, unsigned(tests.size()));
        for (unsigned i = 0; i < count; ++i) workers.emplace_back(run);
        for (auto& worker : workers) worker.join();
        std::cout << tests.size() - failed << " of " << tests.size() << " tests passed" << std::endl;
        return failed ? 1 : 0;
    }
};

void Report(const Summary& summary, bool ok) {
    printf("%s: %zu built, %zu up to date, %zu failed", ok ? "Build finished" : "Build failed", summary.executed, summary.skipped, summary.failed);
    if (summary.warnings) printf(", %zu warnings", summary.warnings);
    printf(" (%.1f s)\n", summary.seconds);
    fflush(stdout);
}
}

int main() try {
    const auto raw = tool::Arguments();
    auto request = ParseArguments(raw);
    if (request.command == "help") { std::cout << help; return 0; }
    wchar_t module[32768]{};
    GetModuleFileNameW(nullptr, module, 32768);
    if (!tool::EnterProject(tool::fs::path(module).parent_path()) && !tool::EnterProject(tool::fs::current_path()))
        throw std::runtime_error("error: BppEngine.project was not found");
    auto project = LoadProject("BppEngine.project");
    if (!request.game.empty()) UseGameProject(project, request.game);
    for (const auto& entry : project.profiles) if (tool::Lower(entry.first) == tool::Lower(request.options.profile)) request.options.profile = entry.first;
    Builder builder{project, request, {}};

    if (request.command == "list") {
        std::map<std::string, std::vector<const Target*>> groups;
        for (const auto& entry : project.targets) groups[entry.second.category].push_back(&entry.second);
        for (const auto& [category, targets] : groups) {
            std::cout << category << "\n";
            for (const auto* target : targets) {
                printf("  %-20s %3zu files", target->name.c_str(), target->sources.size());
                std::string depends;
                for (const auto& name : target->depends) depends += " " + name;
                std::cout << (depends.empty() ? "" : "   uses" + depends) << "\n";
            }
        }
        return 0;
    }
    if (request.command == "graph") {
        std::cout << "digraph " << project.name << " {\n  rankdir=BT;\n";
        for (const auto& [name, target] : project.targets) {
            if (target.kind == Kind::Test) continue;
            std::cout << "  \"" << name << "\" [shape=" << (target.kind == Kind::SharedLibrary ? "box" : "ellipse") << "];\n";
            for (const auto& other : target.depends) std::cout << "  \"" << name << "\" -> \"" << other << "\";\n";
        }
        std::cout << "}\n";
        return 0;
    }
    if (request.command == "clean") { builder.Clean(request.targets); return 0; }

    AddKnownToolFolders({"C:/raylib/w64devkit/bin", "C:/w64devkit/bin", "C:/msys64/ucrt64/bin", "C:/msys64/mingw64/bin",
        std::string(std::getenv("LOCALAPPDATA") ? std::getenv("LOCALAPPDATA") : "") + "/bin/NASM", "C:/Program Files/NASM"});
    for (const auto& name : {project.compiler, project.assembler, project.resourceCompiler})
        if (FindProgram(name).empty()) throw std::runtime_error("error: " + name + " was not found. Install it or add its folder to PATH");

    int code = 0;
    if (!request.options.dryRun) lock.Take();
    if (request.command == "scripts") {
        // The editor is running, so its own modules are not touched.
        request.only = true;
        request.command = "build";
        request.targets = {"Game"};
        // Refresh generated settings after engine upgrades or moves. WriteOwn preserves custom files.
        if (!project.gameFolder.empty() && !request.options.dryRun) WriteEditorFiles(project, request.options.profile);
    }
    // The engine itself runs in the editor, so a game never builds the tools.
    if (!project.gameFolder.empty()) request.only = true;
    if (!request.only && !builder.BuildTools(raw, code)) return code;
    auto names = request.targets.empty() ? project.defaultTargets : request.targets;
    if (request.command == "commands" || request.command == "vscode") {
        std::map<std::string, std::string> generated;
        builder.WriteAssembly();
        if (!builder.Reflect(generated)) return 1;
        builder.WriteDatabase(generated);
        std::cout << "Wrote " << builder.Database() << std::endl;
        if (request.command == "vscode") WriteEditorFiles(project, request.options.profile);
        return 0;
    }
    if (request.command == "rebuild") builder.Clean(names);
    if (request.command == "test") {
        code = builder.Test(request.targets);
        if (builder.total.failed) Report(builder.total, false);
        return code;
    }
    if (request.command == "run" && names.size() != 1) throw std::runtime_error("error: run expects one target");
    const bool ok = builder.Build(names);
    Report(builder.total, ok);
    if (!ok) return 1;
    if (request.command == "run") {
        const auto& target = project.Find(names[0]);
        if (target.kind == Kind::SharedLibrary) throw std::runtime_error("error: " + target.name + " is a library and cannot be started");
        lock.Release();
        std::vector<std::string> command{tool::Slashes(tool::fs::absolute(target.Output()))};
        command.insert(command.end(), request.arguments.begin(), request.arguments.end());
        return RunProcess(command, {}, true).code;
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << std::endl;
    return 1;
}
