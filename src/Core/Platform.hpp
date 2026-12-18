#pragma once
#include <cstdint>

#if defined(_WIN32)
#  include "winApi32.hpp"
inline HWND EngineCreateWindow(uint32_t width, uint32_t height, const wchar_t* title) {
    return nwx::NwxCreateWindow(width, height, title);
}
#elif defined(__linux__)
#  include "linuxApi.hpp"
inline auto EngineCreateWindow(uint32_t width, uint32_t height, const char* title) {
    return NlxCreateWindow(width, height, title);
}
#else
#  error "BPP Engine: unsupported operating system"
#endif
