#pragma once
#include "Core/Systems/Profiler.hpp"
#include <functional>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <vector>

/** High: somebody waits for it in this frame. Low: nobody does, for example for copies and caches. */
enum class ETaskPriority : uint8_t { High, Normal, Low };

/** @brief Work that may be waited for. Copies refer to the same task. */
class BPP_CORE FTask {
public:
    FTask() = default;
    bool IsValid() const { return bool(state); }
    bool IsDone() const;
    /** @brief Wait for the task and run other tasks meanwhile. Rethrows an exception of the task. */
    void Wait() const;
    /** @brief Give the work up when it has not started yet. Dependants do not run then. False when it is too late. */
    bool Cancel() const;
    bool IsCancelled() const;
private:
    friend class FTaskGraph;
    friend struct TaskScheduler;
    struct State;
    std::shared_ptr<State> state;
};

/** @brief What waiting for a cancelled task throws. */
struct FTaskCancelled : std::runtime_error { FTaskCancelled() : std::runtime_error("The task was cancelled") {} };

/** @brief A task with a result. */
template<class T> class TTask {
public:
    bool IsValid() const { return task.IsValid(); }
    bool IsReady() const { return task.IsValid() && task.IsDone(); }
    /** @brief Wait for the result. It stays inside, so every copy can read it. Rethrows an exception of the task. */
    const T& Get() const { task.Wait(); return *result; }
    /** @brief Wait and move the result out. The others find an empty value. */
    T Take() { task.Wait(); return std::move(*result); }
    bool Cancel() const { return task.Cancel(); }
    /** For the list of prerequisites of another task. */
    operator FTask() const { return task; }
private:
    friend class FTaskGraph;
    FTask task;
    std::shared_ptr<T> result;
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
    static FTask Run(const char* name, std::function<void()> work, const std::vector<FTask>& after, ETaskPriority priority = ETaskPriority::Normal);
    /**
     * @brief Calculate a value in the background.
     *
     *     auto Path = FTaskGraph::Async<FPath>("Path", [=] { return Mesh->Find(From, To); });
     *     if (Path.IsReady()) Follow(Path.Get());
     */
    template<class T, class F> static TTask<T> Async(const char* name, F&& work, const std::vector<FTask>& after = {}, ETaskPriority priority = ETaskPriority::Normal) {
        TTask<T> task;
        task.result = std::make_shared<T>();
        task.task = Run(name, [result = task.result, run = std::forward<F>(work)]() mutable { *result = run(); }, after, priority);
        return task;
    }
    /** @brief Queue work for the main thread, such as calls that touch the GPU or widgets. */
    static FTask RunOnMainThread(const char* name, std::function<void()> work, const std::vector<FTask>& after = {});
    /** @brief Run queued main thread work for at most the given time. Call once per frame. */
    static void PumpMainThread(double milliseconds = 2.0);
    static void WaitAll(const std::vector<FTask>& tasks);
    static unsigned Threads();
    /** @brief Finish running tasks and stop the threads. A later Run starts them again. */
    static void Shutdown();
};
