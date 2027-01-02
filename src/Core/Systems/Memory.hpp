#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

/**
 * @brief Memory for data that lives until the end of a frame or a task.
 * Allocation only moves a pointer. Reset keeps the blocks, so a warm arena never calls the heap.
 */
class FArena {
public:
    explicit FArena(size_t blockSize = 64 * 1024) : BlockSize(blockSize) {}
    FArena(const FArena&) = delete;
    FArena& operator=(const FArena&) = delete;
    ~FArena() { Destroy(0); }

    void* Allocate(size_t bytes, size_t alignment = alignof(std::max_align_t)) {
        for (;;) {
            if (Current < Blocks.size()) {
                auto& block = Blocks[Current];
                void* place = block.data.get() + Offset;
                size_t space = block.size - Offset;
                if (std::align(alignment, bytes, place, space)) {
                    Offset = size_t(static_cast<std::byte*>(place) - block.data.get()) + bytes;
                    return place;
                }
                if (Current + 1 < Blocks.size() || Offset) { ++Current; Offset = 0; continue; }
            }
            const size_t size = bytes + alignment > BlockSize ? bytes + alignment : BlockSize;
            Blocks.insert(Blocks.begin() + std::ptrdiff_t(Current), Block{std::make_unique<std::byte[]>(size), size});
            Offset = 0;
        }
    }
    /** @brief Create an object. Its destructor runs in Reset, or never for trivial types. */
    template<class T, class... Args> T* New(Args&&... args) {
        T* object = new (Allocate(sizeof(T), alignof(T))) T(std::forward<Args>(args)...);
        if constexpr (!std::is_trivially_destructible_v<T>) Destructors.push_back({object, [](void* p) { static_cast<T*>(p)->~T(); }});
        return object;
    }
    template<class T> T* NewArray(size_t count) {
        static_assert(std::is_trivially_destructible_v<T>, "Arena arrays never run destructors");
        T* items = static_cast<T*>(Allocate(sizeof(T) * count, alignof(T)));
        for (size_t i = 0; i < count; ++i) new (items + i) T();
        return items;
    }
    void Reset() { Destroy(0); Current = 0; Offset = 0; }
    size_t Capacity() const { size_t total = 0; for (const auto& b : Blocks) total += b.size; return total; }

    /** @brief Releases everything allocated after it was created. */
    class Scope {
    public:
        explicit Scope(FArena& arena) : Arena(arena), Block(arena.Current), Offset(arena.Offset), Count(arena.Destructors.size()) {}
        ~Scope() { Arena.Destroy(Count); Arena.Current = Block; Arena.Offset = Offset; }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    private:
        FArena& Arena;
        size_t Block, Offset, Count;
    };
private:
    struct Block { std::unique_ptr<std::byte[]> data; size_t size; };
    struct Destructor { void* object; void (*run)(void*); };
    std::vector<Block> Blocks;
    std::vector<Destructor> Destructors;
    size_t BlockSize, Current = 0, Offset = 0;
    void Destroy(size_t keep) {
        while (Destructors.size() > keep) { const auto last = Destructors.back(); Destructors.pop_back(); last.run(last.object); }
    }
};

/** @brief Lets containers of the standard library use an arena. Memory of a vector that grew is free again only after Reset. */
template<class T> struct TArenaAllocator {
    using value_type = T;
    FArena* Arena;
    TArenaAllocator(FArena& arena) : Arena(&arena) {}
    template<class U> TArenaAllocator(const TArenaAllocator<U>& other) : Arena(other.Arena) {}
    T* allocate(size_t count) { return static_cast<T*>(Arena->Allocate(count * sizeof(T), alignof(T))); }
    void deallocate(T*, size_t) {}
    template<class U> bool operator==(const TArenaAllocator<U>& other) const { return Arena == other.Arena; }
    template<class U> bool operator!=(const TArenaAllocator<U>& other) const { return Arena != other.Arena; }
};
/** @brief List that takes its memory from an arena: TArenaVector<AActor*> Near(GetWorld()->GetFrameArena()); */
template<class T> using TArenaVector = std::vector<T, TArenaAllocator<T>>;

/**
 * @brief Memory in the order of a stack: what was taken last is given back first. It never grows.
 *
 *     FStackAllocator Stack(64 * 1024);
 *     { FStackAllocator::Scope Level(Stack); float* Row = Stack.NewArray<float>(Width); ... }     // free again
 */
class FStackAllocator {
public:
    explicit FStackAllocator(size_t bytes) : memory(new std::byte[bytes]), size(bytes) {}
    /** @brief Null when it is full. */
    void* Allocate(size_t bytes, size_t alignment = alignof(std::max_align_t)) {
        void* place = memory.get() + used;
        size_t space = size - used;
        if (!std::align(alignment, bytes, place, space)) return nullptr;
        used = size_t(static_cast<std::byte*>(place) - memory.get()) + bytes;
        if (used > most) most = used;
        return place;
    }
    template<class T> T* NewArray(size_t count) {
        static_assert(std::is_trivially_destructible_v<T>, "The stack never runs destructors");
        if (count > size / sizeof(T)) return nullptr;
        T* items = static_cast<T*>(Allocate(sizeof(T) * count, alignof(T)));
        if (items) for (size_t i = 0; i < count; ++i) new (items + i) T();
        return items;
    }
    size_t Used() const { return used; }
    size_t Capacity() const { return size; }
    /** @brief Most bytes that were in use at once. Helps to choose the size. */
    size_t Peak() const { return most; }
    class Scope {
    public:
        explicit Scope(FStackAllocator& stack) : Stack(stack), Mark(stack.used) {}
        ~Scope() { Stack.used = Mark; }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    private:
        FStackAllocator& Stack;
        size_t Mark;
    };
private:
    std::unique_ptr<std::byte[]> memory;
    size_t size, used = 0, most = 0;
};

