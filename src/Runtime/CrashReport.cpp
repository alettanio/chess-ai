#include "Runtime/CrashReport.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Core/Systems/Console.hpp"
#include "Gameplay/World.hpp"
#include <cxxabi.h>
#include <dbghelp.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>
namespace fs = std::filesystem;

namespace {
TConsoleVariable<float> CVarScriptLimit("s.ScriptTimeLimit", 8.f, "Seconds after which a script that does not come back is reported. 0 never asks", ConsoleSave, 0, 600);
std::string programName = "Program";
std::atomic<bool> written{false};

/** Functions of a DLL or program, read from the symbol table that the linker leaves in the file. */
struct FSymbols {
    struct FEntry { uint32_t address, name; };
    std::vector<FEntry> entries;
    std::string names;
    explicit FSymbols(const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if (!in.read(reinterpret_cast<char*>(&dos), sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || !in.seekg(dos.e_lfanew) || !in.read(reinterpret_cast<char*>(&nt), sizeof nt) || !nt.FileHeader.PointerToSymbolTable) return;
        std::vector<IMAGE_SECTION_HEADER> sections(nt.FileHeader.NumberOfSections);
        in.seekg(std::streamoff(dos.e_lfanew) + std::streamoff(offsetof(IMAGE_NT_HEADERS64, OptionalHeader)) + nt.FileHeader.SizeOfOptionalHeader);
        in.read(reinterpret_cast<char*>(sections.data()), std::streamsize(sections.size() * sizeof(IMAGE_SECTION_HEADER)));
        const uint32_t count = nt.FileHeader.NumberOfSymbols;
        if (!in || count > 4000000) return;
        std::vector<char> table(size_t(count) * 18);
        in.seekg(nt.FileHeader.PointerToSymbolTable);
        uint32_t size = 0;
        if (!in.read(table.data(), std::streamsize(table.size())) || !in.read(reinterpret_cast<char*>(&size), 4) || size > 256u * 1024 * 1024) return;
        names.resize(size);
        if (size > 4) in.read(&names[4], std::streamsize(size - 4));
        for (uint32_t i = 0; i < count; ++i) {
            const char* s = &table[size_t(i) * 18];
            uint32_t value;
            int16_t section;
            uint16_t type;
            std::memcpy(&value, s + 8, 4); std::memcpy(&section, s + 12, 2); std::memcpy(&type, s + 14, 2);
            i += uint8_t(s[17]);
            // 0x20 marks functions.
            if (type != 0x20 || section < 1 || size_t(section) > sections.size()) continue;
            uint32_t first, second;
            std::memcpy(&first, s, 4); std::memcpy(&second, s + 4, 4);
            if (first) { second = uint32_t(names.size()); names.append(s, strnlen(s, 8)); names += '\0'; }
            else if (second >= size) continue;
            entries.push_back({sections[size_t(section) - 1].VirtualAddress + value, second});
        }
        std::sort(entries.begin(), entries.end(), [](const FEntry& a, const FEntry& b) { return a.address < b.address; });
    }
    std::string Find(uint32_t address) const {
        auto found = std::upper_bound(entries.begin(), entries.end(), address, [](uint32_t a, const FEntry& e) { return a < e.address; });
        if (found == entries.begin()) return {};
        const char* name = &names[(--found)->name];
        int status = 0;
        char* clear = abi::__cxa_demangle(name, nullptr, nullptr, &status);
        std::string text = status == 0 && clear ? clear : name;
        std::free(clear);
        return text.size() > 200 ? text.substr(0, 200) + "..." : text;
    }
};
const FSymbols& SymbolsOf(const fs::path& path) {
    static std::mutex guard;
    static std::map<std::wstring, std::unique_ptr<FSymbols>> known;
    std::lock_guard<std::mutex> lock(guard);
    auto& entry = known[path.wstring()];
    if (!entry) entry = std::make_unique<FSymbols>(path);
    return *entry;
}
std::vector<std::string> Walk(CONTEXT context) {
    std::vector<const void*> places;
    for (int i = 0; i < 80 && context.Rip; ++i) {
        places.push_back(reinterpret_cast<const void*>(context.Rip));
        DWORD64 base = 0;
        if (auto* function = RtlLookupFunctionEntry(context.Rip, &base, nullptr)) {
            void* data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &data, &frame, nullptr);
        } else {
            // A function without a frame has its caller on top of the stack.
            MEMORY_BASIC_INFORMATION memory{};
            if (!VirtualQuery(reinterpret_cast<const void*>(context.Rsp), &memory, sizeof memory) || memory.State != MEM_COMMIT || (memory.Protect & (PAGE_NOACCESS | PAGE_GUARD))) break;
            context.Rip = *reinterpret_cast<const DWORD64*>(context.Rsp);
            context.Rsp += 8;
        }
    }
    std::vector<std::string> lines;
    for (const auto* place : places) lines.push_back(DescribeAddress(place));
    return lines;
}
LONG WINAPI OnException(EXCEPTION_POINTERS* info) {
    const auto& record = *info->ExceptionRecord;
    const char* meaning = record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION ? "Access to memory that does not belong to the program" : record.ExceptionCode == EXCEPTION_STACK_OVERFLOW ? "A function calls itself without an end" : record.ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO ? "Division by zero" : record.ExceptionCode == EXCEPTION_ILLEGAL_INSTRUCTION ? "The processor does not know an instruction" : "Windows exception";
    char text[160];
    std::snprintf(text, sizeof text, "%s (%08lx)", meaning, record.ExceptionCode);
    std::string reason = text;
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters > 1) { std::snprintf(text, sizeof text, ", %s %p", record.ExceptionInformation[0] ? "writing to" : "reading from", reinterpret_cast<void*>(record.ExceptionInformation[1])); reason += text; }
    WriteCrashReport(reason, info);
    return EXCEPTION_CONTINUE_SEARCH;
}
void OnAbort(int) {
    std::string reason = "The program gave up";
    if (const auto current = std::current_exception()) { try { std::rethrow_exception(current); } catch (const std::exception& e) { reason = std::string("Nobody caught: ") + e.what(); } catch (...) { reason = "Nobody caught an unknown exception"; } }
    else reason += ", for example because a thread was still running";
    WriteCrashReport(reason);
}
/** Debuggers open this file. It is made without loading anything into the broken program before it is needed. */
void WriteDump(const fs::path& path, EXCEPTION_POINTERS* exception) {
    const auto library = LoadLibraryW(L"dbghelp.dll");
    const auto write = library ? reinterpret_cast<decltype(&MiniDumpWriteDump)>(reinterpret_cast<void*>(GetProcAddress(library, "MiniDumpWriteDump"))) : nullptr;
    if (!write) return;
    const auto file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), exception, FALSE};
    write(GetCurrentProcess(), GetCurrentProcessId(), file, MINIDUMP_TYPE(MiniDumpWithDataSegs | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules), exception ? &info : nullptr, nullptr, nullptr);
    CloseHandle(file);
}
}
std::string DescribeAddress(const void* address) {
    HMODULE module = nullptr;
    char text[64];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(address), &module)) { std::snprintf(text, sizeof text, "%p", address); return text; }
    wchar_t name[MAX_PATH]{};
    GetModuleFileNameW(module, name, MAX_PATH);
    const fs::path path(name);
    const auto offset = static_cast<const char*>(address) - reinterpret_cast<const char*>(module);
    std::snprintf(text, sizeof text, "+0x%llx", static_cast<unsigned long long>(offset));
    auto line = path.filename().u8string() + text;
    if (const auto function = SymbolsOf(path).Find(uint32_t(offset)); !function.empty()) line += "  " + function;
    return line;
}
std::vector<std::string> DescribeStack(HANDLE thread) {
    CONTEXT context{};
    context.ContextFlags = CONTEXT_FULL;
    if (!thread || GetThreadId(thread) == GetCurrentThreadId()) { RtlCaptureContext(&context); return Walk(context); }
    if (SuspendThread(thread) == DWORD(-1)) return {};
    // Only addresses are collected while the thread stands still. It may hold a lock that looking up names needs.
    std::vector<const void*> places;
    if (GetThreadContext(thread, &context)) for (int i = 0; i < 80 && context.Rip; ++i) {
        places.push_back(reinterpret_cast<const void*>(context.Rip));
        DWORD64 base = 0;
        auto* function = RtlLookupFunctionEntry(context.Rip, &base, nullptr);
        if (!function) break;
        void* data = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &data, &frame, nullptr);
    }
    ResumeThread(thread);
    std::vector<std::string> lines;
    for (const auto* place : places) lines.push_back(DescribeAddress(place));
    return lines;
}
static std::string WriteReport(const char* kind, const std::string& reason, const std::vector<std::string>& stack, EXCEPTION_POINTERS* exception, bool dump) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    char name[80];
    std::snprintf(name, sizeof name, "%s %04u-%02u-%02u %02u-%02u-%02u.txt", kind, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    const auto path = fs::absolute(fs::u8path(FProject::Get().Saved(name)));
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    std::ofstream out(path);
    out << programName << "\n" << reason << "\n";
    if (const auto* script = UWorld::RunningScript()) out << "Running script: " << script << "\n";
    out << "\n";
    for (const auto& line : stack) out << line << "\n";
    out.flush();
    LOG_ERR(reason + ". See " + path.u8string());
    if (dump) WriteDump(fs::path(path).replace_extension(".dmp"), exception);
    return out ? path.u8string() : std::string();
}
std::string WriteCrashReport(const std::string& reason, EXCEPTION_POINTERS* exception) {
    // One crash often causes others. Only the first one tells something.
    if (written.exchange(true)) return {};
    return WriteReport("Crash", reason, exception ? Walk(*exception->ContextRecord) : DescribeStack(), exception, true);
}
bool RestartProgram() {
    const auto now = GetTickCount64();
    wchar_t last[32]{};
    if (GetEnvironmentVariableW(L"BPP_RESTARTED", last, 32) && now - std::wcstoull(last, nullptr, 10) < 60000) return false;
    SetEnvironmentVariableW(L"BPP_RESTARTED", std::to_wstring(now).c_str());
    std::wstring command = GetCommandLineW();
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return false;
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
void InstallCrashReport(const std::string& program) {
    programName = program;
    SetUnhandledExceptionFilter(OnException);
    // Room for the report when the stack is full.
    ULONG reserve = 64 * 1024;
    SetThreadStackGuarantee(&reserve);
    // Every module may have its own C++ library, but all of them end in the same abort().
    std::signal(SIGABRT, OnAbort);
}

// ---- Scripts without an end ------------------------------------------------
struct FScriptWatch::FState {
    std::thread thread;
    std::mutex guard;
    std::condition_variable wake;
    bool stop = false;
    HANDLE main = nullptr;
};
FScriptWatch::FScriptWatch() : state(new FState) {
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &state->main, THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
    state->thread = std::thread([s = state] {
        uint64_t seen = 0;
        auto since = std::chrono::steady_clock::now();
        bool asked = false;
        std::unique_lock<std::mutex> lock(s->guard);
        while (!s->wake.wait_for(lock, std::chrono::milliseconds(250), [s] { return s->stop; })) {
            const auto call = UWorld::ScriptCall();
            const auto now = std::chrono::steady_clock::now();
            // Every call has its own number, and it is 0 between them.
            if (!call || call != seen) { seen = call; since = now; asked = false; continue; }
            const float limit = *CVarScriptLimit, time = std::chrono::duration<float>(now - since).count();
            if (limit <= 0 || time < limit || asked || IsDebuggerPresent()) continue;
            asked = true;
            const auto* script = UWorld::RunningScript();
            char seconds[32];
            std::snprintf(seconds, sizeof seconds, "%.0f", double(time));
            const auto reason = std::string("The script ") + (script ? script : "of the game") + " has been running for " + seconds + " seconds";
            const auto report = WriteReport("Script", reason, DescribeStack(s->main), nullptr, false);
            lock.unlock();
            const auto text = reason + " without coming back. Probably a loop has no end.\n\nReport: " + report + "\n\nYes waits longer. No ends the program.";
            const bool wait = MessageBoxW(nullptr, fs::u8path(text).c_str(), L"Script without an end", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST) != IDNO;
            if (!wait) TerminateProcess(GetCurrentProcess(), 3);
            lock.lock();
            since = std::chrono::steady_clock::now();
            asked = false;
        }
    });
}
FScriptWatch::~FScriptWatch() {
    { std::lock_guard<std::mutex> lock(state->guard); state->stop = true; }
    state->wake.notify_all();
    state->thread.join();
    if (state->main) CloseHandle(state->main);
    delete state;
}
