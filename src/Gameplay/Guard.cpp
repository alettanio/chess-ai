#include "Gameplay/Guard.hpp"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <exception>

namespace BPP::Gameplay {
namespace {
// Every thread has its own, because ParallelTick runs on several at once.
thread_local void* s_Return[5];
thread_local volatile bool s_Active = false;
thread_local char s_Reason[160];

[[noreturn]] void Recover() { __builtin_longjmp(s_Return, 1); }

LONG CALLBACK Handle(EXCEPTION_POINTERS* info) {
    if (!s_Active) return EXCEPTION_CONTINUE_SEARCH;
    const auto* record = info->ExceptionRecord;
    switch (record->ExceptionCode) {
        case EXCEPTION_ACCESS_VIOLATION: {
            const auto address = record->NumberParameters > 1 ? record->ExceptionInformation[1] : 0;
            const char* what = record->NumberParameters && record->ExceptionInformation[0] == 1 ? "writing" : "reading";
            if (address < 65536) std::snprintf(s_Reason, sizeof s_Reason, "a null pointer was used (%s address 0x%llX)", what, static_cast<unsigned long long>(address));
            else std::snprintf(s_Reason, sizeof s_Reason, "wrong memory access (%s address 0x%llX)", what, static_cast<unsigned long long>(address));
            break;
        }
        case EXCEPTION_INT_DIVIDE_BY_ZERO: std::strcpy(s_Reason, "division by zero"); break;
        case EXCEPTION_ILLEGAL_INSTRUCTION: std::strcpy(s_Reason, "a function without a return value ended, or damaged code was run"); break;
        default: return EXCEPTION_CONTINUE_SEARCH;
    }
    s_Active = false;
    // Continue in Recover() as if it had been called: the stack has to be off by 8 at the start of a function.
    info->ContextRecord->Rsp = (info->ContextRecord->Rsp & ~DWORD64(15)) - 8;
    info->ContextRecord->Rip = reinterpret_cast<DWORD64>(&Recover);
    return EXCEPTION_CONTINUE_EXECUTION;
}
/** @brief Returns false after a hardware exception. Kept apart, because no object of this function may need a destructor. */
__attribute__((noinline)) bool Enter(const std::function<void()>* run) {
    if (__builtin_setjmp(s_Return)) return false;
    s_Active = true;
    (*run)();
    s_Active = false;
    return true;
}
}
std::string RunGuarded(const std::function<void()>& run) {
    static const auto handler = AddVectoredExceptionHandler(1, Handle);
    (void)handler;
    // A script may call another one, for example through SpawnActor.
    void* previous[5];
    std::memcpy(previous, s_Return, sizeof previous);
    const bool active = s_Active;
    std::string reason;
    try { if (!Enter(&run)) reason = s_Reason; }
    catch (const std::exception& e) { reason = std::string("exception: ") + e.what(); }
    catch (...) { reason = "unknown exception"; }
    std::memcpy(s_Return, previous, sizeof previous);
    s_Active = active;
    return reason;
}
}
