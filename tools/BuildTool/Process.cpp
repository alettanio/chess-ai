#include "BuildTool/Process.hpp"
#include "Common/Files.hpp"
#include <chrono>
#include <thread>

namespace ubt {
namespace {
std::wstring Wide(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring out(size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), size);
    return out;
}
struct Handle {
    HANDLE value = nullptr;
    ~Handle() { Close(); }
    void Close() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); value = nullptr; }
};
HANDLE JobObject() {
    static HANDLE job = [] {
        HANDLE handle = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (handle) SetInformationJobObject(handle, JobObjectExtendedLimitInformation, &info, sizeof info);
        return handle;
    }();
    return job;
}
}

std::string QuoteArgument(const std::string& argument) {
    if (!argument.empty() && argument.find_first_of(" \t\"") == std::string::npos) return argument;
    std::string out = "\"";
    size_t slashes = 0;
    for (char c : argument) {
        if (c == '\\') { ++slashes; continue; }
        out.append(c == '"' ? slashes * 2 + 1 : slashes, '\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, '\\');
    return out + "\"";
}
std::string JoinCommand(const std::vector<std::string>& arguments) {
    std::string command;
    for (const auto& argument : arguments) command += (command.empty() ? "" : " ") + QuoteArgument(argument);
    return command;
}

ProcessResult RunProcess(const std::vector<std::string>& arguments, const std::string& folder, bool inherit, unsigned timeoutSeconds) {
    ProcessResult result;
    const auto started = std::chrono::steady_clock::now();
    Handle read, write;
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof startup;
    std::vector<char> attributes;
    HANDLE inherited[1]{};
    if (!inherit) {
        SECURITY_ATTRIBUTES security{sizeof security, nullptr, TRUE};
        if (!CreatePipe(&read.value, &write.value, &security, 1 << 16)) throw std::runtime_error("Cannot create a pipe");
        SetHandleInformation(read.value, HANDLE_FLAG_INHERIT, 0);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = write.value;
        // Pass only this pipe. Otherwise a parallel child keeps it open and reading never ends.
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        attributes.resize(size);
        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        inherited[0] = write.value;
        if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size) ||
            !UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof inherited, nullptr, nullptr))
            throw std::runtime_error("Cannot prepare process attributes");
    }
    auto command = Wide(JoinCommand(arguments));
    const auto directory = Wide(folder);
    PROCESS_INFORMATION process{};
    const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, !inherit,
        CREATE_SUSPENDED | (inherit ? 0 : EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW), nullptr,
        directory.empty() ? nullptr : directory.c_str(), &startup.StartupInfo, &process);
    if (startup.lpAttributeList) DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!ok) {
        result.output = "Cannot start " + (arguments.empty() ? std::string("process") : arguments[0]) + " (Windows error " + std::to_string(GetLastError()) + ")\n";
        return result;
    }
    Handle child{process.hProcess}, thread{process.hThread};
    // A program started with "run" may outlive the build tool on purpose.
    if (!inherit && JobObject()) AssignProcessToJobObject(JobObject(), child.value);
    ResumeThread(thread.value);
    write.Close();
    std::thread watchdog;
    Handle finished{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (timeoutSeconds) watchdog = std::thread([&] {
        if (WaitForSingleObject(finished.value, timeoutSeconds * 1000) == WAIT_TIMEOUT) {
            result.timedOut = true;
            TerminateProcess(child.value, 124);
        }
    });
    if (!inherit) {
        char buffer[8192];
        DWORD count = 0;
        while (ReadFile(read.value, buffer, sizeof buffer, &count, nullptr) && count) result.output.append(buffer, count);
    }
    WaitForSingleObject(child.value, INFINITE);
    SetEvent(finished.value);
    if (watchdog.joinable()) watchdog.join();
    DWORD code = 1;
    GetExitCodeProcess(child.value, &code);
    result.code = int(code);
    result.output.erase(std::remove(result.output.begin(), result.output.end(), '\r'), result.output.end());
    result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return result;
}

std::string FindProgram(const std::string& name) {
    wchar_t buffer[32768];
    if (!SearchPathW(nullptr, Wide(name).c_str(), L".exe", 32768, buffer, nullptr)) return {};
    return tool::fs::path(buffer).generic_string();
}
void AddKnownToolFolders(const std::vector<std::string>& folders) {
    std::wstring path(32768, L'\0');
    path.resize(GetEnvironmentVariableW(L"PATH", path.data(), DWORD(path.size())));
    bool changed = false;
    for (const auto& folder : folders) {
        if (folder.empty() || !tool::fs::is_directory(folder)) continue;
        path += L";" + tool::fs::path(folder).make_preferred().wstring();
        changed = true;
    }
    if (changed) SetEnvironmentVariableW(L"PATH", path.c_str());
}
}
