#include "Core/Project.hpp"
#include "Core/Json.hpp"
#include "Core/Text.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem;

namespace {
constexpr const char* RecentFile = "Engine/Config/Projects.json";
constexpr const char* EngineContent = "Engine/Content";
constexpr size_t RecentCount = 12;

std::string Full(const fs::path& path) { std::error_code error; return fs::absolute(path, error).lexically_normal().generic_u8string(); }
bool IsScript(const fs::path& path) { const auto extension = BPP::FileExtension(path.filename().u8string()); return extension == ".cpp" || extension == ".hpp" || extension == ".h" || extension == ".inl"; }
/** Files of a game in the folder that older versions used, and whether they are scripts. */
std::vector<std::pair<fs::path, bool>> OldFiles() {
    std::vector<std::pair<fs::path, bool>> files;
    std::error_code error;
    for (fs::recursive_directory_iterator it(EngineContent, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored) && it->path().filename().u8string()[0] != '.') files.push_back({it->path(), IsScript(it->path())});
    }
    return files;
}
bool Write(const fs::path& file, const std::string& text) { std::ofstream out(file, std::ios::binary); out << text; return out.good(); }
void SaveRecent(const std::vector<std::string>& files) {
    auto list = FJson::Array();
    for (const auto& file : files) list.Add(file);
    auto root = FJson::Object();
    root.Set("Projects", std::move(list));
    std::error_code error;
    fs::create_directories(fs::path(RecentFile).parent_path(), error);
    root.Save(RecentFile);
}
std::vector<std::string> RecentFiles() {
    std::vector<std::string> files;
    FJson root;
    if (FJson::Load(RecentFile, root)) for (const auto& item : root["Projects"].Items()) if (!item.second.AsString().empty()) files.push_back(item.second.AsString());
    return files;
}
FJson ToJson(const FProjectSettings& settings) {
    auto root = FJson::Object();
    root.Set("Version", 1);
    root.Set("Name", settings.Name);
    root.Set("Title", settings.Title);
    root.Set("StartLevel", settings.StartLevel);
    root.Set("Width", settings.Width);
    root.Set("Height", settings.Height);
    root.Set("Fullscreen", settings.bFullscreen);
    root.Set("CopyLibraries", settings.bCopyLibraries);
    if (!settings.Template.empty()) root.Set("Template", settings.Template);
    return root;
}
}

FProject& FProject::Get() { static FProject project; return project; }

bool FProject::Open(const std::string& path, std::string& error) {
    std::error_code ignored;
    auto found = fs::u8path(path);
    if (fs::is_directory(found, ignored)) {
        fs::path inside;
        for (fs::directory_iterator it(found, ignored), end; !ignored && it != end; it.increment(ignored)) if (it->path().extension() == Extension) { inside = it->path(); break; }
        if (inside.empty()) { error = "There is no project in this folder"; return false; }
        found = inside;
    }
    if (found.extension() != Extension) { error = "A project is a file with the ending .bppproject"; return false; }
    if (!fs::is_regular_file(found, ignored)) { error = "The project was moved or deleted"; return false; }
    FJson root;
    std::string reason;
    if (!FJson::Load(found.u8string(), root, &reason) || !root.IsObject()) { error = "The project file is damaged: " + reason; return false; }
    if (root["Version"].AsNumber(1) > 1) { error = "The project was made by a newer version of the engine"; return false; }
    FProjectSettings next;
    next.Name = root["Name"].AsString();
    if (next.Name.empty()) next.Name = found.stem().u8string();
    next.Title = root["Title"].AsString();
    if (const auto& level = root["StartLevel"].AsString(); !level.empty()) next.StartLevel = level;
    next.Width = std::clamp(int(root["Width"].AsNumber(next.Width)), 320, 16384);
    next.Height = std::clamp(int(root["Height"].AsNumber(next.Height)), 240, 16384);
    next.bFullscreen = root["Fullscreen"].AsBool(next.bFullscreen);
    next.bCopyLibraries = root["CopyLibraries"].AsBool(next.bCopyLibraries);
    next.Template = root["Template"].AsString();
    Settings = std::move(next);
    file = Full(found);
    folder = Full(found.parent_path());
    if (folder.empty() || folder.back() != '/') folder += '/';
    packaged = fs::equivalent(found.has_parent_path() ? found.parent_path() : fs::path("."), fs::current_path(ignored), ignored);
    return true;
}
void FProject::Close() { folder.clear(); file.clear(); packaged = false; Settings = {}; }
bool FProject::Save() const {
    if (!IsOpen()) return false;
    FJson root;
    if (!FJson::Load(file, root) || !root.IsObject()) return false;
    // Keep build settings and other project fields that the settings panel does not edit.
    const auto settings = ToJson(Settings);
    for (const auto& item : settings.Items()) root.Set(item.first, item.second);
    if (Settings.Template.empty()) root.Remove("Template");
    return root.Save(file);
}

