// Allocators, tasks, timers, console, profiler, file watcher and JSON.
#include "Check.hpp"
#include "Core/Json.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/FileWatcher.hpp"
#include "Core/Systems/Memory.hpp"
#include "Core/Systems/Parallel.hpp"
#include "Core/Systems/SpatialGrid.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Core/Systems/Timers.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <random>
#include <thread>

namespace {
struct Counted { int* alive; int value; Counted(int* a, int v) : alive(a), value(v) { ++*alive; } ~Counted() { --*alive; } };

void Memory() {
    int alive = 0;
    FArena arena(256);
    auto* first = arena.New<Counted>(&alive, 1);
    CHECK(first->value == 1 && alive == 1);
    {
        FArena::Scope scope(arena);
        for (int i = 0; i < 100; ++i) CHECK(reinterpret_cast<uintptr_t>(arena.Allocate(24, 32)) % 32 == 0);
        arena.New<Counted>(&alive, 2);
        CHECK(arena.NewArray<int>(1000)[999] == 0);
        CHECK(alive == 2);
    }
    CHECK(alive == 1 && first->value == 1);
    arena.Reset();
    CHECK(alive == 0);
    const auto capacity = arena.Capacity();
    for (int round = 0; round < 10; ++round) { for (int i = 0; i < 20; ++i) arena.Allocate(24); arena.Reset(); }
    CHECK(arena.Capacity() == capacity);

    TPool<Counted> pool;
    std::vector<FHandle> handles;
    for (int i = 0; i < 200; ++i) handles.push_back(pool.Add(&alive, i));
    auto* stable = pool.Get(handles[150]);
    CHECK(pool.Num() == 200 && stable->value == 150);
    CHECK(pool.Remove(handles[3]) && !pool.Remove(handles[3]) && !pool.Get(handles[3]));
    const auto reused = pool.Add(&alive, 999);
    CHECK(reused.Index == handles[3].Index && reused != handles[3] && !pool.Get(handles[3]));
    CHECK(pool.Get(handles[150]) == stable);
    pool.ForEach([&](FHandle handle, Counted& c) { if (c.value % 2) pool.Remove(handle); });
    CHECK(pool.Num() == 100 && alive == 100);
    pool.Clear();
    CHECK(alive == 0);
}
void Tasks() {
    std::atomic<int> sum{0};
    std::vector<FTask> parts;
    for (int i = 1; i <= 100; ++i) parts.push_back(FTaskGraph::Run("Part", [&sum, i] { sum += i; }));
    int seen = 0;
    const auto total = FTaskGraph::Run("Total", [&] { seen = sum; }, parts);
    total.Wait();
    CHECK(seen == 5050 && total.IsDone());
    // More waiting tasks than threads would block forever without helping.
    std::vector<FTask> nested;
    std::atomic<int> inner{0};
    for (int i = 0; i < 64; ++i) nested.push_back(FTaskGraph::Run("Outer", [&] { FTaskGraph::Run("Inner", [&] { ++inner; }).Wait(); }));
    FTaskGraph::WaitAll(nested);
    CHECK(inner == 64);
    bool ran = false, caught = false;
    const auto bad = FTaskGraph::Run("Throws", [] { throw std::runtime_error("expected"); });
    const auto after = FTaskGraph::Run("After", [&] { ran = true; }, {bad});
    try { after.Wait(); } catch (const std::runtime_error& e) { caught = std::string(e.what()) == "expected"; }
    CHECK(caught && !ran);
    const auto here = std::this_thread::get_id();
    bool main = false;
    const auto step = FTaskGraph::RunOnMainThread("Main", [&] { main = std::this_thread::get_id() == here; }, {FTaskGraph::Run("Load", [] {})});
    for (int i = 0; i < 2000 && !step.IsDone(); ++i) { FTaskGraph::PumpMainThread(); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    CHECK(main);
    FTaskGraph::Shutdown();
    CHECK(FTaskGraph::Threads() == 0);
    FTaskGraph::Run("Again", [] {}).Wait();
    FTaskGraph::Shutdown();
}
void Timers() {
    FTimerManager timers;
    std::string order;
    timers.SetTimer([&] { order += 'b'; }, .2);
    timers.SetTimer([&] { order += 'a'; }, .1);
    auto loop = timers.SetTimer([&] { order += 'l'; }, .25, true);
    timers.Tick(.05);
    CHECK(order.empty());
    timers.Tick(.16);
    CHECK(order == "ab");
    timers.Tick(.3);
    CHECK(order == "abll");
    timers.PauseTimer(loop);
    timers.Tick(5);
    CHECK(order == "abll" && !timers.IsTimerActive(loop));
    timers.UnPauseTimer(loop);
    timers.Tick(.3);
    CHECK(order == "abll" + std::string("l"));
    timers.ClearTimer(loop);
    timers.Tick(5);
    CHECK(order.size() == 5 && timers.Num() == 0);
    // Clearing inside the callback and starting a timer that waits for the next tick.
    int calls = 0;
    FTimerHandle self;
    self = timers.SetTimer([&] { if (++calls == 2) timers.ClearTimer(self); }, .1, true);
    for (int i = 0; i < 10; ++i) timers.Tick(.1);
    CHECK(calls == 2);
    int next = 0;
    timers.SetTimerForNextTick([&] { ++next; timers.SetTimerForNextTick([&] { ++next; }); });
    timers.Tick(0);
    CHECK(next == 1);
    timers.Tick(0);
    CHECK(next == 2);
}
void Console() {
    auto& console = FConsole::Get();
    {
        std::ofstream file("build/test-config.ini");
        file << "# comment stays\n[Section]\ntest.Late = 7\nother.Unknown = keep\n";
    }
    CHECK(console.LoadConfig("build/test-config.ini"));
    TConsoleVariable<int> late("test.Late", 1, "Loaded before it existed", ConsoleSave);
    TConsoleVariable<float> speed("test.Speed", 1.5f, "Speed", ConsoleSave, 0, 10);
    TConsoleVariable<std::string> name("test.Name", "none", "Name", ConsoleSave);
    TConsoleVariable<bool> cheat("test.Cheat", false, "Cheat", ConsoleCheat);
    CHECK(*late == 7);
    int changes = 0;
    speed.OnChanged([&](const BppValue&) { ++changes; });
    CHECK(console.Execute("TEST.speed 4; test.Name = \"two words; one\""));
    CHECK(*speed == 4 && *name == "two words; one" && changes == 1);
    console.Execute("test.Speed 400");
    CHECK(*speed == 10);
    speed = 3;
    CHECK(*speed == 3 && changes == 3);
    console.Execute("test.Cheat 1");
    CHECK(!*cheat);
    console.Execute("cheats 1; toggle test.Cheat");
    CHECK(*cheat);
    std::vector<std::string> received;
    console.Command("test.command", "Test", [&](const FConsole::FArguments& args) { received = args; });
    console.Execute("test.command one \"two three\"");
    CHECK(received.size() == 2 && received[1] == "two three");
    CHECK(!console.Execute("nothing.here"));
    const auto names = console.Complete("test.s");
    CHECK(!names.empty() && names[0] == "test.Speed");
    CHECK(console.SaveConfig("build/test-config.ini"));
    std::ifstream saved("build/test-config.ini");
    const std::string text((std::istreambuf_iterator<char>(saved)), {});
    CHECK(text.find("# comment stays") != std::string::npos && text.find("other.Unknown = keep") != std::string::npos);
    CHECK(text.find("test.Speed = 3") != std::string::npos && text.find("test.Cheat") == std::string::npos);
    console.Execute("reset test.Speed");
    CHECK(*speed == 1.5f);
    console.RemoveCommand("test.command");
}
void Profiler() {
    auto& profiler = FProfiler::Get();
    profiler.BeginCapture();
    profiler.BeginFrame();
    for (int frame = 0; frame < 3; ++frame) {
        {
            BPP_PROFILE_SCOPE("Outer");
            for (int i = 0; i < 4; ++i) { BPP_PROFILE_SCOPE("Inner"); std::this_thread::sleep_for(std::chrono::microseconds(200)); }
        }
        profiler.BeginFrame();
    }
    const auto stats = profiler.Stats();
    CHECK(stats.size() == 2);
    if (stats.size() == 2) {
        CHECK(std::string(stats[0].Name) == "Outer" && stats[0].Calls == 1 && stats[1].Calls == 4 && stats[1].Depth == 1);
        CHECK(stats[0].Milliseconds >= stats[1].Milliseconds && stats[1].Milliseconds > .5);
    }
    CHECK(profiler.FrameTimes().size() == 3 && profiler.Percentile(1) >= profiler.Percentile(0));
    CHECK(profiler.EndCapture("build/test-trace.json"));
    FJson trace;
    std::string error;
    std::ifstream file("build/test-trace.json");
    const std::string text((std::istreambuf_iterator<char>(file)), {});
    CHECK(FJson::Parse(text, trace, &error));
    CHECK(trace["traceEvents"].Items().size() == 15);
    profiler.SetEnabled(false);
    { BPP_PROFILE_SCOPE("Off"); }
    const double cost = Milliseconds([] { for (int i = 0; i < 1000000; ++i) { BPP_PROFILE_SCOPE("Off"); } });
    std::cout << "  disabled scope: " << cost << " ns\n";
}
void Watcher() {
    namespace fs = std::filesystem;
    fs::create_directories("build/test-watch/inner");
    std::vector<std::string> changes;
    FFileWatcher watcher("build/test-watch", [&](const std::string& path) { changes.push_back(path); });
    CHECK(watcher.IsValid());
    { std::ofstream file("build/test-watch/inner/one.hud"); file << "1"; }
    for (int i = 0; i < 100 && changes.empty(); ++i) { watcher.Poll(); std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
    CHECK(std::find(changes.begin(), changes.end(), "inner/one.hud") != changes.end());
    CHECK(std::count(changes.begin(), changes.end(), "inner/one.hud") == 1);
    CHECK(!FFileWatcher("build/no-such-folder", [](const std::string&) {}).IsValid());
}
void Parallel() {
    std::vector<double> numbers(100000);
    std::iota(numbers.begin(), numbers.end(), 1);
    for (auto& v : numbers) v = 1 / v;
    double expected = 0;
    for (const unsigned workers : {0u, 1u, 4u}) {
        NwxSetWorkers(workers);
        std::vector<int> visits(10007);
        ParallelFor(int(visits.size()), [&](int i) { ++visits[size_t(i)]; }, 10);
        CHECK(std::count(visits.begin(), visits.end(), 1) == 10007);
        ParallelFor(0, [&](int) { visits[0] = 9; });
        ParallelFor(-5, [&](int) { visits[0] = 9; });
        CHECK(visits[0] == 1);
        // Rounding depends on the order, so equal bits prove that the order is always the same.
        const double sum = ParallelReduce(int(numbers.size()), 0.0, [&](int i) { return numbers[size_t(i)]; }, [](double a, double b) { return a + b; });
        if (!workers) expected = sum;
        CHECK(sum == expected && std::abs(sum - 12.0901) < 1e-3);
        CHECK(ParallelReduce(1000, false, [](int i) { return i == 777; }, [](bool a, bool b) { return a || b; }, 1) && ParallelReduce(0, 5, [](int) { return 1; }, std::plus<int>()) == 5);
        // A loop inside of a loop, and an exception that ends one.
        std::atomic<int> inner{0};
        ParallelFor(20, [&](int) { ParallelFor(20, [&](int) { ++inner; }, 1); }, 1);
        CHECK(inner == 400);
        bool caught = false;
        try { ParallelFor(1000, [](int i) { if (i == 500) throw std::runtime_error("expected"); }, 1); } catch (const std::runtime_error& e) { caught = std::string(e.what()) == "expected"; }
        CHECK(caught);
        // Many short loops in a row: no index may get lost or run twice, and none may hang.
        std::atomic<int64_t> total{0};
        for (int round = 0; round < 20000; ++round) NwxFor(unsigned(round % 13), [&](unsigned i) { total += i + 1; });
        int64_t right = 0;
        for (int round = 0; round < 20000; ++round) right += int64_t(round % 13) * (round % 13 + 1) / 2;
        CHECK(total == right);
        // Loops of several threads wait for each other.
        std::vector<std::thread> threads;
        std::atomic<int> shared{0};
        for (int i = 0; i < 3; ++i) threads.emplace_back([&] { for (int k = 0; k < 500; ++k) NwxFor(7, [&](unsigned) { ++shared; }); });
        for (auto& thread : threads) thread.join();
        CHECK(shared == 3 * 500 * 7);
    }
    NwxSetWorkers(4);
    std::vector<float> values(4000000);
    const auto work = [&](int i) { values[size_t(i)] = std::sin(float(i)) * std::sqrt(float(i)); };
    const double plain = Milliseconds([&] { for (int i = 0; i < int(values.size()); ++i) work(i); }), threads = Milliseconds([&] { ParallelFor(int(values.size()), work, 4096); });
    std::cout << "  4 million square roots and sines: " << plain << " ms, ParallelFor " << threads << " ms\n";
    NwxSetWorkers(0);

    TSpscQueue<std::unique_ptr<int>> queue(100);
    CHECK(queue.Capacity() == 128 && queue.Num() == 0);
    for (int i = 0; i < 128; ++i) CHECK(queue.Push(std::make_unique<int>(i)));
    auto extra = std::make_unique<int>(5);
    CHECK(!queue.Push(std::move(extra)) && extra && queue.Num() == 128);
    std::unique_ptr<int> out;
    for (int i = 0; i < 128; ++i) CHECK(queue.Pop(out) && *out == i);
    CHECK(!queue.Pop(out));
    TSpscQueue<uint64_t> numbersQueue(256);
    constexpr uint64_t many = 2000000;
    std::thread producer([&] { for (uint64_t i = 0; i < many;) if (numbersQueue.Push(i)) ++i; else std::this_thread::yield(); });
    bool ordered = true;
    for (uint64_t i = 0, value = 0; i < many;) if (numbersQueue.Pop(value)) ordered &= value == i++; else std::this_thread::yield();
    producer.join();
    CHECK(ordered && numbersQueue.Num() == 0);
}
void Containers() {
    TSoaArray<int, std::string, float> table;
    for (int i = 0; i < 100; ++i) CHECK(table.Add(i, std::to_string(i), float(i) / 2) == size_t(i));
    table.RemoveSwap(10);
    table.RemoveSwap(98);
    CHECK(table.Num() == 98 && table.Get<0>(10) == 99 && table.Get<1>(10) == "99" && table.Column<2>()[10] == 49.5f && table.Get<0>(97) == 97);
    table.Clear();
    CHECK(table.Num() == 0);
    // Moving bullets that carry other data, as an array of objects and as columns.
    struct FBullet { glm::vec3 position{0}, velocity{1}; float life = 1; char other[180]{}; };
    std::vector<FBullet> objects(100000);
    TSoaArray<glm::vec3, glm::vec3> columns;
    for (size_t i = 0; i < objects.size(); ++i) columns.Add(glm::vec3(0), glm::vec3(1));
    const double large = Milliseconds([&] { for (int round = 0; round < 20; ++round) for (auto& bullet : objects) bullet.position += bullet.velocity * .01f; });
    const double small = Milliseconds([&] { for (int round = 0; round < 20; ++round) { auto* p = columns.Column<0>(); const auto* v = columns.Column<1>(); for (size_t i = 0; i < columns.Num(); ++i) p[i] += v[i] * .01f; } });
    CHECK(columns.Get<0>(5) == objects[5].position);
    std::cout << "  2 million movements: objects " << large << " ms, TSoaArray " << small << " ms\n";

    FArena arena;
    { TArenaVector<int> list(arena); for (int i = 0; i < 1000; ++i) list.push_back(i); CHECK(list[999] == 999 && arena.Capacity() >= 4000); }
    arena.Reset();

    std::mt19937 random(3);
    std::uniform_real_distribution<float> where(-60, 60), size(0, 25);
    FSpatialGrid grid(3);
    std::vector<glm::vec3> points(3000);
    std::vector<char> used(points.size());
    const auto place = [&] { return glm::vec3(where(random), where(random) * .1f, where(random)); };
    bool exact = true, nearest = true;
    for (int round = 0; round < 6000; ++round) {
        const auto id = uint32_t(random() % points.size());
        if (random() % 8) { points[id] = place(); used[id] = 1; grid.Set(id, points[id]); } else { used[id] = 0; grid.Remove(id); }
        if (round % 20) continue;
        const auto center = place();
        const float radius = size(random);
        std::vector<uint32_t> found, slow;
        grid.InRadius(center, radius, [&](uint32_t i, float) { found.push_back(i); });
        uint32_t best = FSpatialGrid::None;
        const auto distance = [&](uint32_t i) { const auto way = points[i] - center; return glm::dot(way, way); };
        for (uint32_t i = 0; i < points.size(); ++i) if (used[i]) {
            if (distance(i) <= radius * radius) slow.push_back(i);
            if (i % 3 == 0 && (best == FSpatialGrid::None || distance(i) < distance(best))) best = i;
        }
        std::sort(found.begin(), found.end());
        exact &= found == slow;
        nearest &= grid.Nearest(center, 1e9f, [](uint32_t i) { return i % 3 == 0; }) == best;
    }
    CHECK(exact && nearest && grid.Num() == size_t(std::count(used.begin(), used.end(), 1)));
    // Places that do not fit into the numbers of a cube.
    grid.Clear();
    grid.Set(1, {1e30f, 0, 0});
    grid.Set(2, {NAN, 0, 0});
    grid.Set(3, {0, 0, 0});
    CHECK(grid.Nearest({1, 0, 0}, 100) == 3 && grid.Nearest({1e30f, 0, 0}, 1) == 1 && grid.Num() == 3);
}
void Counters() {
    auto& profiler = FProfiler::Get();
    const auto count = [] { BPP_COUNT("Test counter", 2); BPP_SCOPE_TIMER("Test time (ms)"); std::this_thread::sleep_for(std::chrono::milliseconds(2)); };
    const auto read = [&](const std::string& name) { for (const auto& [key, value] : profiler.Counters()) if (key == name) return value; return -1.0; };
    count();
    profiler.SetEnabled(true);
    profiler.BeginFrame();
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) threads.emplace_back(count);
    for (auto& thread : threads) thread.join();
    profiler.BeginFrame();
    // Times of all threads are added, and nothing was counted before the profiler was on.
    CHECK(read("Test counter") == 8 && read("Test time (ms)") >= 8);
    profiler.BeginFrame();
    CHECK(read("Test counter") == 0);
    profiler.SetEnabled(false);
}
}
int main() {
    std::cout << std::unitbuf;
    std::filesystem::create_directories("build");
    Memory();
    Tasks();
    Timers();
    Console();
    Profiler();
    Watcher();
    Parallel();
    Containers();
    Counters();
    return Finish("Core systems");
}
