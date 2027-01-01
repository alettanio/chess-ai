// Projects of games: names, files, the list of recent ones, and that assets, scenes and saved games go to the right folder.
#include "Check.hpp"
#include "App/ScriptFiles.hpp"
#include "Engine/Hud/ProjectHud.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Core/Files.hpp"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Gameplay/World.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem;

namespace {
void Write(const fs::path& file, const std::string& text) { if (file.has_parent_path()) fs::create_directories(file.parent_path()); std::ofstream(file, std::ios::binary) << text; }
std::string Read(const fs::path& file) { std::ifstream in(file, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }

void Names() {
    for (const char* good : {"MyGame", "a", "Game_2", "Konsole"}) CHECK(FProject::CheckName(good).empty());
    for (const char* bad : {"", "2Game", "My Game", "za\u017c", "a/b", "..", "con", "COM1", "_x", "a.b", "abcdefghijabcdefghijabcdefghijabcdefghijx"}) CHECK(!FProject::CheckName(bad).empty());
}
void Making(const std::string& parent) {
    std::string file, error;
    FNewProject project{"First", parent, "Character", false, false};
    CHECK(FProject::Create(project, file, error) && error.empty());
    CHECK(file == parent + "/First/First.bppproject");
    for (const char* folder : {"Content", "Source", "Config", "Saved", "Binaries", "Intermediate"}) CHECK(fs::is_directory(fs::u8path(parent) / "First" / folder));
    CHECK(Read(fs::u8path(parent) / "First/.gitignore").find("Intermediate/") != std::string::npos);
    // Nothing that exists is ever replaced.
    const auto before = Read(fs::u8path(file));
    CHECK(!FProject::Create(project, file, error) && !error.empty() && Read(fs::u8path(file)) == before);
    project.Name = "Bad name";
    CHECK(!FProject::Create(project, file, error) && !fs::exists(fs::u8path(parent) / "Bad name"));

    // Files of older versions are copied to the folders where they belong.
    Write("Engine/Content/Hero.cpp", "code");
    Write("Engine/Content/Sub/Enemy.hpp", "code");
    Write("Engine/Content/Studio.scene", "scene");
    Write("Engine/Content/Textures/Wall.bc7", "picture");
    Write("Engine/Content/.gitkeep", "");
    CHECK(FProject::EngineFiles() == 4);
    project = {"Second", parent, "Character", true, true};
    CHECK(FProject::Create(project, file, error));
    const auto root = fs::u8path(parent) / "Second";
    CHECK(Read(root / "Source/Hero.cpp") == "code" && Read(root / "Source/Sub/Enemy.hpp") == "code" && Read(root / "Content/Textures/Wall.bc7") == "picture" && !fs::exists(root / "Content/Hero.cpp") && !fs::exists(root / "Content/.gitkeep"));
    CHECK(fs::exists("Engine/Content/Hero.cpp"));
    FProject second;
    CHECK(second.Open(file, error) && second.Settings.StartLevel == "Studio" && second.Settings.Template.empty() && second.Settings.bCopyLibraries);
    fs::remove_all("Engine/Content");
}
void Copying() {
    Write("a.txt", "new");
    Write("b.txt", "older text");
    CHECK(BPP::CopyFileOver("a.txt", "b.txt") && Read("b.txt") == "new" && !BPP::CopyFileOver("none.txt", "b.txt") && Read("b.txt") == "new");
}
void Opening(const std::string& parent) {
    FProject project;
    std::string error;
    CHECK(!project.IsOpen() && project.Content("A") == "Engine/Content/A" && project.Binaries("Game.dll") == "Binaries/Game.dll" && project.Saved() == "Engine/Saved/" && !project.Save());
    CHECK(project.Open(parent + "/First", error) && project.IsOpen() && !project.IsPackaged());
    CHECK(project.Folder() == parent + "/First/" && project.File() == parent + "/First/First.bppproject" && project.Name() == "First" && project.Title() == "First");
    CHECK(project.Content("A.bppasset") == parent + "/First/Content/A.bppasset" && project.Source() == parent + "/First/Source/" && project.Intermediate() == parent + "/First/Intermediate/");
    CHECK(project.Settings.Template == "Character" && !project.Settings.bCopyLibraries);
    project.Settings.Title = "Za\u017c\u00f3\u0142\u0107 \"1\"";
    project.Settings.Width = 800;
    project.Settings.bFullscreen = true;
    project.Settings.Template.clear();
    FJson descriptor;
    CHECK(FJson::Load(project.File(), descriptor));
    for (const char* key : {"Includes", "LibraryPaths", "Libraries", "Depends"}) {
        CHECK(descriptor[key].IsArray());
        descriptor.Edit(key).Add("custom");
    }
    CHECK(descriptor.Save(project.File()));
    CHECK(project.Save());
    CHECK(FJson::Load(project.File(), descriptor));
    for (const char* key : {"Includes", "LibraryPaths", "Libraries", "Depends"})
        CHECK(descriptor[key][size_t(0)].AsString() == "custom");
    FProject again;
    CHECK(again.Open(project.File(), error) && again.Title() == project.Settings.Title && again.Settings.Width == 800 && again.Settings.bFullscreen && again.Settings.Template.empty());
    // A project that cannot be opened leaves the present one alone.
    for (const auto& bad : {parent, parent + "/None/None.bppproject", parent + "/First/.gitignore"}) { error.clear(); CHECK(!again.Open(bad, error) && !error.empty() && again.Name() == "First"); }
    for (const char* text : {"", "{ \"Name\":", "[1]", "{ \"Version\": 2, \"Name\": \"X\" }"}) { Write(fs::u8path(parent) / "Bad/Bad.bppproject", text); error.clear(); CHECK(!again.Open(parent + "/Bad", error) && !error.empty() && again.Name() == "First"); }
    Write(fs::u8path(parent) / "Bad/Bad.bppproject", "{ \"Width\": -5, \"Height\": 1e9 }");
    CHECK(again.Open(parent + "/Bad", error) && again.Name() == "Bad" && again.Settings.Width == 320 && again.Settings.Height == 16384 && again.Settings.StartLevel == "Main");
    again.Close();
    CHECK(!again.IsOpen() && again.Content() == "Engine/Content/");
}
void List(const std::string& parent) {
    CHECK(FProject::Recent().empty());
    FProject::Remember(parent + "/First/First.bppproject");
    FProject::Remember(parent + "/Second/Second.bppproject");
    FProject::Remember(parent + "/Gone/Gone.bppproject");
    FProject::Remember(parent + "/first/FIRST.bppproject");
    const auto list = FProject::Recent();
    CHECK(list.size() == 3 && list[1].Name == "Gone" && !list[1].bExists && list[0].bExists && list[2].Name == "Second" && list[2].bExists);
    FProject::Forget(parent + "/Gone/Gone.bppproject");
    CHECK(FProject::Recent().size() == 2);
    for (int i = 0; i < 30; ++i) FProject::Remember(parent + "/P" + std::to_string(i) + "/P.bppproject");
    CHECK(FProject::Recent().size() == 12);
}
/** The shared project is used from here on. */
void Files(const std::string& parent) {
    using namespace BPP::SceneEditor;
    auto& project = FProject::Get();
    auto& assets = FAssets::Get();
    std::string error;
    Scene scene;
    scene.Initialize(UINT32_MAX);
    // One level in the engine, which all games can use.
    CHECK(scene.Save("Shared") && scene.Save("Same") && fs::exists("Engine/Content/Shared.bppasset"));
    CHECK(project.Open(parent + "/First", error));
    assets.Refresh();
    CHECK(assets.Find("Shared") == "Engine/Content/Shared.bppasset" && assets.NameOf(assets.Find("Shared")) == "Shared");
    scene.Create(Primitive::Sphere, "Ball");
    CHECK(scene.AddBody(2, EBodyKind::Dynamic));
    scene.objects[2].data.position.y = 5;
    CHECK(scene.Save("Levels/One") && scene.Save("Same"));
    CHECK(fs::exists(fs::u8path(project.Content("Levels/One.bppasset"))) && !fs::exists("Engine/Content/Levels"));
    CHECK(assets.Find("Levels/One") == project.Content("Levels/One.bppasset") && assets.NameOf(project.Content("Levels/One.bppasset")) == "Levels/One");
    CHECK(assets.Find("One", EAssetType::Scene) == project.Content("Levels/One.bppasset"));
    // The project wins, and the list has every name once.
    CHECK(assets.Find("Same") == project.Content("Same.bppasset"));
    size_t same = 0, all = 0;
    for (const auto& item : assets.List(EAssetType::Scene)) { ++all; same += item.Name == "Same"; }
    CHECK(same == 1 && all == 3 && assets.Free("Same") == "Same_1" && assets.Free("Shared") == "Shared");
    Scene other;
    CHECK(other.Load("Same") && other.HasBody(2));
    other.BeginPlay();
    for (int i = 0; i < 30; ++i) other.Step(1.f / 120);
    CHECK(other.objects[2].data.position.y < 4.9f);
    other.StopPlay();
    CHECK(other.objects[2].data.position.y == 5);
    CHECK(other.Load("Same") && other.objects.size() == 3 && other.Load("Shared") && other.objects.size() == 2);
    // Play in own window writes outside of Content and opens the file by its path.
    CHECK(scene.Save("../Intermediate/PlayGame") && other.Load(project.Intermediate("PlayGame.bppasset")) && other.objects.size() == 3);

    auto data = FJson::Object();
    data.Set("Coins", 7);
    FJson back;
    CHECK(UGameplayStatics::SaveGameToSlot(data, "Slot") && fs::exists(fs::u8path(project.Saved("Slot.json"))) && UGameplayStatics::LoadGameFromSlot(back, "Slot") && back["Coins"].AsNumber() == 7);
    CHECK(UGameplayStatics::DeleteGameInSlot("Slot") && !UGameplayStatics::DoesSaveGameExist("Slot"));

    // Classes are written to Source, never beside the project or into the engine.
    const auto source = fs::u8path(project.Source());
    ScriptFiles::CreateClass(source, "Enemy", ScriptFiles::EKind::Object);
    CHECK(fs::exists(source / "Enemy.hpp") && fs::exists(source / "Enemy.cpp"));
    ScriptFiles::Change(source, "Enemy", "Boss");
    CHECK(fs::exists(source / "Boss.cpp") && !fs::exists(source / "Enemy.cpp") && Read(source / "Boss.hpp").find("class Boss") != std::string::npos && !fs::is_empty(fs::u8path(project.Trash())));
    fs::create_directories("Engine/Content");
    CHECK(ScriptFiles::Writable(fs::u8path(project.Content())) && !ScriptFiles::Writable(fs::u8path(project.Folder())) && !ScriptFiles::Writable("Engine/Content"));

    ScriptFiles::CreateHud("InventoryHud");
    ScriptFiles::CreateHud("VehicleHud");
    CHECK(Read(source / "UI/InventoryHud.hpp").find("class InventoryHud : public BPP::UserWidget")!=std::string::npos);
    CHECK(fs::exists(source / "UI/VehicleHud.cpp"));
    bool duplicate=false;
    try { ScriptFiles::CreateHud("VehicleHud"); } catch(const std::runtime_error&) { duplicate=true; }
    CHECK(duplicate);
    for(const auto& path:{BPP::ProjectHudFile(),BPP::ProjectHudPackage()}) {
        BPP::FHudDocument doc;
        CHECK(BPP::LoadHudDocument(path,doc)==BPP::HResult::SUCES);
        CHECK(doc.Classes.size()==2 && doc.Records.size()==4 && doc.FindClass("InventoryHud") && doc.FindClass("VehicleHud"));
        for(const auto& page:doc.Classes) CHECK(doc.PageRecords(page.RootId).size()==2);
    }
    // Old files of the project are converted, those of the engine stay.
    scene.Save("Old");
    Write("Engine/Content/Engine.scene", "text");
    std::string message;
    CHECK(UAssetTools::ConvertOldFiles(message) == 0 && fs::exists("Engine/Content/Engine.scene"));
    project.Close();
    assets.Refresh();
    CHECK(assets.Find("Levels/One").empty());

    // A finished game stands beside its project file.
    fs::current_path(fs::u8path(parent) / "First");
    CHECK(project.Open(".", error) && project.IsPackaged() && project.Name() == "First" && project.Cache("a") == "Saved/Cache/a");
    assets.Refresh();
    CHECK(other.Load("Levels/One"));
    fs::remove(fs::u8path(BPP::ProjectHudFile()));
    CHECK(BPP::InitHudFolder("")==BPP::HResult::SUCES);
    CHECK(BPP::FWidgetLibrary::Get().FindClass("VehicleHud")!=nullptr);
    project.Close();
}
}

int main() {
    // Spaces and letters outside of ASCII appear in the folders of many people.
    const auto start = fs::current_path() / "project-tests";
    fs::remove_all(start);
    fs::create_directories(start);
    fs::current_path(start);
    const auto parent = (start / fs::u8path("Moje gry \u017c\u00f3\u0142w")).generic_u8string();
    Names();
    Copying();
    Making(parent);
    Opening(parent);
    List(parent);
    Files(parent);
    fs::current_path(start.parent_path());
    std::error_code ignored;
    fs::remove_all(start, ignored);
    return Finish("project-tests");
}
