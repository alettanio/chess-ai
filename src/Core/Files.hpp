#pragma once
#include <windows.h>
#include <filesystem>

namespace BPP {
/**
 * @brief Copy a file with its time and replace an older one.
 * std::filesystem::copy_file of MinGW fails when the target exists, also with overwrite_existing.
 */
inline bool CopyFileOver(const std::filesystem::path& from, const std::filesystem::path& to) { return CopyFileW(from.c_str(), to.c_str(), FALSE) != 0; }
}
