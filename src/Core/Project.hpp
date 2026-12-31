#pragma once
/*
 * A game is a project in a folder of its own. The engine stays where it is and is used by all projects.
 *
 *   MyGame/MyGame.bppproject     name, first level, window
 *   MyGame/Content/              assets: .bppasset
 *   MyGame/Source/               scripts: .hpp and .cpp
 *   MyGame/Config/               settings of the game
 *   MyGame/Saved/                saved games
 *   MyGame/Binaries/             Game.dll and the DLLs the game uses
 *   MyGame/Intermediate/         files of the compiler, can be deleted
 *
 * The editor, the game and the scripts ask this class for every path. Without an open project
 * the folders of the engine are used, for example by the tests.
 */
#include "Core/Platform.hpp"
#include <cstddef>
#include <string>
#include <vector>

/** @brief Written to the .bppproject file. */
struct FProjectSettings {
    std::string Name;
    /** Text of the window. Empty is the name. */
    std::string Title;
    /** Scene that opens first, in the editor and in the game. */
    std::string StartLevel = "Main";
    int Width = 1280, Height = 720;
    bool bFullscreen = false;
    /** Copy the DLLs of the engine that the game uses to Binaries whenever the scripts were built. */
    bool bCopyLibraries = true;
    /** What the first start of the editor puts into the empty project: "" or "Character". */
    std::string Template;
};
struct FNewProject {
    std::string Name;
    /** The project is a new folder with its name inside of this one. */
    std::string Folder;
    std::string Template;
    bool bCopyLibraries = true;
    /** Copy scripts and assets that older versions kept in Engine/Content. */
    bool bCopyEngineContent = false;
};
struct FRecentProject {
    std::string Name, File;
    /** False after the folder was moved or deleted. */
    bool bExists = false;
};

class BPP_CORE FProject {
public:
    static constexpr const char* Extension = ".bppproject";
    static FProject& Get();

    /** @brief Use a project from now on. Takes the .bppproject file or its folder. Nothing changes when it fails. */
    bool Open(const std::string& Path, std::string& Error);
    void Close();
    bool IsOpen() const { return !folder.empty(); }
    /** @brief True in a finished game, where the engine is inside of the folder of the game. */
    bool IsPackaged() const { return packaged; }
    /** @brief Write the settings to the .bppproject file. */
    bool Save() const;
    FProjectSettings Settings;

    const std::string& Name() const { return Settings.Name; }
    std::string Title() const { return Settings.Title.empty() ? Settings.Name : Settings.Title; }
    /** Full paths in UTF-8 with "/". Folders end with "/". A file name can be added directly. */
    std::string File() const;
    std::string Folder() const;
    std::string Content(const std::string& Name = {}) const;
    std::string Source(const std::string& Name = {}) const;
    std::string Config(const std::string& Name = {}) const;
    std::string Saved(const std::string& Name = {}) const;
    std::string Binaries(const std::string& Name = {}) const;
    std::string Intermediate(const std::string& Name = {}) const;
    /** Removed files. The user can take them back from here. */
    std::string Trash(const std::string& Name = {}) const;
    /** Results of slow work, such as compiled shaders. All projects share them. Deleting the folder is always safe. */
    std::string Cache(const std::string& Name = {}) const { return (packaged ? "Saved/Cache/" : "build/Cache/") + Name; }

    // ---- All projects ------------------------------------------------------
    /** @brief Make the folder with all files of an empty project. File is the new .bppproject. Existing files are never replaced. */
    static bool Create(const FNewProject& Project, std::string& File, std::string& Error);
    /** @brief Empty when Name can be used. Otherwise the reason. Names consist of letters, digits and "_". */
    static std::string CheckName(const std::string& Name);
    /** @brief Suggested place of new projects: "BPP Projects" in the documents of the user. */
    static std::string DefaultFolder();
    /** @brief Projects that were opened on this computer, the last one first. */
    static std::vector<FRecentProject> Recent();
    /** @brief Put a project to the front of the list. */
    static void Remember(const std::string& File);
    /** @brief Remove a project from the list. Its files stay. */
    static void Forget(const std::string& File);
    /** @brief Number of scripts and assets in Engine/Content that can be taken into a new project. */
    static size_t EngineFiles();
private:
    std::string folder, file;
    bool packaged = false;
    std::string In(const char* project, const char* engine, const std::string& name) const { return (folder.empty() ? engine : folder + project) + name; }
};
