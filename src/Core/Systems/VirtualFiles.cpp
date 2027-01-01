#include "Core/Systems/VirtualFiles.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/Core.h"
#include "Core/Files.hpp"
#include "Core/Project.hpp"
#include "Core/Systems/Serialization.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
namespace fs = std::filesystem;

namespace {
constexpr uint32_t PackMagic = 0x4B505042, PackVersion = 1;     // "BPPK"
/** "/Game//a/./b" becomes "/Game/a/b". Empty when it would leave the root. */
std::string Clean(const std::string& name) {
    std::string out;
    std::vector<size_t> parts;
    for (size_t at = 0; at < name.size();) {
        while (at < name.size() && (name[at] == '/' || name[at] == '\\')) ++at;
        auto end = name.find_first_of("/\\", at);
        if (end == std::string::npos) end = name.size();
        const auto part = name.substr(at, end - at);
        at = end;
        if (part.empty() || part == ".") continue;
        if (part == ".." || part.find(':') != std::string::npos) { if (part != ".." || parts.empty()) return {}; out.resize(parts.back()); parts.pop_back(); continue; }
        parts.push_back(out.size());
        out += "/" + part;
    }
    return out;
}
bool ReadWhole(const fs::path& path, std::string& data) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto size = in.tellg();
    data.resize(size > 0 ? size_t(size) : 0);
    in.seekg(0);
    return data.empty() || bool(in.read(data.data(), std::streamsize(data.size())));
}
}

// ---- Packs -----------------------------------------------------------------
std::string FPackFile::Create(const std::string& target, const std::map<std::string, std::string>& files) {
    std::string body;
    std::vector<FEntry> entries;
    for (const auto& [name, data] : files) {
        FEntry entry;
        entry.Name = Clean(name);
        if (entry.Name.empty()) return "The name " + name + " is not possible";
        entry.Name.erase(0, 1);
        entry.Offset = body.size();
        entry.Size = entry.Stored = data.size();
        entry.Hash = BPP::HashBytes(data.data(), data.size());
        body += data;
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.Name < b.Name; });
    FBinaryWriter table;
    table.Count(entries.size());
    for (const auto& e : entries) { table << e.Name; table.Count(e.Offset); table.Count(e.Size); table.Count(e.Stored); table << e.Hash; }
    FBinaryWriter head;
    head << PackMagic << PackVersion << uint64_t(table.Text().size()) << uint64_t(BPP::HashBytes(table.Text().data(), table.Text().size()));
    return BPP::WriteFileSafely(fs::u8path(target), head.Text() + table.Text() + body) ? std::string() : target + " could not be written";
}
std::string FPackFile::Create(const std::string& target, const std::string& folder) {
    std::map<std::string, std::string> files;
    std::error_code error;
    const auto root = fs::u8path(folder);
    for (fs::recursive_directory_iterator it(root, error), end; !error && it != end; it.increment(error)) if (it->is_regular_file(error)) {
        auto& data = files[it->path().lexically_relative(root).generic_u8string()];
        if (!ReadWhole(it->path(), data)) return it->path().u8string() + " could not be read";
    }
    if (error) return folder + " could not be read";
    return Create(target, files);
}
bool FPackFile::Open(const std::string& path, std::string* error) {
    const auto fail = [&](const char* text) { if (error) *error = path + text; entries.clear(); return false; };
    entries.clear();
    file = path;
    std::ifstream in(fs::u8path(path), std::ios::binary | std::ios::ate);
    if (!in) return fail(" could not be opened");
    const auto whole = uint64_t(in.tellg());
    in.seekg(0);
    std::string head(24, '\0');
    if (whole < 24 || !in.read(head.data(), 24)) return fail(" is no pack");
    FBinaryReader reader(head);
    uint32_t magic, version;
    uint64_t size, hash;
    reader >> magic >> version >> size >> hash;
    if (magic != PackMagic) return fail(" is no pack");
    if (version != PackVersion) return fail(" was made by another version");
    if (size > whole - 24) return fail(" is cut off");
    std::string table(size_t(size), '\0');
    if (size && !in.read(table.data(), std::streamsize(size))) return fail(" is cut off");
    if (BPP::HashBytes(table.data(), table.size()) != hash) return fail(" is damaged");
    FBinaryReader list(table);
    const auto count = list.Count();
    for (uint64_t i = 0; i < count && list.IsValid(); ++i) {
        FEntry e;
        list >> e.Name;
        e.Offset = list.Count(); e.Size = list.Count(); e.Stored = list.Count();
        list >> e.Hash;
        if (e.Offset > whole - 24 - size || e.Stored > whole - 24 - size - e.Offset || e.Stored != e.Size) return fail(" is damaged");
        e.Offset += 24 + size;
        entries.push_back(std::move(e));
    }
    return list.IsValid() || fail(" is damaged");
}
const FPackFile::FEntry* FPackFile::Find(const std::string& name) const {
    const auto found = std::lower_bound(entries.begin(), entries.end(), name, [](const FEntry& e, const std::string& n) { return e.Name < n; });
    return found != entries.end() && found->Name == name ? &*found : nullptr;
}
bool FPackFile::Read(const std::string& name, std::string& data) const {
    const auto* entry = Find(name);
    if (!entry) return false;
    std::ifstream in(fs::u8path(file), std::ios::binary);
    if (!in || !in.seekg(std::streamoff(entry->Offset))) return false;
    data.resize(size_t(entry->Size));
    if (!data.empty() && !in.read(data.data(), std::streamsize(data.size()))) return false;
    if (BPP::HashBytes(data.data(), data.size()) == entry->Hash) return true;
    LOG_ERR(name + " in " + file + " is damaged");
    data.clear();
    return false;
}

