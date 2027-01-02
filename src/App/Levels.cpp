// Open levels and prefabs, copies in case of a crash, and questions before something is lost.
#include "App/StudioUI.hpp"
#include "App/Areas.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "App/UI/Windows.hpp"
#include "Core/Project.hpp"
#include "Core/ProjectBackup.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Runtime/CrashReport.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Slate/Notifications.hpp"
#include <algorithm>
#include <filesystem>
using namespace BPP;
using namespace BPP::SceneEditor;
using BPP::Slate::ENotification;
namespace fs = std::filesystem;

namespace {
constexpr int Copies = 3;
std::string FileName(std::string name) { for (auto& c : name) if (c == '/' || c == '\\' || c == ':') c = '_'; return name; }
std::string SessionFile() { return FProject::Get().Saved("Session.json"); }
}
// ---- Open documents --------------------------------------------------------
StudioUI::FDocument& StudioUI::Document() { if (documents.empty()) documents.push_back({level, false}); document = std::clamp(document, 0, int(documents.size()) - 1); return documents[size_t(document)]; }
bool StudioUI::IsChanged(int index) const {
    if (index < 0 || size_t(index) >= documents.size()) return false;
    return (index == document ? scene.changes : documents[size_t(index)].changes) != documents[size_t(index)].saved;
}
std::vector<std::string> StudioUI::DocumentNames() const {
    std::vector<std::string> names;
    for (size_t i = 0; i < documents.size(); ++i) names.push_back((documents[i].prefab ? "Prefab " : "") + documents[i].name.substr(documents[i].name.rfind('/') + 1) + (IsChanged(int(i)) ? " *" : ""));
    return names;
}
void StudioUI::PutAside() {
    if (game.IsRunning() || scene.HasPlayState()) StopPlay();
    LeaveEditMode();
    auto& now = Document();
    now.changes = scene.changes;
    now.state = scene.Stash();
}
void StudioUI::SelectDocument(int index) {
    Begin();
    Document();
    if (index < 0 || size_t(index) >= documents.size() || index == document) return;
    PutAside();
    document = index;
    auto& next = documents[size_t(index)];
    scene.Unstash(std::exchange(next.state, nullptr));
    if (!next.prefab) level = next.name;
    status = (next.prefab ? "Prefab " : "Level ") + next.name;
    sharedObject = 0;
    WriteSession(false);
}
void StudioUI::NextDocument() { if (documents.size() > 1) SelectDocument((document + 1) % int(documents.size())); }
bool StudioUI::NewDocument(const std::string& name, bool prefab) {
    for (size_t i = 0; i < documents.size(); ++i) if (documents[i].name == name && documents[i].prefab == prefab) { SelectDocument(int(i)); return false; }
    Document();
    PutAside();
    documents.push_back({name, prefab});
    document = int(documents.size()) - 1;
    return true;
}
void StudioUI::CloseDocument() {
    Begin();
    Document();
    if (documents.size() < 2) { status = "The last level stays open"; return; }
    if (IsChanged(document) && !closing) { AskToSave(EAfterSaving::Document); return; }
    closing = false;
    if (game.IsRunning() || scene.HasPlayState()) StopPlay();
    LeaveEditMode();
    documents.erase(documents.begin() + document);
    document = std::max(0, document - 1);
    auto& next = documents[size_t(document)];
    scene.Unstash(std::exchange(next.state, nullptr));
    if (!next.prefab) level = next.name;
    WriteSession(false);
}
void StudioUI::NewLevel() {
    Begin();
    std::string name = "New level";
    const auto known = [&] { return !FAssets::Get().Find(name, EAssetType::Scene).empty() || std::any_of(documents.begin(), documents.end(), [&](const auto& d) { return d.name == name; }); };
    for (int n = 2; known(); ++n) name = "New level " + std::to_string(n);
    if (!NewDocument(name, false)) return;
    level = name;
    scene.environment.sky = true;
    status = "An empty level. Save it to keep it";
}
void StudioUI::OpenDocuments() {
    Begin();
    Document();
    std::vector<FPickerItem> items;
    for (size_t i = 0; i < documents.size(); ++i) items.push_back({documents[i].name + (IsChanged(int(i)) ? " *" : ""), "#" + std::to_string(i), int(i) == document ? Icon::Check : documents[i].prefab ? Icon::Cube : Icon::Scene, "Open", IsChanged(int(i)) ? "Has changes that are not saved" : ""});
    items.push_back({"New level", "+", Icon::Add, "Open", {}});
    if (documents.size() > 1) items.push_back({"Close this one", "-", Icon::Close, "Open", {}});
    for (const auto& item : FAssets::Get().List(EAssetType::Scene)) items.push_back({item.Name, "L" + item.Name, Icon::Scene, "Levels", item.File});
    for (const auto& item : FAssets::Get().List(EAssetType::Prefab)) items.push_back({item.Name, "P" + item.Name, Icon::Cube, "Prefabs", item.File});
    OpenPicker("Levels and prefabs", std::move(items), [this](const std::string& v) {
        if (v[0] == '#') SelectDocument(std::stoi(v.substr(1)));
        if (v[0] == '+') NewLevel();
        if (v[0] == '-') CloseDocument();
        if (v[0] == 'L') ReadScene(v.substr(1));
        if (v[0] == 'P') OpenPrefab(v.substr(1));
        dirty = true;
    });
}

