#pragma once
#include <windows.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace BPP {
/** Names in the import table of a 64 bit program. Empty for everything else. */
inline std::vector<std::string> LibraryImports(const std::filesystem::path& file) {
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
}
