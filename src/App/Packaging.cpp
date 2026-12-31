#include "App/Packaging.hpp"
#include "Core/Files.hpp"
#include "Core/Logger/Logger.hpp"
#include "Core/Project.hpp"
#include "Core/Text.hpp"
#include "Runtime/GameSession.hpp"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <set>
namespace fs = std::filesystem;

namespace Packaging {
namespace {
/** Names in the import table of a 64 bit program. Empty for everything else. */
std::vector<std::string> Imports(const fs::path& file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) return {};
    std::vector<char> data(size_t(in.tellg()));
    in.seekg(0);
    if (!in.read(data.data(), std::streamsize(data.size()))) return {};
    const auto at = [&](size_t offset, auto& value) { if (offset > data.size() || data.size() - offset < sizeof value) return false; std::memcpy(&value, data.data() + offset, sizeof value); return true; };
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 head;
    if (!at(0, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || !at(size_t(dos.e_lfanew), head) || head.Signature != IMAGE_NT_SIGNATURE || head.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return {};
    std::vector<IMAGE_SECTION_HEADER> sections(head.FileHeader.NumberOfSections);
    for (size_t i = 0; i < sections.size(); ++i) if (!at(size_t(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + head.FileHeader.SizeOfOptionalHeader + i * sizeof(IMAGE_SECTION_HEADER), sections[i])) return {};
    const auto offset = [&](DWORD address) { for (const auto& s : sections) if (address >= s.VirtualAddress && address - s.VirtualAddress < s.SizeOfRawData) return size_t(address - s.VirtualAddress + s.PointerToRawData); return data.size(); };
    std::vector<std::string> names;
    auto entry = offset(head.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (IMAGE_IMPORT_DESCRIPTOR item; at(entry, item) && item.Name; entry += sizeof item) {
        const auto start = offset(item.Name);
        std::string name;
        for (auto i = start; i < data.size() && data[i]; ++i) name += data[i];
        if (!name.empty()) names.push_back(name);
    }
    return names;
}
fs::path WindowsFolder() { wchar_t path[MAX_PATH]{}; GetWindowsDirectoryW(path, MAX_PATH); return path; }
bool Inside(const fs::path& file, const fs::path& folder) { return !BPP::Lower(file.generic_u8string()).rfind(BPP::Lower(folder.generic_u8string()) + "/", 0); }
/** Copy when size or time differ. */
bool Copy(const fs::path& from, const fs::path& to) {
    std::error_code error;
    if (fs::exists(to, error) && fs::file_size(from, error) == fs::file_size(to, error) && fs::last_write_time(from, error) == fs::last_write_time(to, error)) return true;
    fs::create_directories(to.parent_path(), error);
    if (BPP::CopyFileOver(from, to)) return true;
    LOG_ERR("Cannot copy " + from.u8string() + " to " + to.u8string() + " (Windows error " + std::to_string(GetLastError()) + ")");
    return false;
}
/** Copy a folder. The filter gets the path inside of it. A missing folder is no error. */
bool CopyFolder(const fs::path& from, const fs::path& to, const std::function<bool(const fs::path&)>& filter = {}) {
    std::error_code error;
    if (!fs::is_directory(from, error)) return true;
    for (fs::recursive_directory_iterator it(from, error), end; !error && it != end; it.increment(error)) {
        const auto inside = it->path().lexically_relative(from);
        if (it->is_regular_file(error) && (!filter || filter(inside)) && !Copy(it->path(), to / inside)) return false;
    }
    return !error;
}
/** Windows finds the DLLs of a program in the folder Binaries through this list. See WriteAssembly in tools/BuildTool/Main.cpp. */
bool WriteLibraryList(const fs::path& folder, const std::vector<fs::path>& libraries) {
    std::ofstream out(folder / "Binaries.manifest", std::ios::binary);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
           "  <assemblyIdentity type=\"win32\" name=\"Binaries\" version=\"1.0.0.0\" processorArchitecture=\"amd64\"/>\n";
    for (const auto& library : libraries) out << "  <file name=\"" << library.filename().u8string() << "\"/>\n";
    out << "</assembly>\n";
    return out.good();
}
}

std::vector<fs::path> FindLibraries(const std::vector<fs::path>& programs, std::vector<std::string>& missing) {
    static const fs::path windows = WindowsFolder();
    std::set<std::string> known;
    std::vector<fs::path> found, waiting = programs;
    for (const auto& program : programs) known.insert(BPP::Lower(program.filename().u8string()));
    const auto locate = [](const std::string& name) -> fs::path {
        std::error_code error;
        const auto file = fs::u8path(name);
        // The project may bring DLLs of its own. The ones that this program has loaded are certain to work.
        for (const auto& folder : {fs::absolute("Binaries"), fs::u8path(FProject::Get().Binaries())}) if (fs::is_regular_file(folder / file, error)) return (folder / file).lexically_normal();
        wchar_t path[32768]{};
        if (const auto loaded = GetModuleHandleW(file.c_str()); loaded && GetModuleFileNameW(loaded, path, 32768)) return path;
        return SearchPathW(nullptr, file.c_str(), nullptr, 32768, path, nullptr) ? fs::path(path) : fs::path();
    };
    while (!waiting.empty()) {
        const auto program = waiting.back();
        waiting.pop_back();
        for (const auto& name : Imports(program)) {
            const auto lower = BPP::Lower(name);
            // These names stand for parts of Windows. No file has them.
            if (!lower.rfind("api-ms-", 0) || !lower.rfind("ext-ms-", 0) || !known.insert(lower).second) continue;
            const auto file = locate(name);
            if (file.empty()) { missing.push_back(name); continue; }
            if (Inside(file, windows)) continue;
            found.push_back(file);
            waiting.push_back(file);
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}
std::string CopyLibraries() {
    const auto folder = fs::u8path(FProject::Get().Binaries());
    std::vector<std::string> missing;
    for (const auto& file : FindLibraries({folder / "Game.dll"}, missing))
        if (const auto target = folder / file.filename(); file != target && !Copy(file, target)) return file.filename().u8string() + " could not be copied";
    return missing.empty() ? std::string() : missing.front() + " was not found";
}
std::string Package(const fs::path& parent) {
    const auto& project = FProject::Get();
    std::error_code error;
    const auto root = parent / fs::u8path(project.Name()), source = fs::u8path(project.Folder()).parent_path();
    const auto program = root / fs::u8path(project.Name() + ".exe"), file = root / fs::u8path(project.Name() + FProject::Extension);
    if (root == source || Inside(root, source / "Content") || Inside(source, root)) return "Choose a folder outside of the project";
    if (fs::exists(root, error) && !fs::is_empty(root, error) && !fs::exists(file, error)) return root.generic_u8string() + " already contains other files";
    if (fs::exists(root / "Source", error)) return root.generic_u8string() + " is a project, not a finished game";
    if (!fs::exists("BppGame.exe", error)) return "BppGame.exe is missing. Build the engine first";

    std::string output;
    if (RunHidden(ScriptBuildCommand(), output)) return "The scripts have errors. See the console";
    std::vector<std::string> missing;
    const auto game = fs::u8path(project.Binaries("Game.dll"));
    auto libraries = FindLibraries({fs::absolute("BppGame.exe"), game}, missing);
    if (!missing.empty()) return missing.front() + " was not found";
    libraries.push_back(game);

    // Files of an older package that the game no longer has must disappear. Saved games stay.
    for (const char* folder : {"Content", "Config", "Binaries", "Engine", "src"}) fs::remove_all(root / folder, error);
    if (error) return "The old files cannot be replaced. Is the game still running?";
    fs::create_directories(root, error);
    bool good = Copy("BppGame.exe", program) && CopyFolder(source / "Content", root / "Content") && CopyFolder(source / "Config", root / "Config");
    for (const auto& library : libraries) good = good && Copy(library, root / "Binaries" / library.filename());
    good = good && WriteLibraryList(root / "Binaries", libraries);
    // What the engine needs at run time. Scripts, sources and pages of the editor are not part of a game.
    const auto assets = [](const fs::path& path) { const auto extension = BPP::FileExtension(path.filename().u8string()); return extension == ".bppasset" || extension == ".bc7" || extension == ".wav"; };
    // An asset of the project hides the one of the engine with the same name.
    const auto unique = [&](const fs::path& path) { std::error_code ignored; return assets(path) && !fs::exists(source / "Content" / path, ignored); };
    good = good && CopyFolder("src/shaders", root / "src/shaders") && CopyFolder("Engine/Content", root / "Engine/Content", unique) &&
        CopyFolder("Engine/assets/texture", root / "Engine/assets/texture", assets) && CopyFolder("Engine/assets/sounds", root / "Engine/assets/sounds", assets) &&
        CopyFolder("Engine/assets/icons", root / "Engine/assets/icons", [](const fs::path& path) { return path.extension() == ".png"; });
    good = good && Copy("third_party/ufbx/LICENSE", root / "Engine/Licenses/ufbx.txt");
    // Shaders that are compiled already make the first start fast.
    good = good && CopyFolder("build/Cache", root / "Saved/Cache", [](const fs::path& path) { return path.extension() == ".spv" && !path.has_parent_path(); });
    // The project file comes last and marks a complete package.
    good = good && Copy(fs::u8path(project.File()), file);
    return good ? std::string() : "A file could not be copied. Is the disk full or the game still running?";
}
}
