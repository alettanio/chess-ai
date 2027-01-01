#pragma once
/*
 * Events between parts of a game that do not know each other.
 *
 *     struct FScored { int Points; };
 *     Subscription = GetWorld()->GetMessages().Subscribe<FScored>([this](const FScored& Event) { Total += Event.Points; });
 *     GetWorld()->GetMessages().Publish(FScored{10});      // now
 *     GetWorld()->GetMessages().Queue(FScored{10});        // at the start of the next frame, also from other threads
 *
 * A subscription ends when its object is destroyed or Reset() is called.
 */
#include "Core/Api.hpp"
#include <algorithm>
#include <functional>
#include <memory>
#include <mutex>
#include <typeindex>
#include <unordered_map>
#include <vector>

class FMessageBus;
/** @brief Messages between the engine, the editor and games. They live as long as the program. Queued ones are sent once per frame. */
BPP_CORE FMessageBus& GlobalMessages();

/** @brief Keeps a function connected. Copies share the connection, and the last one ends it. */
class FSubscription {
public:
    void Reset() { alive.reset(); }
    bool IsActive() const { return alive != nullptr; }
private:
    friend class FMessageBus;
    std::shared_ptr<char> alive;
};
class FMessageBus {
public:
    /** @brief Call a function for every message of a type. Lower orders come first. */
    template<class T, class F> [[nodiscard]] FSubscription Subscribe(F&& function, int order = 0) {
        FSubscription subscription;
        subscription.alive = std::make_shared<char>();
        auto& list = listeners[typeid(T)];
        FListener item{subscription.alive, order, [run = std::forward<F>(function)](const void* message) { run(*static_cast<const T*>(message)); }};
        list.insert(std::upper_bound(list.begin(), list.end(), item, [](const auto& a, const auto& b) { return a.order < b.order; }), std::move(item));
        return subscription;
    }
    /** @brief Call all functions now. Returns their number. Functions may subscribe, publish and end subscriptions. */
    template<class T> size_t Publish(const T& message) { return Send(typeid(T), &message); }
    /** @brief Send it in the next Flush. The only function that other threads may call. */
    template<class T> void Queue(T message) {
        std::lock_guard<std::mutex> lock(guard);
        waiting.push_back([message = std::move(message)](FMessageBus& bus) { bus.Publish(message); });
    }
    /** @brief Send everything that waits. Messages that are queued meanwhile wait for the next time. */
    void Flush() {
        std::vector<std::function<void(FMessageBus&)>> now;
        { std::lock_guard<std::mutex> lock(guard); now.swap(waiting); }
        for (const auto& send : now) send(*this);
    }
    void Clear() { std::lock_guard<std::mutex> lock(guard); listeners.clear(); waiting.clear(); }
private:
    struct FListener { std::weak_ptr<char> alive; int order; std::function<void(const void*)> run; };
    std::unordered_map<std::type_index, std::vector<FListener>> listeners;
    std::vector<std::function<void(FMessageBus&)>> waiting;
    std::mutex guard;

    size_t Send(std::type_index type, const void* message) {
        const auto found = listeners.find(type);
        if (found == listeners.end()) return 0;
        const auto list = found->second;
        size_t count = 0;
        bool ended = false;
        // A listener that another one has just ended is not called any more.
        for (const auto& item : list) if (!item.alive.expired()) { item.run(message); ++count; } else ended = true;
        if (ended) if (const auto again = listeners.find(type); again != listeners.end()) again->second.erase(std::remove_if(again->second.begin(), again->second.end(), [](const auto& item) { return item.alive.expired(); }), again->second.end());
        return count;
    }
};
