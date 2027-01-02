#include "Core/Object.hpp"
#include "Core/Core.h"
#include "Core/Reflection.hpp"
#include <atomic>
#include <mutex>
#include <vector>

namespace {
/** Blocks never move, so other threads can look up an object while new ones are added. */
struct Registry {
    static constexpr uint32_t BlockSize = 4096, MaxBlocks = 4096;
    struct Slot { std::atomic<UObject*> object{nullptr}; std::atomic<uint32_t> generation{1}; };
    std::atomic<Slot*> blocks[MaxBlocks]{};
    std::mutex guard;
    std::vector<uint32_t> free;
    uint32_t next = 0;
    std::atomic<size_t> count{0};

    Slot* At(uint32_t index) const {
        if (index / BlockSize >= MaxBlocks) return nullptr;
        auto* block = blocks[index / BlockSize].load(std::memory_order_acquire);
        return block ? block + index % BlockSize : nullptr;
    }
    FObjectHandle Add(UObject* object) {
        std::lock_guard<std::mutex> lock(guard);
        uint32_t index;
        if (!free.empty()) { index = free.back(); free.pop_back(); }
        else {
            index = next;
            if (index / BlockSize >= MaxBlocks) return {};
            if (index % BlockSize == 0) blocks[index / BlockSize].store(new Slot[BlockSize], std::memory_order_release);
            ++next;
        }
        auto* slot = At(index);
        slot->object.store(object, std::memory_order_release);
        ++count;
        return {index, slot->generation.load(std::memory_order_relaxed)};
    }
    void Remove(FObjectHandle handle) {
        std::lock_guard<std::mutex> lock(guard);
        auto* slot = At(handle.Index);
        if (!slot) return;
        slot->generation.fetch_add(1, std::memory_order_acq_rel);
        slot->object.store(nullptr, std::memory_order_release);
        free.push_back(handle.Index);
        --count;
    }
};
/** Lives until the process ends, because objects of other modules may be destroyed later than this file. */
Registry& Objects() { static auto* registry = new Registry(); return *registry; }
}

UObject::UObject() : handle(Objects().Add(this)) {}
UObject::UObject(const UObject& other) : Class(other.Class), handle(Objects().Add(this)) {}
UObject::~UObject() { Objects().Remove(handle); }
bool UObject::IsA(const std::string& name) const { return Class && (Class->Name == name || BppClassRegistry::Get().IsChildOf(Class, name)); }
UObject* UObject::New(const std::string& name) {
    const auto* type = BppClassRegistry::Get().FindClass(name);
    return type && type->CreateObject ? type->CreateObject() : nullptr;
}
UObject* UObject::Find(FObjectHandle handle) {
    if (!handle) return nullptr;
    const auto* slot = Objects().At(handle.Index);
    if (!slot || slot->generation.load(std::memory_order_acquire) != handle.Generation) return nullptr;
    return slot->object.load(std::memory_order_acquire);
}
size_t UObject::Count() { return Objects().count; }
