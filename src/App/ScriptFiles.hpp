#pragma once
#include <filesystem>
namespace ScriptFiles {
bool Writable(const std::filesystem::path& folder);
/** @brief Create the C++ files of a class deriving from UserWidget. */
void CreateWidget(const std::filesystem::path& folder,const std::string& name);
/** @brief Create, rename or (without a new name) remove a script class. Removed files go to build/Trash. */
void Change(const std::filesystem::path& folder,const std::string& oldName,const std::string& newName);
}