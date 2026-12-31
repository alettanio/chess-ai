#pragma once
/* Files of a finished game. Nothing here touches the running editor, so it can work on another thread. */
#include <filesystem>
#include <string>
#include <vector>

namespace Packaging {
/**
 * @brief All DLLs that a program or DLL needs, also through other DLLs. The ones of Windows are left out.
 * @param missing Names that were not found anywhere.
 */
std::vector<std::filesystem::path> FindLibraries(const std::vector<std::filesystem::path>& programs, std::vector<std::string>& missing);
/** @brief Copy the DLLs that Game.dll of the open project uses to its Binaries. Equal files are skipped. Returns the reason when it fails. */
std::string CopyLibraries();
/**
 * @brief Build the scripts and write the open project as a game that runs without the engine.
 * @param parent The game is a new folder with the name of the project in here. An older package in it is replaced, saved games stay.
 * @return The reason when it fails.
 */
std::string Package(const std::filesystem::path& parent);
}
