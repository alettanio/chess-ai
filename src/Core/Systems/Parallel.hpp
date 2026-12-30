#pragma once
#include "Core/Core.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

/**
 * @brief Run Body(i) for every i below Count on several threads and wait for the end.
 *
 *     ParallelFor(int(Bullets.size()), [&](int i) { Bullets[i].Position += Bullets[i].Velocity * DeltaTime; });
 *
 * Rules: every i writes only its own data, and nothing in the loop spawns, destroys or prints. BatchSize indices
 * run on one thread in order. Use a large one for short bodies: a loop of a few microseconds is faster without threads.
 * A loop inside of another one runs on the thread that has it. An exception ends the loop and arrives at the caller.
 */
template<class F> void ParallelFor(int32_t Count, F&& Body, int32_t BatchSize = 64) {
    if (Count <= 0) return;
    BatchSize = std::max(1, BatchSize);
    NwxFor(unsigned((int64_t(Count) + BatchSize - 1) / BatchSize), [&](unsigned batch) {
        const int32_t first = int32_t(batch) * BatchSize, end = int32_t(std::min<int64_t>(Count, int64_t(first) + BatchSize));
        for (int32_t i = first; i < end; ++i) Body(i);
    });
}
/**
 * @brief Combine Map(i) for every i below Count, for example a sum or the nearest object.
 *
 *     float Health = ParallelReduce(int(Units.size()), 0.f, [&](int i) { return Units[i].Health; }, [](float a, float b) { return a + b; });
 *
 * Batches are combined in their order, so even a sum of floats is the same with any number of threads.
 * @param Start Value that changes nothing when it is combined, such as 0 for a sum.
 */
template<class T, class M, class C> T ParallelReduce(int32_t Count, const T& Start, M&& Map, C&& Combine, int32_t BatchSize = 256) {
    if (Count <= 0) return Start;
    BatchSize = std::max(1, BatchSize);
    // The own type keeps bool results apart, which a std::vector<bool> would pack into shared bytes.
    struct Part { T value; };
    std::vector<Part> parts(size_t((int64_t(Count) + BatchSize - 1) / BatchSize), Part{Start});
    NwxFor(unsigned(parts.size()), [&](unsigned batch) {
        T sum = Start;
        const int32_t first = int32_t(batch) * BatchSize, end = int32_t(std::min<int64_t>(Count, int64_t(first) + BatchSize));
        for (int32_t i = first; i < end; ++i) sum = Combine(std::move(sum), Map(i));
        parts[batch].value = std::move(sum);
    });
    T result = std::move(parts[0].value);
    for (size_t i = 1; i < parts.size(); ++i) result = Combine(std::move(result), std::move(parts[i].value));
    return result;
}

/**
 * @brief Many equal things without an object for each: every member has an array of its own.
 *
 * A loop reads only the members it needs, which is several times faster than walking over large objects.
 *
 *     TSoaArray<FVector, FVector, float> Bullets;                       // position, velocity, seconds left
 *     Bullets.Add(Start, Direction * 40, 3.f);
 *     auto* Position = Bullets.Column<0>(); auto* Velocity = Bullets.Column<1>();
 *     for (size_t i = 0; i < Bullets.Num(); ++i) Position[i] += Velocity[i] * DeltaTime;
 *     for (size_t i = Bullets.Num(); i-- > 0;) if ((Bullets.Get<2>(i) -= DeltaTime) <= 0) Bullets.RemoveSwap(i);
 */
template<class... T> class TSoaArray {
public:
    static_assert(!(std::is_same_v<T, bool> || ...), "Use uint8_t instead of bool, std::vector<bool> has no plain array");
    size_t Add(T... values) { AddAll(std::index_sequence_for<T...>{}, std::move(values)...); return Num() - 1; }
    /** @brief The last element takes the place of the removed one, so the order changes. */
    void RemoveSwap(size_t index) { Each([&](auto& column) { if (index + 1 != column.size()) column[index] = std::move(column.back()); column.pop_back(); }); }
    void Reserve(size_t count) { Each([&](auto& column) { column.reserve(count); }); }
    void Clear() { Each([](auto& column) { column.clear(); }); }
    size_t Num() const { return std::get<0>(columns).size(); }
    /** @brief All values of one member. Add may move the array. */
    template<size_t I> auto* Column() { return std::get<I>(columns).data(); }
    template<size_t I> const auto* Column() const { return std::get<I>(columns).data(); }
    template<size_t I> auto& Get(size_t index) { return std::get<I>(columns)[index]; }
    template<size_t I> const auto& Get(size_t index) const { return std::get<I>(columns)[index]; }
private:
    std::tuple<std::vector<T>...> columns;
    template<size_t... I> void AddAll(std::index_sequence<I...>, T&&... values) { (std::get<I>(columns).push_back(std::move(values)), ...); }
    template<class F> void Each(F&& run) { std::apply([&](auto&... column) { (run(column), ...); }, columns); }
};

/**
 * @brief Queue between exactly one thread that adds and one thread that takes, without locks.
 *
 *     TSpscQueue<FResult> Results(256);
 *     while (Results.Push(Next())) {}                    // on the worker, false when it is full
 *     FResult One; while (Results.Pop(One)) Use(One);    // in Tick
 */
template<class T> class TSpscQueue {
public:
    /** @param capacity Rounded up to a power of two. */
    explicit TSpscQueue(size_t capacity) {
        size_t size = 2;
        while (size < capacity) size *= 2;
        mask = size - 1;
        items = std::make_unique<T[]>(size);
    }
    TSpscQueue(const TSpscQueue&) = delete;
    TSpscQueue& operator=(const TSpscQueue&) = delete;
    /** @brief False when the queue is full. The value is then unchanged. */
    bool Push(T&& value) {
        const auto at = tail.load(std::memory_order_relaxed);
        // The other side is asked only when the last known answer is not enough.
        if (at - knownHead > mask && at - (knownHead = head.load(std::memory_order_acquire)) > mask) return false;
        items[at & mask] = std::move(value);
        tail.store(at + 1, std::memory_order_release);
        return true;
    }
    bool Push(const T& value) { T copy(value); return Push(std::move(copy)); }
    bool Pop(T& value) {
        const auto at = head.load(std::memory_order_relaxed);
        if (at == knownTail && at == (knownTail = tail.load(std::memory_order_acquire))) return false;
        value = std::move(items[at & mask]);
        head.store(at + 1, std::memory_order_release);
        return true;
    }
    /** @brief Exact only while neither side works. */
    size_t Num() const { return tail.load(std::memory_order_acquire) - head.load(std::memory_order_acquire); }
    size_t Capacity() const { return mask + 1; }
private:
    std::unique_ptr<T[]> items;
    size_t mask = 0;
    // Each side has a cache line of its own. Otherwise both processors would keep taking it from each other.
    alignas(64) std::atomic<size_t> tail{0};
    size_t knownHead = 0;
    alignas(64) std::atomic<size_t> head{0};
    size_t knownTail = 0;
};
