#include "winApi32.hpp"
#include "logger/logger.hpp"

#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include <string>

namespace nwx {

    uint8_t windowshuldclose = 0;
    uint8_t minimalized = 0;
    uint8_t boundssize = 8;

    HANDLE heapHandle = 0;

    extern "C" {
        void createheap();
        void freeheap();
        LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    }

    // Accept a wide-character title for the Win32 window.
    HWND NwxCreateWindow(uint32_t width, uint32_t height, const WCHAR* title) {
        createheap();

        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.lpfnWndProc = WindowProc; 
        wc.hInstance = hInstance;
        wc.lpszClassName = L"VulkanWindowClassName";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);

        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            LOG_ERR("RegisterClassExW failed; error=" + std::to_string(GetLastError()));
            return nullptr;
        }
        HWND hwnd = CreateWindowExW(
            0, 
            L"VulkanWindowClassName", 
            title,                   
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            CW_USEDEFAULT, CW_USEDEFAULT, width, height,
            NULL, NULL, hInstance, NULL
        );

        if (!hwnd) LOG_ERR("CreateWindowExW failed; error=" + std::to_string(GetLastError()));
        return hwnd;
    }

    void* NwxAlocateHeap(size_t BUFFER_SIZE, WinResult& result){
        if (heapHandle == NULL) {
            heapHandle = GetProcessHeap();
            if (heapHandle == NULL) { result = WinResult::HEAP_FAILURE_HEAP_HANDLE; return nullptr; }
        }
        if (BUFFER_SIZE == 0) { result = WinResult::HEAP_FAILURE_SIZE_0; return nullptr; }
        void* alloc = HeapAlloc(heapHandle, HEAP_ZERO_MEMORY, BUFFER_SIZE);
        if (alloc == NULL) { result = WinResult::HEAP_FAILURE_ALLOCATION_FAILED; return nullptr; }
        result = WinResult::HEAP_SUCES;
        return alloc;
    }

    void NwxFreeHeap(void* ptr) {
        if (ptr != nullptr) {
            if (heapHandle == NULL) {
                heapHandle = GetProcessHeap();
            }
            if (heapHandle != NULL) {
                HeapFree(heapHandle, 0, ptr);
            }
        }
    }

    void* NwxReAllocHeap(void* ptr, size_t new_size) {
        if (heapHandle == NULL) {
            heapHandle = GetProcessHeap();
            if (heapHandle == NULL) return nullptr;
        }
        
        if (ptr == nullptr) {
            WinResult res;
            return NwxAlocateHeap(new_size, res);
        }
        
        if (new_size == 0) {
            NwxFreeHeap(ptr);
            return nullptr;
        }

        return HeapReAlloc(heapHandle, HEAP_ZERO_MEMORY, ptr, new_size);
    }

    void* NwxAlocateHeapSTB(size_t BUFFER_SIZE) {
        WinResult res;
        return NwxAlocateHeap(BUFFER_SIZE, res);
    }

    HANDLE NwxCreateFilePointer(const char* filename, WinResult& result){
        HANDLE handlf = CreateFileA(filename, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if(handlf == INVALID_HANDLE_VALUE){
            result = WinResult::FILE_FAILURE_CREATEFILEA;
            return 0;
        }
        SetFilePointer(handlf, 0, NULL, FILE_END);
        result = WinResult::FILE_SUCES;
        return handlf;
    }

    MappedView NwxReadfileMapped(const std::string& filename, std::optional<WinResult> result) {
        HANDLE hFile = CreateFileA(
            filename.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );

        if (hFile == INVALID_HANDLE_VALUE) {
            if(result.has_value()){
                result = WinResult::FILE_FAILURE_CREATEFILEA;
            }else{
                LOG_ERR("Nie można otworzyć pliku: " + filename);
            }
            return {};
        }

        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart == 0) {
            CloseHandle(hFile);
            if(result.has_value()){
                result = WinResult::FILE_WRONG_SIZE;
            }else{
                LOG_ERR("Błąd rozmiaru lub pusty plik: " + filename);
            }
            return {};
        }

        HANDLE hMapping = CreateFileMappingA(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    
        // The file handle is no longer needed once the mapping is created.
        CloseHandle(hFile);

        if (!hMapping) {
            if(result.has_value()){
                result = WinResult::FILE_MAPPING_FAILURE;
            }else{
                LOG_ERR("Błąd CreateFileMappingA: " + filename);
            }
            return {};
        }

        const char* ptr = static_cast<const char*>(MapViewOfFile(hMapping, FILE_MAP_READ, 0, 0, 0));
    
        // The mapped view remains valid until UnmapViewOfFile, so close this handle now.
        CloseHandle(hMapping);

        if (!ptr) {
            if(result.has_value()){
                result = WinResult::FILE_MAPPING_VIEW_FAILURE;
            }else{
                LOG_ERR("Błąd MapViewOfFile: " + filename);
            }
            return {};
        }

        MappedView view;
        view.data = ptr;
        view.size = static_cast<size_t>(fileSize.QuadPart);
        if(result.has_value()){
        result = WinResult::FILE_SUCES;
        }
        return view;
    }

    uint32_t getfilesize(const std::string& filename, std::optional<WinResult> result){
        HANDLE hFile = CreateFileA(
            filename.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );

        if (hFile == INVALID_HANDLE_VALUE) {
            if(result.has_value()){
                result = WinResult::FILE_FAILURE_CREATEFILEA;
            }else{
                LOG_ERR("Nie można otworzyć pliku: " + filename);
            }
            return static_cast<uint32_t>(0);
        }

        LARGE_INTEGER fileSize;
        if(!GetFileSizeEx(hFile, &fileSize)){
            if(result.has_value()){
                result = WinResult::FILE_WRONG_SIZE;
            }else{
                LOG_ERR("Błąd rozmiaru lub pusty plik: " + filename);
            }
            return static_cast<uint32_t>(0);
        }

        try{
            uint32_t size = static_cast<uint32_t>(fileSize.QuadPart);
            return size;
        }catch(std::exception e){
            if(result.has_value()){
                result = WinResult::FILE_WRONG_SIZE;
            }else{
                LOG_ERR("2Błąd rozmiaru lub pusty plik: " + filename);
            }
            return static_cast<uint32_t>(0);
        }
    }

    std::string NwxReadFile(const std::string& filename, std::optional<WinResult> result){
        HANDLE hFile = CreateFileA(
            filename.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );
    
        if (hFile == INVALID_HANDLE_VALUE) {
            if(result.has_value()){
                result = WinResult::FILE_FAILURE_CREATEFILEA;
            }else{
                LOG_ERR("Nie można otworzyć pliku: " + filename);
            }
            return {};
        }

        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hFile, &fileSize)) {
            CloseHandle(hFile);
            if(result.has_value()){
                result = WinResult::FILE_WRONG_SIZE;
            }else{
                LOG_ERR("Błąd rozmiaru lub pusty plik: " + filename);
            }
            return {};
        }
    
        std::string buffer(static_cast<size_t>(fileSize.QuadPart), '\0');
    
        DWORD bytesRead;
        if (!ReadFile(hFile, buffer.data(), static_cast<DWORD>(fileSize.QuadPart), &bytesRead, NULL)) {
            CloseHandle(hFile);
            if(result.has_value()){
                result = WinResult::FILE_READ_FAILURE;
            }else{
                LOG_ERR("Błąd odczytu pliku: " + filename);
            }
            return {};
        }
    
        CloseHandle(hFile);
        return buffer;
    }

    bool NwxWriteFile(const std::string& filename, const void* data, size_t size) {
        // CREATE_ALWAYS creates a new file or overwrites the existing one.
        HANDLE hFile = CreateFileA(
            filename.c_str(),
            GENERIC_WRITE,
            0,
            NULL,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );

        if (hFile == INVALID_HANDLE_VALUE) {
            LOG_ERR("Nie mozna utworzyc pliku do zapisu: " + filename);
            return false;
        }

        DWORD bytesWritten = 0;
        BOOL result = WriteFile(hFile, data, static_cast<DWORD>(size), &bytesWritten, NULL);

        CloseHandle(hFile);

        if (!result || bytesWritten != size) {
            LOG_ERR("Blad zapisu do pliku: " + filename);
            return false;
        }

        return true;
    }

    void NwxDestroyWindow(HWND hwnd) {
        if(!DestroyWindow(hwnd)){
            LOG_ERR("DestroyWindow failed; error=" + std::to_string(GetLastError()));
        }
    }

    void GetWindowSize(HWND window, uint32_t* width, uint32_t* height){
        RECT rect;
        if (GetClientRect(window, &rect)) {
            if (width)  *width  = rect.right - rect.left;
            if (height) *height = rect.bottom - rect.top;
        }
    }

    void PollEvents() {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                windowshuldclose = true;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg); // Route the message to WindowProc.
        }
    }
}

extern "C" {
    void WindowResizedCallbackImpl(bool* resized);
    void iboxImpl(Rect* rect, int8_t type);

    void WindowResizedCallback(bool* resized) {
        WindowResizedCallbackImpl(resized);
    }

    void ibox(Rect* rect, int8_t type) {
        iboxImpl(rect, type);
    }
}
