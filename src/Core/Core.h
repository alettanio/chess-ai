#pragma once

/*
    Core files:
    - winApi32.cpp, ?
    - Events.cpp, Events.hpp ????? TODO: think about it
    - event.asm
    - DelegateCombinations.h
    - Functions.cpp .hpp ????
    - logger.cpp .hpp ✅
    - Math.hpp


*/

#ifdef BPP_CORE_EXPORTS
    #define BPP_CORE __declspec(dllexport)
#else
    #define BPP_CORE __declspec(dllimport)
#endif

#include <windows.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <optional>
#include "Logger/Logger.hpp"
#include "Containers/Array.hpp"
#include "Functions.hpp"
#include "DelegateCombinations.h"
#include "Math.hpp"

struct HWND__;
typedef HWND__* HWND; // Local forward declaration used by the Win32 interface.

using ThreadCS = CRITICAL_SECTION;

struct Rect{
    int16_t left[2];
    int16_t top[2];
    int16_t right[2];
    int16_t bottom[2];
}; 

#ifndef BPP_HUD_EDITOR_STANDALONE
extern "C"{
    BPP_CORE void ibox(Rect* rect, int8_t type);
}
#endif // BPP_HUD_EDITOR_STANDALONE

enum class WinResult : int32_t{
    FILE_SUCES = 0,
    FILE_FAILURE_CREATEFILEA = 1,
    FILE_WRONG_SIZE = 2,
    FILE_READ_FAILURE = 3,
    FILE_MAPPING_FAILURE = 4,
    FILE_MAPPING_VIEW_FAILURE = 5,
    FILE_EMPTY = 6,
    HEAP_SUCES = 12,
    HEAP_FAILURE_HEAP_HANDLE = 13,
    HEAP_FAILURE_SIZE_0 = 14,
    HEAP_FAILURE_ALLOCATION_FAILED = 15,
    // Thread:
    THREAD_CREATE_SUCES = 32,
    THREAD_FAILURE_CREATE = 33,
};

BPP_CORE void Nwxinit(WinResult* result = nullptr);

namespace NwxMouseCursor {
    enum Type { Default, Hand, Crosshair, TextEdit, ResizeAll };
}

struct MappedView {
    const char* data = nullptr;
    size_t size = 0;

    // Allow the mapped data to be viewed directly as a std::string_view.
    operator std::string_view() const { return { data, size }; }
    
    // Provide convenient indexed access to the mapped file contents.
    char operator[](size_t index) const { return data[index]; }
    explicit operator bool() const { return data != nullptr; }

    // Disable copying so two objects cannot unmap the same address.
    MappedView() = default;
    MappedView(const MappedView&) = delete;
    MappedView& operator=(const MappedView&) = delete;

    // Transfer ownership when returning the view from a function.
    MappedView(MappedView&& other) noexcept : data(other.data), size(other.size) {
        other.data = nullptr;
        other.size = 0;
    }

    // Unmap the file view when this object is destroyed.
    ~MappedView() {
        if (data) {
            UnmapViewOfFile(data);
        }
    }
};

// Use wide-character strings for Win32 window APIs.
inline HINSTANCE hInstance = GetModuleHandle(NULL);
extern "C" BPP_CORE uint8_t windowshuldclose;
extern "C" BPP_CORE uint8_t minimalized;
extern "C" BPP_CORE uint8_t boundssize;

#ifndef BPP_HUD_EDITOR_STANDALONE
    BPP_CORE HWND NwxCreateWindow(uint32_t width, uint32_t height, const WCHAR* title);
#endif // BPP_HUD_EDITOR_STANDALONE

BPP_CORE void GetWindowSize(HWND window, uint32_t* width, uint32_t* height);
BPP_CORE void NwxDestroyWindow(HWND hwnd);

extern "C" {
    BPP_CORE void* NwxAlocateHeap(size_t BUFFER_SIZE, WinResult* result = (WinResult *)nullptr);
    BPP_CORE void NwxFreeHeap(void* ptr);
    BPP_CORE void* NwxReAllocHeap(void* ptr, size_t new_size);
}

BPP_CORE std::string NwxReadFile(const std::string& filename, WinResult* result = nullptr);
BPP_CORE MappedView NwxReadfileMapped(const std::string& filename, WinResult* result = nullptr);
BPP_CORE bool NwxWriteFile(const std::string& filename, const void* data, size_t size);

BPP_CORE uint32_t getfilesize(const std::string& filename, WinResult* result = nullptr);

BPP_CORE void NwxPollEvents();

// Threads aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:

BPP_CORE HANDLE NwxCreateThread(DWORD& id, void* func, LPVOID data = nullptr, WinResult* result = nullptr);

BPP_CORE void NwxWaitforThread(HANDLE Thread, int time = 0xFFFFFFFF);
BPP_CORE bool NwxCloseThread(HANDLE Thread);

BPP_CORE void NwxThreadEnterCS(LPCRITICAL_SECTION data);
BPP_CORE void NwxThreadLeaveCS(LPCRITICAL_SECTION data);

BPP_CORE HANDLE NwxGetCurrentThread();
BPP_CORE int NwxSetIdealCoreToThread(HANDLE Thread, int coreIndex);