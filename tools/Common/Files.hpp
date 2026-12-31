#pragma once
/* File, text and hashing helpers shared by BppHeaderTool and BppBuildTool. No engine dependencies. */
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace tool {
namespace fs = std::filesystem;

/** Texts are UTF-8 everywhere. GCC for Windows treats paths in the same way. */
inline std::string Slashes(const fs::path& path) { return path.generic_string(); }
/** @brief The arguments of this program in UTF-8, without its name. The ones of main lose letters that the code page of the computer does not have. */
inline std::vector<std::string> Arguments() {
    std::vector<std::string> arguments;
    int count = 0;
    if (wchar_t** list = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i < count; ++i) arguments.push_back(fs::path(list[i]).string());
        LocalFree(list);
    }
    return arguments;
}

inline bool ReadText(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), {});
    if (out.size() >= 3 && out.compare(0, 3, "\xEF\xBB\xBF") == 0) out.erase(0, 3);
    return true;
}

/** @brief Replace a file only when its bytes change, so timestamps stay useful for incremental builds. */
inline bool WriteIfChanged(const fs::path& path, const std::string& text) {
    std::string old;
    if (fs::exists(path) && ReadText(path, old) && old == text) return false;
    if (path.has_parent_path()) fs::create_directories(path.parent_path());
    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(text.data(), std::streamsize(text.size()));
        out.flush();
        if (!out) throw std::runtime_error("Cannot write " + temporary.string());
    }
    // Antivirus scanners briefly lock new files, so a refused rename is retried.
    std::error_code error;
    for (int attempt = 0; attempt < 15; ++attempt) {
        fs::rename(temporary, path, error);
        if (!error) return true;
        Sleep(20);
    }
    // Some security software keeps refusing the rename. Writing in place still works then.
    std::ofstream direct(path, std::ios::binary | std::ios::trunc);
    direct.write(text.data(), std::streamsize(text.size()));
    direct.close();
    fs::remove(temporary, error);
    if (!direct) throw std::runtime_error("Cannot write " + path.string());
    return true;
}

inline std::string Trim(const std::string& text) {
    size_t first = 0, last = text.size();
    while (first < last && std::isspace((unsigned char)text[first])) ++first;
    while (last > first && std::isspace((unsigned char)text[last - 1])) --last;
    return text.substr(first, last - first);
}

inline std::vector<std::string> Split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::string part;
    bool quoted = false;
    for (char c : text) {
        if (c == '"') { quoted = !quoted; continue; }
        if (c == separator && !quoted) {
            part = Trim(part);
            if (!part.empty()) parts.push_back(part);
            part.clear();
        } else part += c;
    }
    part = Trim(part);
    if (!part.empty()) parts.push_back(part);
    return parts;
}

inline std::string Lower(std::string text) {
    for (char& c : text) c = char(std::tolower((unsigned char)c));
    return text;
}

inline uint64_t Hash(const std::string& text, uint64_t seed = 14695981039346656037ull) {
    for (unsigned char c : text) { seed ^= c; seed *= 1099511628211ull; }
    return seed;
}
inline std::string Hex(uint64_t value) {
    char buffer[17];
    snprintf(buffer, sizeof buffer, "%016llx", (unsigned long long)value);
    return buffer;
}

inline bool IsReparsePoint(const fs::path& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

/** @brief List files recursively without following links or junctions out of the project. */
inline std::vector<fs::path> ListFiles(const fs::path& root, const std::vector<std::string>& extensions, bool recursive = true) {
    std::vector<fs::path> files;
    if (!fs::is_directory(root)) return files;
    if (IsReparsePoint(root)) throw std::runtime_error("Refusing to follow a link: " + root.string());
    for (auto it = fs::recursive_directory_iterator(root); it != fs::recursive_directory_iterator(); ++it) {
        if (IsReparsePoint(it->path())) { it.disable_recursion_pending(); continue; }
        if (it->is_directory()) { if (!recursive) it.disable_recursion_pending(); continue; }
        const auto extension = Lower(it->path().extension().string());
        if (std::find(extensions.begin(), extensions.end(), extension) != extensions.end())
            files.push_back(it->path().lexically_normal());
    }
    std::sort(files.begin(), files.end());
    return files;
}

inline std::string JsonEscape(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
                else out += char(c);
        }
    }
    return out;
}
inline std::string Quote(const std::string& text) { return "\"" + JsonEscape(text) + "\""; }

/** @brief Switch to the project root: the directory containing BppEngine.project. */
inline bool EnterProject(const fs::path& start) {
    for (auto path = fs::absolute(start);; path = path.parent_path()) {
        if (fs::exists(path / "BppEngine.project")) { fs::current_path(path); return true; }
        if (path == path.root_path() || path.empty()) return false;
    }
}
}
