#pragma once
#include "Core/Core.h"
#include "Core/GameplayTags.hpp"
#include "Core/Object.hpp"
#include "Core/Reflection.hpp"
#include "Core/ReflectionMarkers.hpp"

namespace Test {
BppEnum()
enum class ERarity { Common, Rare = 5, Epic };

/** Something to carry. */
BppStruct()
struct FItem {
    BppProperty()
    std::string Name = "Stone";
    BppProperty(Min=0, Max=99)
    int Count = 1;
    BppProperty()
    ERarity Rarity = ERarity::Common;
    bool operator==(const FItem& b) const { return Name == b.Name && Count == b.Count && Rarity == b.Rarity; }
};
BppStruct()
struct FBag {
    BppProperty()
    std::vector<FItem> Items;
    BppProperty()
    std::map<std::string, std::vector<int>> Marks;
};

BppClass(Abstract)
class UThing : public UObject {
public:
    BppProperty()
    int Weight = 3;
};
BppClass()
class UChest : public UThing {
public:
    BppProperty(Category="Content", Tooltip="All of it")
    FBag Bag;
    BppProperty()
    std::set<int> Keys;
    BppProperty()
    std::map<int, bool> Doors = {{1, true}};
    BppProperty()
    FGameplayTagContainer Tags;
    BppProperty()
    FUuid Id;
    BppProperty(Transient)
    float Heat = 0;
    BppProperty(ReadOnly)
    std::vector<float> Fixed = {1.5f, 2};
    BppProperty()
    int64_t Large = 0;
    BppFunction()
    int Put(FItem Item, std::vector<std::string> Labels) { Bag.Items.push_back(Item); return int(Bag.Items.size() * 10 + Labels.size()); }
    BppFunction()
    std::vector<FItem> Take() { return Bag.Items; }
};
/** Its constructor needs a value, so it cannot be created by name. */
BppClass()
class UNamed : public UObject { public: explicit UNamed(int number) : Number(number) {} int Number; };
}
