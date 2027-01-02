#include "Engine/Hud/WidgetLibrary.hpp"
#include "Engine/Hud/ProjectHud.hpp"
#include "Core/Project.hpp"
#include "Core/Core.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

namespace BPP {
/** Defined in hud.cpp. */
HudDraw InstantiateHudRecords(const std::vector<FHudSaveRecord>& records, UserWidget* owner, std::vector<std::string>* names);

namespace { void (*s_Upgrade)(FHudDocument&) = nullptr; }

const FWidgetBlueprint* FHudDocument::FindClass(const std::string& className) const {
    for (const auto& entry : Classes) if (entry.ClassName == className) return &entry;
    return nullptr;
}
std::vector<FHudSaveRecord> FHudDocument::PageRecords(uint32_t rootId) const {
    std::vector<FHudSaveRecord> page;
    std::unordered_set<uint32_t> inside{rootId};
    for (const auto& record : Records)
        if (record.WidgetId == rootId || inside.count(record.ParentId)) { inside.insert(record.WidgetId); page.push_back(record); }
    return page;
}
std::string MakeClassName(const std::string& text) {
    std::string name;
    bool upper = false;
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
            name += upper ? char(std::toupper(static_cast<unsigned char>(c))) : c;
            upper = false;
        } else upper = !name.empty();
    }
    if (name.empty() || std::isdigit(static_cast<unsigned char>(name[0]))) name = "Widget" + name;
    name[0] = char(std::toupper(static_cast<unsigned char>(name[0])));
    return name.substr(0, 60);
}

FWidgetLibrary& FWidgetLibrary::Get() { static FWidgetLibrary library; return library; }
void FWidgetLibrary::SetUpgrade(void (*upgrade)(FHudDocument&)) { s_Upgrade = upgrade; }

HResult FWidgetLibrary::Load(const std::string& filename) {
    FHudDocument next;
    const auto result = LoadHudDocument(filename, next);
    if (result != HResult::SUCES) return result;
    ++reads;
    std::vector<FHudDocument> list;
    list.push_back(std::move(next));
    Load(std::move(list));
    return result;
}
HResult FWidgetLibrary::Add(const std::string& filename) {
    FHudDocument next;
    const auto result = LoadHudDocument(filename, next);
    if (result != HResult::SUCES) return result;
    ++reads;
    Register(std::move(next));
    return result;
}
void FWidgetLibrary::Load(std::vector<FHudDocument> list) {
    documents.clear();
    templates.clear();
    for (auto& next : list) Register(std::move(next));
}
const FHudDocument& FWidgetLibrary::Document() const {
    static const FHudDocument empty;
    return documents.empty() ? empty : documents.front();
}
void FWidgetLibrary::Register(FHudDocument next) {
    if (s_Upgrade) s_Upgrade(next);
    auto& registry = BppClassRegistry::Get();
    documents.push_back(std::move(next));
    const auto& document = documents.back();
    for (const auto& entry : document.Classes) {
        if (templates.count(entry.ClassName)) continue;
        templates[entry.ClassName] = document.PageRecords(entry.RootId);
        auto* known = registry.FindClass(entry.ClassName);
        const auto own = generated.find(entry.ClassName);
        if (known && (own == generated.end() || known != own->second.get())) {
            if (!known->FromUserWidget) LOG_ERR("HUD: " + entry.ClassName + " is a C++ class that does not derive from UserWidget");
            continue;
        }
        // No C++ code: the class exists from now on and derives from its parent.
        auto& type = own == generated.end() ? generated[entry.ClassName] : own->second;
        if (!type) type = std::make_unique<BppClass>(entry.ClassName);
        type->SuperName = entry.ParentClass.empty() || entry.ParentClass == entry.ClassName ? "UserWidget" : entry.ParentClass;
        registry.RegisterClass(type.get());
    }
    // Classes stay alive for widgets that still use them, but a removed tab can no longer be created.
}
void FWidgetLibrary::Clear() {
    for (auto& entry : generated) BppClassRegistry::Get().UnregisterClass(entry.second.get());
    generated.clear();
    templates.clear();
    documents.clear();
}
const BppClass* FWidgetLibrary::FindClass(const std::string& className) const {
    return templates.count(className) ? BppClassRegistry::Get().FindClass(className) : nullptr;
}
std::vector<std::string> FWidgetLibrary::ClassNames() const {
    std::vector<std::string> names;
    for (const auto& document : documents) for (const auto& entry : document.Classes)
        if (std::find(names.begin(), names.end(), entry.ClassName) == names.end()) names.push_back(entry.ClassName);
    return names;
}

