#pragma once

/*
 * Public Win32 core interface.
 *
 * Event dispatch and its C++ bindings live in Core/Events/Events.*.  Keep the
 * heap declarations before TArray's include: array.hpp is also a public header
 * and uses these functions when its templates are instantiated.
 */

#ifndef BPP_CORE
    #ifdef BPP_CORE_EXPORTS
        #define BPP_CORE __declspec(dllexport)
    #else
        #define BPP_CORE __declspec(dllimport)
    #endif
#endif

#include <windows.h>
#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <optional>

struct HWND__;
typedef HWND__* HWND;

using ThreadCS = CRITICAL_SECTION;

struct Rect {
    int16_t left[2];
    int16_t top[2];
    int16_t right[2];
    int16_t bottom[2];
};

enum class WinResult : int32_t {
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
    THREAD_CREATE_SUCES = 32,
    THREAD_FAILURE_CREATE = 33,
};

extern "C" {
    BPP_CORE void* NwxAlocateHeap(size_t BUFFER_SIZE, WinResult* result = nullptr);
    BPP_CORE void NwxFreeHeap(void* ptr);
    BPP_CORE void* NwxReAllocHeap(void* ptr, size_t new_size);
}

#include "Containers/array.hpp"
#include "Reflection.hpp"
#include "Logger/Logger.hpp"
#include "DelegateCombinations.h"
#include "Math.hpp"
#include "Events/Events.hpp"
#include "Core/ReflectionMarkers.hpp"

#ifndef BPP_HUD_EDITOR_STANDALONE
extern "C" {
    BPP_CORE void ibox(Rect* rect, int8_t type);
    BPP_CORE void iboxClear();
    BPP_CORE void NwxSetMinWindowSize(uint32_t width, uint32_t height);
}
#endif

BPP_CORE void Nwxinit(WinResult* result = nullptr);
BPP_CORE void NwxDestroy();

namespace NwxMouseCursor {
    enum Type { Default, Hand, Crosshair, TextEdit, ResizeAll, ResizeWidth, ResizeHeight };
}

struct MappedView {
    const char* data = nullptr;
    size_t size = 0;

    operator std::string_view() const { return {data, size}; }
    char operator[](size_t index) const { return data[index]; }
    explicit operator bool() const { return data != nullptr; }

    MappedView() = default;
    MappedView(const MappedView&) = delete;
    MappedView& operator=(const MappedView&) = delete;

    MappedView(MappedView&& other) noexcept : data(other.data), size(other.size) {
        other.data = nullptr;
        other.size = 0;
    }

    ~MappedView() {
        if (data) UnmapViewOfFile(data);
    }
};

// Use wide-character strings for Win32 window APIs.
inline HINSTANCE hInstance = GetModuleHandle(NULL);

#ifndef BPP_HUD_EDITOR_STANDALONE
    BPP_CORE HWND NwxCreateWindow(uint32_t width, uint32_t height, const WCHAR* title);
#endif

BPP_CORE HWND NwxCreateToolWindow(HWND owner, int width, int height, WNDPROC proc, void* context);
BPP_CORE unsigned NwxWorkerLimit();
BPP_CORE unsigned NwxWorkers();
BPP_CORE void NwxSetWorkers(unsigned n);
BPP_CORE void NwxParallel(unsigned count,void (*run)(void*,unsigned),void* data);
template<class F> void NwxFor(unsigned count,F fn){
    NwxParallel(count,[](void* p,unsigned i){(*static_cast<F*>(p))(i);},&fn);
}
BPP_CORE void GetWindowSize(HWND window, uint32_t* width, uint32_t* height);
BPP_CORE void NwxDestroyWindow(HWND hwnd);

BPP_CORE std::string NwxReadFile(const std::string& filename, WinResult* result = nullptr);
BPP_CORE MappedView NwxReadfileMapped(const std::string& filename, WinResult* result = nullptr);
BPP_CORE bool NwxWriteFile(const std::string& filename, const void* data, size_t size);
BPP_CORE uint32_t getfilesize(const std::string& filename, WinResult* result = nullptr);

BPP_CORE void NwxPollEvents();

BPP_CORE HANDLE NwxCreateThread(DWORD& id, void* func, LPVOID data = nullptr, WinResult* result = nullptr);
BPP_CORE void NwxWaitforThread(HANDLE Thread, int time = 0xFFFFFFFF);
BPP_CORE bool NwxCloseThread(HANDLE Thread);
BPP_CORE void NwxThreadEnterCS(LPCRITICAL_SECTION data);
BPP_CORE void NwxThreadLeaveCS(LPCRITICAL_SECTION data);
BPP_CORE HANDLE NwxGetCurrentThread();
BPP_CORE int NwxSetIdealCoreToThread(HANDLE Thread, int coreIndex);

// Keep source compatibility with the former nwx namespace without maintaining
// a second set of implementations.  The symbols themselves remain global/C.
namespace nwx {
    using ::Rect;
    using ::WinResult;
    using ::MappedView;
    using ::hInstance;
    using ::Nwxinit;
    using ::NwxDestroy;
#ifndef BPP_HUD_EDITOR_STANDALONE
    using ::NwxCreateWindow;
    using ::NwxSetMinWindowSize;
#endif
    using ::GetWindowSize;
    using ::NwxDestroyWindow;
    using ::NwxAlocateHeap;
    using ::NwxFreeHeap;
    using ::NwxReAllocHeap;
    using ::NwxReadFile;
    using ::NwxReadfileMapped;
    using ::NwxWriteFile;
    using ::getfilesize;
    using ::NwxPollEvents;
    using ::NwxCreateThread;
    using ::NwxWaitforThread;
    using ::NwxCloseThread;
    using ::NwxThreadEnterCS;
    using ::NwxThreadLeaveCS;
    using ::NwxGetCurrentThread;
    using ::NwxSetIdealCoreToThread;
}
