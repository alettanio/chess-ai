#pragma once
#include "Core/Platform.hpp"
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#ifndef BPP_CORE
#ifdef BPP_CORE_EXPORTS
#define BPP_CORE __declspec(dllexport)
#else
#define BPP_CORE __declspec(dllimport)
#endif
#endif

/** @brief Time spent in one named scope during a frame. */
struct FProfileStat {
    const char* Name = "";
    uint32_t Calls = 0;
    int Depth = 0;
    double Milliseconds = 0;   ///< Last complete frame.
    double Average = 0;        ///< Smoothed over about 30 frames.
    double Peak = 0;           ///< Highest value since the last Reset.
};

/**
 * @brief Low-overhead CPU profiler.
 *
 * Scopes cost two timer reads and are skipped completely while the profiler is off. Every thread writes
 * into its own buffer. Names must be string literals, because only the pointer is stored.
 *
 *     void Update() { BPP_PROFILE_FUNCTION(); ... { BPP_PROFILE_SCOPE("Physics"); world.Step(); } }
 */
class BPP_CORE FProfiler {
public:
    static FProfiler& Get();
    void SetEnabled(bool enabled);
    bool IsEnabled() const { return Enabled.load(std::memory_order_relaxed); }
    /** @brief Close the previous frame and collect its scopes. Call once per frame on the main thread. */
    void BeginFrame();
    /** @brief Scopes of the main thread in call order. */
    std::vector<FProfileStat> Stats() const;
    /** @brief Milliseconds of recent frames, oldest first. */
    std::vector<float> FrameTimes() const;
    double FrameMilliseconds() const;
    /** @brief Frame time that the given share of recent frames did not exceed, for example 0.99. */
    double Percentile(double share) const;
    void Reset();
    /** @brief Named number shown next to the timings, such as draw calls. */
    void SetCounter(const char* name, double value);
    std::vector<std::pair<std::string, double>> Counters() const;

    /** @brief Record every scope of all threads until EndCapture. */
    void BeginCapture();
    /** @brief Save the capture for chrome://tracing or ui.perfetto.dev. */
    bool EndCapture(const std::string& path);
    bool IsCapturing() const { return Capturing.load(std::memory_order_relaxed); }

    void Push(const char* name);
    void Pop();
    static uint64_t Now();
    static double ToMilliseconds(uint64_t ticks);
private:
    FProfiler();
    ~FProfiler();
    FProfiler(const FProfiler&) = delete;
    struct Data;
    Data* data;
    std::atomic<bool> Enabled{false}, Capturing{false};
};

/** @brief Measures the enclosing block. */
class FProfileScope {
public:
    explicit FProfileScope(const char* name) : Active(FProfiler::Get().IsEnabled()) { if (Active) FProfiler::Get().Push(name); }
    ~FProfileScope() { if (Active) FProfiler::Get().Pop(); }
    FProfileScope(const FProfileScope&) = delete;
    FProfileScope& operator=(const FProfileScope&) = delete;
private:
    bool Active;
};

/**
 * @brief Number or time that is added up during a frame and shown in the Statistics editor.
 *
 * Unlike BPP_PROFILE_SCOPE it counts on every thread and needs no lock, so it may stand inside of a parallel loop.
 * A time is the sum of all threads. Nothing is counted while the profiler is off.
 *
 *     BPP_COUNT("Enemies updated", 1);
 *     { BPP_SCOPE_TIMER("Path search (ms)"); FindPath(); }
 */
class BPP_CORE FStatCounter {
public:
    /** @param name A string literal. Counters with the same name are shown as one. */
    explicit FStatCounter(const char* name, bool time = false);
    ~FStatCounter();
    FStatCounter(const FStatCounter&) = delete;
    FStatCounter& operator=(const FStatCounter&) = delete;
    void Add(int64_t amount) { if (FProfiler::Get().IsEnabled()) value.fetch_add(amount, std::memory_order_relaxed); }
private:
    friend class FProfiler;
    const char* name;
    bool time;
    std::atomic<int64_t> value{0};
};
class FScopeTimer {
public:
    explicit FScopeTimer(FStatCounter& counter) : Counter(FProfiler::Get().IsEnabled() ? &counter : nullptr), Start(Counter ? FProfiler::Now() : 0) {}
    ~FScopeTimer() { if (Counter) Counter->Add(int64_t(FProfiler::Now() - Start)); }
    FScopeTimer(const FScopeTimer&) = delete;
    FScopeTimer& operator=(const FScopeTimer&) = delete;
private:
    FStatCounter* Counter;
    uint64_t Start;
};
#define BPP_COUNT(name, amount) do { static FStatCounter counter(name); counter.Add(amount); } while (false)
#define BPP_SCOPE_TIMER(name) static FStatCounter BPP_PROFILE_JOIN(timerCounter, __LINE__)(name, true); const FScopeTimer BPP_PROFILE_JOIN(scopeTimer, __LINE__)(BPP_PROFILE_JOIN(timerCounter, __LINE__))
#define BPP_PROFILE_JOIN2(a, b) a##b
#define BPP_PROFILE_JOIN(a, b) BPP_PROFILE_JOIN2(a, b)
#define BPP_PROFILE_SCOPE(name) const FProfileScope BPP_PROFILE_JOIN(profileScope, __LINE__)(name)
#define BPP_PROFILE_FUNCTION() BPP_PROFILE_SCOPE(__func__)
