#include "Core/Systems/TaskGraph.hpp"
#include "Core/Core.h"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>

struct FTask::State {
    const char* name = "";
    std::function<void()> work;
    std::vector<std::shared_ptr<State>> dependants;
    std::exception_ptr error;
    unsigned waiting = 0;
    bool done = false, mainThread = false;
};

struct TaskScheduler {
    using Item = std::shared_ptr<FTask::State>;
    std::mutex guard;
    std::condition_variable ready, finished;
    std::deque<Item> queue, mainQueue;
    std::vector<std::thread> threads;
    std::thread::id mainThread = std::this_thread::get_id();
    bool stopping = false;

    static TaskScheduler& Get() { static TaskScheduler* scheduler = new TaskScheduler; return *scheduler; }

    void Start() {
        if (!threads.empty()) return;
        stopping = false;
        // The render thread and the loop workers keep their cores.
        const unsigned count = std::max(1u, std::thread::hardware_concurrency() / 2);
        for (unsigned i = 0; i < count; ++i) threads.emplace_back([this] { Work(); });
    }
    void Work() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        std::unique_lock<std::mutex> lock(guard);
        for (;;) {
            ready.wait(lock, [this] { return stopping || !queue.empty(); });
            if (queue.empty()) return;
            Execute(queue, lock);
        }
    }
    void Schedule(const Item& item) {
        auto& target = item->mainThread ? mainQueue : queue;
        target.push_back(item);
        if (item->mainThread) finished.notify_all(); else ready.notify_one();
    }
    /** @brief Run the oldest task of a queue. The lock is released while it runs. */
    void Execute(std::deque<Item>& from, std::unique_lock<std::mutex>& lock) {
        const auto item = from.front();
        from.pop_front();
        auto work = std::move(item->work);
        std::exception_ptr error = item->error;
        lock.unlock();
        if (!error) {
            try {
                BPP_PROFILE_SCOPE(item->name);
                work();
            } catch (...) { error = std::current_exception(); }
        }
        // Captured objects are released before anyone sees the task as done.
        work = {};
        lock.lock();
        item->error = error;
        item->done = true;
        for (auto& next : item->dependants) {
            if (error && !next->error) next->error = error;
            if (--next->waiting == 0) Schedule(next);
        }
        item->dependants.clear();
        finished.notify_all();
    }
    FTask Add(const char* name, std::function<void()> work, const std::vector<FTask>& after, bool onMain) {
        FTask task;
        task.state = std::make_shared<FTask::State>();
        auto& state = *task.state;
        state.name = name;
        state.work = std::move(work);
        state.mainThread = onMain;
        std::lock_guard<std::mutex> lock(guard);
        if (!onMain) Start();
        for (const auto& before : after) {
            if (!before.state) continue;
            if (!before.state->done) { before.state->dependants.push_back(task.state); ++state.waiting; }
            else if (before.state->error && !state.error) state.error = before.state->error;
        }
        if (!state.waiting) Schedule(task.state);
        return task;
    }
    void Wait(const Item& item) {
        std::unique_lock<std::mutex> lock(guard);
        const bool main = std::this_thread::get_id() == mainThread;
        while (!item->done) {
            // Helping prevents a deadlock when every thread waits for a task that has not started.
            if (main && !mainQueue.empty()) Execute(mainQueue, lock);
            else if (!queue.empty()) Execute(queue, lock);
            else finished.wait_for(lock, std::chrono::milliseconds(2));
        }
        if (item->error) std::rethrow_exception(item->error);
    }
};

bool FTask::IsDone() const {
    if (!state) return true;
    std::lock_guard<std::mutex> lock(TaskScheduler::Get().guard);
    return state->done;
}
void FTask::Wait() const { if (state) TaskScheduler::Get().Wait(state); }

FTask FTaskGraph::Run(const char* name, std::function<void()> work, const std::vector<FTask>& after) {
    return TaskScheduler::Get().Add(name, std::move(work), after, false);
}
FTask FTaskGraph::Run(const char* name, std::function<void()> work, std::initializer_list<FTask> after) { return Run(name, std::move(work), std::vector<FTask>(after)); }
FTask FTaskGraph::RunOnMainThread(const char* name, std::function<void()> work, const std::vector<FTask>& after) {
    return TaskScheduler::Get().Add(name, std::move(work), after, true);
}
void FTaskGraph::PumpMainThread(double milliseconds) {
    auto& scheduler = TaskScheduler::Get();
    const auto start = FProfiler::Now();
    std::unique_lock<std::mutex> lock(scheduler.guard);
    while (!scheduler.mainQueue.empty()) {
        scheduler.Execute(scheduler.mainQueue, lock);
        if (FProfiler::ToMilliseconds(FProfiler::Now() - start) >= milliseconds) return;
    }
}
void FTaskGraph::WaitAll(const std::vector<FTask>& tasks) { for (const auto& task : tasks) task.Wait(); }
unsigned FTaskGraph::Threads() { auto& s = TaskScheduler::Get(); std::lock_guard<std::mutex> lock(s.guard); return unsigned(s.threads.size()); }
void FTaskGraph::Shutdown() {
    auto& scheduler = TaskScheduler::Get();
    std::vector<std::thread> threads;
    {
        std::lock_guard<std::mutex> lock(scheduler.guard);
        scheduler.stopping = true;
        threads.swap(scheduler.threads);
        scheduler.ready.notify_all();
    }
    for (auto& thread : threads) thread.join();
}
