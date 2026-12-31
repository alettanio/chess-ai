#include "Core/Systems/FileWatcher.hpp"
#include <windows.h>
#include <filesystem>
#include <map>
#include <vector>

struct FFileWatcher::Data {
    HANDLE folder = INVALID_HANDLE_VALUE, event = nullptr;
    OVERLAPPED overlapped{};
    alignas(DWORD) char buffer[32 * 1024];
    std::function<void(const std::string&)> changed;
    std::map<std::string, ULONGLONG> waiting;
    bool recursive = true, listening = false;

    void Listen() {
        overlapped = {};
        overlapped.hEvent = event;
        listening = ReadDirectoryChangesW(folder, buffer, sizeof buffer, recursive,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE, nullptr, &overlapped, nullptr) != 0;
    }
};
FFileWatcher::FFileWatcher(const std::string& folder, std::function<void(const std::string&)> changed, bool recursive) : data(new Data) {
    data->changed = std::move(changed);
    data->recursive = recursive;
    data->folder = CreateFileW(std::filesystem::u8path(folder).c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (data->folder == INVALID_HANDLE_VALUE) return;
    data->event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    data->Listen();
}
FFileWatcher::~FFileWatcher() {
    if (data->folder == INVALID_HANDLE_VALUE) return;
    if (data->listening) {
        // Windows writes into the buffer until the cancelled request has ended.
        CancelIoEx(data->folder, &data->overlapped);
        DWORD bytes = 0;
        GetOverlappedResult(data->folder, &data->overlapped, &bytes, TRUE);
    }
    CloseHandle(data->folder);
    CloseHandle(data->event);
}
bool FFileWatcher::IsValid() const { return data->listening; }
void FFileWatcher::Poll() {
    const auto now = GetTickCount64();
    DWORD bytes = 0;
    while (data->listening && GetOverlappedResult(data->folder, &data->overlapped, &bytes, FALSE)) {
        for (size_t offset = 0; bytes;) {
            const auto* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(data->buffer + offset);
            const std::wstring name(info->FileName, info->FileNameLength / sizeof(wchar_t));
            if (info->Action != FILE_ACTION_REMOVED && info->Action != FILE_ACTION_RENAMED_OLD_NAME) data->waiting[std::filesystem::path(name).generic_u8string()] = now;
            if (!info->NextEntryOffset) break;
            offset += info->NextEntryOffset;
        }
        ResetEvent(data->event);
        data->Listen();
    }
    std::vector<std::string> ready;
    for (auto it = data->waiting.begin(); it != data->waiting.end();) {
        if (now - it->second < 150) { ++it; continue; }
        ready.push_back(it->first);
        it = data->waiting.erase(it);
    }
    for (const auto& path : ready) data->changed(path);
}
