/*
 * build_docs: reads public headers and writes every class, function and member with its comment into the part of
 * docs/PROGRAMOWANIE.md between the two marks. The text above the marks is written by hand and stays.
 *
 *   Binaries/build_docs.exe           update the file
 *   Binaries/build_docs.exe --check   only report whether the file is current (exit code 1 when it is not)
 */
#include "Common/Files.hpp"
#include <cstdio>
#include <iostream>
#include <regex>
#include <set>
#include <sstream>
#include <utility>

namespace {
struct Entry { std::string text, comment; bool function; };
struct Type { std::string name, kind, comment, base; std::vector<Entry> entries; };
struct Header { std::string file; std::vector<Type> types; };
struct Chapter { const char* title; std::vector<const char*> headers; };

const std::vector<Chapter> Chapters = {
    {"Gra i skrypty", {"src/Gameplay/Actor.hpp", "src/Gameplay/World.hpp", "src/Engine/Renderer/PostSettings.hpp", "src/Engine/Renderer/SceneLights.hpp", "src/Gameplay/Components.hpp", "src/Gameplay/Framework.hpp", "src/Gameplay/Movement.hpp", "src/Gameplay/AI.hpp", "src/Gameplay/WorldPartition.hpp", "src/Gameplay/Animation.hpp", "src/Gameplay/References.hpp", "src/Gameplay/Character.hpp", "src/Gameplay/Particles.hpp", "src/Gameplay/Optimization.hpp", "src/Gameplay/Math.hpp", "src/Gameplay/Guard.hpp", "src/Core/Script.hpp", "src/Core/Project.hpp"}},
    {"Assety, import i eksport", {"src/Engine/Assets/Assets.hpp", "src/Engine/Assets/AssetData.hpp", "src/AssetTools/AssetTools.hpp", "src/AssetTools/ModelData.hpp", "src/Core/Assets/Package.hpp"}},
    {"Klawiatura i mysz", {"src/Core/Events/Events.hpp"}},
    {"Scena, siatki i modyfikatory", {"src/SceneEditor/SceneEditor.hpp", "src/SceneEditor/MeshEdit.hpp", "src/SceneEditor/MeshEditor.hpp", "src/SceneEditor/Modifiers.hpp", "src/SceneEditor/Drag.hpp"}},
    {"AI i nawigacja", {"src/AI/NavMesh.hpp", "src/AI/Crowd.hpp", "src/AI/Steering.hpp", "src/AI/BehaviorTree.hpp", "src/SceneEditor/Navigation.hpp"}},
    {"Teren i świat", {"src/SceneEditor/Landscape.hpp", "src/SceneEditor/Paths.hpp", "src/SceneEditor/Procedural.hpp", "src/SceneEditor/Partition.hpp"}},
    {"Fizyka", {"src/Physichs/Physichs.hpp", "src/Physichs/Shapes.hpp", "src/Physichs/Vehicle.hpp", "src/Physichs/SoftBody.hpp", "src/SceneEditor/Bodies.hpp"}},
    {"Animacje", {"src/Animation/Skeleton.hpp", "src/Animation/Clip.hpp", "src/Animation/AnimationGraph.hpp", "src/Animation/AnimationAssets.hpp", "src/Engine/Renderer/Skinning.hpp"}},
    {"Materiały z nodów", {"src/Engine/Materials/MaterialGraph.hpp", "src/Engine/Materials/MaterialLibrary.hpp"}},
    {"Interfejs: klasy z HudEditora", {"src/Engine/Hud/WidgetLibrary.hpp", "src/Engine/Hud/hud.hpp"}},
    {"Interfejs: widgety", {"src/PWidget/Pannels.hpp", "src/PWidget/Widgets.hpp", "src/PWidget/KeyChord.hpp", "src/PWidget/WidgetClass.hpp", "src/PWidget/TextEdit.hpp"}},
    {"Interfejs: Slate", {"src/Slate/Application.hpp", "src/Slate/Declarative.hpp", "src/Slate/Animation.hpp", "src/Slate/Style.hpp", "src/Slate/Commands.hpp", "src/Slate/Notifications.hpp", "src/Slate/Icons.hpp", "src/Slate/Painter.hpp", "src/Slate/DevTools.hpp"}},
    {"Refleksja", {"src/Core/Object.hpp", "src/Core/Types.hpp", "src/Core/Uuid.hpp", "src/Core/GameplayTags.hpp", "src/Core/MessageBus.hpp", "src/Core/Reflection.hpp", "src/Core/Value.hpp"}},
    {"Systemy Core", {"src/Core/Systems/Timers.hpp", "src/Core/Systems/TaskGraph.hpp", "src/Core/Systems/Console.hpp", "src/Core/Systems/Profiler.hpp", "src/Core/Systems/Memory.hpp", "src/Core/Systems/Parallel.hpp", "src/Core/Systems/SpatialGrid.hpp", "src/Core/Systems/FileWatcher.hpp", "src/Core/Systems/Serialization.hpp", "src/Core/Systems/VirtualFiles.hpp", "src/Core/Systems/Config.hpp", "src/Core/ProjectBackup.hpp", "src/Runtime/CrashReport.hpp", "src/Engine/Renderer/VulkanErrors.hpp", "src/Core/Json.hpp", "src/Core/Containers/array.hpp", "src/Core/Core.h"}},
    {"Renderer i tekstury", {"src/Engine/Engine.hpp", "src/Engine/Objects/Objects.hpp", "src/Engine/Renderer/MeshOptimizer.hpp", "src/Engine/Renderer/MeshSimplifier.hpp", "src/Engine/Renderer/LodSettings.hpp", "src/Engine/Renderer/ViewModes.hpp", "src/Engine/Renderer/TextureStreaming.hpp", "src/Engine/Renderer/OcclusionCuller.hpp", "src/Engine/Renderer/SceneTargets.hpp", "src/Engine/Renderer/ShadowMaps.hpp", "src/Engine/Renderer/Particles.hpp", "src/Engine/Renderer/Overlay.hpp", "src/Engine/Renderer/GpuProfiler.hpp", "src/Engine/Renderer/CacheFiles.hpp", "src/TextureEngine/TextureLoader.hpp", "src/TextureEngine/TextureChain.hpp"}}};

std::string Squeeze(const std::string& text) {
    std::string out;
    for (const char c : text) { if (std::isspace(static_cast<unsigned char>(c))) { if (!out.empty() && out.back() != ' ') out += ' '; } else out += c; }
    return tool::Trim(out);
}
/** @brief Text of a comment without its decoration. */
std::string CleanComment(std::string text) {
    static const std::regex stars(R"((^|\n)[ \t]*\*+ ?)"), brief(R"(@brief\s*)"), param(R"(\s*@param\s+(\w+)\s*)"), returns(R"(\s*@return\s*)");
    text = std::regex_replace(text, stars, "\n");
    // Examples in comments would not survive in one line.
    if (const auto example = text.find("\n\n    "); example != std::string::npos) text.resize(example);
    text = std::regex_replace(text, brief, "");
    text = std::regex_replace(text, param, " *$1*: ");
    text = std::regex_replace(text, returns, " Returns: ");
    return Squeeze(text);
}
std::string CleanCode(std::string text) {
    static const std::regex macros(R"(\b(BPP_[A-Z_]+|SLATE_API|PANNELS_API|INPUTS_API|SHADER_API)\b\s*)"), words(R"(\b(virtual|inline|explicit|constexpr|static inline|override|final)\b\s*)"), markers(R"re(\bBpp(Function|Property|Class|Enum)\s*\((?:[^()"]|"[^"]*")*\)\s*)re"), attributes(R"re(\[\[[^\]]*\]\]\s*)re");
    text = std::regex_replace(text, markers, "");
    text = std::regex_replace(text, attributes, "");
    text = std::regex_replace(text, macros, "");
    text = std::regex_replace(text, words, "");
    return Squeeze(text);
}

