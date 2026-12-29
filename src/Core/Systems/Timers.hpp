#pragma once
#include "Core/Systems/Memory.hpp"
#include <functional>
#include <vector>

#ifndef BPP_CORE
#ifdef BPP_CORE_EXPORTS
#define BPP_CORE __declspec(dllexport)
#else
#define BPP_CORE __declspec(dllimport)
#endif
#endif

using FTimerHandle = FHandle;

/** @brief Delayed and repeated calls on the main thread, similar to the timer manager in Unreal Engine. */
class BPP_CORE FTimerManager {
public:
    static FTimerManager& Get();
    /**
     * @brief Call a function after some seconds.
     * @param rate Seconds between calls.
     * @param loop Repeat until ClearTimer.
     * @param firstDelay Seconds to the first call. A negative value uses rate.
     */
    FTimerHandle SetTimer(std::function<void()> callback, double rate, bool loop = false, double firstDelay = -1);
    template<class T> FTimerHandle SetTimer(T* object, void (T::*method)(), double rate, bool loop = false, double firstDelay = -1) {
        return SetTimer([object, method] { (object->*method)(); }, rate, loop, firstDelay);
    }
    FTimerHandle SetTimerForNextTick(std::function<void()> callback) { return SetTimer(std::move(callback), 0, false, 0); }
    /** @brief Stop a timer and reset the handle. Safe inside its own callback. */
    void ClearTimer(FTimerHandle& handle);
    void PauseTimer(FTimerHandle handle);
    void UnPauseTimer(FTimerHandle handle);
    bool IsTimerActive(FTimerHandle handle) const;
    /** @brief Seconds until the next call, or -1. */
    double GetTimerRemaining(FTimerHandle handle) const;
    /** @brief Advance time and run timers that are due. Late loops catch up, but at most 8 calls per tick. */
    void Tick(double seconds);
    size_t Num() const { return timers.Num(); }
    void Clear();
private:
    struct Timer { std::function<void()> callback; double rate = 0, due = 0, remaining = 0; bool loop = false, paused = false; uint64_t created = 0; };
    struct Entry { double due; uint64_t order; FTimerHandle handle; };
    TPool<Timer> timers;
    std::vector<Entry> heap;
    double now = 0;
    uint64_t order = 0, tick = 0;
    void Push(double due, FTimerHandle handle);
};
