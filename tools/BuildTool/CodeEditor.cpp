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
        {"BPP actor header", "bpactor", "Class that runs on an object", {"#pragma once", "#include \"Gameplay/Game.hpp\"", "", "BppClass()", "class ${1:${TM_FILENAME_BASE}} : public AActor {", "public:",
            "    /** Units per second. */", "    BppProperty(Min=0, Max=50)", "    float ${2:Speed} = 5;", "", "protected:", "    void BeginPlay() override;", "    void Tick(float DeltaTime) override;", "    void SetupInput(FInputComponent& Input) override;", "$0};", ""}},
        {"BPP actor source", "bpactorcpp", "Functions of an actor", {"#include \"${TM_FILENAME_BASE}.hpp\"", "", "void ${TM_FILENAME_BASE}::BeginPlay() {", "    $0", "}", "", "void ${TM_FILENAME_BASE}::Tick(float DeltaTime) {", "}", "", "void ${TM_FILENAME_BASE}::SetupInput(FInputComponent& Input) {", "}", ""}},
        {"BppProperty", "bpprop", "Value shown in Details", {"BppProperty(Min=${1:0}, Max=${2:100})", "${3:float} ${4:Name} = ${5:1};"}},
        {"BppFunction", "bpfunc", "Function for buttons, keys and the console", {"BppFunction(Category=\"${1:Game}\", Tooltip=\"${2:What it does}\")", "void ${3:Name}();"}},
        {"Bind an action", "bpbind", "Key from Project Input", {"Input.BindAction(\"${1:Jump}\", ${2|IE_Pressed,IE_Released|}, this, &${3:Class}::${4:Jump});"}},
        {"Bind an axis", "bpaxis", "Value between -1 and 1 every frame", {"Input.BindAxis(\"${1:MoveForward}\", this, &${2:Class}::${3:MoveForward});"}},
        {"Bind a key", "bpkey", "Fixed key", {"Input.BindKey(EKeys::${1:SpaceBar}, ${2|IE_Pressed,IE_Released|}, [this] { $0 });"}},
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
    std::vector<std::string> includes, defines = project.defines;
    for (const auto& path : project.includes) includes.push_back(tool::fs::path(path).is_absolute() ? path : "${workspaceFolder}/" + path);
    includes.push_back("${workspaceFolder}/tools");
    if (const auto it = project.profiles.find(profile); it != project.profiles.end()) defines.insert(defines.end(), it->second.defines.begin(), it->second.defines.end());
    // Headers have no entry in compile_commands.json, so the folders are listed here as well.
    WriteOwn(".vscode/c_cpp_properties.json",
        "{\n  \"version\": 4,\n  \"configurations\": [{\n    \"name\": " + tool::Quote(project.name) + ",\n    \"compilerPath\": " + tool::Quote(FindProgram(project.compiler)) +
        ",\n    \"compileCommands\": \"${workspaceFolder}/compile_commands.json\",\n    \"includePath\": " + List(includes) + ",\n    \"defines\": " + List(defines) +
        ",\n    \"cppStandard\": " + tool::Quote(project.standard) + ",\n    \"cStandard\": \"c11\",\n    \"intelliSenseMode\": \"windows-gcc-x64\"\n  }]\n}\n");
    WriteOwn(".vscode/settings.json",
        "{\n  \"C_Cpp.intelliSenseEngine\": \"default\",\n  \"C_Cpp.autocomplete\": \"default\",\n  \"C_Cpp.autocompleteAddParentheses\": true,\n  \"C_Cpp.errorSquiggles\": \"enabled\",\n"
        "  \"C_Cpp.inlayHints.parameterNames.enabled\": true,\n  \"C_Cpp.files.exclude\": { \"build/**\": true, \"Binaries/**\": true },\n"
        "  \"editor.quickSuggestions\": { \"other\": \"on\", \"comments\": \"off\", \"strings\": \"off\" },\n  \"editor.suggest.snippetsPreventQuickSuggestions\": false,\n"
        "  \"files.associations\": { \"*.inl\": \"cpp\", \"*.build\": \"ini\", \"*.project\": \"ini\" },\n"
        "  \"search.exclude\": { \"build/**\": true, \"Binaries/**\": true, \"third_party/**\": true, \"compile_commands.json\": true }\n}\n");
    const auto matcher = "\"problemMatcher\": \"$gcc\"";
    const auto task = [&](const std::string& label, const std::string& arguments, const std::string& more = {}) {
        return "    { \"label\": " + tool::Quote(label) + ", \"type\": \"process\", \"command\": \"${workspaceFolder}/BppBuildTool.exe\", \"args\": [" + arguments + "], " + matcher + more + " }";
    };
    WriteOwn(".vscode/tasks.json", "{\n  \"version\": \"2.0.0\",\n  \"tasks\": [\n" +
        task("Build scripts", "\"scripts\"", ", \"group\": { \"kind\": \"build\", \"isDefault\": true }") + ",\n" + task("Build everything", "\"build\"") + ",\n" +
        task("Run BPP Studio", "\"run\", \"app\"") + ",\n" + task("Run tests", "\"test\"") + ",\n" + task("Refresh completion", "\"vscode\"") + "\n  ]\n}\n");
    const auto debugger = FindProgram("gdb");
    WriteOwn(".vscode/launch.json", "{\n  \"version\": \"0.2.0\",\n  \"configurations\": [{\n    \"name\": \"BPP Studio\", \"type\": \"cppdbg\", \"request\": \"launch\", \"program\": \"${workspaceFolder}/app.exe\",\n"
        "    \"cwd\": \"${workspaceFolder}\", \"MIMode\": \"gdb\", \"miDebuggerPath\": " + tool::Quote(debugger.empty() ? "gdb" : debugger) + ", \"preLaunchTask\": \"Build everything\"\n  }]\n}\n");
    WriteOwn(".vscode/extensions.json", "{ \"recommendations\": [\"ms-vscode.cpptools\"] }\n");
    WriteOwn(".vscode/bpp.code-snippets", Snippets());
}
}