/** @brief Reads declarations. Bodies of functions and private parts are skipped. */
class Reader {
public:
    explicit Reader(const std::string& s) : source(s) {}
    std::vector<Type> Run() {
        types.push_back({"", "", "", "", {}});
        Scope({}, true, 0);
        std::vector<Type> result;
        for (auto& type : types) if (!type.entries.empty() || (!type.name.empty() && !type.comment.empty())) result.push_back(std::move(type));
        return result;
    }
private:
    const std::string& source;
    size_t at = 0;
    std::vector<Type> types;
    std::string comment;
    Entry* last = nullptr;

    bool Starts(const char* text) const { return source.compare(at, std::char_traits<char>::length(text), text) == 0; }
    /** @brief Skip a string, a character or a raw string. */
    void Quoted() {
        const char quote = source[at];
        if (quote == '"' && at && source[at - 1] == 'R') { const auto open = source.find('(', at); const auto end = ")" + source.substr(at + 1, open - at - 1) + "\""; at = source.find(end, open) + end.size(); return; }
        for (++at; at < source.size() && source[at] != quote; ++at) if (source[at] == '\\') ++at;
        ++at;
    }
    bool Comment() {
        if (Starts("///<") || Starts("//!<")) {
            const auto end = std::min(source.find('\n', at), source.size());
            const auto text = Squeeze(source.substr(at + 4, end - at - 4));
            if (last) last->comment += (last->comment.empty() ? "" : " ") + text;
            at = end;
            return true;
        }
        if (Starts("//")) { at = std::min(source.find('\n', at), source.size()); return true; }
        if (!Starts("/*")) return false;
        const auto end = std::min(source.find("*/", at + 2), source.size());
        if (source[at + 2] == '*') comment = CleanComment(source.substr(at + 3, end - at - 3));
        at = std::min(end + 2, source.size());
        return true;
    }
    void SkipBlock() {
        int depth = 0;
        while (at < source.size()) {
            if (Starts("//")) { at = std::min(source.find('\n', at), source.size()); continue; }
            if (Starts("/*")) { at = source.find("*/", at) + 2; continue; }
            if (source[at] == '"' || (source[at] == '\'' && !std::isalnum(static_cast<unsigned char>(at ? source[at - 1] : ' ')))) { Quoted(); continue; }
            if (source[at] == '{') ++depth;
            if (source[at++] == '}' && !--depth) return;
        }
    }
    void Add(size_t type, const std::string& raw, bool function) {
        auto text = CleanCode(raw);
        const auto note = std::exchange(comment, {});
        last = nullptr;
        if (text.empty() || text.rfind("friend", 0) == 0 || text.rfind("static_assert", 0) == 0 || text.rfind("typedef", 0) == 0 || text.rfind("extern \"C\"", 0) == 0) return;
        if (text.find("= delete") != std::string::npos || text.find("= default") != std::string::npos || text.find('~') != std::string::npos) return;
        const bool alias = text.rfind("using ", 0) == 0;
        if (alias && (types[type].name.empty() ? note.empty() : true)) return;
        // Forward declarations.
        if (std::regex_match(text, std::regex(R"((template\s*<.*>\s*)?(class|struct|enum|enum class)\s+\w+)"))) return;
        if (function) {
            // An initializer list starts with a single colon after the parameters.
            if (const auto close = text.rfind(')'); close != std::string::npos) {
                int depth = 0;
                for (size_t i = 0; i < text.size(); ++i) {
                    if (text[i] == '(') ++depth;
                    if (text[i] == ')') --depth;
                    if (!depth && text[i] == ':' && text[i + 1] != ':' && (!i || text[i - 1] != ':') && text.find('(') < i) { text = tool::Trim(text.substr(0, i)); break; }
                }
            }
            // Constructors without an explanation say nothing new.
            const auto open = text.find('(');
            if (open != std::string::npos && tool::Trim(text.substr(0, open)) == types[type].name && note.empty()) return;
        }
        types[type].entries.push_back({text, note, function});
        last = &types[type].entries.back();
    }
    void Scope(const std::string& name, bool open, size_t type) {
        std::string statement;
        int round = 0, square = 0;
        while (at < source.size()) {
            const char c = source[at];
            if (Comment()) continue;
            if (c == '#' && tool::Trim(statement).empty()) { while (at < source.size() && source[at] != '\n') { if (source[at] == '\\' && source[at + 1] == '\r') ++at; if (source[at] == '\\') ++at; ++at; } statement.clear(); continue; }
            if (c == '"' || (c == '\'' && !std::isalnum(static_cast<unsigned char>(at ? source[at - 1] : ' ')))) { const auto begin = at; Quoted(); statement += source.substr(begin, at - begin); continue; }
            if (c == '(') ++round;
            if (c == ')') --round;
            if (c == '[') ++square;
            if (c == ']') --square;
            if (!round && !square) {
                if (c == '}') { ++at; return; }
                if (c == ':' && source[at + 1] != ':' && source[at - 1] != ':') {
                    const auto word = tool::Trim(statement);
                    if (word == "public" || word == "protected" || word == "private") { open = word != "private"; statement.clear(); comment.clear(); ++at; continue; }
                }
                if (c == ';') { ++at; if (open) { const auto text = Squeeze(statement); Add(type, text, text.find('(') != std::string::npos && (text.find('=') == std::string::npos || text.find('(') < text.find('='))); } else comment.clear(); statement.clear(); continue; }
                if (c == '{') {
                    const auto text = CleanCode(statement);
                    std::smatch match;
                    if (std::regex_search(text, match, std::regex(R"(^namespace\b\s*([\w:]*))"))) {
                        ++at;
                        const bool hidden = match[1].str().empty() || match[1].str().find("Detail") != std::string::npos || match[1].str().find("detail") != std::string::npos;
                        comment.clear();
                        Scope(match[1], !hidden, type);
                    } else if (std::regex_search(text, match, std::regex(R"(^(?:template\s*<.*?>\s*)?(class|struct|union|enum class|enum struct|enum)\s+(\w+)?\s*(?::(.*))?)")) && text.find('(') == std::string::npos) {
                        const auto kind = match[1].str(), title = match[2].str();
                        const auto note = std::exchange(comment, {});
                        if (kind.rfind("enum", 0) == 0) {
                            const auto begin = at;
                            SkipBlock();
                            auto body = source.substr(begin + 1, at - begin - 2);
                            body = std::regex_replace(body, std::regex(R"(//[^\n]*|/\*[\s\S]*?\*/)"), "");
                            if (open && !title.empty()) { types[type].entries.push_back({"enum " + title + " { " + Squeeze(body) + " }", note, false}); }
                        } else {
                            ++at;
                            types.push_back({(types[type].name.empty() ? "" : types[type].name + "::") + title, kind, note, Squeeze(match[3]), {}});
                            const auto index = types.size() - 1;
                            const bool hidden = !open || title.empty();
                            Scope(title, !hidden && kind != "class", index);
                            if (hidden) types[index].entries.clear(), types[index].comment.clear();
                        }
                        // Up to the semicolon, which may name a variable.
                        while (at < source.size() && source[at] != ';' && source[at] != '\n') ++at;
                        if (at < source.size() && source[at] == ';') ++at;
                    } else if (text.find('(') != std::string::npos && !std::regex_search(text, std::regex(R"(=\s*$)"))) {
                        SkipBlock();
                        if (open) Add(type, statement, true); else comment.clear();
                    } else { const auto begin = at; SkipBlock(); statement += source.substr(begin, at - begin); last = nullptr; continue; }
                    statement.clear();
                    last = open && !types[type].entries.empty() ? &types[type].entries.back() : nullptr;
                    continue;
                }
            }
            statement += c;
            ++at;
        }
        (void)name;
    }
};
std::string Escape(std::string text) { std::string out; for (const char c : text) { if (c == '|') out += '\\'; out += c; } return out; }
std::string Short(std::string text) {
    if (text.size() <= 220) return text;
    return text.substr(0, 217) + "...";
}
std::string Render(size_t& types, size_t& entries) {
    std::ostringstream out;
    for (const auto& chapter : Chapters) {
        out << "\n### " << chapter.title << "\n";
        for (const char* file : chapter.headers) {
            std::string source;
            if (!tool::ReadText(file, source)) { std::cerr << "Skipped " << file << " (missing)\n"; continue; }
            const auto found = Reader(source).Run();
            if (found.empty()) continue;
            out << "\n**`" << std::string(file).substr(4) << "`**\n";
            for (const auto& type : found) {
                if (!type.name.empty()) {
                    ++types;
                    out << "\n#### " << type.name << "\n";
                    if (!type.base.empty()) out << "\n`" << type.kind << " " << type.name << " : " << Short(type.base) << "`\n";
                    if (!type.comment.empty()) out << "\n" << type.comment << "\n";
                }
                if (type.entries.empty()) continue;
                out << "\n| Deklaracja | Opis |\n| --- | --- |\n";
                for (const auto& entry : type.entries) { ++entries; out << "| `" << Escape(Short(entry.text)) << "` | " << Escape(entry.comment) << " |\n"; }
            }
        }
    }
    return out.str();
}
}
int main(int argc, char** argv) try {
    wchar_t module[32768]{};
    GetModuleFileNameW(nullptr, module, 32768);
    if (!tool::fs::exists("BppEngine.project")) tool::fs::current_path(tool::fs::path(module).parent_path().parent_path());
    const std::string file = "docs/PROGRAMOWANIE.md", begin = "<!-- API: poczatek, tworzy Binaries/build_docs.exe -->", end = "<!-- API: koniec -->";
    std::string text;
    if (!tool::ReadText(file, text)) throw std::runtime_error("Cannot read " + file);
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    const auto from = text.find(begin), to = text.find(end);
    if (from == std::string::npos || to == std::string::npos || to < from) throw std::runtime_error("The marks of the API list are missing in " + file);
    size_t types = 0, entries = 0;
    const auto next = text.substr(0, from + begin.size()) + "\n" + Render(types, entries) + "\n" + text.substr(to);
    if (argc > 1 && std::string(argv[1]) == "--check") { std::cout << (next == text ? "The API list is current\n" : "The API list is out of date. Run Binaries/build_docs.exe\n"); return next == text ? 0 : 1; }
    const bool changed = tool::WriteIfChanged(file, next);
    std::cout << "docs: " << types << " types, " << entries << " functions and members" << (changed ? ", file updated\n" : ", nothing changed\n");
    return 0;
} catch (const std::exception& error) { std::cerr << "build_docs: " << error.what() << '\n'; return 1; }
