#pragma once
#include <string>
#include <vector>
#include <windows.h>

/**
 * @brief From now on a crash leaves two files in the Saved folder of the project: a text with the reason and the names of
 * the functions that were running, and a .dmp for a debugger.
 */
void InstallCrashReport(const std::string& program);
/** @brief The same text for an error that the program has noticed itself. Returns its path, or nothing. */
std::string WriteCrashReport(const std::string& reason, EXCEPTION_POINTERS* exception = nullptr);
/** @brief Start this program again with the same arguments. False when it was restarted less than a minute ago, so it never repeats forever. */
bool RestartProgram();
/** @brief "Engine.dll+0x1234  BppEngine::beginFrame(...)". The name needs the symbols that the compiler leaves in the file. */
std::string DescribeAddress(const void* address);
/** @brief Functions of a thread, the innermost first. Another thread is stopped for a moment. */
std::vector<std::string> DescribeStack(HANDLE thread = nullptr);

/**
 * @brief Notices scripts that never come back. C++ cannot be stopped from outside, so the person decides: wait, or end the
 * program. A report with the running function is written in both cases.
 */
class FScriptWatch {
public:
    /** @param main Thread that runs the scripts, usually the calling one. */
    FScriptWatch();
    ~FScriptWatch();
    FScriptWatch(const FScriptWatch&) = delete;
    FScriptWatch& operator=(const FScriptWatch&) = delete;
private:
    struct FState;
    FState* state;
};
