#include "Core/Uuid.hpp"
#include "Core/Assets/Package.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>
#include <stdexcept>

namespace {
FUuid Mark(FUuid id, uint64_t version) {
    id.High = (id.High & ~0xF000ull) | version << 12;
    id.Low = (id.Low & ~(3ull << 62)) | 2ull << 62;
    return id;
}
}
FUuid FUuid::New() {
    FUuid id;
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&id), sizeof id, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) throw std::runtime_error("Windows gives no random numbers");
    return Mark(id, 4);
}
FUuid FUuid::FromName(const std::string& name) { return Mark({BPP::HashBytes(name.data(), name.size()), BPP::HashBytes(name.data(), name.size(), 0x9E3779B97F4A7C15ull)}, 8); }
FUuid FUuid::Parse(const std::string& text) {
    if (text.size() != 36) return {};
    FUuid id;
    int digits = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) { if (c != '-') return {}; continue; }
        const int value = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (value < 0) return {};
        auto& part = digits++ < 16 ? id.High : id.Low;
        part = part << 4 | uint64_t(value);
    }
    return id;
}
std::string FUuid::ToString() const {
    char text[40];
    std::snprintf(text, sizeof text, "%08x-%04x-%04x-%04x-%012llx", unsigned(High >> 32), unsigned(High >> 16 & 0xFFFF), unsigned(High & 0xFFFF), unsigned(Low >> 48), static_cast<unsigned long long>(Low & 0xFFFFFFFFFFFFull));
    return text;
}
