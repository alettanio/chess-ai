#include "Core/Systems/Profiler.hpp"
#include <windows.h>
#include <algorithm>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>

namespace {
struct Sample { const char* name; uint64_t begin, end; int depth; };
struct Open { const char* name; uint64_t begin; };
struct ThreadLog {
    std::mutex guard;            // Contended only while a frame or capture is collected.
    uint32_t id = 0;
    std::vector<Open> stack;
    std::vector<Sample> frame, capture;
};
constexpr size_t MaxCapture = 400000, History = 240;
thread_local std::shared_ptr<ThreadLog> t_Log;
struct CounterList { std::mutex guard; std::vector<FStatCounter*> all; };
/** Never destroyed, because counters of other modules may end later. */
CounterList& StatCounters() { static auto* list = new CounterList; return *list; }
}

struct FProfiler::Data {
    std::mutex guard;
    std::vector<std::shared_ptr<ThreadLog>> threads;
    std::vector<FProfileStat> stats;
    std::deque<float> frames;
    std::map<std::string, double> counters;
    uint64_t frameStart = 0;
    uint32_t mainThread = 0;

    ThreadLog& Log() {
        if (!t_Log) {
            t_Log = std::make_shared<ThreadLog>();
            t_Log->id = GetCurrentThreadId();
            std::lock_guard<std::mutex> lock(guard);
            threads.push_back(t_Log);
        }
        return *t_Log;
    }
};

FStatCounter::FStatCounter(const char* n, bool t) : name(n), time(t) { auto& list = StatCounters(); std::lock_guard<std::mutex> lock(list.guard); list.all.push_back(this); }
FStatCounter::~FStatCounter() { auto& list = StatCounters(); std::lock_guard<std::mutex> lock(list.guard); list.all.erase(std::remove(list.all.begin(), list.all.end(), this), list.all.end()); }

