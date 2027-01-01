#include "BuildTool/Config.hpp"
#include "Common/Files.hpp"
#include "Core/Json.hpp"
#include <functional>
#include <set>

namespace ubt {
namespace {
[[noreturn]] void Fail(const std::string& file, int line, const std::string& message) {
    throw std::runtime_error(file + "(" + std::to_string(line) + "): error: " + message);
}
std::string Expand(const std::string& text, const std::string& file, int line) {
    std::string out;
    for (size_t i = 0; i < text.size();) {
        if (text[i] == '$' && i + 1 < text.size() && text[i + 1] == '(') {
            const size_t close = text.find(')', i);
            if (close == std::string::npos) Fail(file, line, "Missing ) after $(");
            const auto name = text.substr(i + 2, close - i - 2);
            const char* value = std::getenv(name.c_str());
            if (!value) Fail(file, line, "Environment variable " + name + " is not set");
            for (const char* c = value; *c; ++c) out += *c == '\\' ? '/' : *c;
            i = close + 1;
        } else out += text[i++];
    }
    return out;
}
/** @brief Match one path component against * and ? wildcards. */
bool Match(const char* pattern, const char* text) {
    for (; *pattern; ++pattern, ++text) {
        if (*pattern == '*') {
            while (*pattern == '*') ++pattern;
            if (!*pattern) return true;
            for (; *text; ++text) if (Match(pattern, text)) return true;
            return false;
        }
        if (!*text || (*pattern != '?' && std::tolower((unsigned char)*pattern) != std::tolower((unsigned char)*text))) return false;
    }
    return !*text;
}
}

std::string Section::Get(const std::string& key, const std::string& fallback) const {
    auto it = entries.find(key);
    return it == entries.end() ? fallback : it->second.value;
}
std::vector<std::string> Section::List(const std::string& key) const { return tool::Split(Get(key), ','); }
bool Section::Flag(const std::string& key, bool fallback) const {
    auto it = entries.find(key);
    if (it == entries.end()) return fallback;
    const auto value = tool::Lower(it->second.value);
    if (value == "true" || value == "yes" || value == "1") return true;
    if (value == "false" || value == "no" || value == "0") return false;
    Fail(file, it->second.line, key + " must be true or false");
}
void Section::AllowOnly(const std::vector<std::string>& keys) const {
    for (const auto& [key, entry] : entries)
        if (std::find(keys.begin(), keys.end(), key) == keys.end()) Fail(file, entry.line, "Unknown key " + key + " in [" + name + "]");
}

std::vector<Section> ReadConfig(const std::string& file) {
    std::string text;
    if (!tool::ReadText(file, text)) throw std::runtime_error("Cannot read " + file);
    std::vector<Section> sections;
    size_t at = 0;
    int number = 0;
    while (at < text.size()) {
        std::string line;
        const int first = number + 1;
        for (;;) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            auto part = tool::Trim(text.substr(at, end - at));
            at = std::min(end + 1, text.size());
            ++number;
            const bool more = !part.empty() && part.back() == '\\' && at < text.size();
            if (more) part.pop_back();
            line += part;
            if (!more) break;
            line += ' ';
        }
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[') {
            if (line.back() != ']') Fail(file, first, "Missing ]");
            Section section;
            section.name = tool::Trim(line.substr(1, line.size() - 2));
            section.file = file;
            section.line = first;
            sections.push_back(std::move(section));
            continue;
        }
        const size_t equals = line.find('=');
        if (equals == std::string::npos || sections.empty()) Fail(file, first, "Expected Key = Value inside a [Section]");
        const bool append = equals > 0 && line[equals - 1] == '+';
        const auto key = tool::Trim(line.substr(0, equals - (append ? 1 : 0)));
        const auto value = Expand(tool::Trim(line.substr(equals + 1)), file, first);
        auto& entries = sections.back().entries;
        auto it = entries.find(key);
        if (it != entries.end() && !append) Fail(file, first, "Duplicate key " + key);
        if (it != entries.end()) it->second.value += ", " + value;
        else entries[key] = {value, first};
    }
    return sections;
}

