#pragma once
#include <windows.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>

namespace BPP {
/**
 * @brief Copy a file with its time and replace an older one.
 * std::filesystem::copy_file of MinGW fails when the target exists, also with overwrite_existing.
 */
inline bool CopyFileOver(const std::filesystem::path& from, const std::filesystem::path& to) { return CopyFileW(from.c_str(), to.c_str(), FALSE) != 0; }
/** @brief Write a whole file through a temporary one beside it. The old content stays when anything goes wrong. */
inline bool WriteFileSafely(const std::filesystem::path& path, const std::string& content) {
    static std::atomic<unsigned> number{0};
    auto temporary = path;
    temporary += "." + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++number) + ".tmp";
    { std::ofstream file(temporary, std::ios::binary | std::ios::trunc); file << content; file.flush(); if (!file) { file.close(); DeleteFileW(temporary.c_str()); return false; } }
    if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temporary.c_str());
    return false;
}
}
