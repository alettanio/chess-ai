#pragma once
#include <filesystem>
namespace ScriptFiles {
bool Writable(const std::filesystem::path& folder);
void Change(const std::filesystem::path& folder,const std::string& oldName,const std::string& newName);
}