const Target& Project::Find(const std::string& wanted) const {
    const auto key = tool::Lower(wanted);
    for (const auto& [name_, target] : targets)
        if (tool::Lower(name_) == key || tool::Lower(target.FileName()) == key) return target;
    std::string known;
    for (const auto& [name_, target] : targets) known += " " + name_;
    throw std::runtime_error("error: Unknown target " + wanted + ". Known targets:" + known);
}
std::vector<const Target*> Project::Closure(const std::vector<std::string>& names) const {
    std::vector<const Target*> order;
    std::set<std::string> done, active;
    std::function<void(const Target&)> visit = [&](const Target& target) {
        if (done.count(target.name)) return;
        if (!active.insert(target.name).second) throw std::runtime_error(target.file + "(1): error: Dependency cycle through " + target.name);
        for (const auto& name_ : target.depends) visit(Find(name_));
        for (const auto& name_ : target.requires_) visit(Find(name_));
        done.insert(target.name);
        order.push_back(&target);
    };
    for (const auto& name_ : names) visit(Find(name_));
    return order;
}

namespace {
constexpr const char* CodeFiles[] = {".cpp", ".c", ".cc", ".asm", ".rc"};
std::vector<std::string> ResolveSources(const Section& section, const std::string& folder) {
    std::set<std::string> found;
    const int line = section.entries.at("Sources").line;
    for (const auto& pattern : section.List("Sources")) {
        const bool exclude = pattern[0] == '!';
        const tool::fs::path path(exclude ? pattern.substr(1) : pattern);
        const auto base = (path.is_absolute() || path.generic_string().rfind("//", 0) == 0 ? path.parent_path() : tool::fs::path(folder) / path.parent_path()).lexically_normal();
        const auto mask = path.filename().string();
        const bool recursive = base.filename() == "**";
        std::vector<std::string> matches;
        if (mask.find_first_of("*?") == std::string::npos) matches.push_back(tool::Slashes(base / mask));
        else for (const auto& file : tool::ListFiles(recursive ? base.parent_path() : base, {std::begin(CodeFiles), std::end(CodeFiles)}, recursive))
            if (Match(mask.c_str(), file.filename().string().c_str())) matches.push_back(tool::Slashes(file));
        for (const auto& file : matches) {
            if (exclude) { found.erase(file); continue; }
            if (!tool::fs::exists(file)) Fail(section.file, line, "Source file not found: " + file);
            found.insert(file);
        }
    }
    if (found.empty()) Fail(section.file, line, "[" + section.name + "] has no source files");
    return {found.begin(), found.end()};
}
Target ReadTarget(const Section& section) {
    section.AllowOnly({"Type", "Alias", "Sources", "Depends", "Requires", "Defines", "PublicDefines", "Includes", "Libraries", "CompilerFlags",
        "LinkerFlags", "Reflect", "Scripts", "StaticRuntime", "Windowed", "OptimizeAlways", "FreshDirectory", "NeedsGpu", "RunArguments", "Category", "OutputFolder", "PrecompiledHeader"});
    Target target;
    target.name = section.name;
    target.file = section.file;
    target.folder = tool::Slashes(tool::fs::path(section.file).parent_path());
    const auto type = section.Get("Type", "Program");
    if (type == "SharedLibrary") target.kind = Kind::SharedLibrary;
    else if (type == "Program") target.kind = Kind::Program;
    else if (type == "Test") target.kind = Kind::Test;
    else Fail(section.file, section.line, "Type must be SharedLibrary, Program or Test");
    if (!section.Has("Sources")) Fail(section.file, section.line, "[" + section.name + "] needs Sources");
    target.sources = ResolveSources(section, target.folder);
    target.depends = section.List("Depends");
    target.requires_ = section.List("Requires");
    target.aliases = section.List("Alias");
    target.defines = section.List("Defines");
    target.publicDefines = section.List("PublicDefines");
    target.includes = section.List("Includes");
    target.libraries = section.List("Libraries");
    target.compilerFlags = section.List("CompilerFlags");
    target.linkerFlags = section.List("LinkerFlags");
    target.reflect = section.List("Reflect");
    target.runArguments = section.List("RunArguments");
    target.precompiledHeader = section.Get("PrecompiledHeader");
    target.category = section.Get("Category", target.kind == Kind::Test ? "Tests" : target.kind == Kind::SharedLibrary ? "Modules" : "Programs");
    target.outputFolder = section.Get("OutputFolder");
    target.scripts = section.Flag("Scripts");
    target.staticRuntime = section.Flag("StaticRuntime");
    target.windowed = section.Flag("Windowed");
    target.optimizeAlways = section.Flag("OptimizeAlways");
    target.freshDirectory = section.Flag("FreshDirectory");
    target.needsGpu = section.Flag("NeedsGpu");
    return target;
}
}