std::unique_ptr<UserWidget> FWidgetLibrary::Create(const BppClass* type) const {
    if (!type) return nullptr;
    const auto layout = templates.find(type->Name);
    if (layout == templates.end()) { LOG_ERR("HUD: there is no layout for class " + type->Name); return nullptr; }

    // The object has the C++ type of the closest compiled class.
    const BppClass* native = type;
    for (int depth = 0; native && !native->NativeType && depth < 64; ++depth) native = BppClassRegistry::Get().FindClass(native->SuperName);
    if (native && !native->CreateUserWidget) { LOG_ERR("HUD: class " + type->Name + " is abstract"); return nullptr; }
    std::unique_ptr<UserWidget> widget(native ? native->CreateUserWidget() : new UserWidget());
    widget->Class = type;
    widget->SetOwnsChildren(false);

    const auto& records = layout->second;
    std::vector<FHudSaveRecord> children;
    for (const auto& record : records) {
        if (record.ParentId && &record != &records.front()) {
            children.push_back(record);
            if (record.ParentId == records.front().WidgetId) children.back().ParentId = 0;
            continue;
        }
        // The root record describes the object itself.
        widget->Padding = record.Padding;
        widget->ColorAndOpacity = record.Color;
        widget->ForegroundColor = record.ForegroundColor;
        widget->VisibilityState = record.VisibilityState == Visibility::Hidden ? Visibility::SelfHitTestInvisible : record.VisibilityState;
        widget->RenderOpacity = record.RenderOpacity;
        widget->bIsEnabled = record.bIsEnabled;
    }
    widget->Content = InstantiateHudRecords(children, widget.get(), &widget->WidgetNames);
    widget->RebuildTree();
    if (native) {
        void* object = native->FromUserWidget(widget.get());
        for (const auto& binding : native->WidgetBindings) {
            auto* value = widget->GetWidgetFromName(binding.Name);
            if (binding.Assign(object, value) || binding.Optional) continue;
            widget->MissingWidgets.push_back(binding.Name);
            LOG_ERR("HUD: class " + type->Name + " needs a " + binding.TypeName + " named \"" + binding.Name + "\"" + (value ? ", but this widget has another type" : ". Add it in HudEditor, or save the page there again when it is new in the code"));
        }
    }
    // Code of the class may rely on its members, so an incomplete page never starts.
    if (widget->MissingWidgets.empty()) widget->NativeOnInitialized();
    return widget;
}

std::unique_ptr<UserWidget> CreateWidget(const std::string& className) {
    const auto* type = FWidgetLibrary::Get().FindClass(className);
    if (!type) LOG_ERR("HUD: unknown widget class " + className);
    return FWidgetLibrary::Get().Create(type);
}
HResult InitHud(const std::string& filename) { return FWidgetLibrary::Get().Load(filename); }
HResult InitHudFolder(const std::string& mainFile) {
    auto& library = FWidgetLibrary::Get();
    auto result = HResult::SUCES;
    if (mainFile.empty()) library.Load(std::vector<FHudDocument>{});
    else if (result = library.Load(mainFile); result != HResult::SUCES) return result;
    namespace fs = std::filesystem;
    std::error_code error;
    std::vector<std::string> others;
    if (!mainFile.empty()) for (fs::directory_iterator it(fs::path(mainFile).parent_path(), error), end; !error && it != end; it.increment(error))
        if (it->path().extension() == ".hud" && !fs::equivalent(it->path(), mainFile, error)) others.push_back(it->path().generic_string());
    std::sort(others.begin(), others.end());
    // Pages of the game are kept in its project.
    if (const auto& project = FProject::Get(); project.IsOpen()) {
        const auto package = ProjectHudPackage();
        const bool packed = fs::is_regular_file(fs::u8path(package), error) &&
            (project.IsPackaged() || !fs::exists(fs::u8path(ProjectHudFile()), error));
        if (packed) others.push_back(package);
        for (fs::recursive_directory_iterator it(fs::u8path(project.Content()), error), end; !error && it != end; it.increment(error))
            if (it->path().extension() == ".hud" && !(packed && IsProjectHud(it->path().generic_u8string()))) others.push_back(it->path().generic_u8string());
    }
    for (const auto& file : others) if (library.Add(file) != HResult::SUCES) LOG_ERR("HUD: cannot read " + file + ". Its classes are missing");
    return result;
}
HResult DestroyHud() { FWidgetLibrary::Get().Clear(); return HResult::SUCES; }
}