// ---- Prefab editor ---------------------------------------------------------
void StudioUI::OpenPrefab(std::string name) {
    Begin();
    const auto file = FAssets::Get().Find(name, EAssetType::Prefab);
    if (file.empty()) { Notify("The prefab " + name + " does not exist", ENotification::Error); return; }
    name = FAssets::NameOf(file);
    if (!NewDocument(name, true)) return;
    // A scene of its own with an even light. Only the prefab is saved.
    scene.environment.sky = true;
    const auto parts = scene.AddPrefab(name, glm::vec3(0));
    if (parts.empty()) { Notify("The prefab " + name + " cannot be opened", ENotification::Error); Document().saved = scene.changes; CloseDocument(); return; }
    scene.EnsureIds();
    Document().root = scene.components[size_t(parts[0])].uid;
    scene.FrameAll();
    scene.Select(parts[0], false);
    Document().saved = scene.changes;
    status = "Editing the prefab " + name + ". Saving changes every instance";
}
void StudioUI::EditPrefab() {
    const auto asset = selectedAsset;
    Begin();
    if (!asset.empty() && FAssets::TypeOf(asset.u8string()) == EAssetType::Prefab) { OpenPrefab(FAssets::NameOf(asset.u8string())); return; }
    if (scene.active >= 0 && !scene.components[size_t(scene.active)].prefab.asset.empty()) { OpenPrefab(scene.components[size_t(scene.active)].prefab.asset); return; }
    Notify("Choose a prefab in the content browser or an instance in the scene", ENotification::Warning);
}
bool StudioUI::SavePrefabDocument() {
    auto& now = Document();
    LeaveEditMode();
    scene.Finish(false);
    const int root = scene.IndexOf(now.root);
    if (root < 0) { Notify("The first object of the prefab was deleted. Undo that before saving", ENotification::Error); return false; }
    // Everything in this scene belongs to the prefab, also objects that hang on nothing.
    std::vector<int> members{root};
    for (int i = 0; i < int(scene.objects.size()); ++i) if (i != root && scene.ParentOf(i) < 0) { scene.SetParent(i, root); }
    for (const int i : scene.TreeOf(root)) if (i != root) members.push_back(i);
    const auto problem = scene.SavePrefab(now.name, members);
    ReloadAssets();
    Notify(problem.empty() ? "Saved the prefab " + now.name : problem, problem.empty() ? ENotification::Success : ENotification::Error);
    if (problem.empty()) now.saved = scene.changes;
    return problem.empty();
}