FProfiler::FProfiler() : data(new Data) {}
FProfiler::~FProfiler() { delete data; }
FProfiler& FProfiler::Get() {
    // Never destroyed: worker threads may close scopes while the program exits.
    static FProfiler* instance = new FProfiler;
    return *instance;
}
uint64_t FProfiler::Now() {
    LARGE_INTEGER value;
    QueryPerformanceCounter(&value);
    return uint64_t(value.QuadPart);
}
double FProfiler::ToMilliseconds(uint64_t ticks) {
    static const double scale = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / double(f.QuadPart); }();
    return double(ticks) * scale;
}
void FProfiler::SetEnabled(bool enabled) {
    if (enabled == IsEnabled()) return;
    if (enabled) Reset();
    Enabled = enabled;
}
void FProfiler::Push(const char* name) {
    auto& log = data->Log();
    std::lock_guard<std::mutex> lock(log.guard);
    log.stack.push_back({name, Now()});
}
void FProfiler::Pop() {
    const auto now = Now();
    auto& log = data->Log();
    std::lock_guard<std::mutex> lock(log.guard);
    // Reset may have removed scopes that were still open.
    if (log.stack.empty()) return;
    const Sample event{log.stack.back().name, log.stack.back().begin, now, int(log.stack.size()) - 1};
    log.stack.pop_back();
    // Only the main thread closes frames, so the others keep nothing outside a capture.
    if (log.id == data->mainThread) log.frame.push_back(event);
    if (IsCapturing() && log.capture.size() < MaxCapture) log.capture.push_back(event);
}
void FProfiler::BeginFrame() {
    if (!IsEnabled()) return;
    const auto now = Now();
    auto& log = data->Log();
    std::vector<Sample> events;
    {
        std::lock_guard<std::mutex> lock(log.guard);
        events.swap(log.frame);
    }
    std::lock_guard<std::mutex> lock(data->guard);
    data->mainThread = log.id;
    if (data->frameStart) {
        data->frames.push_back(float(ToMilliseconds(now - data->frameStart)));
        if (data->frames.size() > History) data->frames.pop_front();
    }
    data->frameStart = now;
    // Scopes are closed from the inside out. Sorting by start restores the call order.
    std::sort(events.begin(), events.end(), [](const Sample& a, const Sample& b) { return a.begin != b.begin ? a.begin < b.begin : a.depth < b.depth; });
    std::vector<FProfileStat> next;
    for (const auto& event : events) {
        auto it = std::find_if(next.begin(), next.end(), [&](const FProfileStat& s) { return s.Depth == event.depth && std::string_view(s.Name) == event.name; });
        if (it == next.end()) { next.push_back({event.name, 0, event.depth, 0, 0, 0}); it = next.end() - 1; }
        ++it->Calls;
        it->Milliseconds += ToMilliseconds(event.end - event.begin);
    }
    for (auto& stat : next) {
        stat.Average = stat.Peak = stat.Milliseconds;
        for (const auto& old : data->stats) if (old.Depth == stat.Depth && std::string_view(old.Name) == stat.Name) {
            stat.Average = old.Average + (stat.Milliseconds - old.Average) / 30.0;
            stat.Peak = std::max(old.Peak, stat.Milliseconds);
        }
    }
    data->stats.swap(next);
    // Counters of one frame. New code of a script adds a second one with the same name, so they are summed.
    auto& list = StatCounters();
    std::lock_guard<std::mutex> inner(list.guard);
    std::map<std::string, double> sums;
    for (auto* counter : list.all) { const auto value = counter->value.exchange(0, std::memory_order_relaxed); sums[counter->name] += counter->time ? ToMilliseconds(uint64_t(value)) : double(value); }
    for (const auto& [name, value] : sums) data->counters[name] = value;
}
std::vector<FProfileStat> FProfiler::Stats() const { std::lock_guard<std::mutex> lock(data->guard); return data->stats; }
std::vector<float> FProfiler::FrameTimes() const { std::lock_guard<std::mutex> lock(data->guard); return {data->frames.begin(), data->frames.end()}; }
double FProfiler::FrameMilliseconds() const {
    const auto frames = FrameTimes();
    const size_t count = std::min<size_t>(frames.size(), 30);
    double sum = 0;
    for (size_t i = 0; i < count; ++i) sum += frames[frames.size() - 1 - i];
    return count ? sum / double(count) : 0;
}
double FProfiler::Percentile(double share) const {
    auto frames = FrameTimes();
    if (frames.empty()) return 0;
    const auto index = size_t(std::clamp(share, 0.0, 1.0) * double(frames.size() - 1) + 0.5);
    std::nth_element(frames.begin(), frames.begin() + std::ptrdiff_t(index), frames.end());
    return frames[index];
}
void FProfiler::Reset() {
    std::lock_guard<std::mutex> lock(data->guard);
    for (auto& thread : data->threads) {
        std::lock_guard<std::mutex> inner(thread->guard);
        thread->stack.clear();
        thread->frame.clear();
    }
    data->stats.clear();
    data->frames.clear();
    data->frameStart = 0;
}
void FProfiler::SetCounter(const char* name, double value) {
    if (!IsEnabled()) return;
    std::lock_guard<std::mutex> lock(data->guard);
    data->counters[name] = value;
}
std::vector<std::pair<std::string, double>> FProfiler::Counters() const {
    std::lock_guard<std::mutex> lock(data->guard);
    return {data->counters.begin(), data->counters.end()};
}
void FProfiler::BeginCapture() {
    SetEnabled(true);
    std::lock_guard<std::mutex> lock(data->guard);
    for (auto& thread : data->threads) { std::lock_guard<std::mutex> inner(thread->guard); thread->capture.clear(); }
    Capturing = true;
}
bool FProfiler::EndCapture(const std::string& path) {
    if (!Capturing.exchange(false)) return false;
    std::ofstream file(path, std::ios::binary);
    if (!file) return false;
    file << "{\"traceEvents\":[\n";
    bool first = true;
    std::lock_guard<std::mutex> lock(data->guard);
    uint64_t origin = UINT64_MAX;
    for (auto& thread : data->threads) { std::lock_guard<std::mutex> inner(thread->guard); for (const auto& e : thread->capture) origin = std::min(origin, e.begin); }
    for (auto& thread : data->threads) {
        std::lock_guard<std::mutex> inner(thread->guard);
        for (const auto& e : thread->capture) {
            std::string name;
            for (const char* c = e.name; *c; ++c) { if (*c == '"' || *c == '\\') name += '\\'; name += *c; }
            char line[96];
            std::snprintf(line, sizeof line, "\",\"ph\":\"X\",\"pid\":1,\"tid\":%u,\"ts\":%.3f,\"dur\":%.3f}", thread->id,
                ToMilliseconds(e.begin - origin) * 1000.0, ToMilliseconds(e.end - e.begin) * 1000.0);
            file << (first ? "" : ",\n") << "{\"name\":\"" << name << line;
            first = false;
        }
        thread->capture.clear();
        thread->capture.shrink_to_fit();
    }
    file << "\n]}\n";
    return bool(file);
}
