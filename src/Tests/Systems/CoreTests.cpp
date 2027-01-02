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
#include "Core/MessageBus.hpp"
#include "Core/ProjectBackup.hpp"
#include "Core/Systems/Config.hpp"
#include "Core/Systems/Serialization.hpp"
#include "Core/Systems/VirtualFiles.hpp"
#include "Core/Systems/Timers.hpp"
#include <atomic>
#include <mutex>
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
void MoreTasks() {
    // One thread at a time decides the order, so the threads are kept busy first.
    std::atomic<bool> hold{true}, rest{true};
    std::vector<FTask> blockers;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency() / 2); ++i) blockers.push_back(FTaskGraph::Run("Hold", [&, i] { while (i ? rest : hold) std::this_thread::yield(); }));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::mutex guard;
    std::string order;
    std::vector<FTask> tasks;
    for (const auto& [name, priority] : {std::pair<char, ETaskPriority>{'l', ETaskPriority::Low}, {'n', ETaskPriority::Normal}, {'h', ETaskPriority::High}}) for (int i = 0; i < 3; ++i) tasks.push_back(FTaskGraph::Run("Ordered", [&, c = name] { std::lock_guard<std::mutex> lock(guard); order += c; }, std::vector<FTask>{}, priority));
    const auto late = FTaskGraph::Run("Late", [&] { order += 'x'; }, std::vector<FTask>{}, ETaskPriority::Low);
    const auto next = FTaskGraph::Run("Next", [&] { order += 'y'; }, {late});
    CHECK(late.Cancel() && late.IsCancelled());
    hold = false;
    // Only looking: a thread that waits would help, and then two of them decide the order.
    while (!std::all_of(tasks.begin(), tasks.end(), [](const auto& t) { return t.IsDone(); })) std::this_thread::yield();
    rest = false;
    FTaskGraph::WaitAll(tasks);
    bool cancelled = false;
    try { next.Wait(); } catch (const FTaskCancelled&) { cancelled = true; }
    // One of eight comes from the other end, so only the average counts.
    const auto middle = [&](char c) { size_t sum = 0; for (size_t i = 0; i < order.size(); ++i) if (order[i] == c) sum += i; return sum; };
    CHECK(cancelled && order.size() == 9 && middle('h') < middle('n') && middle('n') <= middle('l'));
    const auto value = FTaskGraph::Async<std::vector<int>>("Value", [] { return std::vector<int>{1, 2, 3}; });
    auto sum = FTaskGraph::Async<int>("Sum", [value] { int s = 0; for (const int v : value.Get()) s += v; return s; }, {value});
    CHECK(sum.Get() == 6 && sum.IsReady() && !sum.Cancel());
    FTaskGraph::Shutdown();
}
void Allocators() {
    FStackAllocator stack(1024);
    auto* first = stack.NewArray<int>(10);
    size_t inner = 0;
    { FStackAllocator::Scope level(stack); CHECK(stack.NewArray<double>(20) && !stack.NewArray<char>(1000)); inner = stack.Used(); }
    CHECK(first && inner > stack.Used() && stack.Used() == 40 && stack.Peak() == inner);
    TFrameAllocator<2> frames;
    int* old = frames.Get().New<int>(7);
    frames.Next();
    frames.Get().New<int>(8);
    CHECK(*old == 7 && &frames.Before(1) != &frames.Get());
    TReusePool<std::vector<int>> pool([](std::vector<int>& v) { v.clear(); });
    const int* place = nullptr;
    { auto v = pool.Take(); v->assign(100, 1); place = v->data(); }
    { auto v = pool.Take(); CHECK(v->empty() && v->capacity() >= 100 && v->data() == place && pool.NumFree() == 0); }
    std::shared_ptr<int> left;
    { TReusePool<int> shortLived; left = shortLived.Take(); }
    left.reset();
}
void Saving() {
    FBinaryWriter out;
    auto json = FJson::Object();
    json.Set("Name", "Ala"); json.Set("List", FJson::Array()); json.Set("Half", .5);
    out.Begin("PLAYER", 2);
    out << std::string("Zo\xC5\xBC") << 42 << std::vector<float>{1, 2.5f} << std::map<std::string, int>{{"gold", 7}} << json << true;
    out.End();
    out.Begin("UNKNOWN", 9); out << 1 << 2; out.End();
    out.Begin("LAST", 1); out << 5; out.End();
    const auto text = out.Text();
    FBinaryReader in(text);
    std::string name; int number = 0; std::vector<float> list; std::map<std::string, int> map; FJson read;
    CHECK(in.Begin("LAST") == 0 && in.Begin("PLAYER") == 2);
    in >> name >> number >> list >> map >> read;
    in.End();   // the last value is unknown to this version
    CHECK(in.IsValid() && name == "Zo\xC5\xBC" && number == 42 && list.size() == 2 && map["gold"] == 7 && EqualJson(read, json));
    CHECK(in.Next() == "UNKNOWN");
    in.Skip();
    CHECK(in.Begin("LAST") == 1);
    in >> number;
    in.End();
    CHECK(number == 5 && in.AtEnd() && in.IsValid());
    // Cut off or changed at any place: never a crash, and never more than the data could contain.
    uint32_t seed = 1;
    for (int i = 0; i < 4000; ++i) {
        auto broken = text;
        seed = seed * 1664525 + 1013904223;
        if (i % 2) broken.resize(seed % text.size()); else broken[seed % text.size()] = char(seed >> 24);
        FBinaryReader bad(broken);
        if (bad.Begin("PLAYER")) { bad >> name >> number >> list >> map >> read; bad.End(); }
        CHECK(name.size() <= text.size() && list.size() <= text.size());
    }
    FMigrations steps;
    steps.Add(1, [](FJson& s) { s.Set("Gold", s["Money"]); s.Remove("Money"); }).Add(2, [](FJson& s) { s.Set("Gold", s["Gold"].AsNumber() * 10); });
    auto save = FJson::Object();
    save.Set("Money", 3);
    CHECK(steps.Run(save, 3) && save["Gold"].AsNumber() == 30 && !save.Has("Money") && save["Version"].AsNumber() == 3 && !steps.Run(save, 2));
}
void Files() {
    namespace fs = std::filesystem;
    const std::string root = "build/test-run/files";
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root + "/Mod/Maps", error);
    { std::ofstream(root + "/Mod/Maps/One.txt") << "from the folder"; std::ofstream(root + "/Mod/Two.txt") << "two"; }
    auto& files = FVirtualFiles::Get();
    files.Mount("/Mods", root + "/Mod");
    std::string data;
    CHECK(files.Read("/Mods/Maps/One.txt", data) && data == "from the folder" && files.Exists("/Mods//./Maps/../Two.txt"));
    CHECK(!files.Read("/Mods/../../secret.txt", data) && !files.Exists("/Mods/C:/Windows/win.ini") && !files.Exists("/Modsx/Two.txt"));
    files.MountMemory("/Mods", {{"Maps/One.txt", "from memory"}, {"Three.txt", "3"}}, 5);
    CHECK(files.ReadAsync("/Mods/Maps/One.txt").Get() == "from memory" && files.List("/Mods").size() == 3);
    std::string problem = FPackFile::Create(root + "/Mod.bpppak", root + "/Mod");
    CHECK(problem.empty() && files.MountPack("/Packed", root + "/Mod.bpppak") && files.Read("/Packed/Maps/One.txt", data) && data == "from the folder" && files.List("/Packed/Maps").size() == 1);
    files.Unmount("/Mods", "memory");
    CHECK(files.Read("/Mods/Maps/One.txt", data) && data == "from the folder");
    files.WriteAsync("/Mods/New/Four.txt", "four").Wait();
    CHECK(files.Read("/Mods/New/Four.txt", data) && data == "four" && !files.Write("/Packed/No.txt", "x"));
    // A damaged pack is refused, and a damaged file inside of it is not given out.
    std::string pack;
    { std::ifstream in(root + "/Mod.bpppak", std::ios::binary); pack.assign(std::istreambuf_iterator<char>(in), {}); }
    int refused = 0;
    for (size_t i = 0; i < pack.size(); i += 3) {
        auto broken = pack;
        broken[i] = char(broken[i] ^ 0x5A);
        { std::ofstream(root + "/Broken.bpppak", std::ios::binary) << broken; }
        FPackFile file;
        refused += !file.Open(root + "/Broken.bpppak") || !file.Read("Maps/One.txt", data) || !file.Read("Two.txt", data);
    }
    CHECK(refused == int((pack.size() + 2) / 3));
    files.Unmount("/Mods"); files.Unmount("/Packed");
    FTaskGraph::Shutdown();
}
void Settings() {
    auto& config = FConfig::File("TestValues");
    std::string changed;
    config.OnChanged = [&](const std::string& path) { changed = path; };
    CHECK(config.Get("Enemies/Count", 5) == 5 && config.Get("Title", "none") == "none");
    config.Set("Enemies/Count", 8, FConfig::ELayer::Project);
    config.Set("Enemies/Count", 9);
    config.Set("Enemies/Names", std::vector<std::string>{"A", "B"});
    CHECK(changed == "Enemies/Names" && config.Get("Enemies/Count", 5) == 9 && config.Get("Enemies/Names", std::vector<std::string>()).size() == 2);
    config.Reset("Enemies/Count");
    CHECK(config.Get("Enemies/Count", 5) == 8);
    config.Reset("Enemies/Names"); config.Reset("Enemies/Count", FConfig::ELayer::Project);
    CHECK(config.Get("Enemies/Count", 5) == 5 && config.Find("Enemies").IsNull());
    FConfig::Forget();
    int heard = 0;
    { auto listening = GlobalMessages().Subscribe<int>([&](const int& v) { heard += v; }); GlobalMessages().Queue(3); CHECK(heard == 0); GlobalMessages().Flush(); GlobalMessages().Publish(4); }
    GlobalMessages().Publish(100);
    CHECK(heard == 7);
}
void Backups() {
    namespace fs = std::filesystem;
    const std::string root = "build/test-run/backup/";
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root + "Content", error); fs::create_directories(root + "Saved", error);
    const auto write = [&](const char* name, const std::string& text) { std::ofstream(root + name, std::ios::binary) << text; };
    const auto read = [&](const char* name) { std::ifstream in(root + name, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); };
    write("Content/A.txt", "first"); write("Content/B.txt", "same"); write("Saved/Game.sav", "not copied"); write("Game.bppproject", "{}");
    FProjectBackup backup(root);
    CHECK(backup.Make("One").empty());
    write("Content/A.txt", "second one"); write("Content/C.txt", "new"); fs::remove(root + "Content/B.txt", error);
    CHECK(backup.Make("Two").empty());
    auto copies = backup.List();
    CHECK(copies.size() == 2 && copies[1].Reason == "One" && copies[1].Files == 3 && copies[0].Files == 3);
    const auto changes = backup.Compare(copies[1].Name);
    CHECK(changes.size() == 3 && backup.Compare(copies[0].Name).empty());
    CHECK(backup.Restore(copies[1].Name).empty() && read("Content/A.txt") == "first" && read("Content/B.txt") == "same" && !fs::exists(root + "Content/C.txt") && read("Saved/Game.sav") == "not copied" && backup.Compare(copies[1].Name).empty());
    CHECK(backup.Restore(copies[0].Name).empty() && read("Content/A.txt") == "second one" && read("Content/C.txt") == "new");
    // A damaged store changes nothing.
    for (fs::recursive_directory_iterator it(root + "Saved/Backups/Files"), end; it != end; ++it) if (it->is_regular_file() && it->file_size() == 5) std::ofstream(it->path(), std::ios::binary) << "wrong";
    CHECK(!backup.Restore(copies[1].Name).empty() && read("Content/A.txt") == "second one");
    // Only the newest copies stay, and what they do not need goes.
    CHECK(backup.Make("Three", 1).empty() && backup.List().size() == 1);
    size_t stored = 0;
    for (fs::recursive_directory_iterator it(root + "Saved/Backups/Files"), end; it != end; ++it) stored += it->is_regular_file();
    CHECK(stored == 3);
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
    MoreTasks();
    Allocators();
    Saving();
    Files();
    Settings();
    Backups();
    Timers();
    Console();
    Profiler();
    Watcher();
    Parallel();
    Containers();
    Counters();
    return Finish("Core systems");
}
