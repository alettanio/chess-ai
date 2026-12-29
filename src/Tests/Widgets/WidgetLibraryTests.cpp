// CreateWidget builds the exact class from memory. The .hud file is read once.
#include "TestPages.hpp"
#include "Slate/Slate.hpp"
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace BPP;

#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " at line " + std::to_string(__LINE__)); } while (false)

namespace {
FHudSaveRecord Record(uint32_t id, uint32_t parent, uint8_t type, const char* name) {
    FHudSaveRecord r;
    r.WidgetId = id; r.ParentId = parent; r.TypeMarker = type; r.Name = name; r.bIsVariable = r.Name != "Root";    return r;
}
void AddPage(FHudDocument& document, uint32_t root, const char* className, const char* parent, const char* clickClass, const char* clickFunction, std::vector<BppValue> args) {
    document.Classes.push_back({root, className, className, parent});
    document.Records.push_back(Record(root, 0, 16, ""));
    document.Records.push_back(Record(root + 1, root, 1, "Root"));
    auto button = Record(root + 2, root + 1, 5, "Accept");
    button.Offsets = {10, 10, 100, 30};
    button.Events.emplace_back(EHudEventSlot::OnClicked, clickClass, clickFunction, std::move(args));
    document.Records.push_back(button);
    document.Records.push_back(Record(root + 3, root + 1, 6, "Title"));
}
}
int main() try {
    const std::string file = "build/widget-library.hud";
    FHudDocument document;
    AddPage(document, 100, "TestPage", "UserWidget", "TestPage", "Pressed", {BppValue(int32_t(2))});
    AddPage(document, 200, "SpecialPage", "TestPage", "SpecialPage", "OnlySpecial", {});
    AddPage(document, 300, "OnlyInFile", "TestPage", "OnlyInFile", "Pressed", {BppValue(int32_t(5))});
    AddPage(document, 400, "PlainPage", "UserWidget", "", "", {});
    CHECK(SaveHudDocument(file, document));

    auto& library = FWidgetLibrary::Get();
    CHECK(InitHud(file) == HResult::SUCES && library.FileReads() == 1);
    CHECK(library.ClassNames().size() == 4);
    {
        // The engine file has only names used by code. The other file has all of them.
        FHudDocument engine;
        CHECK(LoadHudDocument(file, engine) == HResult::SUCES && engine.Records[1].Name.empty() && !engine.Records[1].bIsVariable && engine.Records[2].bIsVariable);
        CHECK(HudNamesPath("a.b/file") == "a.b/file.names" && std::filesystem::exists(HudNamesPath(file)));
        CHECK(LoadHudNames(file, engine) && engine.Records[1].Name == "Root");
        std::filesystem::remove(HudNamesPath(file));
        CHECK(!LoadHudNames(file, engine));
    }
    // Names and classes survive the file.
    CHECK(library.Document().Classes[2].ParentClass == "TestPage" && library.Document().Records[2].Name == "Accept");
    std::filesystem::remove(file);

    // The file is gone, so everything below comes from memory.
    auto first = CreateWidget<TestPage>(), second = CreateWidget<TestPage>();
    CHECK(first && second && first.get() != second.get() && first->Accept != second->Accept);
    CHECK(typeid(*first) == typeid(TestPage) && first->GetClass() == StaticClass<TestPage>() && first->GetClassName() == "TestPage");
    CHECK(first->initialized && !first->Missing && first->GetWidgetFromName("Title") == first->Title && !first->GetWidgetFromName("Nothing"));
    // A click runs the function of the page that contains the button.
    first->Accept->OnClicked.Broadcast();
    CHECK(first->clicks == 2 && second->clicks == 0);

    // The exact class, also when only a base type is asked for.
    auto special = CreateWidget<TestPage>("SpecialPage");
    CHECK(special && typeid(*special) == typeid(SpecialPage));
    special->Accept->OnClicked.Broadcast();
    CHECK(static_cast<SpecialPage*>(special.get())->special && special->IsA("TestPage") && special->IsA("UserWidget") && !first->IsA("SpecialPage"));

    // A tab without C++ code is a class of its own that derives from its parent.
    auto generated = CreateWidget("OnlyInFile");
    CHECK(generated && generated->GetClassName() == "OnlyInFile" && generated->IsA("TestPage") && dynamic_cast<TestPage*>(generated.get()));
    generated->GetWidget<Button>("Accept")->OnClicked.Broadcast();
    CHECK(dynamic_cast<TestPage&>(*generated).clicks == 5);
    auto plain = CreateWidget("PlainPage");
    CHECK(plain && plain->GetClassName() == "PlainPage" && plain->GetClass()->SuperName == "UserWidget" && plain->GetClass() != generated->GetClass());
    CHECK(!CreateWidget("NoSuchClass") && !CreateWidget<SpecialPage>("PlainPage"));
    CHECK(library.FileReads() == 1);

    // Construct, tick and destruct follow the viewport.
    CHECK(first->constructed == 0);
    first->AddToViewport(1);
    second->AddToViewport(2);
    Viewport::Get().Tick(0.5f);
    CHECK(first->constructed == 1 && second->constructed == 1 && first->time == 0.5f);
    first->RemoveFromParent();
    CHECK(first->destructed == 1);
    Viewport::Get().Tick(0.25f);
    CHECK(first->time == 0.5f && second->time == 0.75f);
    first->AddToViewport(3);
    CHECK(first->constructed == 2);

    // A damaged file keeps the classes that are in memory.
    { FILE* broken = std::fopen(file.c_str(), "wb"); std::fputs("HUD", broken); std::fclose(broken); }
    CHECK(InitHud(file) != HResult::SUCES && CreateWidget<TestPage>());
    std::filesystem::remove(file);

    first.reset(); second.reset(); special.reset(); generated.reset(); plain.reset();
    DestroyHud();
    CHECK(!CreateWidget<TestPage>());
    // Every .hud file of a folder is loaded. The main file wins when a class exists twice.
    {
        namespace fs = std::filesystem;
        fs::remove_all("build/widget-folder");
        fs::create_directories("build/widget-folder");
        FHudDocument main, other;
        AddPage(main, 100, "TestPage", "UserWidget", "", "", {});
        AddPage(other, 100, "TestPage", "UserWidget", "", "", {});
        other.Records[2].Name = "Wrong";
        AddPage(other, 200, "Inventory", "UserWidget", "", "", {});
        CHECK(SaveHudDocument("build/widget-folder/main.hud", main) && SaveHudDocument("build/widget-folder/a.hud", other));
        { FILE* broken = std::fopen("build/widget-folder/b.hud", "wb"); std::fputs("HUD", broken); std::fclose(broken); }
        CHECK(InitHudFolder("build/widget-folder/main.hud") == HResult::SUCES && library.Documents().size() == 2 && library.ClassNames().size() == 2);
        CHECK(CreateWidget<TestPage>()->Accept && CreateWidget("Inventory")->GetClassName() == "Inventory");
        const auto saved = library.Documents();
        DestroyHud();
        CHECK(!CreateWidget("Inventory"));
        library.Load(saved);
        CHECK(CreateWidget("Inventory") && CreateWidget<TestPage>());
        DestroyHud();
        fs::remove_all("build/widget-folder");
    }
    CHECK(MakeClassName("my window 2") == "MyWindow2" && MakeClassName("3 d") == "Widget3D");

    // Shortcuts written as text.
    CHECK(FKeyChord::Parse("Ctrl+Shift+Num5").ToString() == "Ctrl+Shift+Num5" && FKeyChord::Parse("NumDecimal").Key == VK_DECIMAL && !FKeyChord::Parse("Ctrl+Nothing").IsValid());
    InputKeySelector selector;
    int changes = 0;
    selector.OnKeySelected.Add([&] { ++changes; });
    FPointerEvent click;
    selector.OnMouseButtonDown(click);
    FKeyEvent key;
    key.Key = VK_CONTROL; key.Ctrl = true;
    selector.OnKeyDown(key);
    CHECK(selector.bIsSelectingKey && !changes);
    key.Key = 'K';
    selector.OnKeyDown(key);
    CHECK(!selector.bIsSelectingKey && selector.SelectedKey == "Ctrl+K" && changes == 1);
    std::cout << "Widget library tests passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAILED: " << e.what() << '\n';
    return 1;
}
