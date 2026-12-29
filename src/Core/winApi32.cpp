#include "Core/Core.h"
#include "Core/Events/Events.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <timeapi.h>
#include <iostream>
#include <string>

static HANDLE heapHandle = 0;

static HANDLE GetHeapHandle() {
    if (heapHandle == NULL) heapHandle = GetProcessHeap();
    return heapHandle;
}

extern "C" {
    void init();
    void destroy();
    LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
}

extern "C" {
    void* NwxAlocateHeap(size_t BUFFER_SIZE, WinResult* result);
    extern "C" void NwxFreeHeap(void* ptr);
}

void Nwxinit(WinResult* result) {
    GetHeapHandle();
    if (heapHandle == NULL) {
        if (result != nullptr){
            *result = WinResult::HEAP_FAILURE_HEAP_HANDLE; 
        }else{
            // LOG_OUT
        }
    }

    timeBeginPeriod(1);
}

    void NwxDestroy(){
        NwxSetWorkers(0);
        timeEndPeriod(1);
    }

#ifndef BPP_HUD_EDITOR_STANDALONE
    // Each borderless companion has its own procedure and receives context in WM_NCCREATE.
    // It never reinitializes the main window's input ring or posts WM_QUIT on close.
    HWND NwxCreateToolWindow(HWND owner,int width,int height,WNDPROC proc,void* context){
        if(!proc||width<=0||height<=0)return nullptr;
        std::wstring name=L"BppTool"+std::to_wstring(reinterpret_cast<uintptr_t>(proc));
        WNDCLASSW cls{};
        cls.lpfnWndProc=proc;cls.hInstance=hInstance;cls.lpszClassName=name.c_str();
        cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return nullptr;
        RECT r{};GetWindowRect(owner,&r);
        return CreateWindowExW(WS_EX_TOOLWINDOW,name.c_str(),L"",WS_POPUP|WS_VISIBLE,
            r.left+60,r.top+60,width,height,owner,nullptr,hInstance,context);
    }
    // Accept a wide-character title for the Win32 window.
    HWND NwxCreateWindow(uint32_t width, uint32_t height, const WCHAR* title) {
        Nwxinit();
        BPP::inputs::InitInput();
        init();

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
#endif // BPP_HUD_EDITOR_STANDALONE

    extern "C" void* NwxAlocateHeap(size_t BUFFER_SIZE, WinResult* result){
        void* alloc = HeapAlloc(GetHeapHandle(), HEAP_ZERO_MEMORY, BUFFER_SIZE);
        if (alloc == NULL) {
            if (result != nullptr){ 
                *result = WinResult::HEAP_FAILURE_ALLOCATION_FAILED; 
            }else{
                // LOG_OUT
            }
            return nullptr; 
        }
        if (result != nullptr){
            *result = WinResult::HEAP_SUCES;
        }
        return alloc;
    }

    extern "C" void NwxFreeHeap(void* ptr) {
        if (ptr != nullptr) {
            HeapFree(GetHeapHandle(), 0, ptr);
        }
    }

    extern "C" void* NwxReAllocHeap(void* ptr, size_t new_size) {
        if (ptr == nullptr) {
            WinResult res;
            return NwxAlocateHeap(new_size, &res);
        }
        
        if (new_size == 0) {
            NwxFreeHeap(ptr);
            return nullptr;
        }

        return HeapReAlloc(GetHeapHandle(), HEAP_ZERO_MEMORY, ptr, new_size);
    }

    HANDLE NwxCreateFilePointer(const char* filename, WinResult* result){
        HANDLE handlf = CreateFileA(filename, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if(handlf == INVALID_HANDLE_VALUE){
            if (result != nullptr){
                *result = WinResult::FILE_FAILURE_CREATEFILEA;
            }else{
                // LOG_OUT
            }
            return INVALID_HANDLE_VALUE;
        }
        SetFilePointer(handlf, 0, NULL, FILE_END);
        if (result != nullptr){
            *result = WinResult::FILE_SUCES;
        }
        return handlf;
    }

    /** @brief Paths are UTF-8, as in std::filesystem. Text that is not valid UTF-8 uses the code page of the system. */
    static HANDLE OpenFile(const std::string& path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD creation, DWORD flags, HANDLE pattern) {
        UINT page = CP_UTF8;
        int size = MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
        if (!size) size = MultiByteToWideChar(page = CP_ACP, 0, path.c_str(), -1, nullptr, 0);
        std::wstring wide(size_t(size), L'\0');
        MultiByteToWideChar(page, 0, path.c_str(), -1, wide.data(), size);
        return CreateFileW(wide.c_str(), access, share, security, creation, flags, pattern);
    }
    MappedView NwxReadfileMapped(const std::string& filename, WinResult* result) {
        HANDLE hFile = OpenFile(
            filename,
            GENERIC_READ,
            FILE_SHARE_READ,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );

        if (hFile == INVALID_HANDLE_VALUE) {
            if(result != nullptr){
                *result = WinResult::FILE_FAILURE_CREATEFILEA;
            }else{
                LOG_ERR("Nie można otworzyć pliku: " + filename);
            }
            return {};
        }

        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hFile, &fileSize)) {
            CloseHandle(hFile);
            if(result != nullptr){
                *result = WinResult::FILE_WRONG_SIZE;
            }else{
                LOG_ERR("Błąd rozmiaru pliku: " + filename);
            }
            return {};
        }
        if (fileSize.QuadPart == 0) {
            CloseHandle(hFile);
            if (result != nullptr) *result = WinResult::FILE_EMPTY;
            return {};
        }

        HANDLE hMapping = CreateFileMappingA(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    
        // The file handle is no longer needed once the mapping is created.
        CloseHandle(hFile);

        if (!hMapping) {
            if(result != nullptr){
                *result = WinResult::FILE_MAPPING_FAILURE;
            }else{
                LOG_ERR("Błąd CreateFileMappingA: " + filename);
            }
            return {};
        }

        const char* ptr = static_cast<const char*>(MapViewOfFile(hMapping, FILE_MAP_READ, 0, 0, 0));
    
        // The mapped view remains valid until UnmapViewOfFile, so close this handle now.
        CloseHandle(hMapping);

        if (!ptr) {
            if(result != nullptr){
                *result = WinResult::FILE_MAPPING_VIEW_FAILURE;
            }else{
                LOG_ERR("Błąd MapViewOfFile: " + filename);
            }
            return {};
        }

        MappedView view;
        view.data = ptr;
        view.size = static_cast<size_t>(fileSize.QuadPart);
        if(result != nullptr){
            *result = WinResult::FILE_SUCES;
        }
        return view;
    }

    uint32_t getfilesize(const std::string& filename, WinResult* result) {
        HANDLE hFile = OpenFile(filename, GENERIC_READ, FILE_SHARE_READ,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE) {
            if (result != nullptr) *result = WinResult::FILE_FAILURE_CREATEFILEA;
            return 0;
        }

        LARGE_INTEGER fileSize{};
        const BOOL sizeOK = GetFileSizeEx(hFile, &fileSize);
        CloseHandle(hFile);
        if (!sizeOK || fileSize.QuadPart <= 0 ||
            static_cast<unsigned long long>(fileSize.QuadPart) > UINT32_MAX) {
            if (result != nullptr) *result = WinResult::FILE_WRONG_SIZE;
            return 0;
        }

        if (result != nullptr) *result = WinResult::FILE_SUCES;
        return static_cast<uint32_t>(fileSize.QuadPart);
    }

    std::string NwxReadFile(const std::string& filename, WinResult* result) {
        HANDLE hFile = OpenFile(filename, GENERIC_READ, FILE_SHARE_READ,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE) {
            if (result) *result = WinResult::FILE_FAILURE_CREATEFILEA;
            return {};
        }

        LARGE_INTEGER fileSize{};
        if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart < 0 ||
            static_cast<unsigned long long>(fileSize.QuadPart) > MAXDWORD) {
            CloseHandle(hFile);
            if (result) *result = WinResult::FILE_WRONG_SIZE;
            return {};
        }

        std::string buffer(static_cast<size_t>(fileSize.QuadPart), '\0');
        DWORD bytesRead = 0;
        const BOOL readOK = buffer.empty() ||
            ReadFile(hFile, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, nullptr);
        CloseHandle(hFile);

        if (!readOK || bytesRead != buffer.size()) {
            if (result) *result = WinResult::FILE_READ_FAILURE;
            return {};
        }
    
        if (result) *result = WinResult::FILE_SUCES; // Keep the existing enum name for API compatibility.
        return buffer;
    }


    bool NwxWriteFile(const std::string& filename, const void* data, size_t size) {
        if ((data == nullptr && size != 0) || size > MAXDWORD) return false;

        HANDLE hFile = OpenFile(filename, GENERIC_WRITE, 0, nullptr,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE) {
            LOG_ERR("Nie mozna utworzyc pliku do zapisu: " + filename);
            return false;
        }

        DWORD bytesWritten = 0;
        const BOOL writeOK = size == 0 ||
            WriteFile(hFile, data, static_cast<DWORD>(size), &bytesWritten, nullptr);
        CloseHandle(hFile);
        return writeOK && bytesWritten == size;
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

    void NwxPollEvents() {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                windowshuldclose = true;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        // WindowProc only enqueues events; callbacks run after message routing.
        ::DispatchPendingEvents();
    }

    // Threads aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:

    HANDLE NwxCreateThread(DWORD& id, void* func, LPVOID data, WinResult* result){

        HANDLE Thread = CreateThread(
            NULL,                   // security attributes (default)
            0,                      // stack size (1mb defult)
            reinterpret_cast<LPTHREAD_START_ROUTINE>(func),
            data,                   // arg
            0,
            &id
        );

        if (Thread == NULL) {
            if(result != nullptr){
                *result = WinResult::THREAD_FAILURE_CREATE;
            }else{
                // LOG_OUT
            }
        }

        return Thread;
    }

    void NwxWaitforThread(HANDLE Thread, int time){
        WaitForSingleObject(Thread, time);
    }

    bool NwxCloseThread(HANDLE Thread){
        return CloseHandle(Thread);
    }

    void NwxThreadEnterCS(LPCRITICAL_SECTION data){
        EnterCriticalSection(data);
    }

    void NwxThreadLeaveCS(LPCRITICAL_SECTION data){
        LeaveCriticalSection(data);
    }

    int NwxSetIdealCoreToThread(HANDLE Thread, int coreIndex){
        return SetThreadIdealProcessor(Thread, coreIndex);
    }

    HANDLE NwxGetCurrentThread(){
        return GetCurrentThread();
    }

#ifndef BPP_HUD_EDITOR_STANDALONE
extern "C" {
    void iboxImpl(Rect* rect, int8_t type);
    void iboxClearImpl();
    void setMinWindowSizeImpl(uint32_t width, uint32_t height);

    void ibox(Rect* rect, int8_t type) {
        iboxImpl(rect, type);
    }

    void iboxClear() {
        iboxClearImpl();
    }

    void NwxSetMinWindowSize(uint32_t width, uint32_t height) {
        setMinWindowSizeImpl(width, height);
    }
}

#endif // BPP_HUD_EDITOR_STANDALONE