// ---- Mounts ----------------------------------------------------------------
FVirtualFiles& FVirtualFiles::Get() { static FVirtualFiles files; return files; }
void FVirtualFiles::Add(FMount mount) {
    mount.point = Clean(mount.point);
    std::lock_guard<std::mutex> lock(guard);
    // The newest of equal ones comes first.
    mounts.insert(std::find_if(mounts.begin(), mounts.end(), [&](const FMount& m) { return m.priority <= mount.priority; }), std::move(mount));
}
void FVirtualFiles::Mount(const std::string& point, const std::string& folder, int priority) { Add({point, folder, priority, nullptr, nullptr}); }
bool FVirtualFiles::MountPack(const std::string& point, const std::string& file, int priority, std::string* error) {
    auto pack = std::make_shared<FPackFile>();
    if (!pack->Open(file, error)) return false;
    Add({point, file, priority, std::move(pack), nullptr});
    return true;
}
void FVirtualFiles::MountMemory(const std::string& point, std::map<std::string, std::string> files, int priority) {
    auto memory = std::make_shared<std::map<std::string, std::string>>();
    for (auto& [name, data] : files) if (const auto clean = Clean(name); !clean.empty()) (*memory)[clean.substr(1)] = std::move(data);
    Add({point, "memory", priority, nullptr, std::move(memory)});
}
void FVirtualFiles::Unmount(const std::string& point, const std::string& source) {
    const auto clean = Clean(point);
    std::lock_guard<std::mutex> lock(guard);
    mounts.erase(std::remove_if(mounts.begin(), mounts.end(), [&](const FMount& m) { return m.point == clean && (source.empty() || m.source == source); }), mounts.end());
}
std::vector<FVirtualFiles::FMount> FVirtualFiles::Matching(const std::string& wanted, std::vector<std::string>& inside) const {
    std::vector<FMount> found;
    const auto name = Clean(wanted);
    if (name.empty()) return found;
    const auto add = [&](const FMount& m) { if (!name.compare(0, m.point.size(), m.point) && (name.size() == m.point.size() || name[m.point.size()] == '/')) { found.push_back(m); inside.push_back(name.size() == m.point.size() ? std::string() : name.substr(m.point.size() + 1)); } };
    { std::lock_guard<std::mutex> lock(guard); for (const auto& m : mounts) add(m); }
    // The folders of the open project, whichever it is now.
    const auto& project = FProject::Get();
    for (const auto& m : {FMount{"/Game/Config", project.Config()}, FMount{"/Game", project.Content()}, FMount{"/Saved", project.Saved()}, FMount{"/Engine", "Engine/"}}) add(m);
    return found;
}
bool FVirtualFiles::Exists(const std::string& name) const {
    std::vector<std::string> inside;
    const auto found = Matching(name, inside);
    std::error_code error;
    for (size_t i = 0; i < found.size(); ++i) if (found[i].memory ? found[i].memory->count(inside[i]) > 0 : found[i].pack ? found[i].pack->Find(inside[i]) != nullptr : fs::is_regular_file(fs::u8path(found[i].source) / fs::u8path(inside[i]), error)) return true;
    return false;
}
bool FVirtualFiles::Read(const std::string& name, std::string& data) const {
    std::vector<std::string> inside;
    const auto found = Matching(name, inside);
    for (size_t i = 0; i < found.size(); ++i) {
        if (found[i].memory) { const auto file = found[i].memory->find(inside[i]); if (file != found[i].memory->end()) { data = file->second; return true; } }
        else if (found[i].pack ? found[i].pack->Read(inside[i], data) : ReadWhole(fs::u8path(found[i].source) / fs::u8path(inside[i]), data)) return true;
    }
    data.clear();
    return false;
}
TTask<std::string> FVirtualFiles::ReadAsync(const std::string& name, ETaskPriority priority) const {
    return FTaskGraph::Async<std::string>("Read file", [this, name] { std::string data; Read(name, data); return data; }, {}, priority);
}
std::string FVirtualFiles::RealPath(const std::string& name) const {
    std::vector<std::string> inside;
    const auto found = Matching(name, inside);
    std::error_code error;
    std::string first;
    for (size_t i = 0; i < found.size(); ++i) if (!found[i].memory && !found[i].pack) {
        const auto path = (fs::u8path(found[i].source) / fs::u8path(inside[i])).generic_u8string();
        if (fs::exists(fs::u8path(path), error)) return path;
        if (first.empty()) first = path;
    }
    return first;
}
bool FVirtualFiles::Write(const std::string& name, const std::string& data) {
    const auto path = RealPath(name);
    if (path.empty()) return false;
    std::error_code error;
    fs::create_directories(fs::u8path(path).parent_path(), error);
    return BPP::WriteFileSafely(fs::u8path(path), data);
}
FTask FVirtualFiles::WriteAsync(const std::string& name, std::string data) {
    return FTaskGraph::Run("Write file", [this, name, data = std::move(data)] { if (!Write(name, data)) LOG_ERR(name + " could not be written"); }, std::vector<FTask>{}, ETaskPriority::Low);
}
std::vector<std::string> FVirtualFiles::List(const std::string& point) const {
    std::vector<std::string> inside;
    const auto root = Clean(point);
    const auto found = Matching(point, inside);
    std::set<std::string> names;
    std::error_code error;
    for (size_t i = 0; i < found.size(); ++i) {
        const auto prefix = inside[i].empty() ? std::string() : inside[i] + "/";
        const auto take = [&](const std::string& file) { if (!file.compare(0, prefix.size(), prefix)) names.insert(root + "/" + file.substr(prefix.size())); };
        if (found[i].memory) { for (const auto& file : *found[i].memory) take(file.first); continue; }
        if (found[i].pack) { for (const auto& file : found[i].pack->Entries()) take(file.Name); continue; }
        const auto folder = fs::u8path(found[i].source) / fs::u8path(inside[i]);
        for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) if (std::error_code e; it->is_regular_file(e)) names.insert(root + "/" + it->path().lexically_relative(folder).generic_u8string());
        error.clear();
    }
    return {names.begin(), names.end()};
}
