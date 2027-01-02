#pragma once
/*
 * Copies of a whole project: assets, scripts and settings. Every version of a file is stored once, so a copy only needs
 * room for what has changed. They lie in Saved/Backups and can be read without the engine: each copy is a JSON list of names.
 */
#include "Core/Api.hpp"
#include <cstdint>
#include <string>
#include <vector>

struct FProjectCopy {
    std::string Name;                       ///< "2027-01-01 12-30-05", also the order of the list.
    std::string Reason;
    size_t Files = 0;
    uint64_t Bytes = 0;                     ///< Of all files, not of the room that is needed.
};
class BPP_CORE FProjectBackup {
public:
    /** @param Folder Of the project, for example FProject::Get().Folder(). */
    explicit FProjectBackup(std::string Folder);
    /** @brief Copy everything that is new. Takes a moment for large projects, so call it in a background task. Returns the reason when it fails. */
    std::string Make(const std::string& Reason, size_t Keep = 20);
    /** @brief The newest copy first. */
    std::vector<FProjectCopy> List() const;
    /** @brief Files that differ from a copy, with '+' for new, '-' for missing and '*' for changed ones in front. */
    std::vector<std::string> Compare(const std::string& Name) const;
    /**
     * @brief Make the project what it was. Files that are replaced or did not exist then go to Intermediate/Trash, nothing is deleted.
     * Every stored file is checked before the first one is written. Returns the reason when it fails.
     */
    std::string Restore(const std::string& Name);
private:
    std::string folder;
    std::string Store() const { return folder + "Saved/Backups/"; }
};
