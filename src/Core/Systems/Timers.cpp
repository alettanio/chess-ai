#include "Core/Systems/Timers.hpp"
#include <algorithm>

namespace {
// The earliest entry is on top. Equal times keep the order in which the timers were set.
const auto Later = [](const auto& a, const auto& b) { return a.due != b.due ? a.due > b.due : a.order > b.order; };
}
FTimerManager& FTimerManager::Get() { static FTimerManager manager; return manager; }
void FTimerManager::Push(double due, FTimerHandle handle) {
    heap.push_back({due, ++order, handle});
    std::push_heap(heap.begin(), heap.end(), Later);
}
FTimerHandle FTimerManager::SetTimer(std::function<void()> callback, double rate, bool loop, double firstDelay) {
    if (!callback) return {};
    Timer timer;
    timer.callback = std::move(callback);
    timer.rate = std::max(0.0, rate);
    // A loop without a pause would never end inside one tick.
    if (loop) timer.rate = std::max(timer.rate, 1e-4);
    timer.loop = loop;
    timer.due = now + (firstDelay < 0 ? timer.rate : firstDelay);
    timer.created = tick;
    const double due = timer.due;
    const auto handle = timers.Add(std::move(timer));
    Push(due, handle);
    return handle;
}
void FTimerManager::ClearTimer(FTimerHandle& handle) {
    // The heap entry stays and is ignored later, because its handle no longer resolves.
    timers.Remove(handle);
    handle = {};
}
void FTimerManager::PauseTimer(FTimerHandle handle) {
    if (auto* timer = timers.Get(handle); timer && !timer->paused) { timer->paused = true; timer->remaining = std::max(0.0, timer->due - now); }
}
void FTimerManager::UnPauseTimer(FTimerHandle handle) {
    if (auto* timer = timers.Get(handle); timer && timer->paused) { timer->paused = false; timer->due = now + timer->remaining; Push(timer->due, handle); }
}
bool FTimerManager::IsTimerActive(FTimerHandle handle) const { const auto* timer = timers.Get(handle); return timer && !timer->paused; }
double FTimerManager::GetTimerRemaining(FTimerHandle handle) const {
    const auto* timer = timers.Get(handle);
    return !timer ? -1 : timer->paused ? timer->remaining : std::max(0.0, timer->due - now);
}
void FTimerManager::Tick(double seconds) {
    now += std::max(0.0, seconds);
    ++tick;
    std::vector<Entry> nextTick;
    while (!heap.empty() && heap.front().due <= now) {
        std::pop_heap(heap.begin(), heap.end(), Later);
        const auto entry = heap.back();
        heap.pop_back();
        auto* timer = timers.Get(entry.handle);
        // Entries of cleared, paused or moved timers are left over in the heap.
        if (!timer || timer->paused || timer->due != entry.due) continue;
        if (timer->created == tick) { nextTick.push_back(entry); continue; }
        if (!timer->loop) {
            const auto callback = std::move(timer->callback);
            timers.Remove(entry.handle);
            callback();
            continue;
        }
        // The timer may be cleared by its own callback, so the function is copied first.
        const auto callback = timer->callback;
        timer->due = std::max(timer->due + timer->rate, now - timer->rate * 8);
        Push(timer->due, entry.handle);
        callback();
    }
    for (const auto& entry : nextTick) { heap.push_back(entry); std::push_heap(heap.begin(), heap.end(), Later); }
}
void FTimerManager::Clear() { timers.Clear(); heap.clear(); }
