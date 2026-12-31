#pragma once
/*
 * Widget classes kept in memory.
 *
 *   InitHud("Engine/assets/hud/hud.hud");          reads the file once; everything stays in RAM
 *   auto page = CreateWidget<SettingsWindow>();    builds the class from memory, never opens a file
 *   page->AddToViewport(10);
 *
 * Every tab of HudEditor is a class deriving from UserWidget. A class with C++ code is created as that C++
 * type. A tab without code gets a class of its own while the file is loaded (Unreal: blueprint generated class).
 */
#include "Engine/Hud/hud.hpp"
#include "Core/Reflection.hpp"
#include <map>

namespace BPP {
/** @brief One tab of HudEditor: the widgets below one root and the class they belong to. */
struct FWidgetBlueprint {
    uint32_t RootId = 0;                    ///< ID of the UserWidget record that contains the page.
    std::string Name;                       ///< Text of the tab. Stored in the .names file.
    std::string ClassName;                  ///< Valid C++ name, unique in the document.
    std::string ParentClass = "UserWidget";
};
/** @brief Complete content of a .hud file. */
struct BPP_ENGINE FHudDocument {
    std::vector<FWidgetBlueprint> Classes;
    std::vector<FHudSaveRecord> Records;

    const FWidgetBlueprint* FindClass(const std::string& className) const;
    /** @brief The root and everything below it. Parents always come before their children. */
    std::vector<FHudSaveRecord> PageRecords(uint32_t rootId) const;
};
/** @brief Files older than v1707 have records but no classes. Only names used by C++ code are loaded. */
BPP_ENGINE HResult LoadHudDocument(const std::string& filename, FHudDocument& document);
/** @brief Write two files: X.hud with everything the engine needs and X.names with all names for HudEditor. */
BPP_ENGINE bool SaveHudDocument(const std::string& filename, const FHudDocument& document);
/** @brief Add the names that only HudEditor needs. False when there is no .names file. */
BPP_ENGINE bool LoadHudNames(const std::string& filename, FHudDocument& document);
/** @brief "Engine/assets/hud/hud.hud" becomes "Engine/assets/hud/hud.names". */
BPP_ENGINE std::string HudNamesPath(const std::string& filename);
/** @brief Turn any text into a C++ class name: "My window" becomes "MyWindow". */
BPP_ENGINE std::string MakeClassName(const std::string& text);

class BPP_ENGINE FWidgetLibrary {
public:
    static FWidgetLibrary& Get();

    /** @brief Read a file into memory. A damaged file leaves the present classes unchanged. */
    HResult Load(const std::string& filename);
    /** @brief Read one more file. Classes that already exist stay as they are. */
    HResult Add(const std::string& filename);
    /** @brief Use documents that are already in memory. */
    void Load(std::vector<FHudDocument> documents);
    void Clear();
    /** Called for each loaded document before its classes are created, for example to convert old files. */
    static void SetUpgrade(void (*upgrade)(FHudDocument&));

    bool IsLoaded() const { return !templates.empty(); }
    /** @brief How often a file was read. Creating widgets never changes this number. */
    size_t FileReads() const { return reads; }
    const FHudDocument& Document() const;
    /** @brief All files in memory. The first one is the main file. */
    const std::vector<FHudDocument>& Documents() const { return documents; }
    /** @brief Class with a layout in memory, compiled or created from the file. */
    const BppClass* FindClass(const std::string& className) const;
    std::vector<std::string> ClassNames() const;
    /** @brief New object of exactly this class with its widgets. Null when the class is unknown or abstract. */
    std::unique_ptr<UserWidget> Create(const BppClass* type) const;
private:
    FWidgetLibrary() = default;
    void Register(FHudDocument document);
    std::vector<FHudDocument> documents;
    std::map<std::string, std::vector<FHudSaveRecord>> templates;
    std::map<std::string, std::unique_ptr<BppClass>> generated;   ///< Classes that exist only in the file.
    size_t reads = 0;
};

/**
 * @brief Read a .hud file and all other .hud files in its folder into memory.
 * Every file may contain any number of classes. When two files have the same class, the main file wins.
 * Pages in Content of the open project follow. A finished game has no main file: an empty name reads only those.
 */
BPP_ENGINE HResult InitHudFolder(const std::string& mainFile);
/** Pages of the editor. */
constexpr const char* MainHudFile = "Engine/assets/hud/hud.hud";
/** @brief Create a widget by class name. The class comes from memory. */
BPP_ENGINE std::unique_ptr<UserWidget> CreateWidget(const std::string& className);
/** @brief Reflected class of a C++ type (Unreal T::StaticClass()). */
template<class T> const BppClass* StaticClass() {
    static const BppClass* type = BppClassRegistry::Get().FindClass(typeid(T));
    return type;
}
template<class T> std::unique_ptr<T> CreateWidget(const BppClass* type = StaticClass<T>()) {
    auto widget = FWidgetLibrary::Get().Create(type);
    if (!dynamic_cast<T*>(widget.get())) return nullptr;
    return std::unique_ptr<T>(static_cast<T*>(widget.release()));
}
template<class T> std::unique_ptr<T> CreateWidget(const std::string& className) { return CreateWidget<T>(FWidgetLibrary::Get().FindClass(className)); }
}
