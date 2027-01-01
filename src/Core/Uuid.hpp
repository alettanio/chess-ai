#pragma once
#include "Core/Api.hpp"
#include <cstdint>
#include <functional>
#include <string>

/** @brief Number that is unique everywhere. Files and objects keep it when their name or place changes. */
struct FUuid {
    uint64_t High = 0, Low = 0;

    /** @brief A new random number (version 4). */
    BPP_CORE static FUuid New();
    /** @brief Always the same number for the same text, for things that had no number yet (version 8). */
    BPP_CORE static FUuid FromName(const std::string& Name);
    /** @brief Read "6ba7b810-9dad-41d1-80b4-00c04fd430c8". Invalid text gives an invalid number. */
    BPP_CORE static FUuid Parse(const std::string& Text);
    BPP_CORE std::string ToString() const;
    bool IsValid() const { return High || Low; }

    friend bool operator==(const FUuid& a, const FUuid& b) { return a.High == b.High && a.Low == b.Low; }
    friend bool operator!=(const FUuid& a, const FUuid& b) { return !(a == b); }
    friend bool operator<(const FUuid& a, const FUuid& b) { return a.High != b.High ? a.High < b.High : a.Low < b.Low; }
};
template<> struct std::hash<FUuid> { size_t operator()(const FUuid& id) const noexcept { return size_t(id.High ^ (id.Low * 0x9E3779B97F4A7C15ull)); } };
