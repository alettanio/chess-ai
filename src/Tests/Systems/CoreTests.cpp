// Allocators, tasks, timers, console, profiler, file watcher and JSON.
#include "Check.hpp"
#include "Core/Json.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/FileWatcher.hpp"
#include "Core/Systems/Memory.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Core/Systems/Timers.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <numeric>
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
    return Finish("Core systems");
}