Project LoadProject(const std::string& file) {
    Project project;
    std::vector<std::string> folders;
    for (const auto& section : ReadConfig(file)) {
        if (section.name == "Project") {
            section.AllowOnly({"Name", "Standard", "Intermediate", "Manifest", "Compiler", "Assembler", "ResourceCompiler", "ModuleFolders",
                "Includes", "LibraryPaths", "Defines", "CompilerFlags", "LinkerFlags", "DefaultTargets", "BinaryFolder", "LibraryFolder", "TestFolder"});
            project.name = section.Get("Name", "Project");
            project.standard = section.Get("Standard", project.standard);
            project.intermediate = section.Get("Intermediate", project.intermediate);
            project.manifest = section.Get("Manifest", project.manifest);
            project.compiler = section.Get("Compiler", project.compiler);
            project.assembler = section.Get("Assembler", project.assembler);
            project.resourceCompiler = section.Get("ResourceCompiler", project.resourceCompiler);
            project.includes = section.List("Includes");
            project.libraryPaths = section.List("LibraryPaths");
            project.defines = section.List("Defines");
            project.compilerFlags = section.List("CompilerFlags");
            project.linkerFlags = section.List("LinkerFlags");
            project.defaultTargets = section.List("DefaultTargets");
            project.binaryFolder = section.Get("BinaryFolder");
            project.libraryFolder = section.Get("LibraryFolder", project.binaryFolder);
            project.testFolder = section.Get("TestFolder", project.binaryFolder);
            folders = section.List("ModuleFolders");
        } else if (section.name.rfind("Configuration.", 0) == 0) {
            section.AllowOnly({"CompilerFlags", "LinkerFlags", "Defines"});
            Profile profile;
            profile.name = section.name.substr(14);
            profile.compilerFlags = section.List("CompilerFlags");
            profile.linkerFlags = section.List("LinkerFlags");
            profile.defines = section.List("Defines");
            project.profiles[profile.name] = profile;
        } else Fail(file, section.line, "Unknown section [" + section.name + "]");
    }
    if (project.profiles.empty()) project.profiles["Release"] = {"Release", {"-O3"}, {}, {}};
    for (const auto& folder : folders)
        for (const auto& path : tool::ListFiles(folder, {".build"}))
            for (const auto& section : ReadConfig(tool::Slashes(path))) {
                auto target = ReadTarget(section);
                if (project.targets.count(target.name)) Fail(section.file, section.line, "Duplicate target " + target.name);
                if (target.outputFolder.empty()) {
                    if (target.kind == Kind::SharedLibrary) target.outputFolder = project.binaryFolder;
                    if (target.kind == Kind::Test) target.outputFolder = project.testFolder;
                }
                target.libraryFolder = project.libraryFolder;
                project.targets[target.name] = std::move(target);
            }
    // A module may be known under a second name, for example Physics for Physichs.
    for (const auto& [name, target] : project.targets) for (const auto& alias : target.aliases) {
        if (project.targets.count(alias) || project.aliases.count(alias)) Fail(target.file, 1, "The name " + alias + " is used twice");
        project.aliases[alias] = name;
    }
    for (auto& [name, target] : project.targets) for (auto* list : {&target.depends, &target.requires_}) for (auto& other : *list) if (const auto real = project.aliases.find(other); real != project.aliases.end()) other = real->second;
    for (const auto& [name, target] : project.targets) {
        for (const auto& other : target.depends) {
            if (!project.targets.count(other)) Fail(target.file, 1, name + " depends on unknown target " + other);
            if (project.targets.at(other).kind != Kind::SharedLibrary) Fail(target.file, 1, name + " cannot link against " + other + ". Use Requires for programs");
        }
        for (const auto& other : target.requires_) if (!project.targets.count(other)) Fail(target.file, 1, name + " requires unknown target " + other);
    }
    return project;
}
void UseGameProject(Project& project, const std::string& given) {
    auto file = tool::fs::absolute(given).lexically_normal();
    if (tool::fs::is_directory(file)) {
        const auto files = tool::ListFiles(file, {".bppproject"}, false);
        if (files.size() != 1) Fail(given, 1, "Expected exactly one .bppproject file. Specify the project file explicitly");
        file = files.front();
    }
    const auto path = file.parent_path();
    const auto descriptor = tool::Slashes(file);
    FJson root;
    std::string json, reason;
    if (file.extension() != ".bppproject" || !tool::ReadText(file, json)) Fail(descriptor, 1, "Cannot read .bppproject");
    if (!FJson::Parse(json, root, &reason) || !root.IsObject()) Fail(descriptor, 1, "Invalid project JSON: " + reason);
    const auto folder = tool::Slashes(path.lexically_normal());
    if (!tool::fs::is_directory(folder + "/Source")) throw std::runtime_error("error: " + given + " is no game project");
    const auto found = project.targets.find("Game");
    if (found == project.targets.end()) throw std::runtime_error("error: The engine has no target Game");
    auto& game = found->second;
    // What does not come from the scripts of the engine stays, for example the start of the module.
    std::vector<std::string> sources;
    for (const auto& source : game.sources) {
        const bool script = std::any_of(game.reflect.begin(), game.reflect.end(), [&](const auto& other) { return !source.compare(0, other.size() + 1, other + "/"); });
        if (!script) sources.push_back(source);
    }
    for (const auto& file : tool::ListFiles(folder + "/Source", {std::begin(CodeFiles), std::end(CodeFiles)}, true)) sources.push_back(tool::Slashes(file));
    game.sources = std::move(sources);
    game.reflect = {folder + "/Source"};
    game.sourceIncludes = {folder + "/Source"};
    const auto values = [&](const char* key) {
        std::vector<std::string> result;
        if (!root.Has(key)) return result;
        const auto& list = root[key];
        if (!list.IsArray()) Fail(descriptor, 1, std::string(key) + " must be an array of strings");
        for (const auto& item : list.Items()) {
            const auto& text = item.second.AsString();
            if (tool::Trim(text).empty() || text.find_first_of("\r\n\0", 0, 3) != std::string::npos)
                Fail(descriptor, 1, std::string(key) + " requires non-empty strings");
            result.push_back(Expand(text, descriptor, 1));
        }
        return result;
    };
    const auto absolute = [&](const std::string& value) {
        return tool::Slashes((path / tool::fs::u8path(value)).lexically_normal());
    };
    for (const auto& dir : values("Includes")) game.sourceIncludes.push_back(absolute(dir));
    for (const auto& dir : values("LibraryPaths")) game.libraryPaths.push_back(absolute(dir));
    for (const auto& name : values("Libraries")) {
        const auto lib = tool::fs::u8path(name);
        const auto ext = tool::Lower(lib.extension().string());
        if (lib.has_parent_path() || ext == ".a" || ext == ".lib" || ext == ".dll") {
            auto resolved = absolute(name);
            if (!lib.has_parent_path() && !tool::fs::is_regular_file(resolved)) {
                for (const auto& dir : game.libraryPaths) {
                    const auto candidate = tool::fs::path(dir) / lib;
                    if (tool::fs::is_regular_file(candidate)) { resolved = tool::Slashes(candidate); break; }
                }
            }
            if (!tool::fs::is_regular_file(resolved)) Fail(descriptor, 1, "Libraries: cannot find " + name);
            game.libraries.push_back(resolved);
        } else game.libraries.push_back(name);
    }
    for (const auto& name : values("Depends")) {
        const auto real = project.aliases.find(name);
        const auto it = project.targets.find(real == project.aliases.end() ? name : real->second);
        if (it == project.targets.end()) Fail(descriptor, 1, "Depends: unknown engine module " + name);
        const auto& dependency = it->second;
        if (dependency.kind != Kind::SharedLibrary || dependency.name == game.name)
            Fail(descriptor, 1, "Depends: expected an engine library, got " + name);
        if (std::find(game.depends.begin(), game.depends.end(), dependency.name) == game.depends.end())
            game.depends.push_back(dependency.name);
    }
    project.Closure({game.name});
    game.outputFolder = folder + "/Binaries";
    game.libraryFolder = game.intermediateFolder = folder + "/Intermediate";
    project.gameFolder = folder;
    project.manifest = folder + "/Intermediate/Reflection.json";
}
}
