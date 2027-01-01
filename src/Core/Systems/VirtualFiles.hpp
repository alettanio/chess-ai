#pragma once
/*
 * One name for files that lie in folders, in packs or only in memory.
 *
 *     auto& Files = FVirtualFiles::Get();
 *     Files.Mount("/Mods", "C:/Games/Mods/Snow", 10);          // wins against mounts with a lower number
 *     std::string Text;
 *     if (Files.Read("/Game/Config/Waves.json", Text)) ...
 *     auto Loading = Files.ReadAsync("/Game/Music/Theme.ogg");  // later: if (Loading.IsReady()) Use(Loading.Get());
 *
 * "/Game", "/Engine" and "/Saved" always exist. Names use '/' and never leave their mount with "..".
 */
#include "Core/Api.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include <map>
#include <mutex>
#include <string>
#include <vector>

/** @brief Many files in one, with a checksum for each. The extension is .bpppak. */
class BPP_CORE FPackFile {
public:
    struct FEntry { std::string Name; uint64_t Offset = 0, Size = 0, Stored = 0, Hash = 0; };
    /** @brief Write all files of a folder. Returns the reason when it fails. */
    static std::string Create(const std::string& File, const std::string& Folder);
    static std::string Create(const std::string& File, const std::map<std::string, std::string>& Files);
    bool Open(const std::string& File, std::string* Error = nullptr);
    const std::vector<FEntry>& Entries() const { return entries; }
    const FEntry* Find(const std::string& Name) const;
    /** @brief False when the entry is missing or damaged. Several threads may read at the same time. */
    bool Read(const std::string& Name, std::string& Data) const;
private:
    std::string file;
    std::vector<FEntry> entries;            ///< In the order of their names.
};

class BPP_CORE FVirtualFiles {
public:
    static FVirtualFiles& Get();
    /** @brief A folder appears under a name like "/Mods". Several folders may share a name. */
    void Mount(const std::string& Point, const std::string& Folder, int Priority = 0);
    bool MountPack(const std::string& Point, const std::string& File, int Priority = 0, std::string* Error = nullptr);
    /** @brief Files that only exist in memory, for tests and generated data. */
    void MountMemory(const std::string& Point, std::map<std::string, std::string> Files, int Priority = 0);
    void Unmount(const std::string& Point, const std::string& Source = {});

    bool Exists(const std::string& Name) const;
    bool Read(const std::string& Name, std::string& Data) const;
    /** @brief Read in a background thread. Empty data when the file is missing. */
    TTask<std::string> ReadAsync(const std::string& Name, ETaskPriority Priority = ETaskPriority::Normal) const;
    /** @brief Write through a temporary file, so a crash leaves the old content. Only folders can be written. */
    bool Write(const std::string& Name, const std::string& Data);
    FTask WriteAsync(const std::string& Name, std::string Data);
    /** @brief Names of all files below a name, without doubles. */
    std::vector<std::string> List(const std::string& Point) const;
    /** @brief Path in Windows, or empty for files in packs and in memory. */
    std::string RealPath(const std::string& Name) const;
private:
    struct FMount { std::string point, source; int priority = 0; std::shared_ptr<const FPackFile> pack; std::shared_ptr<const std::map<std::string, std::string>> memory; };
    mutable std::mutex guard;
    std::vector<FMount> mounts;
    std::vector<FMount> Matching(const std::string& name, std::vector<std::string>& inside) const;
    void Add(FMount mount);
};
