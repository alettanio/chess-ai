#include "BuildTool/Graph.hpp"
#include "BuildTool/Process.hpp"
#include "Common/Files.hpp"
#include <iostream>

/* Files for Visual Studio Code. Completion needs the same include folders and definitions as the compiler. */
namespace ubt {
namespace {
const std::string Mark = "// Written by \"BppBuildTool vscode\". Remove this line to keep your own changes.\n";

/** @brief Replace files made by this tool. A file changed by the user has no mark any more and stays. */
void WriteOwn(const std::string& file, const std::string& text) {
    std::string old;
    if (tool::ReadText(file, old) && old.compare(0, Mark.size() - 1, Mark, 0, Mark.size() - 1) != 0) { std::cout << "Kept " << file << std::endl; return; }
    if (tool::WriteIfChanged(file, Mark + text)) std::cout << "Wrote " << file << std::endl;
}
std::string List(const std::vector<std::string>& items) {
    std::string text = "[";
    for (size_t i = 0; i < items.size(); ++i) text += (i ? ", " : "") + tool::Quote(items[i]);
    return text + "]";
}
struct Snippet { const char *name, *prefix, *help; std::vector<std::string> body; };
std::string Snippets() {
    const std::vector<Snippet> all = {
        {"BPP keyboard or mouse key", "ekeys", "EKeys uses a capital K. Choose a keyboard or mouse button.", {"EKeys::${1:SpaceBar}"}},
        {"BPP world", "bpworld", "Access the game world", {"GetWorld()->$0"}},
        {"BPP view target", "bpview", "Look through a camera actor", {"GetWorld()->SetViewTarget(${1:this});"}},
        {"BPP actor location", "bplocation", "Read the actor position", {"GetActorLocation()"}},
        {"BPP actor header", "bpactor", "Class that runs on an object", {"#pragma once", "#include \"Gameplay/Game.hpp\"", "", "BppClass()", "class ${1:${TM_FILENAME_BASE}} : public AActor {", "public:",
            "    /** Units per second. */", "    BppProperty(Min=0, Max=50)", "    float ${2:Speed} = 5;", "", "protected:", "    void BeginPlay() override;", "    void Tick(float DeltaTime) override;", "    void SetupInput(FInputComponent& Input) override;", "$0};", ""}},
        {"BPP actor source", "bpactorcpp", "Functions of an actor", {"#include \"${TM_FILENAME_BASE}.hpp\"", "", "void ${TM_FILENAME_BASE}::BeginPlay() {", "    $0", "}", "", "void ${TM_FILENAME_BASE}::Tick(float DeltaTime) {", "}", "", "void ${TM_FILENAME_BASE}::SetupInput(FInputComponent& Input) {", "}", ""}},
        {"BppProperty", "bpprop", "Value shown in Details", {"BppProperty(Min=${1:0}, Max=${2:100})", "${3:float} ${4:Name} = ${5:1};"}},
        {"BppFunction", "bpfunc", "Function for buttons, keys and the console", {"BppFunction(Category=\"${1:Game}\", Tooltip=\"${2:What it does}\")", "void ${3:Name}();"}},
        {"Keys of an action", "bpaction", "Give an action its keys, in SetupInput", {"Input.AddAction(\"${1:Jump}\", {EKeys::${2:SpaceBar}});"}},
        {"Keys of an axis", "bpaxiskeys", "Give an axis its keys and values, in SetupInput", {"Input.AddAxis(\"${1:MoveForward}\", {{EKeys::${2:W}, 1.f}, {EKeys::${3:S}, -1.f}});"}},
        {"Bind an action", "bpbind", "Call a function for a named action", {"Input.BindAction(\"${1:Jump}\", ${2|IE_Pressed,IE_Released|}, this, &${3:Class}::${4:Jump});"}},
        {"Bind an axis", "bpaxis", "Value between -1 and 1 every frame", {"Input.BindAxis(\"${1:MoveForward}\", this, &${2:Class}::${3:MoveForward});"}},
        {"Bind a key", "bpkey", "Call a function for a key without a name", {"Input.BindKey(EKeys::${1:SpaceBar}, ${2|IE_Pressed,IE_Released|}, [this] { $0 });"}},
        {"Timer", "bptimer", "Call a function later", {"GetWorldTimerManager().SetTimer([this] { $0 }, ${1:1.0}, ${2|false,true|});"}},
        {"Spawn an actor", "bpspawn", "New object with a class", {"GetWorld()->SpawnActor<${1:ABullet}>(${2:GetActorLocation()}, ${3:GetActorRotation()});"}},
        {"Line trace", "bptrace", "First object on a line", {"FHitResult Hit;", "if (GetWorld()->LineTraceSingle(Hit, ${1:GetActorLocation()}, ${2:GetActorLocation() + GetActorForwardVector() * 100.f}, this)) {", "    $0", "}"}},
        {"Bind a widget", "bpwidget", "Widget of the tab with the same name", {"BppProperty(BindWidget)", "BPP::${1:TextBlock}* ${2:Title} = nullptr;"}}};
    std::string text = "{\n";
    for (size_t i = 0; i < all.size(); ++i)
        text += "  " + tool::Quote(all[i].name) + ": { \"scope\": \"cpp\", \"prefix\": " + tool::Quote(all[i].prefix) + ", \"description\": " + tool::Quote(all[i].help) + ", \"body\": " + List(all[i].body) + " }" + (i + 1 < all.size() ? ",\n" : "\n");
    return text + "}\n";
}
}

void WriteEditorFiles(const Project& project, const std::string& profile) {
    // The folder of a game contains only the game. Everything else is found in the folder of the engine.
    const bool game = !project.gameFolder.empty();
    const std::string engine = game ? tool::Slashes(tool::fs::current_path()) : "${workspaceFolder}", folder = game ? project.gameFolder + "/.vscode/" : ".vscode/";
    std::vector<std::string> includes, defines = project.defines;
    if (game) {
        const auto& target = project.Find("Game");
        includes = target.sourceIncludes;
        for (const auto* dependency : project.Closure(target.depends))
            defines.insert(defines.end(), dependency->publicDefines.begin(), dependency->publicDefines.end());
    }
    for (const auto& path : project.includes) includes.push_back(tool::fs::path(path).is_absolute() ? path : engine + "/" + path);
    if (!game) includes.push_back(engine + "/tools");
    if (const auto it = project.profiles.find(profile); it != project.profiles.end()) defines.insert(defines.end(), it->second.defines.begin(), it->second.defines.end());
    // Headers have no entry in compile_commands.json, so the folders are listed here as well.
    WriteOwn(folder + "c_cpp_properties.json",
        "{\n  \"version\": 4,\n  \"configurations\": [{\n    \"name\": " + tool::Quote(game ? tool::fs::path(project.gameFolder).filename().string() : project.name) + ",\n    \"compilerPath\": " + tool::Quote(FindProgram(project.compiler)) +
        ",\n    \"compileCommands\": \"${workspaceFolder}/compile_commands.json\",\n    \"includePath\": " + List(includes) + ",\n    \"defines\": " + List(defines) +
        ",\n    \"cppStandard\": " + tool::Quote(project.standard) + ",\n    \"cStandard\": \"c11\",\n    \"intelliSenseMode\": \"windows-gcc-x64\"\n  }]\n}\n");
    WriteOwn(folder + "settings.json",
        "{\n  \"C_Cpp.intelliSenseEngine\": \"default\",\n  \"C_Cpp.autocomplete\": \"default\",\n  \"C_Cpp.autocompleteAddParentheses\": true,\n  \"C_Cpp.errorSquiggles\": \"enabled\",\n"
        "  \"C_Cpp.inlayHints.parameterNames.enabled\": true,\n  \"C_Cpp.files.exclude\": { \"build/**\": true, \"Binaries/**\": true, \"Intermediate/**\": true },\n"
        "  \"editor.quickSuggestions\": { \"other\": \"on\", \"comments\": \"off\", \"strings\": \"off\" },\n  \"editor.suggest.snippetsPreventQuickSuggestions\": false,\n"
        "  \"[cpp]\": { \"editor.suggestOnTriggerCharacters\": true, \"editor.parameterHints.enabled\": true, \"editor.quickSuggestions\": { \"other\": \"on\" } },\n"
        "  \"files.associations\": { \"*.inl\": \"cpp\", \"*.build\": \"ini\", \"*.project\": \"ini\" },\n"
        "  \"search.exclude\": { \"build/**\": true, \"Binaries/**\": true, \"Intermediate/**\": true, \"third_party/**\": true, \"compile_commands.json\": true }\n}\n");
    const auto matcher = "\"problemMatcher\": \"$gcc\"";
    const auto task = [&](const std::string& label, const std::string& arguments, const std::string& more = {}) {
        return "    { \"label\": " + tool::Quote(label) + ", \"type\": \"process\", \"command\": \"" + engine + "/BppBuildTool.exe\", \"args\": [" + arguments + "], " + matcher + more + " }";
    };
    const std::string main = ", \"group\": { \"kind\": \"build\", \"isDefault\": true }", own = ", \"--project\", \"${workspaceFolder}\"";
    WriteOwn(folder + "tasks.json", "{\n  \"version\": \"2.0.0\",\n  \"tasks\": [\n" + (game ?
        task("Build scripts", "\"scripts\"" + own, main) + ",\n" + task("Refresh completion", "\"vscode\"" + own) :
        task("Build scripts", "\"scripts\"", main) + ",\n" + task("Build everything", "\"build\"") + ",\n" +
        task("Run BPP Studio", "\"run\", \"app\"") + ",\n" + task("Run tests", "\"test\"") + ",\n" + task("Refresh completion", "\"vscode\"")) + "\n  ]\n}\n");
    const auto debugger = FindProgram("gdb");
    WriteOwn(folder + "launch.json", "{\n  \"version\": \"0.2.0\",\n  \"configurations\": [{\n    \"name\": \"BPP Studio\", \"type\": \"cppdbg\", \"request\": \"launch\", \"program\": \"" + engine + "/app.exe\",\n"
        "    \"args\": [" + (game ? "\"${workspaceFolder}\"" : "") + "], \"cwd\": \"" + engine + "\", \"MIMode\": \"gdb\", \"miDebuggerPath\": " + tool::Quote(debugger.empty() ? "gdb" : debugger) + ", \"preLaunchTask\": \"" + (game ? "Build scripts" : "Build everything") + "\"\n  }]\n}\n");
    WriteOwn(folder + "extensions.json", "{ \"recommendations\": [\"ms-vscode.cpptools\"] }\n");
    WriteOwn(folder + "bpp.code-snippets", Snippets());
}
}