std::string FProject::File() const { return file; }
std::string FProject::Folder() const { return folder; }
std::string FProject::Content(const std::string& name) const { return In("Content/", "Engine/Content/", name); }
std::string FProject::Source(const std::string& name) const { return In("Source/", "Engine/Content/", name); }
std::string FProject::Config(const std::string& name) const { return In("Config/", "Engine/Config/", name); }
std::string FProject::Saved(const std::string& name) const { return In("Saved/", "Engine/Saved/", name); }
std::string FProject::Binaries(const std::string& name) const { return In("Binaries/", "Binaries/", name); }
std::string FProject::Intermediate(const std::string& name) const { return In("Intermediate/", "build/", name); }
std::string FProject::Trash(const std::string& name) const { return In("Intermediate/Trash/", "build/Trash/", name); }

std::string FProject::CheckName(const std::string& name) {
    if (name.empty()) return "Write a name";
    if (name.size() > 40) return "The name is too long";
    if (!std::isalpha(static_cast<unsigned char>(name[0])) || static_cast<unsigned char>(name[0]) > 127) return "The name must start with a letter from A to Z";
    for (const unsigned char c : name) if (c > 127 || (!std::isalnum(c) && c != '_')) return "Only letters from A to Z, digits and _ can be used";
    const auto lower = BPP::Lower(name);
    for (const char* device : {"con", "prn", "aux", "nul"}) if (lower == device) return "Windows does not allow this name";
    if (lower.size() == 4 && (!lower.compare(0, 3, "com") || !lower.compare(0, 3, "lpt")) && std::isdigit(static_cast<unsigned char>(lower[3]))) return "Windows does not allow this name";
    return {};
}
std::string FProject::DefaultFolder() {
    const wchar_t* home = _wgetenv(L"USERPROFILE");
    return Full(home ? fs::path(home) / "Documents" / "BPP Projects" : fs::path("Projects"));
}
bool FProject::Create(const FNewProject& project, std::string& file, std::string& error) {
    error = CheckName(project.Name);
    if (!error.empty()) return false;
    if (project.Folder.empty()) { error = "Choose a folder"; return false; }
    const auto root = fs::u8path(Full(fs::u8path(project.Folder))) / project.Name;
    std::error_code failed;
    if (fs::exists(root, failed) && !fs::is_empty(root, failed)) { error = "The folder " + root.generic_u8string() + " already contains files"; return false; }
    for (const char* folder : {"Content", "Source", "Config", "Saved", "Binaries", "Intermediate"}) {
        fs::create_directories(root / folder, failed);
        if (failed) { error = "The folder could not be created: " + failed.message(); return false; }
    }
    FProjectSettings settings;
    settings.Name = project.Name;
    settings.bCopyLibraries = project.bCopyLibraries;
    settings.Template = project.Template;
    if (project.bCopyEngineContent) for (const auto& [from, script] : OldFiles()) {
        const auto inside = from.lexically_relative(EngineContent);
        const auto to = root / (script ? "Source" : "Content") / inside;
        fs::create_directories(to.parent_path(), failed);
        // The originals stay where they are.
        fs::copy_file(from, to, failed);
        if (failed) { error = from.generic_u8string() + " could not be copied: " + failed.message(); return false; }
        // The scene that older versions opened at the start.
        if (inside.stem() == "Studio" && !inside.has_parent_path()) { settings.StartLevel = "Studio"; settings.Template.clear(); }
    }
    const bool ok = Write(root / ".gitignore", "Binaries/\nIntermediate/\nSaved/\n.vscode/\ncompile_commands.json\n");
    const auto target = root / (project.Name + Extension);
    // The project file comes last, so a folder that was interrupted is no project.
    auto descriptor = ToJson(settings);
    for (const char* key : {"Includes", "LibraryPaths", "Libraries", "Depends"}) descriptor.Set(key, FJson::Array());
    if (!ok || !descriptor.Save(target.u8string())) { error = "The project file could not be written"; return false; }
    file = Full(target);
    return true;
}
size_t FProject::EngineFiles() { return OldFiles().size(); }

std::vector<FRecentProject> FProject::Recent() {
    std::vector<FRecentProject> projects;
    for (const auto& path : RecentFiles()) {
        std::error_code error;
        projects.push_back({fs::u8path(path).stem().u8string(), path, fs::is_regular_file(fs::u8path(path), error)});
    }
    return projects;
}
void FProject::Remember(const std::string& path) {
    auto files = RecentFiles();
    const auto file = Full(fs::u8path(path));
    files.erase(std::remove_if(files.begin(), files.end(), [&](const auto& other) { return BPP::Lower(other) == BPP::Lower(file); }), files.end());
    files.insert(files.begin(), file);
    if (files.size() > RecentCount) files.resize(RecentCount);
    SaveRecent(files);
}
void FProject::Forget(const std::string& path) {
    auto files = RecentFiles();
    files.erase(std::remove_if(files.begin(), files.end(), [&](const auto& other) { return BPP::Lower(other) == BPP::Lower(path); }), files.end());
    SaveRecent(files);
}
