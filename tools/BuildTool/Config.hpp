#pragma once
#include <map>
#include <string>
#include <vector>

namespace ubt {
/** @brief One [Section] of a .project or .build file. Keys keep their source line for error messages. */
struct Section {
    std::string name, file;
    int line = 0;
    struct Entry { std::string value; int line = 0; };
    std::map<std::string, Entry> entries;

    bool Has(const std::string& key) const { return entries.count(key) != 0; }
    std::string Get(const std::string& key, const std::string& fallback = {}) const;
    std::vector<std::string> List(const std::string& key) const;
    bool Flag(const std::string& key, bool fallback = false) const;
    /** @brief Reject misspelled keys instead of silently ignoring them. */
    void AllowOnly(const std::vector<std::string>& keys) const;
};
/**
 * @brief Read an ini-style file.
 * "Key += value" appends to a list, a trailing backslash continues the line and
 * $(NAME) is replaced with an environment variable.
 */
std::vector<Section> ReadConfig(const std::string& file);

enum class Kind { SharedLibrary, Program, Test };
struct Target {
    std::string name, folder, file;
    Kind kind = Kind::Program;
    std::vector<std::string> sources;       ///< Project-relative, sorted and unique.
    std::vector<std::string> depends;       ///< Targets linked into this one.
    std::vector<std::string> requires_;     ///< Targets built first but not linked.
    std::vector<std::string> aliases;       ///< Other names for Depends and Requires.
    std::vector<std::string> defines, publicDefines, includes, libraries, compilerFlags, linkerFlags;
    std::vector<std::string> reflect;       ///< Folders read by BppHeaderTool.
    std::vector<std::string> runArguments;
    std::string precompiledHeader;          ///< Compiled once and included first in every C++ source.
    std::string category;
    std::string outputFolder, libraryFolder; ///< Empty means the project folder.
    std::string intermediateFolder;          ///< Empty means a folder with the name of the target below Project::intermediate.
    std::vector<std::string> sourceIncludes; ///< Not used for the precompiled header, so all games share it.
    std::vector<std::string> libraryPaths;   ///< Additional search paths local to this target.
    bool scripts = false, staticRuntime = false, windowed = false, optimizeAlways = false;
    bool freshDirectory = false, needsGpu = false;
    std::string FileName() const { return name + (kind == Kind::SharedLibrary ? ".dll" : ".exe"); }
    std::string Output() const { return outputFolder.empty() ? FileName() : outputFolder + "/" + FileName(); }
    std::string ImportLibrary() const { return (libraryFolder.empty() ? "" : libraryFolder + "/") + "lib" + name + ".a"; }
};
struct Profile { std::string name; std::vector<std::string> compilerFlags, linkerFlags, defines; };
struct Project {
    std::string name, standard = "c++17", intermediate = "build/obj", manifest = "build/Reflection.json";
    /** Folder of the game that is built, empty for the engine alone. */
    std::string gameFolder;
    /** DLLs, import libraries and tests. Programs stay in the project folder. */
    std::string binaryFolder, libraryFolder, testFolder;
    std::string compiler = "g++", assembler = "nasm", resourceCompiler = "windres";
    std::vector<std::string> includes, libraryPaths, defines, compilerFlags, linkerFlags, defaultTargets;
    std::map<std::string, Profile> profiles;
    std::map<std::string, Target> targets;
    std::map<std::string, std::string> aliases;     ///< Second names of targets.
    const Target& Find(const std::string& name) const;
    /** @brief True for a program that has to be told where the DLLs of the project are. */
    bool NeedsAssembly(const Target& target) const { return target.kind == Kind::Program && !target.depends.empty() && target.outputFolder != binaryFolder; }
    std::string GeneratedFile(const Target& target) const { return (target.intermediateFolder.empty() ? intermediate : target.intermediateFolder) + "/generated/" + target.name + ".generated.cpp"; }
    std::string AssemblyResource(const Target& target) const { return intermediate + "/generated/" + target.name + ".modules.rc"; }
    /** @brief Targets in dependency order. Throws when dependencies form a cycle. */
    std::vector<const Target*> Closure(const std::vector<std::string>& names) const;
};
Project LoadProject(const std::string& file);
/** @brief Build the target Game from the scripts of a game project instead of Engine/Content. All its files stay in that folder. */
void UseGameProject(Project& project, const std::string& folder);
}
