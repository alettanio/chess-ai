#pragma once
/* Small functions for texts that several parts of the engine need. */
#include <cctype>
#include <string>

namespace BPP {
/** @brief The text with small letters. Only A to Z change. */
inline std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
/** @brief Extension of a file name with its dot in small letters, for example ".fbx". */
inline std::string FileExtension(const std::string& path) {
    const auto dot = path.rfind('.'), slash = path.find_last_of("/\\");
    return dot == std::string::npos || (slash != std::string::npos && dot < slash) ? std::string() : Lower(path.substr(dot));
}
}
