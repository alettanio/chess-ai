// Objects with weak references, unique numbers, tags, messages, delegates, and properties of every type.
#include "../Systems/Check.hpp"
#include "TestObjects.hpp"
#include "Core/Core.h"
#include "Core/MessageBus.hpp"
#include <filesystem>
#include <memory>
#include <thread>
using namespace Test;

namespace {
void Objects() {
    const auto before = UObject::Count();
    std::unique_ptr<UObject> object(UObject::New("UChest"));
    CHECK(object && object->Class && object->Class->Name == "UChest" && object->IsA("UThing") && object->IsA("UObject") && !object->IsA("UNamed"));
    CHECK(!UObject::New("UThing") && !UObject::New("UNamed") && !UObject::New("Nothing"));
    TWeakObjectPtr<UChest> chest(dynamic_cast<UChest*>(object.get()));
    TWeakObjectPtr<UNamed> wrong;
    CHECK(chest && chest->Weight == 3 && !wrong && UObject::Count() == before + 1);
    const auto id = object->GetUuid();
    CHECK(id.IsValid() && id == object->GetUuid());
    object.reset();
    CHECK(!chest && UObject::Count() == before);
    // The place is used again, but the old handle must not find the new object.
    std::unique_ptr<UObject> next(UObject::New("UChest"));
    CHECK(!chest && chest != TWeakObjectPtr<UChest>(static_cast<UChest*>(next.get())));
    CHECK(TWeakObjectPtr<UObject>(next.get()).Get() == next.get());
    UChest copy(*static_cast<UChest*>(next.get()));
    CHECK(copy.GetHandle() != next->GetHandle());
    const auto list = BppClassRegistry::Get().ChildrenOf("UObject");
    CHECK(std::find(list.begin(), list.end(), "UChest") != list.end() && std::find(list.begin(), list.end(), "UThing") == list.end());
    // Objects come and go on several threads.
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) threads.emplace_back([] { for (int i = 0; i < 5000; ++i) { UChest object; const auto handle = object.GetHandle(); if (UObject::Find(handle) != &object) ++g_Failures; } });
    for (auto& thread : threads) thread.join();
    CHECK(UObject::Count() == before + 2);
}
void Numbers() {
    std::set<FUuid> seen;
    for (int i = 0; i < 1000; ++i) seen.insert(FUuid::New());
    CHECK(seen.size() == 1000);
    const auto id = FUuid::New();
    CHECK(FUuid::Parse(id.ToString()) == id && id.ToString().size() == 36 && id.ToString()[14] == '4');
    CHECK(FUuid::Parse("6BA7B810-9dad-41d1-80b4-00c04fd430c8").ToString() == "6ba7b810-9dad-41d1-80b4-00c04fd430c8");
    for (const char* bad : {"", "6ba7b810", "6ba7b810-9dad-41d1-80b4-00c04fd430cg", "6ba7b8109-dad-41d1-80b4-00c04fd430c8"}) CHECK(!FUuid::Parse(bad).IsValid());
    CHECK(FUuid::FromName("a") == FUuid::FromName("a") && FUuid::FromName("a") != FUuid::FromName("b"));
}
void Properties() {
    UChest chest;
    const auto* type = BppClassRegistry::Get().FindClass("UChest");
    CHECK(type && type->FindProperty("Weight"));
    if (!type) return;
    chest.Bag.Items = {{"Sword", 1, ERarity::Epic}, {"\"Quote\"\n", 7, ERarity::Rare}};
    chest.Bag.Marks = {{"a", {1, 2, 3}}, {"", {}}};
    chest.Keys = {5, -2};
    chest.Doors = {{3, false}, {4, true}};
    chest.Tags = {"Enemy.Boss", "Fire"};
    chest.Id = FUuid::New();
    chest.Large = 9007199254740993ll;
    chest.Weight = 11;
    chest.Heat = 40;
    const auto saved = SaveProperties(*type, &chest);
    CHECK(!saved.Has("Heat") && saved["Bag"]["Items"].Size() == 2);
    FJson read;
    CHECK(FJson::Parse(saved.ToString(), read));
    UChest other;
    LoadProperties(*type, &other, read);
    CHECK(other.Bag.Items == chest.Bag.Items && other.Bag.Marks == chest.Bag.Marks && other.Keys == chest.Keys && other.Doors == chest.Doors && other.Weight == 11);
    CHECK(other.Tags.HasTagExact("Enemy.Boss") && other.Id == chest.Id && other.Large == chest.Large);
    // The same through BppValue, as scenes and new code do it.
    UChest third;
    for (const auto& property : type->Properties) property.Set(&third, property.Get(&chest));
    CHECK(third.Bag.Items == chest.Bag.Items && third.Doors == chest.Doors && third.Large == chest.Large);
    CHECK(!type->FindProperty("Fixed")->Set(&third, BppValue("[]")) && third.Fixed.size() == 2);
    // Only what differs from a new object.
    UChest fresh, changed;
    changed.Keys = {1};
    const auto difference = SaveProperties(*type, &changed, &fresh);
    CHECK(difference.Size() == 1 && difference.Has("Keys"));
    // Limits work inside of structs, and damaged text changes nothing important.
    type->FindProperty("Bag")->Set(&third, BppValue("{\"Items\":[{\"Count\":500},{\"Name\":\"X\"}]}"));
    CHECK(third.Bag.Items.size() == 2 && third.Bag.Items[0].Count == 99 && third.Bag.Items[0].Name == "Stone" && third.Bag.Items[1].Name == "X");
    type->FindProperty("Bag")->Set(&third, BppValue("{{{"));
    CHECK(third.Bag.Items.empty());

    const auto& node = *type->FindProperty("Bag")->Node;
    CHECK(node.Kind == EBppKind::Struct && node.Name == "FBag" && type->FindProperty("Bag")->IsCompound() && !type->FindProperty("Weight")->IsCompound());
    const auto* bag = BppClassRegistry::Get().FindStruct("FBag");
    CHECK(bag && bag->Properties.size() == 2 && bag->Properties[0].Node->Kind == EBppKind::Array && bag->Properties[0].Node->Value->Name == "FItem" && bag->Properties[1].Node->Value->Kind == EBppKind::Array);
    CHECK(bag && bag->Properties[0].TypeName == "vector<FItem>");

    const auto* put = type->FindFunction("Put");
    BppValue arguments[] = {BppValue("{\"Name\":\"Map\",\"Count\":2}"), BppValue("[\"a\",\"b\"]")}, result;
    CHECK(put && put->Call(&fresh, arguments, 2, &result) && result.AsInt() == 12 && fresh.Bag.Items[0].Name == "Map");
    CHECK(type->FindFunction("Take")->Call(&fresh, nullptr, 0, &result) && result.AsString().find("\"Map\"") != std::string::npos);
}
void Differences() {
    const auto parse = [](const char* text) { FJson json; CHECK(FJson::Parse(text, json)); return json; };
    const auto a = parse(R"({"x":1,"list":[1,2],"in":{"a":1,"b":2},"old":true})"), b = parse(R"({"list":[1,3],"x":1,"in":{"a":1,"b":5,"c":[]},"new":"n"})");
    const auto change = DiffJson(a, b);
    CHECK(!change.Has("x") && change.Has("old") && change["in"].Size() == 2);
    auto merged = a;
    MergeJson(merged, change);
    CHECK(EqualJson(merged, b) && DiffJson(a, a).IsNull() && DiffJson(merged, b).IsNull());
}
void Tags() {
    FGameplayTagContainer tags{"Enemy.Boss.Fire", "State.Burning", "Enemy.Boss.Fire", "", ".x", "a..b"};
    CHECK(tags.Num() == 2 && tags.HasTag("Enemy") && tags.HasTag("Enemy.Boss") && !tags.HasTag("Enemy.Bo") && !tags.HasTagExact("Enemy"));
    CHECK(FGameplayTag("Enemy.Boss").GetParent() == FGameplayTag("Enemy") && !FGameplayTag("Enemy").GetParent().IsValid());
    CHECK((FGameplayTagQuery{{"Enemy"}, {"State.Burning", "State.Wet"}, {"State.Dead"}}.Matches(tags)) && !(FGameplayTagQuery{{}, {}, {"Enemy"}}.Matches(tags)));
    CHECK(tags.Remove("State.Burning") && !tags.Remove("State.Burning"));
}
void Messages() {
    struct FScored { int Points; };
    FMessageBus bus;
    std::vector<int> order;
    auto late = bus.Subscribe<FScored>([&](const FScored& m) { order.push_back(m.Points * 10); }, 5);
    FSubscription second;
    auto first = bus.Subscribe<FScored>([&](const FScored& m) { order.push_back(m.Points); second.Reset(); });
    second = bus.Subscribe<FScored>([&](const FScored&) { order.push_back(-1); }, 1);
    CHECK(bus.Publish(FScored{2}) == 2 && order == (std::vector<int>{2, 20}));
    late.Reset();
    CHECK(bus.Publish(FScored{3}) == 1 && bus.Publish(1.5f) == 0);
    std::thread([&] { bus.Queue(FScored{4}); }).join();
    CHECK(order.back() == 3);
    bus.Flush();
    CHECK(order.back() == 4);
    // A message that is queued by a listener waits for the next round.
    auto again = bus.Subscribe<int>([&](const int& n) { order.push_back(100 + n); if (n < 3) bus.Queue(n + 1); });
    bus.Queue(1);
    bus.Flush();
    CHECK(order.back() == 101);
    bus.Flush();
    CHECK(order.back() == 102);
}
void Delegates() {
    TMulticastDelegate<int> event;
    int sum = 0;
    const auto a = event.Add([&](int n) { sum += n; });
    uint64_t b = 0;
    event.Add([&](int) { event.Remove(b); });
    b = event.Add([&](int) { sum += 1000; });
    event.Broadcast(5);
    CHECK(sum == 5 && event.Remove(a) && !event.Remove(a));
    event.Broadcast(5);
    CHECK(sum == 5 && event.IsBound());
}
void SafeFiles() {
    std::filesystem::create_directory("safe");
    const std::filesystem::path file = std::filesystem::path("safe") / std::filesystem::u8path("za\u017c.json");
    CHECK(BPP::WriteFileSafely(file, "one") && BPP::WriteFileSafely(file, "two") && std::filesystem::file_size(file) == 3);
    CHECK(!BPP::WriteFileSafely("missing/folder/file.txt", "x"));
    size_t files = 0;
    for (const auto& unused : std::filesystem::directory_iterator("safe")) { (void)unused; ++files; }
    CHECK(files == 1);
}
}
int main() {
    Objects();
    Numbers();
    Properties();
    Differences();
    Tags();
    Messages();
    Delegates();
    SafeFiles();
    return Finish("object-tests");
}
