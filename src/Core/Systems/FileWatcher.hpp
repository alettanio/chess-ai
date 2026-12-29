#pragma once
#include <functional>
#include <memory>
#include <string>

#ifndef BPP_CORE
#ifdef BPP_CORE_EXPORTS
#define BPP_CORE __declspec(dllexport)
#else
#define BPP_CORE __declspec(dllimport)
#endif
#endif

/**
 * @brief Reports files changed inside a folder.
 * Windows sends the changes, so nothing is scanned. Call Poll on the thread that should receive the callback.
 */
class BPP_CORE FFileWatcher {
public:
    /** @param changed Receives the path relative to the folder, with forward slashes. */
    FFileWatcher(const std::string& folder, std::function<void(const std::string&)> changed, bool recursive = true);
    ~FFileWatcher();
    FFileWatcher(const FFileWatcher&) = delete;
    FFileWatcher& operator=(const FFileWatcher&) = delete;
    bool IsValid() const;
    /**
     * @brief Deliver changes that are complete.
     * Programs save a file in several steps, so a path is reported once it was quiet for 150 ms.
     */
    void Poll();
private:
    struct Data;
    std::unique_ptr<Data> data;
};