// ---- Saving ----------------------------------------------------------------
bool StudioUI::SaveDocument() {
    auto& now = Document();
    if (now.prefab) return SavePrefabDocument();
    now.name = level;
    return WriteScene(level);
}
void StudioUI::SaveEverything() {
    Begin();
    Document();
    const int before = document;
    for (int i = 0; i < int(documents.size()); ++i) if (IsChanged(i)) { SelectDocument(i); SaveDocument(); }
    SelectDocument(before);
}
void StudioUI::AskToSave(EAfterSaving after) {
    afterSaving = after;
    ShowPage("UnsavedWindow");
}
void StudioUI::AnswerSaving(int32_t answer) {
    const auto after = std::exchange(afterSaving, EAfterSaving::Nothing);
    CloseWindow();
    if (answer == 0) return;
    if (after == EAfterSaving::Document) {
        if (answer == 1 && !SaveDocument()) return;
        closing = true;
        CloseDocument();
    } else if (after == EAfterSaving::Program) {
        if (answer == 1) { SaveEverything(); for (int i = 0; i < int(documents.size()); ++i) if (IsChanged(i)) return; }
        closing = true;
        RequestExit();
    }
}
bool StudioUI::MayClose() {
    if (closing || !persistent) { WriteSession(true); return true; }
    Document();
    for (int i = 0; i < int(documents.size()); ++i) if (IsChanged(i)) {
        Begin();
        if (!FindPage("UnsavedWindow")) AskToSave(EAfterSaving::Program);
        return false;
    }
    WriteSession(true);
    return true;
}

