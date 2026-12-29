#pragma once
#include "Core/Systems/Profiler.hpp"
#include <functional>
#include <initializer_list>
#include <memory>

/** @brief Work that may be waited for. Copies refer to the same task. */
class BPP_CORE FTask {
public:
    FTask() = default;
    bool IsValid() const { return bool(state); }
    bool IsDone() const;
    /** @brief Wait for the task and run other tasks meanwhile. Rethrows an exception of the task. */
    void Wait() const;
private:
    friend class FTaskGraph;
    friend struct TaskScheduler;
    struct State;
    std::shared_ptr<State> state;
};

/**
 * @brief Background tasks with dependencies.
 *
 *     auto load = FTaskGraph::Run("Load", [&] { mesh = Load(path); });
 *     auto lods = FTaskGraph::Run("LOD", [&] { BuildLods(mesh); }, {load});
 *     lods.Wait();
 *
 * A task starts when all its prerequisites are done. If one of them throws, its dependants do not run and
 * report the same exception. NwxParallel stays the tool for splitting one loop.
 */
class BPP_CORE FTaskGraph {
public:
    static FTask Run(const char* name, std::function<void()> work, std::initializer_list<FTask> after = {});
    static FTask Run(const char* name, std::function<void()> work, const std::vector<FTask>& after);
    /** @brief Queue work for the main thread, such as calls that touch the GPU or widgets. */
    static FTask RunOnMainThread(const char* name, std::function<void()> work, const std::vector<FTask>& after = {});
    /** @brief Run queued main thread work for at most the given time. Call once per frame. */
    static void PumpMainThread(double milliseconds = 2.0);
    static void WaitAll(const std::vector<FTask>& tasks);
    static unsigned Threads();
    /** @brief Finish running tasks and stop the threads. A later Run starts them again. */
    static void Shutdown();
};
