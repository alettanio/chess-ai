#pragma once
#include "Core/Systems/Memory.hpp"
#include "PWidget/Pannels.hpp"
#include "Slate/Animation.hpp"
#include <functional>
#include <string>

namespace BPP::Slate {
enum class ENotification : uint8_t { Info, Success, Warning, Error, Progress };
struct FNotificationInfo {
    std::string Text, SubText;
    ENotification Kind = ENotification::Info;
    float Duration = 4;                 ///< Seconds; 0 keeps the message until it is closed.
    float Progress = -1;                ///< 0 to 1 draws a bar.
    std::string ActionText;             ///< Button inside the message.
    std::function<void()> Action;
};

/** @brief Messages in the lower right corner (Unreal FSlateNotificationManager). */
class SLATE_API FNotificationManager {
public:
    static FNotificationManager& Get();
    ~FNotificationManager();
    FHandle Add(FNotificationInfo info);
    FHandle Add(const std::string& text, ENotification kind = ENotification::Info) { FNotificationInfo info; info.Text = text; info.Kind = kind; return Add(std::move(info)); }
    /** @brief Null after the message disappeared. */
    FNotificationInfo* Find(FHandle handle);
    /** @brief Update a progress message. */
    void SetProgress(FHandle handle, float progress, const std::string& subText = {});
    /** @brief End a progress message with a result that disappears by itself. */
    void Complete(FHandle handle, bool success, const std::string& text = {});
    void Close(FHandle handle);
    void Tick(float seconds);
    size_t Num() const { return items.Num(); }
    /** Distance from the window corner, for example to leave room for a status bar. */
    FVector2D Offset{12, 36};

    struct Item { FNotificationInfo info; FSpring shown, position; float age = 0; bool closing = false; uint64_t order = 0; };
    /** @brief Oldest first. */
    std::vector<std::pair<FHandle, Item*>> Sorted();
    static constexpr float Width = 320;
    static float Height(const Item& item);
private:
    FNotificationManager();
    struct Layer;
    std::unique_ptr<Layer> layer;
    TPool<Item> items;
    uint64_t order = 0;
};
}
