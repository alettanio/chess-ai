#pragma once
#include <filesystem>
namespace BPP { struct FHudDocument; }
namespace ScriptFiles {
void UpdateHudBindings(const BPP::FHudDocument& document);
bool Writable(const std::filesystem::path& folder);
/** @brief Create the C++ files of a class deriving from UserWidget. */
void CreateHud(const std::string& name);
void CreateWidget(const std::filesystem::path& folder,const std::string& name);
/** Object: code for an object. Character: walks and jumps. Global: once per game. Window: page of HudEditor. */
enum class EKind { Object, Character, Global, Window };
/** @brief Create the C++ files of a new class with its most important functions. */
void CreateClass(const std::filesystem::path& folder,const std::string& name,EKind kind);
/** @brief Create, rename or (without a new name) remove a script class. Removed files go to the trash of the project. */
void Change(const std::filesystem::path& folder,const std::string& oldName,const std::string& newName);
}