// ---- Copies and sessions ---------------------------------------------------
void StudioUI::WriteBackup() {
    if (!FProject::Get().IsOpen()) return;
    Document();
    if (!IsChanged(document) || backedUp == scene.changes) return;
    backedUp = scene.changes;
    const auto& now = Document();
    const auto base = "../Saved/Autosave/" + FileName((now.prefab ? "Prefab " : "") + now.name);
    std::error_code error;
    // The newest copy has the number 1.
    const auto file = [&](int n) { return fs::u8path(FProject::Get().Content(base + " " + std::to_string(n)) + AssetExtension); };
    fs::create_directories(file(1).parent_path(), error);
    for (int n = Copies - 1; n >= 1; --n) if (fs::exists(file(n), error)) fs::rename(file(n), file(n + 1), error);
    if (!scene.Save(base + " 1")) { Notify("The copy of the level could not be written", ENotification::Warning); return; }
    documents[size_t(document)].backup = fs::absolute(file(1)).lexically_normal().generic_u8string();
    status = "Copy of " + now.name + " written";
    WriteSession(false);
}
void StudioUI::WriteSession(bool finished) {
    if (!persistent || !FProject::Get().IsOpen()) return;
    auto json = FJson::Object();
    json.Set("Finished", finished);
    json.Set("Active", document);
    auto open = FJson::Array();
    for (int i = 0; i < int(documents.size()); ++i) {
        const auto& d = documents[size_t(i)];
        auto item = FJson::Object();
        item.Set("Name", d.name);
        item.Set("Prefab", d.prefab);
        if (IsChanged(i) && !finished) item.Set("Copy", d.backup);
        open.Add(std::move(item));
    }
    json.Set("Open", std::move(open));
    // A new project has no folder for saved things yet.
    std::error_code error;
    fs::create_directories(fs::u8path(SessionFile()).parent_path(), error);
    if (!json.Save(SessionFile())) LOG_ERR("The list of open levels could not be written");
}
void StudioUI::RestoreSession() {
    // One copy of the project per day, made before the first change.
    if (persistent && projectCopies && FProject::Get().IsOpen()) {
        SYSTEMTIME now;
        GetLocalTime(&now);
        char day[16];
        std::snprintf(day, sizeof day, "%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
        const auto copies = FProjectBackup(FProject::Get().Folder()).List();
        if (copies.empty() || copies[0].Name.compare(0, 10, day)) CopyProject("Every day", false);
    }
    FJson json;
    std::error_code error;
    if (!persistent || !fs::exists(fs::u8path(SessionFile()), error) || !FJson::Parse(NwxReadFile(SessionFile()), json)) { WriteSession(false); return; }
    const bool crashed = !json["Finished"].AsBool(true);
    std::vector<std::pair<std::string, std::string>> copies;
    if (restoreSession) {
        const auto first = level;
        const int active = int(json["Active"].AsNumber());
        std::string wanted;
        bool prefab = false;
        int at = 0;
        for (const auto& [unused, item] : json["Open"].Items()) {
            const auto name = item["Name"].AsString();
            const bool isPrefab = item["Prefab"].AsBool();
            if (at++ == active) { wanted = name; prefab = isPrefab; }
            if (FAssets::Get().Find(name, isPrefab ? EAssetType::Prefab : EAssetType::Scene).empty()) continue;
            if (isPrefab) OpenPrefab(name); else if (name != first) ReadScene(name);
        }
        for (size_t i = 0; i < documents.size(); ++i) if (documents[i].name == wanted && documents[i].prefab == prefab) SelectDocument(int(i));
    }
    if (crashed) for (const auto& [unused, item] : json["Open"].Items()) if (const auto& copy = item["Copy"].AsString(); !copy.empty() && fs::exists(fs::u8path(copy), error)) copies.emplace_back(item["Name"].AsString(), copy);
    WriteSession(false);
    if (copies.empty()) return;
    Slate::FNotificationInfo info;
    info.Text = "The editor did not end properly";
    info.SubText = "There is a newer copy of " + copies[0].first + (copies.size() > 1 ? " and " + std::to_string(copies.size() - 1) + " more" : "");
    info.Kind = ENotification::Warning;
    info.Duration = 0;
    info.ActionText = "Open the copies";
    info.Action = [this, copies] { for (const auto& [name, copy] : copies) OpenCopy(name, copy); };
    Slate::FNotificationManager::Get().Add(std::move(info));
}
void StudioUI::OpenCopy(const std::string& name, const std::string& file) {
    // The copy opens beside the level. Saving it writes the level itself.
    for (size_t i = 0; i < documents.size(); ++i) if (documents[i].name == name && !documents[i].prefab && int(i) != document) { SelectDocument(int(i)); break; }
    if (Document().name != name || Document().prefab) if (!NewDocument(name, false)) return;
    if (!scene.Load(file)) { Notify("The copy of " + name + " cannot be read", ENotification::Error); return; }
    level = name;
    ++scene.changes;
    dirty = true;
    Notify("This is the copy of " + name + ". Save it to keep it", ENotification::Info);
}
void StudioUI::OpenBackups() {
    Begin();
    std::vector<std::pair<fs::file_time_type, FPickerItem>> found;
    std::error_code error;
    for (fs::directory_iterator it(fs::u8path(FProject::Get().Saved("Autosave")), error), end; !error && it != end; it.increment(error)) if (it->path().extension() == AssetExtension) {
        const auto age = std::chrono::duration_cast<std::chrono::minutes>(fs::file_time_type::clock::now() - it->last_write_time(error)).count();
        const auto path = fs::absolute(it->path()).lexically_normal().generic_u8string();
        found.push_back({it->last_write_time(error), {it->path().stem().u8string() + "     " + (age < 60 ? std::to_string(age) + " min" : age < 2880 ? std::to_string(age / 60) + " h" : std::to_string(age / 1440) + " days"), path, Icon::Scene, "Newest first", path}});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<FPickerItem> items;
    for (auto& entry : found) items.push_back(std::move(entry.second));
    if (items.empty()) { status = "There are no copies yet"; return; }
    OpenPicker("Copies", std::move(items), [this](const std::string& file) {
        auto name = fs::u8path(file).stem().u8string();
        name = name.substr(0, name.rfind(' '));
        for (const auto& item : FAssets::Get().List(EAssetType::Scene)) if (FileName(item.Name) == name) name = item.Name;
        OpenCopy(name, file);
    });
}

// ---- Copies of the project -------------------------------------------------
void StudioUI::CopyProject(const std::string& reason, bool tell) {
    if (!FProject::Get().IsOpen()) return;
    FTaskGraph::Run("Copy the project", [folder = FProject::Get().Folder(), reason, tell] {
        const auto problem = FProjectBackup(folder).Make(reason);
        if (!problem.empty()) LOG_ERR("Copy of the project: " + problem);
        if (tell || !problem.empty()) FTaskGraph::RunOnMainThread("Tell", [problem] { Slate::FNotificationManager::Get().Add(problem.empty() ? "The project has a new copy" : problem, problem.empty() ? ENotification::Success : ENotification::Error); });
    }, std::vector<FTask>{}, ETaskPriority::Low);
}
void StudioUI::OpenProjectCopies() {
    Begin();
    if (!FProject::Get().IsOpen()) { status = "Open a project first"; return; }
    std::vector<FPickerItem> items{{"Make a copy now", "+", Icon::Add, "", "Assets, scripts and settings. Only what has changed needs room"}};
    for (const auto& copy : FProjectBackup(FProject::Get().Folder()).List()) items.push_back({copy.Name + "     " + copy.Reason, copy.Name, Icon::Refresh, "Copies", std::to_string(copy.Files) + " files, " + std::to_string(copy.Bytes >> 20) + " MB"});
    OpenPicker("Copies of the project", std::move(items), [this](const std::string& name) {
        if (name == "+") { SaveEverything(); CopyProject("Made by hand", true); return; }
        // What would happen comes first. Nothing changes before the second click.
        const auto changes = FProjectBackup(FProject::Get().Folder()).Compare(name);
        if (changes.empty()) { status = "The project is the same as in this copy"; dirty = true; return; }
        std::vector<FPickerItem> answer{{"Return to this copy", "yes", Icon::Refresh, std::to_string(changes.size()) + " files change", "The present files go to Intermediate/Trash. The editor starts again"}, {"Leave everything as it is", "no", Icon::Close, std::to_string(changes.size()) + " files change", {}}};
        for (size_t i = 0; i < changes.size() && i < 200; ++i) answer.push_back({changes[i].substr(1), "no", changes[i][0] == '+' ? Icon::Delete : changes[i][0] == '-' ? Icon::Add : Icon::Edit, changes[i][0] == '+' ? "Goes away" : changes[i][0] == '-' ? "Comes back" : "Becomes older", {}});
        OpenPicker(name, std::move(answer), [this, name](const std::string& chosen) { if (chosen == "yes") RestoreProject(name); });
    });
}
void StudioUI::RestoreProject(const std::string& name) {
    if (game.IsRunning() || scene.HasPlayState()) StopPlay();
    const auto folder = FProject::Get().Folder(), file = FProject::Get().File();
    // The present state gets a copy as well, so this step can be taken back.
    SaveEverything();
    FProjectBackup backup(folder);
    if (const auto problem = backup.Make("Before returning to " + name); !problem.empty()) { Notify("Nothing was changed: " + problem, ENotification::Error); return; }
    if (const auto problem = backup.Restore(name); !problem.empty()) { Notify(problem, ENotification::Error); return; }
    closing = true;
    if (RestartProgram()) RequestExit(); else Notify("The project is older now. Close and open the editor to see it", ENotification::Warning);
}

// ---- Check of the assets ---------------------------------------------------
void StudioUI::CheckAssets() {
    Begin();
    auto& assets = FAssets::Get();
    std::vector<FPickerItem> items;
    for (const auto& [name, reason] : assets.Damaged()) items.push_back({name, name, Icon::Error, "Damaged", reason + ". A copy of the project may have a good one"});
    for (const auto& [name, use] : assets.Missing()) items.push_back({use, name, Icon::Warning, "Missing", name + " needs it, but it does not exist"});
    std::vector<std::string> roots{FProject::Get().Settings.StartLevel};
    // Every level counts, because games may open them by name.
    for (const auto& item : assets.List(EAssetType::Scene)) roots.push_back(item.Name);
    for (const auto& name : assets.Unused(roots)) items.push_back({name, name, Icon::File, "Not used by any level", "Scripts can still use it by its name"});
    if (items.empty()) { Notify("All assets can be read, and nothing is missing", ENotification::Success); return; }
    OpenPicker("Check of the assets", std::move(items), [this](const std::string& name) {
        selectedAsset = fs::u8path(FAssets::Get().Find(name));
        if (!selectedAsset.empty()) ShowAssetUses();
    });
}
