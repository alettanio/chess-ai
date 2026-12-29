#pragma once
#include "Core/ReflectionMarkers.hpp"
#include <cstdint>
#include <string>

BppEnum()
enum class EFixtureMode : uint8_t { Idle, Walk = 4, Run };

BppClass(Category="Tests")
class ReflectionBase {
public:
    virtual ~ReflectionBase() = default;
    int calls = 0;
    BppFunction()
    void Touch() { ++calls; }
};

namespace Fixture {
// Exercises every type accepted by BppHeaderTool.
BppClass()
class ReflectionTarget : public ReflectionBase {
public:
    BppProperty(Min=0, Max=10)
    float speed = 1.5f;
    BppProperty(ReadOnly)
    int generation = 7;
    BppProperty()
    std::string title = "none";

    // Adds two numbers.
    BppFunction(Category="Math")
    int Add(int a, int b) { ++calls; return a + b; }
    BppFunction()
    void Rename(const std::string& name) { title = name; }
    BppFunction()
    void SetMode(EFixtureMode value) { mode = value; }
    BppFunction()
    std::string Describe(bool upper, float scale) const { return (upper ? "UP:" : "low:") + std::to_string(int(speed * scale)); }
    EFixtureMode mode = EFixtureMode::Idle;
};
}