/**
 * @brief Memory of the last frames. What was made in a frame stays readable for Frames - 1 more, for example for the graphics card.
 */
template<size_t Frames = 2> class TFrameAllocator {
public:
    /** @brief Arena of the present frame. */
    FArena& Get() { return arenas[index]; }
    /** @brief Arena of an earlier frame, 1 is the last one. */
    FArena& Before(size_t frames) { return arenas[(index + Frames - frames % Frames) % Frames]; }
    /** @brief Start a frame and forget the oldest one. */
    void Next() { index = (index + 1) % Frames; arenas[index].Reset(); }
private:
    FArena arenas[Frames];
    size_t index = 0;
};

/**
 * @brief Keeps objects that are expensive to make and gives them out again.
 *
 *     TReusePool<std::vector<char>> Buffers([](auto& Buffer) { Buffer.clear(); });
 *     auto Buffer = Buffers.Take();            // goes back by itself
 */
template<class T> class TReusePool {
public:
    explicit TReusePool(void (*clean)(T&) = nullptr, size_t keep = 64) : state(std::make_shared<FState>()) { state->clean = clean; state->keep = keep; }
    std::shared_ptr<T> Take() {
        std::unique_ptr<T> object;
        { std::lock_guard<std::mutex> lock(state->guard); if (!state->free.empty()) { object = std::move(state->free.back()); state->free.pop_back(); } }
        if (!object) object = std::make_unique<T>();
        // The pool may be gone before the last object comes back.
        return std::shared_ptr<T>(object.release(), [home = std::weak_ptr<FState>(state)](T* used) {
            std::unique_ptr<T> back(used);
            const auto pool = home.lock();
            if (!pool) return;
            if (pool->clean) pool->clean(*back);
            std::lock_guard<std::mutex> lock(pool->guard);
            if (pool->free.size() < pool->keep) pool->free.push_back(std::move(back));
        });
    }
    size_t NumFree() const { std::lock_guard<std::mutex> lock(state->guard); return state->free.size(); }
private:
    struct FState { mutable std::mutex guard; std::vector<std::unique_ptr<T>> free; void (*clean)(T&) = nullptr; size_t keep = 64; };
    std::shared_ptr<FState> state;
};

/** @brief Stable reference to a pool object. It stops resolving when the object is removed. */
struct FHandle {
    uint32_t Index = UINT32_MAX, Generation = 0;
    explicit operator bool() const { return Index != UINT32_MAX; }
    bool operator==(const FHandle& o) const { return Index == o.Index && Generation == o.Generation; }
    bool operator!=(const FHandle& o) const { return !(*this == o); }
};

/**
 * @brief Objects of one type in blocks of 64.
 * Addresses never change and removed places are reused. Handles detect use after removal.
 */
template<class T> class TPool {
public:
    TPool() = default;
    TPool(const TPool&) = delete;
    TPool& operator=(const TPool&) = delete;
    ~TPool() { Clear(); }

    template<class... Args> FHandle Add(Args&&... args) {
        if (Free == UINT32_MAX) {
            const auto base = uint32_t(Blocks.size() * BlockCount);
            Blocks.push_back(std::make_unique<Block>());
            for (uint32_t i = BlockCount; i-- > 0;) { Blocks.back()->slots[i].next = Free; Free = base + i; }
        }
        const uint32_t index = Free;
        auto& slot = At(index);
        const uint32_t next = slot.next;
        // The place leaves the free list only after the constructor succeeded.
        new (slot.storage) T(std::forward<Args>(args)...);
        Free = next;
        slot.used = true;
        ++Used;
        return {index, slot.generation};
    }
    bool Remove(FHandle handle) {
        T* object = Get(handle);
        if (!object) return false;
        auto& slot = At(handle.Index);
        slot.used = false;
        ++slot.generation;
        --Used;
        object->~T();
        slot.next = Free;
        Free = handle.Index;
        return true;
    }
    T* Get(FHandle handle) {
        if (handle.Index >= Blocks.size() * BlockCount) return nullptr;
        auto& slot = At(handle.Index);
        return slot.used && slot.generation == handle.Generation ? slot.Object() : nullptr;
    }
    const T* Get(FHandle handle) const { return const_cast<TPool*>(this)->Get(handle); }
    /** @brief Visit objects in memory order. The callback may remove the visited object. */
    template<class F> void ForEach(F&& visit) {
        for (uint32_t i = 0; i < Blocks.size() * BlockCount; ++i) if (auto& slot = At(i); slot.used) visit(FHandle{i, slot.generation}, *slot.Object());
    }
    void Clear() { ForEach([this](FHandle handle, T&) { Remove(handle); }); }
    size_t Num() const { return Used; }
private:
    static constexpr uint32_t BlockCount = 64;
    struct Slot {
        alignas(T) std::byte storage[sizeof(T)];
        uint32_t next = UINT32_MAX, generation = 1;
        bool used = false;
        T* Object() { return std::launder(reinterpret_cast<T*>(storage)); }
    };
    struct Block { Slot slots[BlockCount]; };
    std::vector<std::unique_ptr<Block>> Blocks;
    uint32_t Free = UINT32_MAX;
    size_t Used = 0;
    Slot& At(uint32_t index) { return Blocks[index / BlockCount]->slots[index % BlockCount]; }
};
