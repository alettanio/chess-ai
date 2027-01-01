#include "BuildTool/Graph.hpp"
#include "BuildTool/Process.hpp"
#include "Common/Files.hpp"
#include <set>
#include <sstream>

namespace ubt {
Planner::Planner(const Project& p, const Options& o) : project(p), options(o), profile([&]() -> const Profile& {
    for (const auto& [name, value] : p.profiles) if (tool::Lower(name) == tool::Lower(o.profile)) return value;
    std::string known;
    for (const auto& entry : p.profiles) known += " " + entry.first;
    throw std::runtime_error("error: Unknown configuration " + o.profile + ". Known configurations:" + known);
}()) {}

std::string Planner::IntermediateFolder(const Target& target) const {
    return (target.intermediateFolder.empty() ? project.intermediate : target.intermediateFolder) + "/" + profile.name + "/" + target.name;
}

std::vector<std::string> Planner::CompileFlags(const Target& target) const {
    std::vector<std::string> flags{"-std=" + project.standard};
    auto append = [&](const std::vector<std::string>& list) { flags.insert(flags.end(), list.begin(), list.end()); };
    append(project.compilerFlags);
    append(profile.compilerFlags);
    if (target.optimizeAlways) flags.push_back("-O3");
    append(target.compilerFlags);
    std::set<std::string> defines(project.defines.begin(), project.defines.end());
    defines.insert(profile.defines.begin(), profile.defines.end());
    defines.insert(target.defines.begin(), target.defines.end());
    defines.insert(target.publicDefines.begin(), target.publicDefines.end());
    for (const auto* other : project.Closure(target.depends)) defines.insert(other->publicDefines.begin(), other->publicDefines.end());
    for (const auto& define : defines) flags.push_back("-D" + define);
    for (const auto& path : target.includes) flags.push_back("-I" + path);
    for (const auto& path : project.includes) flags.push_back("-I" + path);
    return flags;
}

std::vector<Action> Planner::Plan(const std::vector<const Target*>& targets, const std::map<std::string, std::string>& generated) const {
    std::vector<Action> actions;
    std::map<std::string, size_t> linkOf;
    for (const auto* target : targets) {
        const auto folder = IntermediateFolder(*target);
        const auto shared = CompileFlags(*target);
        auto flags = shared;
        for (const auto& path : target->sourceIncludes) flags.push_back("-I" + path);
        auto sources = target->sources;
        if (auto it = generated.find(target->name); it != generated.end()) sources.push_back(it->second);
        if (project.NeedsAssembly(*target)) sources.push_back(project.AssemblyResource(*target));
        std::vector<std::string> objects;
        std::vector<size_t> compiled;
        // GCC uses "Name.hpp.gch" instead of "Name.hpp" when both options and contents fit.
        std::string prefix;
        if (!target->precompiledHeader.empty()) {
            prefix = project.intermediate + "/" + profile.name + "/" + target->name + "/precompiled/" + target->name + ".hpp";
            Action action;
            action.target = target->name;
            action.label = "Prepare " + target->precompiledHeader;
            action.inputs = {target->precompiledHeader};
            action.outputs = {prefix + ".gch"};
            action.dependencyFile = prefix + ".d";
            action.responseFile = prefix;
            action.responseText = "#include \"" + tool::Slashes(tool::fs::absolute(target->precompiledHeader)) + "\"\n";
            action.command = {project.compiler, "-x", "c++-header"};
            action.command.insert(action.command.end(), shared.begin(), shared.end());
            action.command.insert(action.command.end(), {"-MMD", "-MF", action.dependencyFile, prefix, "-o", action.outputs[0]});
            actions.push_back(std::move(action));
        }
        const size_t prepared = actions.size() - 1;
        for (const auto& source : sources) {
            Action action;
            action.target = target->name;
            action.inputs = {source};
            // A path hash keeps equal file names from different folders apart.
            const tool::fs::path path(source);
            const auto extension = tool::Lower(path.extension().string());
            const auto object = folder + "/" + path.stem().string() + "." + tool::Hex(tool::Hash(source)).substr(8) + ".o";
            action.outputs = {object};
            if (extension == ".asm") {
                action.label = "Assemble " + source;
                action.dependencyFile = object + ".d";
                action.command = {project.assembler, "-f", "win64", "-MD", action.dependencyFile, source, "-o", object};
            } else if (extension == ".rc") {
                action.label = "Resource " + source;
                action.command = {project.resourceCompiler, "-O", "coff", source, "-o", object};
                // windres writes no dependency file. Quoted names inside the script are its inputs.
                std::string text;
                tool::ReadText(source, text);
                for (size_t open = text.find('"'); open != std::string::npos; open = text.find('"', open + 1)) {
                    const size_t close = text.find('"', open + 1);
                    if (close == std::string::npos) break;
                    const auto name = text.substr(open + 1, close - open - 1);
                    for (const auto& candidate : {tool::fs::path(name), path.parent_path() / name})
                        if (!name.empty() && tool::fs::is_regular_file(candidate)) { action.inputs.push_back(tool::Slashes(candidate)); break; }
                    open = close;
                }
            } else {
                action.label = "Compile " + source;
                action.dependencyFile = object + ".d";
                action.command = {project.compiler, "-c"};
                action.command.insert(action.command.end(), flags.begin(), flags.end());
                if (!prefix.empty()) {
                    action.command.insert(action.command.end(), {"-include", prefix});
                    action.inputs.push_back(prefix + ".gch");
                    action.after.push_back(prepared);
                }
                action.command.insert(action.command.end(), {"-MMD", "-MF", action.dependencyFile, source, "-o", object});
            }
            objects.push_back(object);
            compiled.push_back(actions.size());
            actions.push_back(std::move(action));
        }

        Action link;
        link.link = true;
        link.target = target->name;
        link.label = "Link " + target->Output();
        link.after = compiled;
        link.inputs = objects;
        link.outputs = {target->Output()};
        std::vector<std::string> arguments = objects;
        arguments.insert(arguments.end(), {"-o", target->Output(), "-L" + (project.libraryFolder.empty() ? "." : project.libraryFolder)});
        for (const auto& path : project.libraryPaths) arguments.push_back("-L" + path);
        for (const auto& path : target->libraryPaths) arguments.push_back("-L" + path);
        if (target->kind == Kind::SharedLibrary) {
            arguments.push_back("-shared");
            link.library = target->ImportLibrary();
            link.stagedLibrary = folder + "/lib" + target->name + ".a";
            arguments.push_back("-Wl,--out-implib," + link.stagedLibrary);
            link.outputs.push_back(link.library);
        }
        if (target->windowed) arguments.push_back("-mwindows");
        if (target->staticRuntime) arguments.insert(arguments.end(), {"-static-libgcc", "-static-libstdc++"});
        // Dependents come before the libraries they use because GNU ld resolves from left to right.
        auto libraries = project.Closure(target->depends);
        for (auto it = libraries.rbegin(); it != libraries.rend(); ++it) {
            if ((*it)->kind != Kind::SharedLibrary) continue;
            // Only direct dependencies are linked, matching what the module declares.
            if (std::find(target->depends.begin(), target->depends.end(), (*it)->name) == target->depends.end()) continue;
            arguments.push_back("-l" + (*it)->name);
            link.inputs.push_back((*it)->ImportLibrary());
        }
        for (const auto& library : target->libraries) {
            if (tool::fs::path(library).is_absolute()) {
                arguments.push_back(library);
                link.inputs.push_back(library);
                continue;
            }
            arguments.push_back("-l" + library);
            // Relink when a project replaces an archive without changing its name.
            for (const auto& dir : target->libraryPaths)
                for (const auto& name : {"lib" + library + ".dll.a", "lib" + library + ".a", library + ".lib",
                                         library + ".dll", "lib" + library + ".dll"}) {
                    const auto file = tool::fs::path(dir) / name;
                    if (tool::fs::is_regular_file(file)) link.inputs.push_back(tool::Slashes(file));
                }
        }
        arguments.insert(arguments.end(), project.linkerFlags.begin(), project.linkerFlags.end());
        arguments.insert(arguments.end(), profile.linkerFlags.begin(), profile.linkerFlags.end());
        arguments.insert(arguments.end(), target->linkerFlags.begin(), target->linkerFlags.end());
        for (const auto& name : target->depends) if (auto it = linkOf.find(project.Find(name).name); it != linkOf.end()) link.after.push_back(it->second);
        for (const auto& name : target->requires_) if (auto it = linkOf.find(project.Find(name).name); it != linkOf.end()) link.after.push_back(it->second);
        link.responseFile = folder + "/link.rsp";
        auto response = link.responseFile;
        if (!target->intermediateFolder.empty() && !project.gameFolder.empty()) {
            // The linker cannot open paths with letters outside of the code page, so a game is linked with short paths from its own folder.
            link.folder = project.gameFolder;
            const auto shorten = [&](std::string& text) { if (const auto at = text.find(project.gameFolder + "/"); at != std::string::npos) text.erase(at, project.gameFolder.size() + 1); };
            shorten(response);
            for (auto& argument : arguments) {
                if (!argument.compare(0, 2, "-L")) argument = "-L" + tool::Slashes(tool::fs::absolute(argument.substr(2)));
                shorten(argument);
            }
        }
        for (const auto& argument : arguments) {
            // GCC response files treat a backslash as an escape character.
            std::string escaped;
            for (char c : argument) { if (c == '\\' || c == '"') escaped += '\\'; escaped += c; }
            link.responseText += (argument.find(' ') == std::string::npos ? escaped : "\"" + escaped + "\"") + "\n";
        }
        link.command = {project.compiler, "@" + response};
        linkOf[target->name] = actions.size();
        actions.push_back(std::move(link));
    }
    return actions;
}

std::string Planner::CompileCommands(const std::vector<Action>& actions) const {
    std::ostringstream out;
    const auto root = tool::Slashes(tool::fs::current_path());
    const auto compiler = FindProgram(project.compiler);
    out << "[";
    bool first = true;
    for (const auto& action : actions) {
        if (action.link || action.command[0] != project.compiler || action.command[1] == "-x") continue;
        out << (first ? "\n" : ",\n") << "  {\"directory\": " << tool::Quote(root) << ", \"file\": " << tool::Quote(action.inputs[0])
            << ", \"output\": " << tool::Quote(action.outputs[0]) << ", \"arguments\": [";
        first = false;
        // The game workspace can be outside the engine and opened before any build.
        // IntelliSense needs the real header, not the temporary GCC precompiled wrapper.
        const auto& header = project.Find(action.target).precompiledHeader;
        for (size_t i = 0; i < action.command.size(); ++i) {
            std::string arg = action.command[i];
            if (!i && !compiler.empty()) arg = compiler;
            else if (arg.rfind("-I", 0) == 0 && arg.size() > 2)
                arg = "-I" + tool::Slashes(tool::fs::absolute(arg.substr(2)));
            else if (i && action.command[i - 1] == "-include" && !header.empty() &&
                     action.inputs.size() > 1 && arg + ".gch" == action.inputs[1])
                arg = tool::Slashes(tool::fs::absolute(header));
            out << (i ? ", " : "") << tool::Quote(arg);
        }
        out << "]}";
    }
    out << "\n]\n";
    return out.str();
}
}
