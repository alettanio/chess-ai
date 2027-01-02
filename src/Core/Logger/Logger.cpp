#ifndef NDEBUG

#include "Core/Logger/Logger.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>

namespace BPP::logger {
    static HANDLE g_file_handle = INVALID_HANDLE_VALUE;
    static HANDLE g_heap_handle = NULL;
    static char*  g_log_buffer  = nullptr;
    static size_t g_buffer_idx  = 0;
    const size_t  BUFFER_SIZE   = 3000;

    // --- Win32-only helper for writing to the console ---
    static void writeConsole(const char* data, size_t len, bool isError) {
        if (!data || len == 0) return;

        HANDLE h = GetStdHandle(isError ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
        if (h == NULL || h == INVALID_HANDLE_VALUE) return;

        DWORD written = 0;
        WriteFile(h, data, static_cast<DWORD>(len), &written, NULL);
    }

    // --- Safely append one character to the log buffer ---
    static void appendCharToBuffer(char value) {
        if (g_buffer_idx >= BUFFER_SIZE) {
            DWORD written = 0;
            WriteFile(g_file_handle, g_log_buffer, static_cast<DWORD>(g_buffer_idx), &written, NULL);
            g_buffer_idx = 0;
            SecureZeroMemory(g_log_buffer, BUFFER_SIZE);
        }
        g_log_buffer[g_buffer_idx++] = value;
    }

    // Only the old runtime names and their numeric PID suffixes belong to us.
    static bool legacyLog(std::string_view name) {
        for (std::string_view base : {"bpp-engine.log", "bpp-game.log", "game.log"}) {
            if (name == base) return true;
            if (name.size() <= base.size() + 5 || name.substr(0, base.size()) != base ||
                name[base.size()] != '.' || name.substr(name.size() - 4) != ".log") continue;
            auto pid = name.substr(base.size() + 1, name.size() - base.size() - 5);
            return pid.find_first_not_of("0123456789") == std::string_view::npos;
        }
        return false;
    }

    static void cleanLegacyLogs() {
        WIN32_FIND_DATAA file{};
        HANDLE search = FindFirstFileA("*.log", &file);
        if (search == INVALID_HANDLE_VALUE) return;
        std::string newest;
        FILETIME time{};
        const bool migrate = GetFileAttributesA("previous.log") == INVALID_FILE_ATTRIBUTES;
        do {
            if (file.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            if (!legacyLog(file.cFileName)) continue;
            if (migrate && CompareFileTime(&file.ftLastWriteTime, &time) > 0) {
                if (!newest.empty()) DeleteFileA(newest.c_str());
                newest = file.cFileName;
                time = file.ftLastWriteTime;
            } else DeleteFileA(file.cFileName);
        } while (FindNextFileA(search, &file));
        FindClose(search);
        if (!newest.empty() && CopyFileA(newest.c_str(), "previous.log", TRUE)) DeleteFileA(newest.c_str());
    }

    void initlogger(const char* filename) {
        if (std::string_view(filename) == "latest.log") {
            // While another process has the session open, rename is denied and
            // both processes append to the same file without sharing a seek offset.
            MoveFileExA(filename, "previous.log", MOVEFILE_REPLACE_EXISTING);
            g_file_handle = CreateFileA(filename, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (g_file_handle != INVALID_HANDLE_VALUE) cleanLegacyLogs();
        } else {
            g_file_handle = CreateFileA(filename, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
        if(g_file_handle==INVALID_HANDLE_VALUE){
            OutputDebugStringA("BPP: log file unavailable. Using console output.\n");
        }

        g_heap_handle = GetProcessHeap();
        g_log_buffer = static_cast<char*>(HeapAlloc(g_heap_handle, HEAP_ZERO_MEMORY, BUFFER_SIZE));
        g_buffer_idx = 0;
    }

    void destroylogger() {
        if (g_file_handle != INVALID_HANDLE_VALUE && g_buffer_idx > 0) {
            DWORD written = 0;
            WriteFile(g_file_handle, g_log_buffer, static_cast<DWORD>(g_buffer_idx), &written, NULL);
        }
        if (g_log_buffer && g_heap_handle) {
            HeapFree(g_heap_handle, 0, g_log_buffer);
            g_log_buffer = nullptr;
        }
        if (g_file_handle != INVALID_HANDLE_VALUE) {
            CloseHandle(g_file_handle);
            g_file_handle = INVALID_HANDLE_VALUE;
        }
    }

    static void parser(std::string_view fmt, std::initializer_list<Arg> args) {
        auto arg_it = args.begin();

        for (size_t i = 0; i < fmt.size(); ++i) {
            if (arg_it != args.end()) {
                if (i + 4 <= fmt.size() && fmt.substr(i, 4) == "%i32") {
                    if (arg_it->type == Arg::Type::INT32 || arg_it->type == Arg::Type::UINT32) {
                        char tmp[32];
                        const int len = snprintf(tmp, sizeof(tmp), "%d", arg_it->i32_val);
                        for (int j = 0; j < len; ++j) appendCharToBuffer(tmp[j]);
                    }
                    ++arg_it;
                    i += 3;
                    continue;
                }
                if (i + 2 <= fmt.size() && fmt.substr(i, 2) == "%s") {
                    if (arg_it->type == Arg::Type::STR && arg_it->s_val) {
                        for (size_t j = 0; arg_it->s_val[j] != '\0'; ++j) appendCharToBuffer(arg_it->s_val[j]);
                    }
                    ++arg_it;
                    ++i;
                    continue;
                }
                if (i + 2 <= fmt.size() && fmt.substr(i, 2) == "%b") {
                    if (arg_it->type == Arg::Type::BOOL) {
                        const char* value = arg_it->b_val ? "true" : "false";
                        for (size_t j = 0; value[j] != '\0'; ++j) appendCharToBuffer(value[j]);
                    }
                    ++arg_it;
                    ++i;
                    continue;
                }
                if (i + 2 <= fmt.size() && fmt.substr(i, 2) == "%%") {
                    char tmp[32];
                    const int len = snprintf(tmp, sizeof(tmp), "0x%llX",
                                             static_cast<unsigned long long>(arg_it->hex_val));
                    for (int j = 0; j < len; ++j) appendCharToBuffer(tmp[j]);
                    ++arg_it;
                    ++i;
                    continue;
                }
            }
            appendCharToBuffer(fmt[i]);
        }
    }

    // --- Append a " (file:line) " source location to the buffer ---
    static void appendSourceLocation(const char* file, int line) {
        appendCharToBuffer('(');
        for (size_t i = 0; file[i] != '\0'; ++i) appendCharToBuffer(file[i]);
        appendCharToBuffer(':');
        char tmp[16];
        int len = snprintf(tmp, sizeof(tmp), "%d", line);
        for (int i = 0; i < len; ++i) appendCharToBuffer(tmp[i]);
        appendCharToBuffer(')');
        appendCharToBuffer(' ');
    }

    static void appendCString(const char* text) {
        for (size_t i = 0; text[i] != '\0'; ++i) appendCharToBuffer(text[i]);
    }

    // --- STANDALONE LOGGER OUT ---
    void out(std::string_view fmt, bool write, std::initializer_list<Arg> args) {
        if (!g_log_buffer) return;

        const size_t msgStart = g_buffer_idx;

        appendCString("[LOG] ");
        parser(fmt, args);
        appendCharToBuffer('\n');

        // Always write the complete current message to the console.
        writeConsole(g_log_buffer + msgStart, g_buffer_idx - msgStart, false);

        // Flush the file only when requested.
        if (write && g_file_handle != INVALID_HANDLE_VALUE && g_buffer_idx > 0) {
            DWORD written = 0;
            WriteFile(g_file_handle, g_log_buffer, static_cast<DWORD>(g_buffer_idx), &written, NULL);
            g_buffer_idx = 0;
            SecureZeroMemory(g_log_buffer, BUFFER_SIZE);
        }
    }

    // --- STANDALONE LOGGER WARN ---
    void warn(std::string_view fmt, bool write, const char* file, int line, std::initializer_list<Arg> args) {
        if (!g_log_buffer) return;

        const size_t msgStart = g_buffer_idx;

        appendCString("[WARN] ");
        appendSourceLocation(file, line);
        parser(fmt, args);
        appendCharToBuffer('\n');

        // Always write warnings to the console.
        writeConsole(g_log_buffer + msgStart, g_buffer_idx - msgStart, false);

        // Flush the file only when requested.
        if (write && g_file_handle != INVALID_HANDLE_VALUE && g_buffer_idx > 0) {
            DWORD written = 0;
            WriteFile(g_file_handle, g_log_buffer, static_cast<DWORD>(g_buffer_idx), &written, NULL);
            g_buffer_idx = 0;
            SecureZeroMemory(g_log_buffer, BUFFER_SIZE);
        }
    }

    // --- STANDALONE LOGGER ERR ---
    void err(std::string_view fmt, const char* file, int line, std::initializer_list<Arg> args) {
        if (!g_log_buffer) return;

        const size_t msgStart = g_buffer_idx;

        appendCString("[ERROR] ");
        appendSourceLocation(file, line);
        parser(fmt, args);
        appendCharToBuffer('\n');

        // Always write errors to stderr.
        writeConsole(g_log_buffer + msgStart, g_buffer_idx - msgStart, true);

        // Errors are always flushed to the log file.
        if (g_file_handle != INVALID_HANDLE_VALUE && g_buffer_idx > 0) {
            DWORD written = 0;
            WriteFile(g_file_handle, g_log_buffer, static_cast<DWORD>(g_buffer_idx), &written, NULL);
            g_buffer_idx = 0;
            SecureZeroMemory(g_log_buffer, BUFFER_SIZE);
        }

        OutputDebugStringA("BPP: error recorded in the engine log.\n");
    }
}

#endif
