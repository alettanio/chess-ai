#include "Core/ProjectBackup.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/Core.h"
#include "Core/Json.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
namespace fs = std::filesystem;

namespace {
struct FFile { std::string hash; uint64_t size = 0; int64_t time = 0; };
using FFiles = std::map<std::string, FFile>;
bool Ignored(const std::string& first) { static const std::set<std::string> names{"Saved", "Intermediate", "Binaries", ".git", ".vscode", ".vs", "build", "Packaged"}; return names.count(first) > 0; }
int64_t TimeOf(const fs::path& path) { std::error_code error; return int64_t(fs::last_write_time(path, error).time_since_epoch().count()); }
/** Two different seeds make a match of different files practically impossible. */
bool HashFile(const fs::path& path, std::string& hash) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::vector<char> block(1 << 20);
    uint64_t a = 0xCBF29CE484222325ull, b = 0x9E3779B97F4A7C15ull;
    while (in) { in.read(block.data(), std::streamsize(block.size())); const auto count = size_t(in.gcount()); if (!count) break; a = BPP::HashBytes(block.data(), count, a); b = BPP::HashBytes(block.data(), count, b ^ count); }
    char text[40];
    std::snprintf(text, sizeof text, "%016llx%016llx", static_cast<unsigned long long>(a), static_cast<unsigned long long>(b));
    hash = text;
    return true;
}
std::vector<std::string> ListFiles(const fs::path& root) {
    std::vector<std::string> files;
    std::error_code error;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
        const auto name = it->path().lexically_relative(root);
        std::error_code e;
        if (it->is_directory(e)) { if (it.depth() == 0 && Ignored(name.generic_u8string())) it.disable_recursion_pending(); continue; }
        if (it->is_regular_file(e)) files.push_back(name.generic_u8string());
    }
    std::sort(files.begin(), files.end());
    return files;
}
FFiles ReadList(const FJson& json) { FFiles files; for (const auto& [name, item] : json["Files"].Items()) files[name] = {item["Hash"].AsString(), uint64_t(item["Size"].AsNumber()), int64_t(std::strtoll(item["Time"].AsString().c_str(), nullptr, 10))}; return files; }
fs::path PlaceOf(const std::string& store, const std::string& hash) { return fs::u8path(store + "Files/" + hash.substr(0, 2) + "/" + hash); }
std::string Now() { SYSTEMTIME t; GetLocalTime(&t); char text[40]; std::snprintf(text, sizeof text, "%04u-%02u-%02u %02u-%02u-%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); return text; }
}
FProjectBackup::FProjectBackup(std::string path) : folder(std::move(path)) { if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') folder += '/'; }
std::vector<FProjectCopy> FProjectBackup::List() const {
    std::vector<FProjectCopy> copies;
    std::error_code error;
    for (fs::directory_iterator it(fs::u8path(Store()), error), end; !error && it != end; it.increment(error)) if (it->path().extension() == ".json") {
        FJson json;
        if (!FJson::Load(it->path().u8string(), json)) continue;
        FProjectCopy copy{it->path().stem().u8string(), json["Reason"].AsString(), json["Files"].Size(), 0};
        for (const auto& item : json["Files"].Items()) copy.Bytes += uint64_t(item.second["Size"].AsNumber());
        copies.push_back(std::move(copy));
    }
    std::sort(copies.begin(), copies.end(), [](const auto& a, const auto& b) { return a.Name > b.Name; });
    return copies;
}
std::string FProjectBackup::Make(const std::string& reason, size_t keep) {
    std::error_code error;
    fs::create_directories(fs::u8path(Store()), error);
    if (error) return Store() + " could not be created";
    // Files with the same time and size as in the last copy need no second look.
    auto copies = List();
    FFiles last;
    if (!copies.empty()) { FJson json; if (FJson::Load(Store() + copies[0].Name + ".json", json)) last = ReadList(json); }
    auto list = FJson::Object();
    for (const auto& name : ListFiles(fs::u8path(folder))) {
        const auto path = fs::u8path(folder + name);
        FFile file{{}, fs::file_size(path, error), TimeOf(path)};
        if (error) { error.clear(); continue; }
        if (const auto old = last.find(name); old != last.end() && old->second.size == file.size && old->second.time == file.time) file.hash = old->second.hash;
        else if (!HashFile(path, file.hash)) return name + " could not be read";
        const auto place = PlaceOf(Store(), file.hash);
        if (!fs::exists(place, error)) {
            fs::create_directories(place.parent_path(), error);
            // First under another name, so a file with the right name is always complete.
            auto part = place;
            part += ".part";
            if (!CopyFileW(path.c_str(), part.c_str(), FALSE) || !MoveFileExW(part.c_str(), place.c_str(), MOVEFILE_REPLACE_EXISTING)) return name + " could not be copied. The disk may be full";
        }
        auto item = FJson::Object();
        item.Set("Hash", file.hash);
        item.Set("Size", double(file.size));
        item.Set("Time", std::to_string(file.time));
        list.Set(name, std::move(item));
    }
    auto json = FJson::Object();
    json.Set("Version", 1);
    json.Set("Reason", reason);
    json.Set("Files", std::move(list));
    auto name = Now();
    for (int n = 2; fs::exists(fs::u8path(Store() + name + ".json"), error); ++n) name = Now() + " " + std::to_string(n);
    if (!json.Save(Store() + name + ".json")) return "The list of the copy could not be written";
    // Old copies go, and with them what only they have used.
    copies = List();
    if (copies.size() <= std::max<size_t>(keep, 1)) return {};
    for (size_t i = std::max<size_t>(keep, 1); i < copies.size(); ++i) fs::remove(fs::u8path(Store() + copies[i].Name + ".json"), error);
    std::set<std::string> used;
    for (const auto& copy : List()) { FJson other; if (!FJson::Load(Store() + copy.Name + ".json", other)) return {}; for (const auto& file : ReadList(other)) used.insert(file.second.hash); }
    std::vector<fs::path> spare;
    for (fs::recursive_directory_iterator it(fs::u8path(Store() + "Files"), error), end; !error && it != end; it.increment(error)) if (std::error_code e; it->is_regular_file(e) && !used.count(it->path().filename().u8string())) spare.push_back(it->path());
    for (const auto& path : spare) fs::remove(path, error);
    return {};
}
std::vector<std::string> FProjectBackup::Compare(const std::string& name) const {
    FJson json;
    std::vector<std::string> changes;
    if (!FJson::Load(Store() + name + ".json", json)) return changes;
    auto old = ReadList(json);
    for (const auto& file : ListFiles(fs::u8path(folder))) {
        const auto path = fs::u8path(folder + file);
        const auto known = old.find(file);
        if (known == old.end()) { changes.push_back("+" + file); continue; }
        std::error_code error;
        std::string hash;
        if (fs::file_size(path, error) != known->second.size || (TimeOf(path) != known->second.time && (!HashFile(path, hash) || hash != known->second.hash))) changes.push_back("*" + file);
        old.erase(known);
    }
    for (const auto& file : old) changes.push_back("-" + file.first);
    return changes;
}
std::string FProjectBackup::Restore(const std::string& name) {
    FJson json;
    if (!FJson::Load(Store() + name + ".json", json)) return "The copy " + name + " cannot be read";
    const auto files = ReadList(json);
    const auto changes = Compare(name);
    for (const auto& change : changes) if (change[0] != '+') {
        const auto& file = files.at(change.substr(1));
        std::string hash;
        if (!HashFile(PlaceOf(Store(), file.hash), hash) || hash != file.hash) return change.substr(1) + " is damaged in the copy. Nothing was changed";
    }
    std::error_code error;
    auto trash = folder + "Intermediate/Trash/Before restoring " + Now();
    for (int n = 2; fs::exists(fs::u8path(trash), error); ++n) trash = folder + "Intermediate/Trash/Before restoring " + Now() + " " + std::to_string(n);
    trash += "/";
    for (const auto& change : changes) {
        const auto file = change.substr(1);
        const auto path = fs::u8path(folder + file), away = fs::u8path(trash + file);
        if (change[0] != '-') {
            fs::create_directories(away.parent_path(), error);
            if (!MoveFileExW(path.c_str(), away.c_str(), MOVEFILE_COPY_ALLOWED)) return file + " is in use. The files that were moved are in " + trash;
        }
        if (change[0] == '+') continue;
        fs::create_directories(path.parent_path(), error);
        if (!CopyFileW(PlaceOf(Store(), files.at(file).hash).c_str(), path.c_str(), FALSE)) return file + " could not be written";
        // The old time, so the next copy knows the file again.
        fs::last_write_time(path, fs::file_time_type(fs::file_time_type::duration(files.at(file).time)), error);
    }
    return {};
}
